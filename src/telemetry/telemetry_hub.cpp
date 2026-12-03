#include "telemetry_hub.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace hud {

namespace {

uint32_t LerpRgb(uint32_t c0, uint32_t c1, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    int r0 = (c0 >> 16) & 0xFF, g0 = (c0 >> 8) & 0xFF, b0 = c0 & 0xFF;
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r = static_cast<int>(std::lround(r0 + (r1 - r0) * t));
    int g = static_cast<int>(std::lround(g0 + (g1 - g0) * t));
    int b = static_cast<int>(std::lround(b0 + (b1 - b0) * t));
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

} // namespace

TelemetryHub::TelemetryHub() = default;

TelemetryHub::~TelemetryHub() {
    Stop();
}

void TelemetryHub::Start(const AppConfig& initialCfg) {
    if (running_.load()) return;
    {
        std::lock_guard<std::mutex> lk(cfgMutex_);
        cfg_ = initialCfg;
    }

    gpu_.Initialize();
    cpu_.Initialize();
    etw_.Start();

    running_.store(true);
    worker_ = std::thread(&TelemetryHub::WorkerLoop, this);
}

void TelemetryHub::Stop() {
    running_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    etw_.Stop();
    cpu_.Shutdown();
    gpu_.Shutdown();
}

void TelemetryHub::UpdateConfig(const AppConfig& cfg) {
    std::lock_guard<std::mutex> lk(cfgMutex_);
    cfg_ = cfg;
}

void TelemetryHub::ResetFrameStats() {
    etw_.ResetStats();
}

TelemetrySnapshot TelemetryHub::GetSnapshot() {
    std::lock_guard<std::mutex> lk(snapMutex_);
    TelemetrySnapshot copy = latest_;
    // Refresh instant frame stats directly for crisp 60Hz frametime graph updates
    etw_.FillSnapshot(copy);
    AppConfig cfgCopy;
    {
        std::lock_guard<std::mutex> clk(cfgMutex_);
        cfgCopy = cfg_;
    }
    ComputeHealthAndAccent(copy, cfgCopy);
    return copy;
}

void TelemetryHub::WorkerLoop() {
    while (running_.load()) {
        AppConfig cfgCopy;
        {
            std::lock_guard<std::mutex> lk(cfgMutex_);
            cfgCopy = cfg_;
        }

        TelemetrySnapshot snap{};
        gpu_.Poll(snap);
        cpu_.Poll(snap);
        etw_.FillSnapshot(snap);

        uint32_t islandRgb = 0;
        if (ReadWindhawkLiveArtColor(islandRgb)) {
            snap.islandSyncValid = true;
            snap.islandSyncRgb = islandRgb;
        }

        ComputeHealthAndAccent(snap, cfgCopy);

        {
            std::lock_guard<std::mutex> lk(snapMutex_);
            latest_ = snap;
        }

        int sleepMs = std::clamp(cfgCopy.pollIntervalMs, 200, 2000);
        for (int elapsed = 0; elapsed < sleepMs && running_.load(); elapsed += 50) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

bool TelemetryHub::ReadWindhawkLiveArtColor(uint32_t& outRgb) {
    if (!islandPathScanned_) {
        islandPathScanned_ = true;
        HKEY root = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"SOFTWARE\\Windhawk\\Engine\\ModsWritable",
                          0, KEY_READ, &root) == ERROR_SUCCESS) {
            wchar_t sub[256] = {};
            DWORD idx = 0;
            while (true) {
                DWORD len = 256;
                if (RegEnumKeyExW(root, idx++, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
                    break;
                }
                std::wstring name(sub, len);
                std::wstring low = name;
                for (auto& c : low) c = towlower(c);
                if (low.find(L"dynamic-island") != std::wstring::npos) {
                    std::wstring base = L"SOFTWARE\\Windhawk\\Engine\\ModsWritable\\" + name;
                    HKEY testKey = nullptr;
                    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, (base + L"\\LocalStorage").c_str(), 0, KEY_READ, &testKey) == ERROR_SUCCESS) {
                        RegCloseKey(testKey);
                        cachedIslandRegPath_ = base + L"\\LocalStorage";
                    } else {
                        cachedIslandRegPath_ = base + L"\\Storage";
                    }
                    break;
                }
            }
            RegCloseKey(root);
        }
    }

