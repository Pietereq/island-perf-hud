#include "gpu_provider.h"

#include <pdhmsg.h>
#include <algorithm>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <cmath>

namespace hud {

namespace {

// --- Minimal NVML ABI ---
using nvmlReturn_t = int;
using nvmlDevice_t = void*;
struct nvmlUtilization_t { unsigned int gpu; unsigned int memory; };
struct nvmlMemory_t { unsigned long long total; unsigned long long free; unsigned long long used; };

using pfn_nvmlInit_v2 = nvmlReturn_t (*)();
using pfn_nvmlShutdown = nvmlReturn_t (*)();
using pfn_nvmlDeviceGetCount_v2 = nvmlReturn_t (*)(unsigned int*);
using pfn_nvmlDeviceGetHandleByIndex_v2 = nvmlReturn_t (*)(unsigned int, nvmlDevice_t*);
using pfn_nvmlDeviceGetName = nvmlReturn_t (*)(nvmlDevice_t, char*, unsigned int);
using pfn_nvmlDeviceGetTemperature = nvmlReturn_t (*)(nvmlDevice_t, unsigned int, unsigned int*);
using pfn_nvmlDeviceGetUtilizationRates = nvmlReturn_t (*)(nvmlDevice_t, nvmlUtilization_t*);
using pfn_nvmlDeviceGetClockInfo = nvmlReturn_t (*)(nvmlDevice_t, unsigned int, unsigned int*);
using pfn_nvmlDeviceGetPowerUsage = nvmlReturn_t (*)(nvmlDevice_t, unsigned int*);
using pfn_nvmlDeviceGetMemoryInfo = nvmlReturn_t (*)(nvmlDevice_t, nvmlMemory_t*);
using pfn_nvmlDeviceGetFanSpeed = nvmlReturn_t (*)(nvmlDevice_t, unsigned int*);

struct NvmlApi {
    pfn_nvmlInit_v2 init = nullptr;
    pfn_nvmlShutdown shutdown = nullptr;
    pfn_nvmlDeviceGetCount_v2 getCount = nullptr;
    pfn_nvmlDeviceGetHandleByIndex_v2 getHandle = nullptr;
    pfn_nvmlDeviceGetName getName = nullptr;
    pfn_nvmlDeviceGetTemperature getTemp = nullptr;
    pfn_nvmlDeviceGetUtilizationRates getUtil = nullptr;
    pfn_nvmlDeviceGetClockInfo getClock = nullptr;
    pfn_nvmlDeviceGetPowerUsage getPower = nullptr;
    pfn_nvmlDeviceGetMemoryInfo getMem = nullptr;
    pfn_nvmlDeviceGetFanSpeed getFan = nullptr;
};
NvmlApi g_nvml{};

// --- Minimal AMD ADL2 ABI ---
using ADL_MAIN_MALLOC_CALLBACK = void* (__stdcall*)(int);
void* __stdcall AdlAlloc(int sz) { return std::malloc(sz); }

constexpr int ADL_MAX_PATH = 256;
constexpr int ADL_PMLOG_MAX_SENSORS = 256;

struct AdlAdapterInfo {
    int iSize;
    int iAdapterIndex;
    char strUDID[ADL_MAX_PATH];
    int iBusNumber;
    int iDeviceNumber;
    int iFunctionNumber;
    int iVendorID;
    char strAdapterName[ADL_MAX_PATH];
    char strDisplayName[ADL_MAX_PATH];
    int iPresent;
    int iExist;
    char strDriverPath[ADL_MAX_PATH];
    char strDriverPathExt[ADL_MAX_PATH];
    char strPNPString[ADL_MAX_PATH];
    int iOSDisplayIndex;
};

struct AdlSingleSensorData {
    int supported;
    int value;
};

struct AdlPmLogDataOutput {
    int size;
    AdlSingleSensorData sensors[ADL_PMLOG_MAX_SENSORS];
};

// Standard ADL PMLog sensor indices (RDNA / Polaris / Vega)
constexpr int ADL_SENSOR_CLK_GFXCLK = 1;
constexpr int ADL_SENSOR_TEMPERATURE_EDGE = 9;
constexpr int ADL_SENSOR_TEMPERATURE_HOTSPOT = 13;
constexpr int ADL_SENSOR_FAN_PERCENTAGE = 19;
constexpr int ADL_SENSOR_GFX_POWER = 20;
constexpr int ADL_SENSOR_SOC_POWER = 21;
constexpr int ADL_SENSOR_GFX_ACTIVITY = 27;
constexpr int ADL_SENSOR_BOARD_POWER = 48; // Total Board Power on newer RDNA

using pfn_ADL2_Main_Control_Create = int (*)(ADL_MAIN_MALLOC_CALLBACK, int, void**);
using pfn_ADL2_Main_Control_Destroy = int (*)(void*);
using pfn_ADL2_Adapter_NumberOfAdapters_Get = int (*)(void*, int*);
using pfn_ADL2_Adapter_AdapterInfo_Get = int (*)(void*, AdlAdapterInfo*, int);
using pfn_ADL2_New_QueryPMLogData_Get = int (*)(void*, int, AdlPmLogDataOutput*);

struct AdlApi {
    pfn_ADL2_Main_Control_Create create = nullptr;
    pfn_ADL2_Main_Control_Destroy destroy = nullptr;
    pfn_ADL2_Adapter_NumberOfAdapters_Get getNum = nullptr;
    pfn_ADL2_Adapter_AdapterInfo_Get getInfo = nullptr;
    pfn_ADL2_New_QueryPMLogData_Get queryPmLog = nullptr;
};
AdlApi g_adl{};

std::wstring AnsiToWide(const char* s) {
    if (!s || !*s) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (len <= 1) return {};
    std::wstring out(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out.data(), len);
    return out;
}

} // namespace

GpuProvider::GpuProvider() = default;

GpuProvider::~GpuProvider() {
    Shutdown();
}

void GpuProvider::Initialize() {
    DetectPrimaryDxgi();

    // Auto-select vendor backend matching the strongest discrete GPU detected via DXGI!
    if (dxgi_.vendorId == 0x10DE) {
        if (InitNvml()) {
            backend_ = Backend::Nvml;
            return;
        }
    } else if (dxgi_.vendorId == 0x1002) {
        if (InitAmdAdl()) {
            backend_ = Backend::AmdAdl;
            return;
        }
    }

    // Fallback order if DXGI vendor match wasn't decisive
    if (InitNvml()) {
        backend_ = Backend::Nvml;
        return;
    }
    if (InitAmdAdl()) {
        backend_ = Backend::AmdAdl;
        return;
    }

    InitPdhGpuFallback();
    backend_ = Backend::DxgiPdh;
}

void GpuProvider::Shutdown() {
    if (nvmlMod_) {
        if (g_nvml.shutdown) g_nvml.shutdown();
        FreeLibrary(nvmlMod_);
        nvmlMod_ = nullptr;
        nvmlDevice_ = nullptr;
    }
    if (adlMod_) {
        if (adlContext_ && g_adl.destroy) g_adl.destroy(adlContext_);
        adlContext_ = nullptr;
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
    }
    if (pdhQuery_) {
        PdhCloseQuery(pdhQuery_);
        pdhQuery_ = nullptr;
        pdhGpuUtil_ = nullptr;
    }
    if (dxgi_.adapter3) {
        dxgi_.adapter3->Release();
        dxgi_.adapter3 = nullptr;
    }
    if (dxgiFactory_) {
        dxgiFactory_->Release();
        dxgiFactory_ = nullptr;
    }
    backend_ = Backend::None;
}

bool GpuProvider::DetectPrimaryDxgi() {
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&dxgiFactory_)))) {
        return false;
    }

    IDXGIAdapter1* best = nullptr;
    DXGI_ADAPTER_DESC1 bestDesc{};
    SIZE_T bestScore = 0;

    for (UINT i = 0;; ++i) {
        IDXGIAdapter1* adapter = nullptr;
        if (dxgiFactory_->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) {
                // Prioritize discrete GPU with largest dedicated VRAM
                SIZE_T score = desc.DedicatedVideoMemory;
                if (score > bestScore || !best) {
                    if (best) best->Release();
                    best = adapter;
                    bestDesc = desc;
                    bestScore = score;
                    continue;
                }
            }
        }
        adapter->Release();
    }

    if (!best) return false;

    dxgi_.vendorId = bestDesc.VendorId;
    dxgi_.deviceId = bestDesc.DeviceId;
    dxgi_.luid = bestDesc.AdapterLuid;
    dxgi_.dedicatedVram = bestDesc.DedicatedVideoMemory;
    dxgi_.description = bestDesc.Description;
    best->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&dxgi_.adapter3));
    best->Release();
    return true;
}

