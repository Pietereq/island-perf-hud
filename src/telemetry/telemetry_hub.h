#pragma once

#include "telemetry_types.h"
#include "etw_fps.h"
#include "gpu_provider.h"
#include "cpu_provider.h"
#include "../config/config.h"

#include <atomic>
#include <mutex>
#include <thread>
#include <string>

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
    std::wstring BuildBenchmarkReport();

private:
    void WorkerLoop();
    bool ReadWindhawkLiveArtColor(uint32_t& outRgb);
    void FillExtras(TelemetrySnapshot& snap);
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

    // Session benchmark accumulators
    float maxGpuTemp_ = 0.0f;
    float maxCpuTemp_ = 0.0f;
    double sumGpuPower_ = 0.0;
    uint64_t cntGpuPower_ = 0;
    double sumCpuPower_ = 0.0;
    uint64_t cntCpuPower_ = 0;
    uint64_t appStartTick_ = 0;

    std::wstring cachedIslandRegPath_;
    bool islandPathScanned_ = false;
};

} // namespace hud
