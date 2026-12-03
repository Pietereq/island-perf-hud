#pragma once

#include <string>
#include <array>
#include <cstdint>

namespace hud {

inline constexpr size_t kFrametimeHistorySize = 96;

enum class HealthState : int {
    Optimal = 0,  // Emerald / Cyan
    Warm = 1,     // Amber / Gold
    Critical = 2  // Coral / Red
};

struct TelemetrySnapshot {
    // Frame telemetry (ETW)
    bool etwAvailable = false;
    bool hasFrames = false;
    float fps = 0.0f;
    float avgFps = 0.0f;
    float fps1Low = 0.0f;
    float fps01Low = 0.0f;
    float frametimeMs = 0.0f;
    bool stutterDetected = false;
    std::array<float, kFrametimeHistorySize> frametimeHistory{};
    size_t frametimeCount = 0;
    std::wstring activeProcess;

    // GPU telemetry
    std::wstring gpuName;
    std::wstring gpuBackend; // "NVML", "AMD ADL", "DXGI/PDH"
    bool hasGpuTemp = false;
    float gpuTempC = 0.0f;
    bool hasGpuHotspot = false;
    float gpuHotspotC = 0.0f;
    bool hasGpuUsage = false;
    float gpuUsagePct = 0.0f;
    bool hasGpuClock = false;
    uint32_t gpuClockMhz = 0;
    bool hasGpuMemClock = false;
    uint32_t gpuMemClockMhz = 0;
    bool hasGpuPower = false;
    float gpuPowerW = 0.0f;
    bool hasGpuVram = false;
    float gpuVramUsedGb = 0.0f;
    float gpuVramTotalGb = 0.0f;
    bool hasGpuFan = false;
    uint32_t gpuFanPct = 0;

    // CPU telemetry
    std::wstring cpuName;
    std::wstring cpuTempSource; // "PawnIO (AMD)", "PawnIO (Intel)", "HWiNFO", "ACPI", "Brak"
    bool hasCpuTemp = false;
    float cpuTempC = 0.0f;
    bool hasCpuUsage = false;
    float cpuUsagePct = 0.0f;
    bool hasCpuClock = false;
    uint32_t cpuClockMhz = 0;
    bool hasCpuPower = false;
    float cpuPowerW = 0.0f;

    // System RAM
    float ramUsedGb = 0.0f;
    float ramTotalGb = 0.0f;

    // Dynamic visual health state
    HealthState health = HealthState::Optimal;
    float healthSeverity = 0.0f; // 0.0 (cool/smooth) .. 0.5 (warm) .. 1.0 (hot/stutter)
    uint32_t dynamicAccentRgb = 0x34D399; // Computed accent color (0xRRGGBB)
    uint32_t islandSyncRgb = 0x38BDF8;
    bool islandSyncValid = false;
};

} // namespace hud