bool GpuProvider::InitNvml() {
    nvmlMod_ = LoadLibraryW(L"nvml.dll");
    if (!nvmlMod_) {
        nvmlMod_ = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
    }
    if (!nvmlMod_) return false;

    g_nvml.init = reinterpret_cast<pfn_nvmlInit_v2>(GetProcAddress(nvmlMod_, "nvmlInit_v2"));
    g_nvml.shutdown = reinterpret_cast<pfn_nvmlShutdown>(GetProcAddress(nvmlMod_, "nvmlShutdown"));
    g_nvml.getCount = reinterpret_cast<pfn_nvmlDeviceGetCount_v2>(GetProcAddress(nvmlMod_, "nvmlDeviceGetCount_v2"));
    g_nvml.getHandle = reinterpret_cast<pfn_nvmlDeviceGetHandleByIndex_v2>(GetProcAddress(nvmlMod_, "nvmlDeviceGetHandleByIndex_v2"));
    g_nvml.getName = reinterpret_cast<pfn_nvmlDeviceGetName>(GetProcAddress(nvmlMod_, "nvmlDeviceGetName"));
    g_nvml.getTemp = reinterpret_cast<pfn_nvmlDeviceGetTemperature>(GetProcAddress(nvmlMod_, "nvmlDeviceGetTemperature"));
    g_nvml.getUtil = reinterpret_cast<pfn_nvmlDeviceGetUtilizationRates>(GetProcAddress(nvmlMod_, "nvmlDeviceGetUtilizationRates"));
    g_nvml.getClock = reinterpret_cast<pfn_nvmlDeviceGetClockInfo>(GetProcAddress(nvmlMod_, "nvmlDeviceGetClockInfo"));
    g_nvml.getPower = reinterpret_cast<pfn_nvmlDeviceGetPowerUsage>(GetProcAddress(nvmlMod_, "nvmlDeviceGetPowerUsage"));
    g_nvml.getMem = reinterpret_cast<pfn_nvmlDeviceGetMemoryInfo>(GetProcAddress(nvmlMod_, "nvmlDeviceGetMemoryInfo"));
    g_nvml.getFan = reinterpret_cast<pfn_nvmlDeviceGetFanSpeed>(GetProcAddress(nvmlMod_, "nvmlDeviceGetFanSpeed"));

    if (!g_nvml.init || !g_nvml.getCount || !g_nvml.getHandle) {
        FreeLibrary(nvmlMod_);
        nvmlMod_ = nullptr;
        return false;
    }

    if (g_nvml.init() != 0) {
        FreeLibrary(nvmlMod_);
        nvmlMod_ = nullptr;
        return false;
    }

    unsigned int count = 0;
    if (g_nvml.getCount(&count) != 0 || count == 0) {
        if (g_nvml.shutdown) g_nvml.shutdown();
        FreeLibrary(nvmlMod_);
        nvmlMod_ = nullptr;
        return false;
    }

    // Pick NVIDIA GPU with largest VRAM
    nvmlDevice_t bestDev = nullptr;
    unsigned long long bestMem = 0;
    for (unsigned int i = 0; i < count; ++i) {
        nvmlDevice_t dev = nullptr;
        if (g_nvml.getHandle(i, &dev) == 0 && dev) {
            nvmlMemory_t mem{};
            unsigned long long total = 0;
            if (g_nvml.getMem && g_nvml.getMem(dev, &mem) == 0) total = mem.total;
            if (!bestDev || total > bestMem) {
                bestDev = dev;
                bestMem = total;
            }
        }
    }

    if (!bestDev) {
        if (g_nvml.shutdown) g_nvml.shutdown();
        FreeLibrary(nvmlMod_);
        nvmlMod_ = nullptr;
        return false;
    }

    nvmlDevice_ = bestDev;
    return true;
}

