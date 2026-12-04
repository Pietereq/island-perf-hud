#include "etw_fps.h"

#include <evntrace.h>
#include <evntcons.h>
#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hud {

namespace {

constexpr wchar_t kSessionName[] = L"IslandPerfHud_ETW_Session";

// Microsoft-Windows-DXGI: {CA11C036-0102-4A2D-A6AD-F03CFED5D3C9}
constexpr GUID kDxgiProviderGuid = {
    0xCA11C036, 0x0102, 0x4A2D, {0xA6, 0xAD, 0xF0, 0x3C, 0xFE, 0xD5, 0xD3, 0xC9}
};

// Microsoft-Windows-D3D9: {783ACA0A-790E-4D7F-8451-AA850511C6B9}
constexpr GUID kD3d9ProviderGuid = {
    0x783ACA0A, 0x790E, 0x4D7F, {0x84, 0x51, 0xAA, 0x85, 0x05, 0x11, 0xC6, 0xB9}
};

// Microsoft-Windows-DXGKrnl: {802EC45A-1E99-4B83-9920-87C98277BA9D}
constexpr GUID kDxgKrnlProviderGuid = {
    0x802EC45A, 0x1E99, 0x4B83, {0x99, 0x20, 0x87, 0xC9, 0x82, 0x77, 0xBA, 0x9D}
};

bool IsGuidEqual(const GUID& a, const GUID& b) {
    return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}

std::wstring QueryProcessShortName(DWORD pid) {
    if (pid == 0) return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return {};
    wchar_t buf[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring name;
    if (QueryFullProcessImageNameW(h, 0, buf, &sz)) {
        std::wstring full(buf, sz);
        size_t slash = full.find_last_of(L"\\/");
        name = (slash != std::wstring::npos) ? full.substr(slash + 1) : full;
        if (name.size() > 4) {
            std::wstring tail = name.substr(name.size() - 4);
            for (auto& ch : tail) ch = towlower(ch);
            if (tail == L".exe") name.resize(name.size() - 4);
        }
    }
    CloseHandle(h);
    return name;
}

// Desktop / Electron / browser / chat apps that should NEVER hijack the FPS counter or wake Game-Only mode
bool IsIgnoredDesktopProcess(const std::wstring& lowerName) {
    static const wchar_t* kBlacklist[] = {
        L"dwm", L"csrss", L"explorer", L"shellexperiencehost", L"startmenuexperiencehost",
        L"searchhost", L"textinputhost", L"applicationframehost", L"lockapp", L"islandperfhud",
        L"chrome", L"msedge", L"msedgewebview2", L"firefox", L"brave", L"opera", L"vivaldi",
        L"discord", L"discordptb", L"discordcanary", L"spotify", L"slack", L"ms-teams",
        L"telegram", L"whatsapp", L"code", L"devenv", L"antigravity", L"cursor",
        L"steamwebhelper", L"steam", L"epicwebhelper", L"epicgameslauncher", L"riotclientux",
        L"battle.net", L"wallpaper32", L"wallpaper64", L"obs64", L"nvcontainer",
        L"nvidia overlay", L"radeonsoftware", L"windowsterminal", L"powershell", L"cmd",
        L"notepad", L"taskmgr", L"systemsettings", L"snippingtool"
    };
    for (const wchar_t* b : kBlacklist) {
        if (lowerName == b) return true;
    }
    return false;
}

} // namespace

std::atomic<EtwFpsTracker*> EtwFpsTracker::s_instance_{nullptr};

EtwFpsTracker::EtwFpsTracker() {
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    qpcFreq_ = static_cast<double>(freq.QuadPart);
    selfPid_ = GetCurrentProcessId();
}

EtwFpsTracker::~EtwFpsTracker() {
    Stop();
}

bool EtwFpsTracker::Start() {
    if (running_.load()) return true;
    stopRequested_.store(false);

    size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kSessionName) + 64;
    std::vector<uint8_t> propBuf(propsSize, 0);
    auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(propBuf.data());
    props->Wnode.BufferSize = static_cast<ULONG>(propsSize);
    props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
    ControlTraceW(0, kSessionName, props, EVENT_TRACE_CONTROL_STOP);

