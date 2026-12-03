#pragma once

#include "telemetry_types.h"
#include <windows.h>
#include <pdh.h>
#include <dxgi1_4.h>
#include <cstdint>
#include <string>

namespace hud {

class GpuProvider {
public:
    GpuProvider();
    ~GpuProvider();

    void Initialize();
    void Shutdown();
    void Poll(TelemetrySnapshot& out);

private:
    enum class Backend {
        None,
        Nvml,
        AmdAdl,
        DxgiPdh
    };

    struct DxgiPrimary {
        UINT vendorId = 0;
        UINT deviceId = 0;
        LUID luid{};
        SIZE_T dedicatedVram = 0;
        std::wstring description;
        IDXGIAdapter3* adapter3 = nullptr;
    };

    bool DetectPrimaryDxgi();
    bool InitNvml();
    bool InitAmdAdl();
    void InitPdhGpuFallback();

    void PollNvml(TelemetrySnapshot& out);
    void PollAmdAdl(TelemetrySnapshot& out);
    void PollDxgiPdh(TelemetrySnapshot& out);

    Backend backend_ = Backend::None;
    DxgiPrimary dxgi_{};
    IDXGIFactory4* dxgiFactory_ = nullptr;

    // NVML dynamic handles
    HMODULE nvmlMod_ = nullptr;
    void* nvmlDevice_ = nullptr;

    // AMD ADL dynamic handles
    HMODULE adlMod_ = nullptr;
    void* adlContext_ = nullptr;
    int adlAdapterIndex_ = -1;

    // PDH GPU Engine fallback
    PDH_HQUERY pdhQuery_ = nullptr;
    PDH_HCOUNTER pdhGpuUtil_ = nullptr;
    bool pdhPrimed_ = false;
};

} // namespace hud