bool GpuProvider::InitAmdAdl() {
    adlMod_ = LoadLibraryW(L"atiadlxx.dll");
    if (!adlMod_) return false;

    g_adl.create = reinterpret_cast<pfn_ADL2_Main_Control_Create>(GetProcAddress(adlMod_, "ADL2_Main_Control_Create"));
    g_adl.destroy = reinterpret_cast<pfn_ADL2_Main_Control_Destroy>(GetProcAddress(adlMod_, "ADL2_Main_Control_Destroy"));
    g_adl.getNum = reinterpret_cast<pfn_ADL2_Adapter_NumberOfAdapters_Get>(GetProcAddress(adlMod_, "ADL2_Adapter_NumberOfAdapters_Get"));
    g_adl.getInfo = reinterpret_cast<pfn_ADL2_Adapter_AdapterInfo_Get>(GetProcAddress(adlMod_, "ADL2_Adapter_AdapterInfo_Get"));
    g_adl.queryPmLog = reinterpret_cast<pfn_ADL2_New_QueryPMLogData_Get>(GetProcAddress(adlMod_, "ADL2_New_QueryPMLogData_Get"));

    if (!g_adl.create || !g_adl.getNum || !g_adl.getInfo || !g_adl.queryPmLog) {
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
        return false;
    }

    if (g_adl.create(AdlAlloc, 1, &adlContext_) != 0 || !adlContext_) {
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
        return false;
    }

    int count = 0;
    if (g_adl.getNum(adlContext_, &count) != 0 || count <= 0) {
        g_adl.destroy(adlContext_);
        adlContext_ = nullptr;
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
        return false;
    }

    std::vector<AdlAdapterInfo> infos(count);
    std::memset(infos.data(), 0, sizeof(AdlAdapterInfo) * count);
    if (g_adl.getInfo(adlContext_, infos.data(), static_cast<int>(sizeof(AdlAdapterInfo) * count)) != 0) {
        g_adl.destroy(adlContext_);
        adlContext_ = nullptr;
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
        return false;
    }

    for (const auto& info : infos) {
        if (info.iVendorID == 0x1002 && info.iPresent && info.iExist) {
            adlAdapterIndex_ = info.iAdapterIndex;
            break;
        }
    }

    if (adlAdapterIndex_ < 0) {
        g_adl.destroy(adlContext_);
        adlContext_ = nullptr;
        FreeLibrary(adlMod_);
        adlMod_ = nullptr;
        return false;
    }
    return true;
}