    std::fill(propBuf.begin(), propBuf.end(), 0);
    props->Wnode.BufferSize = static_cast<ULONG>(propsSize);
    props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    props->Wnode.ClientContext = 1;
    props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    props->BufferSize = 64;
    props->MinimumBuffers = 4;
    props->MaximumBuffers = 16;
    props->FlushTimer = 1;
    props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);

    TRACEHANDLE hSession = 0;
    ULONG status = StartTraceW(&hSession, kSessionName, props);
    if (status != ERROR_SUCCESS) return false;
    sessionHandle_ = hSession;

    EnableTraceEx2(sessionHandle_, &kDxgiProviderGuid, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                   TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, nullptr);
    EnableTraceEx2(sessionHandle_, &kD3d9ProviderGuid, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                   TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, nullptr);
    EnableTraceEx2(sessionHandle_, &kDxgKrnlProviderGuid, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                   TRACE_LEVEL_INFORMATION, 0x40ULL, 0, 0, nullptr);

    s_instance_.store(this);
    running_.store(true);
    traceThread_ = std::thread(&EtwFpsTracker::TraceThreadProc, this);
    return true;
}

void EtwFpsTracker::Stop() {
    stopRequested_.store(true);

    if (traceHandle_ != 0) {
        CloseTrace(traceHandle_);
        traceHandle_ = 0;
    }

    if (sessionHandle_ != 0) {
        size_t propsSize = sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kSessionName) + 64;
        std::vector<uint8_t> propBuf(propsSize, 0);
        auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(propBuf.data());
        props->Wnode.BufferSize = static_cast<ULONG>(propsSize);
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        ControlTraceW(sessionHandle_, kSessionName, props, EVENT_TRACE_CONTROL_STOP);
        sessionHandle_ = 0;
    }

    if (traceThread_.joinable()) {
        traceThread_.join();
    }
    running_.store(false);
    if (s_instance_.load() == this) {
        s_instance_.store(nullptr);
    }
}

void EtwFpsTracker::ResetStats() {
    std::lock_guard<std::mutex> lk(mutex_);
    recentWindowMs_.clear();
    statsWindowMs_.clear();
    graphRing_.fill(0.0f);
    graphHead_ = 0;
    graphCount_ = 0;
    totalFrames_ = 0;
    totalTimeMs_ = 0.0;
    lastFrameQpc_ = 0;
    lastPercentileQpc_ = 0;
    cachedFps1Low_ = 0.0f;
    cachedFps01Low_ = 0.0f;
    cachedStutter_ = false;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    sessionStartQpc_ = now.QuadPart;
}

void EtwFpsTracker::TraceThreadProc() {
    EVENT_TRACE_LOGFILEW logFile{};
    logFile.LoggerName = const_cast<LPWSTR>(kSessionName);
    logFile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
    logFile.EventRecordCallback = &EtwFpsTracker::StaticEventCallback;

    TRACEHANDLE hTrace = OpenTraceW(&logFile);
    if (hTrace == INVALID_PROCESSTRACE_HANDLE) {
        running_.store(false);
        return;
    }
    traceHandle_ = hTrace;

    ProcessTrace(&hTrace, 1, nullptr, nullptr);

    if (traceHandle_ != 0) {
        CloseTrace(traceHandle_);
        traceHandle_ = 0;
    }
    running_.store(false);
}

void WINAPI EtwFpsTracker::StaticEventCallback(EVENT_RECORD* rec) {
    auto* self = s_instance_.load(std::memory_order_relaxed);
    if (!self || !rec) return;

    const auto& hdr = rec->EventHeader;
    const auto& desc = hdr.EventDescriptor;
    bool isPresent = false;

    if (IsGuidEqual(hdr.ProviderId, kDxgiProviderGuid)) {
        if (desc.Id == 42 || desc.Id == 55) isPresent = true;
    } else if (IsGuidEqual(hdr.ProviderId, kD3d9ProviderGuid)) {
        if (desc.Id == 1) isPresent = true;
    } else if (IsGuidEqual(hdr.ProviderId, kDxgKrnlProviderGuid)) {
        if (desc.Id == 184) isPresent = true;
    }

    if (isPresent) {
        self->HandlePresentEvent(hdr.ProcessId, hdr.TimeStamp.QuadPart);
    }
}

