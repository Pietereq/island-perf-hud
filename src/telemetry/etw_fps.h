#pragma once

#include "telemetry_types.h"
#include <windows.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <deque>
#include <unordered_map>

struct _EVENT_RECORD;

namespace hud {

class EtwFpsTracker {
public:
    EtwFpsTracker();
    ~EtwFpsTracker();

    bool Start();
    void Stop();
    void ResetStats();

    void FillSnapshot(TelemetrySnapshot& out);
    bool IsActive() const { return running_.load(); }

private:
    void TraceThreadProc();
    void HandlePresentEvent(DWORD pid, int64_t qpcTimestamp);
    static void WINAPI StaticEventCallback(::_EVENT_RECORD* eventRecord);

    static std::atomic<EtwFpsTracker*> s_instance_;

    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::thread traceThread_;

    uint64_t sessionHandle_ = 0;
    uint64_t traceHandle_ = 0;
    double qpcFreq_ = 1.0;
    DWORD selfPid_ = 0;

    std::mutex mutex_;
    DWORD trackedPid_ = 0;
    std::wstring trackedName_;
    int64_t lastFrameQpc_ = 0;
    int64_t lastAnyFrameQpc_ = 0;
    int64_t sessionStartQpc_ = 0;

    struct PidInfo {
        int64_t lastQpc = 0;
        uint32_t recentCount = 0;
        std::wstring shortName;
        bool ignored = false;
        bool resolved = false;
    };
    std::unordered_map<DWORD, PidInfo> pidTable_;

    std::deque<float> recentWindowMs_;
    std::deque<float> statsWindowMs_;
    std::array<float, kFrametimeHistorySize> graphRing_{};
    size_t graphHead_ = 0;
    size_t graphCount_ = 0;
    uint64_t totalFrames_ = 0;
    double totalTimeMs_ = 0.0;

    // Throttled percentile cache (recomputed at most every 300ms — zero 60Hz sorting overhead!)
    int64_t lastPercentileQpc_ = 0;
    float cachedFps1Low_ = 0.0f;
    float cachedFps01Low_ = 0.0f;
    bool cachedStutter_ = false;
};

} // namespace hud