void GpuProvider::InitPdhGpuFallback() {
    if (PdhOpenQueryW(nullptr, 0, &pdhQuery_) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(pdhQuery_, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &pdhGpuUtil_) == ERROR_SUCCESS) {
            PdhCollectQueryData(pdhQuery_);
            pdhPrimed_ = true;
        }
    }
}

void GpuProvider::Poll(TelemetrySnapshot& out) {
    out.gpuName = dxgi_.description;
    switch (backend_) {
        case Backend::Nvml:
            PollNvml(out);
            break;
        case Backend::AmdAdl:
            PollAmdAdl(out);
            break;
        case Backend::DxgiPdh:
        default:
            PollDxgiPdh(out);
            break;
    }
}

void GpuProvider::PollNvml(TelemetrySnapshot& out) {
    out.gpuBackend = L"NVML";
    if (!nvmlDevice_) return;

    if (g_nvml.getName) {
        char nameBuf[128] = {};
        if (g_nvml.getName(nvmlDevice_, nameBuf, sizeof(nameBuf)) == 0) {
            out.gpuName = AnsiToWide(nameBuf);
        }
    }

    if (g_nvml.getTemp) {
        unsigned int t = 0;
        if (g_nvml.getTemp(nvmlDevice_, 0, &t) == 0) {
            out.hasGpuTemp = true;
            out.gpuTempC = static_cast<float>(t);
        }
    }

    if (g_nvml.getUtil) {
        nvmlUtilization_t u{};
        if (g_nvml.getUtil(nvmlDevice_, &u) == 0) {
            out.hasGpuUsage = true;
            out.gpuUsagePct = static_cast<float>(u.gpu);
        }
    }

    if (g_nvml.getClock) {
        unsigned int clk = 0;
        if (g_nvml.getClock(nvmlDevice_, 0, &clk) == 0) {
            out.hasGpuClock = true;
            out.gpuClockMhz = clk;
        }
        unsigned int memClk = 0;
        if (g_nvml.getClock(nvmlDevice_, 2 /* NVML_CLOCK_MEM */, &memClk) == 0 && memClk > 0) {
            out.hasGpuMemClock = true;
            out.gpuMemClockMhz = memClk;
        }
    }

    if (g_nvml.getPower) {
        unsigned int mw = 0;
        if (g_nvml.getPower(nvmlDevice_, &mw) == 0) {
            out.hasGpuPower = true;
            out.gpuPowerW = static_cast<float>(mw) / 1000.0f;
        }
    }

    if (g_nvml.getMem) {
        nvmlMemory_t m{};
        if (g_nvml.getMem(nvmlDevice_, &m) == 0 && m.total > 0) {
            out.hasGpuVram = true;
            constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
            out.gpuVramUsedGb = static_cast<float>(m.used / kGiB);
            out.gpuVramTotalGb = static_cast<float>(m.total / kGiB);
        }
    }

    if (g_nvml.getFan) {
        unsigned int fan = 0;
        if (g_nvml.getFan(nvmlDevice_, &fan) == 0) {
            out.hasGpuFan = true;
            out.gpuFanPct = fan;
        }
    }
}