void EtwFpsTracker::HandlePresentEvent(DWORD pid, int64_t qpc) {
    if (pid == 0 || pid == selfPid_) return;

    DWORD fgPid = 0;
    HWND fgWnd = GetForegroundWindow();
    if (fgWnd) {
        GetWindowThreadProcessId(fgWnd, &fgPid);
    }

    std::lock_guard<std::mutex> lk(mutex_);

    // Prevent unbounded growth of pidTable_ on long uptimes
    if (pidTable_.size() > 256) {
        pidTable_.clear();
    }

    auto& info = pidTable_[pid];
    if (!info.resolved) {
        info.shortName = QueryProcessShortName(pid);
        std::wstring low = info.shortName;
        for (auto& c : low) c = towlower(c);
        info.ignored = info.shortName.empty() || IsIgnoredDesktopProcess(low);
        info.resolved = true;
    }

    // Never let blacklisted desktop apps (Chrome, Discord, Spotify, etc.) hijack the FPS counter!
    if (info.ignored) return;

    if (qpc > info.lastQpc) {
        double dtMs = (qpc - info.lastQpc) * 1000.0 / qpcFreq_;
        if (dtMs > 2000.0) info.recentCount = 0;
        info.recentCount++;
        info.lastQpc = qpc;
    }

    DWORD targetPid = trackedPid_;
    if (fgPid != 0 && fgPid == pid) {
        targetPid = fgPid;
    } else {
        auto itFg = pidTable_.find(fgPid);
        bool fgActive = (itFg != pidTable_.end() && !itFg->second.ignored &&
                         ((qpc - itFg->second.lastQpc) * 1000.0 / qpcFreq_) < 1200.0);
        if (!fgActive) {
            // Track active 3D game even if user briefly focused taskbar/secondary monitor
            if (targetPid == 0 || ((qpc - lastAnyFrameQpc_) * 1000.0 / qpcFreq_) > 1500.0) {
                if (info.recentCount >= 4) {
                    targetPid = pid;
                }
            }
        }
    }

    if (pid != targetPid) return;

    if (trackedPid_ != targetPid) {
        trackedPid_ = targetPid;
        trackedName_ = info.shortName;
        recentWindowMs_.clear();
        statsWindowMs_.clear();
        graphRing_.fill(0.0f);
        graphHead_ = 0;
        graphCount_ = 0;
        totalFrames_ = 0;
        totalTimeMs_ = 0.0;
        lastFrameQpc_ = qpc;
        lastAnyFrameQpc_ = qpc;
        sessionStartQpc_ = qpc;
        lastPercentileQpc_ = 0;
        cachedFps1Low_ = 0.0f;
        cachedFps01Low_ = 0.0f;
        cachedStutter_ = false;
        return;
    }

    if (lastFrameQpc_ == 0) {
        lastFrameQpc_ = qpc;
        lastAnyFrameQpc_ = qpc;
        if (sessionStartQpc_ == 0) sessionStartQpc_ = qpc;
        return;
    }

    double deltaMs = (qpc - lastFrameQpc_) * 1000.0 / qpcFreq_;
    if (deltaMs < 0.45) return; // Deduplicate DXGI + DXGKrnl same-frame events

    lastFrameQpc_ = qpc;
    lastAnyFrameQpc_ = qpc;
    if (deltaMs > 1500.0) return;

    float ft = static_cast<float>(deltaMs);
    recentWindowMs_.push_back(ft);
    double recentSum = 0.0;
    for (float v : recentWindowMs_) recentSum += v;
    while (recentWindowMs_.size() > 5 && recentSum > 1000.0) {
        recentSum -= recentWindowMs_.front();
        recentWindowMs_.pop_front();
    }

    statsWindowMs_.push_back(ft);
    if (statsWindowMs_.size() > 3000) {
        statsWindowMs_.pop_front();
    }

    graphRing_[graphHead_] = ft;
    graphHead_ = (graphHead_ + 1) % kFrametimeHistorySize;
    if (graphCount_ < kFrametimeHistorySize) graphCount_++;

    totalFrames_++;
    totalTimeMs_ += deltaMs;
}