    if (cachedIslandRegPath_.empty()) return false;

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, cachedIslandRegPath_.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }

    DWORD val = 0;
    DWORD type = 0;
    DWORD sz = sizeof(val);
    bool ok = false;
    if (RegQueryValueExW(key, L"liveArtColor", nullptr, &type, reinterpret_cast<LPBYTE>(&val), &sz) == ERROR_SUCCESS &&
        type == REG_DWORD) {
        if ((val & 0x01000000u) != 0) {
            outRgb = val & 0x00FFFFFFu;
            ok = true;
        }
    }
    RegCloseKey(key);
    return ok;
}

void TelemetryHub::ComputeHealthAndAccent(TelemetrySnapshot& snap, const AppConfig& cfg) {
    float severity = 0.0f;

    // GPU temperature contribution
    if (snap.hasGpuTemp) {
        float warn = cfg.gpuWarnTemp;
        float crit = std::max(warn + 5.0f, cfg.gpuCritTemp);
        if (snap.gpuTempC >= crit) {
            severity = std::max(severity, 1.0f);
        } else if (snap.gpuTempC >= warn) {
            float t = (snap.gpuTempC - warn) / (crit - warn);
            severity = std::max(severity, 0.45f + 0.55f * t);
        } else if (snap.gpuTempC >= warn - 10.0f) {
            float t = (snap.gpuTempC - (warn - 10.0f)) / 10.0f;
            severity = std::max(severity, 0.25f * t);
        }
    }

    // CPU temperature contribution
    if (snap.hasCpuTemp) {
        float warn = cfg.cpuWarnTemp;
        float crit = std::max(warn + 5.0f, cfg.cpuCritTemp);
        if (snap.cpuTempC >= crit) {
            severity = std::max(severity, 1.0f);
        } else if (snap.cpuTempC >= warn) {
            float t = (snap.cpuTempC - warn) / (crit - warn);
            severity = std::max(severity, 0.45f + 0.55f * t);
        } else if (snap.cpuTempC >= warn - 10.0f) {
            float t = (snap.cpuTempC - (warn - 10.0f)) / 10.0f;
            severity = std::max(severity, 0.25f * t);
        }
    }

    // Performance / Stutter contribution
    if (snap.hasFrames) {
        if (snap.stutterDetected) {
            severity = std::max(severity, 0.85f);
        }
        if (snap.fps > 1.0f && snap.fps < cfg.fpsWarnThreshold) {
            float drop = std::clamp((cfg.fpsWarnThreshold - snap.fps) / std::max(15.0f, cfg.fpsWarnThreshold * 0.5f), 0.0f, 1.0f);
            severity = std::max(severity, 0.5f + 0.5f * drop);
        }
    }

    snap.healthSeverity = std::clamp(severity, 0.0f, 1.0f);
    if (snap.healthSeverity >= 0.78f) {
        snap.health = HealthState::Critical;
    } else if (snap.healthSeverity >= 0.42f) {
        snap.health = HealthState::Warm;
    } else {
        snap.health = HealthState::Optimal;
    }

    // Compute dynamic accent color: Emerald (#34D399) -> Amber (#FBBF24) -> Coral Red (#FB4C56)
    constexpr uint32_t kColOptimal  = 0x34D399;
    constexpr uint32_t kColWarm     = 0xFBBF24;
    constexpr uint32_t kColCritical = 0xFB4C56;

    if (snap.healthSeverity < 0.5f) {
        snap.dynamicAccentRgb = LerpRgb(kColOptimal, kColWarm, snap.healthSeverity * 2.0f);
    } else {
        snap.dynamicAccentRgb = LerpRgb(kColWarm, kColCritical, (snap.healthSeverity - 0.5f) * 2.0f);
    }
}

} // namespace hud