void GpuProvider::PollAmdAdl(TelemetrySnapshot& out) {
    out.gpuBackend = L"AMD ADL";
    if (adlContext_ && adlAdapterIndex_ >= 0 && g_adl.queryPmLog) {
        AdlPmLogDataOutput pm{};
        pm.size = sizeof(pm);
        if (g_adl.queryPmLog(adlContext_, adlAdapterIndex_, &pm) == 0) {
            if (pm.sensors[ADL_SENSOR_TEMPERATURE_EDGE].supported) {
                out.hasGpuTemp = true;
                out.gpuTempC = static_cast<float>(pm.sensors[ADL_SENSOR_TEMPERATURE_EDGE].value);
            }
            if (pm.sensors[ADL_SENSOR_TEMPERATURE_HOTSPOT].supported) {
                out.hasGpuHotspot = true;
                out.gpuHotspotC = static_cast<float>(pm.sensors[ADL_SENSOR_TEMPERATURE_HOTSPOT].value);
            }
            if (pm.sensors[ADL_SENSOR_GFX_ACTIVITY].supported) {
                out.hasGpuUsage = true;
                out.gpuUsagePct = static_cast<float>(pm.sensors[ADL_SENSOR_GFX_ACTIVITY].value);
            }
            if (pm.sensors[ADL_SENSOR_CLK_GFXCLK].supported) {
                out.hasGpuClock = true;
                out.gpuClockMhz = static_cast<uint32_t>(pm.sensors[ADL_SENSOR_CLK_GFXCLK].value);
            }
            if (pm.sensors[ADL_SENSOR_BOARD_POWER].supported && pm.sensors[ADL_SENSOR_BOARD_POWER].value > 0) {
                out.hasGpuPower = true;
                out.gpuPowerW = static_cast<float>(pm.sensors[ADL_SENSOR_BOARD_POWER].value);
            } else if (pm.sensors[ADL_SENSOR_GFX_POWER].supported) {
                out.hasGpuPower = true;
                float w = static_cast<float>(pm.sensors[ADL_SENSOR_GFX_POWER].value);
                if (pm.sensors[ADL_SENSOR_SOC_POWER].supported) {
                    w += static_cast<float>(pm.sensors[ADL_SENSOR_SOC_POWER].value);
                }
                out.gpuPowerW = w;
            }
            if (pm.sensors[ADL_SENSOR_FAN_PERCENTAGE].supported) {
                out.hasGpuFan = true;
                out.gpuFanPct = static_cast<uint32_t>(std::max(0, pm.sensors[ADL_SENSOR_FAN_PERCENTAGE].value));
            }
        }
    }

    // Supplement VRAM via DXGI
    if (dxgi_.adapter3) {
        DXGI_QUERY_VIDEO_MEMORY_INFO memInfo{};
        if (SUCCEEDED(dxgi_.adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memInfo))) {
            constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
            out.hasGpuVram = true;
            out.gpuVramUsedGb = static_cast<float>(memInfo.CurrentUsage / kGiB);
            out.gpuVramTotalGb = static_cast<float>(dxgi_.dedicatedVram / kGiB);
        }
    }
}

void GpuProvider::PollDxgiPdh(TelemetrySnapshot& out) {
    out.gpuBackend = L"DXGI/PDH";
    if (dxgi_.adapter3) {
        DXGI_QUERY_VIDEO_MEMORY_INFO memInfo{};
        if (SUCCEEDED(dxgi_.adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memInfo))) {
            constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
            out.hasGpuVram = true;
            out.gpuVramUsedGb = static_cast<float>(memInfo.CurrentUsage / kGiB);
            out.gpuVramTotalGb = static_cast<float>(dxgi_.dedicatedVram / kGiB);
        }
    }

    if (pdhQuery_ && pdhGpuUtil_ && pdhPrimed_) {
        if (PdhCollectQueryData(pdhQuery_) == ERROR_SUCCESS) {
            DWORD bufSize = 0, itemCount = 0;
            if (PdhGetFormattedCounterArrayW(pdhGpuUtil_, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr) == (PDH_STATUS)PDH_MORE_DATA && bufSize > 0) {
                std::vector<uint8_t> raw(bufSize);
                auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(raw.data());
                if (PdhGetFormattedCounterArrayW(pdhGpuUtil_, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) == ERROR_SUCCESS) {
                    double totalUtil = 0.0;
                    for (DWORD i = 0; i < itemCount; ++i) {
                        if (items[i].FmtValue.CStatus == ERROR_SUCCESS) {
                            totalUtil += items[i].FmtValue.doubleValue;
                        }
                    }
                    out.hasGpuUsage = true;
                    out.gpuUsagePct = static_cast<float>(std::clamp(totalUtil, 0.0, 100.0));
                }
            }
        }
    }
}

} // namespace hud