void EtwFpsTracker::FillSnapshot(TelemetrySnapshot& out) {
    out.etwAvailable = running_.load();

    LARGE_INTEGER nowQpc{};
    QueryPerformanceCounter(&nowQpc);

    std::lock_guard<std::mutex> lk(mutex_);
    out.activeProcess = trackedName_;

    double ageMs = (lastFrameQpc_ > 0) ? ((nowQpc.QuadPart - lastFrameQpc_) * 1000.0 / qpcFreq_) : 99999.0;
    if (recentWindowMs_.empty() || ageMs > 1800.0) {
        out.hasFrames = false;
        out.isGameActive = false;
        out.fps = 0.0f;
        out.frametimeMs = 0.0f;
        out.stutterDetected = false;
        return;
    }

    out.hasFrames = true;
    out.isGameActive = (totalFrames_ >= 12);
    if (sessionStartQpc_ > 0 && nowQpc.QuadPart > sessionStartQpc_) {
        out.sessionSeconds = static_cast<uint32_t>((nowQpc.QuadPart - sessionStartQpc_) / qpcFreq_);
    }

    double sum = 0.0;
    for (float v : recentWindowMs_) sum += v;
    float avgRecentFt = static_cast<float>(sum / recentWindowMs_.size());
    out.frametimeMs = avgRecentFt;
    out.fps = (avgRecentFt > 0.01f) ? (1000.0f / avgRecentFt) : 0.0f;

    if (totalTimeMs_ > 1.0 && totalFrames_ > 0) {
        out.avgFps = static_cast<float>(totalFrames_ * 1000.0 / totalTimeMs_);
    } else {
        out.avgFps = out.fps;
    }

    // Recompute expensive percentile sort at most every 300ms (zero 60Hz CPU waste!)
    double sinceSortMs = (lastPercentileQpc_ > 0)
                             ? ((nowQpc.QuadPart - lastPercentileQpc_) * 1000.0 / qpcFreq_)
                             : 9999.0;
    if (statsWindowMs_.size() >= 10) {
        if (sinceSortMs >= 300.0) {
            std::vector<float> sorted(statsWindowMs_.begin(), statsWindowMs_.end());
            std::sort(sorted.begin(), sorted.end());

            size_t n = sorted.size();
            size_t count1 = std::max<size_t>(1, n / 100);
            double sum1 = 0.0;
            for (size_t i = n - count1; i < n; ++i) sum1 += sorted[i];
            double ft1 = sum1 / count1;
            cachedFps1Low_ = (ft1 > 0.01) ? static_cast<float>(1000.0 / ft1) : out.fps;

            size_t count01 = std::max<size_t>(1, n / 1000);
            double sum01 = 0.0;
            for (size_t i = n - count01; i < n; ++i) sum01 += sorted[i];
            double ft01 = sum01 / count01;
            cachedFps01Low_ = (ft01 > 0.01) ? static_cast<float>(1000.0 / ft01) : cachedFps1Low_;

            float medianFt = sorted[n / 2];
            float recentMax = 0.0f;
            size_t checkN = std::min<size_t>(12, recentWindowMs_.size());
            for (size_t i = recentWindowMs_.size() - checkN; i < recentWindowMs_.size(); ++i) {
                if (recentWindowMs_[i] > recentMax) recentMax = recentWindowMs_[i];
            }
            cachedStutter_ = (medianFt > 1.0f && recentMax > std::max(medianFt * 2.2f, 22.0f));
            lastPercentileQpc_ = nowQpc.QuadPart;
        }
        out.fps1Low = cachedFps1Low_;
        out.fps01Low = cachedFps01Low_;
        out.stutterDetected = cachedStutter_;
    } else {
        out.fps1Low = out.fps;
        out.fps01Low = out.fps;
        out.stutterDetected = false;
    }

    out.frametimeCount = graphCount_;
    if (graphCount_ > 0) {
        size_t start = (graphCount_ == kFrametimeHistorySize) ? graphHead_ : 0;
        for (size_t i = 0; i < graphCount_; ++i) {
            out.frametimeHistory[i] = graphRing_[(start + i) % kFrametimeHistorySize];
        }
    }
}

} // namespace hud
