#pragma once

#include "telemetry_types.h"
#include "etw_fps.h"
#include "gpu_provider.h"
#include "cpu_provider.h"
#include "../config/config.h"

#include <atomic>
#include <mutex>
#include <thread>

namespace hud {

class TelemetryHub {
public:
    TelemetryHub();
    ~TelemetryHub();

    void Start(const AppConfig& initialCfg);
    void Stop();
    void UpdateConfig(const AppConfig& cfg);
    void ResetFrameStats();

    TelemetrySnapshot GetSnapshot();

private:
    void WorkerLoop();
    bool ReadWindhawkLiveArtColor(uint32_t& outRgb);
    void ComputeHealthAndAccent(TelemetrySnapshot& snap, const AppConfig& cfg);

    EtwFpsTracker etw_;
    GpuProvider gpu_;
    CpuProvider cpu_;

    std::atomic<bool> running_{false};
    std::thread worker_;

    std::mutex cfgMutex_;
    AppConfig cfg_{};

    std::mutex snapMutex_;
    TelemetrySnapshot latest_{};

    std::wstring cachedIslandRegPath_;
    bool islandPathScanned_ = false;
};

} // namespace hud
