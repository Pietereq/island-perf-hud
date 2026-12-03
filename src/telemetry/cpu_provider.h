#pragma once

#include "telemetry_types.h"
#include <windows.h>
#include <pdh.h>
#include <cstdint>
#include <string>

namespace hud {

class CpuProvider {
public:
    CpuProvider();
    ~CpuProvider();

    void Initialize();
    void Shutdown();
    void Poll(TelemetrySnapshot& out);

private:
    enum class CpuVendor { Unknown, Amd, Intel };
    enum class TempSource { None, PawnIoAmd, PawnIoIntel, HwInfo, AcpiPdh };

    void DetectCpuInfo();
    bool InitPawnIo();
    bool PollPawnIoAmd(TelemetrySnapshot& out);
    bool PollPawnIoIntel(TelemetrySnapshot& out);
    bool PollHwInfoSharedMem(TelemetrySnapshot& out);
    bool PollAcpiPdh(TelemetrySnapshot& out);
    void PollUsageAndClock(TelemetrySnapshot& out);
    void PollRam(TelemetrySnapshot& out);

    CpuVendor vendor_ = CpuVendor::Unknown;
    uint32_t cpuFamily_ = 0;
    uint32_t cpuModel_ = 0;
    std::wstring cpuBrand_;
    float amdTctlOffset_ = 0.0f;

    // CPU usage via GetSystemTimes
    uint64_t prevIdle_ = 0;
    uint64_t prevKernel_ = 0;
    uint64_t prevUser_ = 0;
    bool hasPrevTimes_ = false;

    // CPU clock via PDH % Processor Performance * base MHz
    uint32_t baseClockMhz_ = 0;
    PDH_HQUERY pdhQuery_ = nullptr;
    PDH_HCOUNTER pdhPerfPct_ = nullptr;
    PDH_HCOUNTER pdhThermal_ = nullptr;
    bool pdhPrimed_ = false;

    // PawnIO dynamic handles
    HMODULE pawnMod_ = nullptr;
    HANDLE pawnHandle_ = nullptr;
    HANDLE pciMutex_ = nullptr;
    TempSource tempSource_ = TempSource::None;
    bool pawnNeedsAdmin_ = false;

    // Energy delta tracking for CPU Package Power (W)
    double energyUnitJoules_ = 0.0;
    uint32_t prevEnergyRaw_ = 0;
    int64_t prevEnergyQpc_ = 0;
    double qpcFreq_ = 1.0;
    int intelTjMax_ = 100;
};

} // namespace hud
