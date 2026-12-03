#include "cpu_provider.h"
#include "pawnio_blobs.h"

#include <cpuid.h>
#include <pdhmsg.h>
#include <powerbase.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace hud {

namespace {

// PawnIO dynamic ABI
using pfn_pawnio_open = HRESULT (STDAPICALLTYPE*)(PHANDLE);
using pfn_pawnio_load = HRESULT (STDAPICALLTYPE*)(HANDLE, const UCHAR*, SIZE_T);
using pfn_pawnio_execute = HRESULT (STDAPICALLTYPE*)(HANDLE, PCSTR, const ULONG64*, SIZE_T, PULONG64, SIZE_T, PSIZE_T);
using pfn_pawnio_close = HRESULT (STDAPICALLTYPE*)(HANDLE);

struct PawnIoApi {
    pfn_pawnio_open open = nullptr;
    pfn_pawnio_load load = nullptr;
    pfn_pawnio_execute execute = nullptr;
    pfn_pawnio_close close = nullptr;
};
PawnIoApi g_pawn{};

// Needed for CallNtPowerInformation(ProcessorInformation)
struct ProcessorPowerInfo {
    ULONG Number;
    ULONG MaxMhz;
    ULONG CurrentMhz;
    ULONG MhzLimit;
    ULONG MaxIdleState;
    ULONG CurrentIdleState;
};

// HWiNFO64 Shared Memory v2 minimal read-only structs
#pragma pack(push, 1)
struct HwInfoSharedHeader {
    DWORD signature; // 'HWiS' = 0x53695748
    DWORD version;
    DWORD revision;
    int64_t pollTime;
    DWORD offsetOfSensorSection;
    DWORD sizeOfSensorElement;
    DWORD numSensorElements;
    DWORD offsetOfReadingSection;
    DWORD sizeOfReadingElement;
    DWORD numReadingElements;
};

struct HwInfoReadingElement {
    DWORD type; // 1=Temp, 5=Power
    DWORD sensorIndex;
    DWORD readingId;
    char labelOrig[128];
    char labelUser[128];
    char unit[16];
    double value;
    double valueMin;
    double valueMax;
    double valueAvg;
};
#pragma pack(pop)

uint64_t FileTimeToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::wstring TrimStr(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return {};
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool ContainsCI(const char* haystack, const char* needle) {
    if (!haystack || !needle) return false;
    std::string h(haystack), n(needle);
    for (char& c : h) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    for (char& c : n) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return h.find(n) != std::string::npos;
}

} // namespace

CpuProvider::CpuProvider() {
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    qpcFreq_ = static_cast<double>(f.QuadPart);
}

CpuProvider::~CpuProvider() {
    Shutdown();
}

void CpuProvider::Initialize() {
    DetectCpuInfo();

    // Base clock MHz from CallNtPowerInformation
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    DWORD numCpus = std::max<DWORD>(1, si.dwNumberOfProcessors);
    std::vector<ProcessorPowerInfo> ppi(numCpus);
    if (CallNtPowerInformation(ProcessorInformation, nullptr, 0,
                               ppi.data(), static_cast<ULONG>(ppi.size() * sizeof(ProcessorPowerInfo))) == 0) {
        baseClockMhz_ = ppi[0].MaxMhz;
    }

    // PDH for CPU Turbo Clock % + ACPI Thermal Zone fallback
    if (PdhOpenQueryW(nullptr, 0, &pdhQuery_) == ERROR_SUCCESS) {
        PdhAddEnglishCounterW(pdhQuery_, L"\\Processor Information(_Total)\\% Processor Performance", 0, &pdhPerfPct_);
        PdhAddEnglishCounterW(pdhQuery_, L"\\Thermal Zone Information(*)\\Temperature", 0, &pdhThermal_);
        PdhCollectQueryData(pdhQuery_);
        pdhPrimed_ = true;
    }

    // Prime GetSystemTimes
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        prevIdle_ = FileTimeToU64(idle);
        prevKernel_ = FileTimeToU64(kernel);
        prevUser_ = FileTimeToU64(user);
        hasPrevTimes_ = true;
    }

    // Tier 1: PawnIO (WHQL-signed, Riot Vanguard safe)
    if (InitPawnIo()) {
        return;
    }

    // Fallback evaluated dynamically on Poll (HWiNFO Shared Memory -> ACPI PDH)
    tempSource_ = TempSource::None;
}

void CpuProvider::Shutdown() {
    if (pawnHandle_ && g_pawn.close) {
        g_pawn.close(pawnHandle_);
        pawnHandle_ = nullptr;
    }
    if (pawnMod_) {
        FreeLibrary(pawnMod_);
        pawnMod_ = nullptr;
    }
    if (pciMutex_) {
        CloseHandle(pciMutex_);
        pciMutex_ = nullptr;
    }
    if (pdhQuery_) {
        PdhCloseQuery(pdhQuery_);
        pdhQuery_ = nullptr;
        pdhPerfPct_ = nullptr;
        pdhThermal_ = nullptr;
    }
}

void CpuProvider::DetectCpuInfo() {
    unsigned int eax = 0, ebx = 0, ecx = 0, edx = 0;
    if (__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        char vendor[13] = {};
        std::memcpy(vendor + 0, &ebx, 4);
        std::memcpy(vendor + 4, &edx, 4);
        std::memcpy(vendor + 8, &ecx, 4);
        if (std::strcmp(vendor, "AuthenticAMD") == 0) vendor_ = CpuVendor::Amd;
        else if (std::strcmp(vendor, "GenuineIntel") == 0) vendor_ = CpuVendor::Intel;
    }

    if (__get_cpuid(1, &eax, &ebx, &ecx, &edx)) {
        uint32_t baseFamily = (eax >> 8) & 0xF;
        uint32_t extFamily = (eax >> 20) & 0xFF;
        uint32_t baseModel = (eax >> 4) & 0xF;
        uint32_t extModel = (eax >> 16) & 0xF;
        cpuFamily_ = (baseFamily == 0xF) ? (baseFamily + extFamily) : baseFamily;
        cpuModel_ = (baseFamily == 0x6 || baseFamily == 0xF) ? ((extModel << 4) | baseModel) : baseModel;
    }

    // Brand string
    char brand[49] = {};
    unsigned int maxExt = 0;
    if (__get_cpuid(0x80000000, &maxExt, &ebx, &ecx, &edx) && maxExt >= 0x80000004) {
        for (unsigned int i = 0; i < 3; ++i) {
            unsigned int r[4] = {};
            __get_cpuid(0x80000002 + i, &r[0], &r[1], &r[2], &r[3]);
            std::memcpy(brand + i * 16, r, 16);
        }
    }
    std::wstring wbrand;
    for (char c : brand) {
        if (c == '\0') break;
        wbrand.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    }
    cpuBrand_ = TrimStr(wbrand);

    // Legacy Zen 1 / Zen+ X-series Tctl offset handling
    if (vendor_ == CpuVendor::Amd && cpuFamily_ == 0x17) {
        if (cpuBrand_.find(L"1600X") != std::wstring::npos ||
            cpuBrand_.find(L"1700X") != std::wstring::npos ||
            cpuBrand_.find(L"1800X") != std::wstring::npos) {
            amdTctlOffset_ = 20.0f;
        } else if (cpuBrand_.find(L"2700X") != std::wstring::npos) {
            amdTctlOffset_ = 10.0f;
        }
    }
}

bool CpuProvider::InitPawnIo() {
    if (vendor_ != CpuVendor::Amd && vendor_ != CpuVendor::Intel) return false;
    if (vendor_ == CpuVendor::Amd && (cpuFamily_ < 0x17 || cpuFamily_ > 0x1A)) return false;

    pawnMod_ = LoadLibraryW(L"PawnIOLib.dll");
    if (!pawnMod_) {
        pawnMod_ = LoadLibraryW(L"C:\\Program Files\\PawnIO\\PawnIOLib.dll");
    }
    if (!pawnMod_) return false;

    g_pawn.open = reinterpret_cast<pfn_pawnio_open>(GetProcAddress(pawnMod_, "pawnio_open"));
    g_pawn.load = reinterpret_cast<pfn_pawnio_load>(GetProcAddress(pawnMod_, "pawnio_load"));
    g_pawn.execute = reinterpret_cast<pfn_pawnio_execute>(GetProcAddress(pawnMod_, "pawnio_execute"));
    g_pawn.close = reinterpret_cast<pfn_pawnio_close>(GetProcAddress(pawnMod_, "pawnio_close"));

    if (!g_pawn.open || !g_pawn.load || !g_pawn.execute || !g_pawn.close) {
        FreeLibrary(pawnMod_);
        pawnMod_ = nullptr;
        return false;
    }

    HRESULT hrOpen = g_pawn.open(&pawnHandle_);
    if (FAILED(hrOpen) || !pawnHandle_) {
        if (hrOpen == E_ACCESSDENIED || hrOpen == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) {
            pawnNeedsAdmin_ = true;
        }
        FreeLibrary(pawnMod_);
        pawnMod_ = nullptr;
        return false;
    }

    const unsigned char* blob = nullptr;
    size_t blobSize = 0;
    if (vendor_ == CpuVendor::Amd) {
        blob = pawnio_blobs::kAmdFamily17Bin;
        blobSize = sizeof(pawnio_blobs::kAmdFamily17Bin);
    } else {
        blob = pawnio_blobs::kIntelMsrBin;
        blobSize = sizeof(pawnio_blobs::kIntelMsrBin);
    }

    if (FAILED(g_pawn.load(pawnHandle_, blob, blobSize))) {
        g_pawn.close(pawnHandle_);
        pawnHandle_ = nullptr;
        FreeLibrary(pawnMod_);
        pawnMod_ = nullptr;
        return false;
    }

    if (vendor_ == CpuVendor::Amd) {
        // Respect shared PCI access mutex used by HWiNFO / LHM / FanControl
        pciMutex_ = CreateMutexW(nullptr, FALSE, L"Global\\Access_PCI");
        if (!pciMutex_) pciMutex_ = OpenMutexW(SYNCHRONIZE, FALSE, L"Global\\Access_PCI");

        // Read MSR_PWR_UNIT (0xC0010299)
        ULONG64 in = 0xC0010299ULL, out = 0;
        SIZE_T ret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &in, 1, &out, 1, &ret)) && ret == 1) {
            uint32_t eBits = static_cast<uint32_t>((out >> 8) & 0x1F);
            if (eBits > 0 && eBits < 30) {
                energyUnitJoules_ = 1.0 / static_cast<double>(1ULL << eBits);
            }
        }
        tempSource_ = TempSource::PawnIoAmd;
    } else {
        // Intel: read TjMax (0x1A2) and RAPL Power Unit (0x606)
        ULONG64 in = 0x1A2ULL, out = 0;
        SIZE_T ret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &in, 1, &out, 1, &ret)) && ret == 1) {
            int tj = static_cast<int>((out >> 16) & 0xFF);
            if (tj >= 60 && tj <= 125) intelTjMax_ = tj;
        }
        in = 0x606ULL; out = 0; ret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &in, 1, &out, 1, &ret)) && ret == 1) {
            uint32_t eBits = static_cast<uint32_t>((out >> 8) & 0x1F);
            if (eBits > 0 && eBits < 30) {
                energyUnitJoules_ = 1.0 / static_cast<double>(1ULL << eBits);
            }
        }
        tempSource_ = TempSource::PawnIoIntel;
    }

    return true;
}

bool CpuProvider::PollPawnIoAmd(TelemetrySnapshot& out) {
    if (!pawnHandle_ || !g_pawn.execute) return false;

    // 1. SMN THM_TCON_CUR_TMP (0x00059800)
    bool locked = false;
    if (pciMutex_) {
        DWORD w = WaitForSingleObject(pciMutex_, 25);
        locked = (w == WAIT_OBJECT_0 || w == WAIT_ABANDONED);
    }

    ULONG64 smnAddr = 0x00059800ULL;
    ULONG64 smnVal = 0;
    SIZE_T ret = 0;
    HRESULT hrTemp = g_pawn.execute(pawnHandle_, "ioctl_read_smn", &smnAddr, 1, &smnVal, 1, &ret);

    if (locked && pciMutex_) {
        ReleaseMutex(pciMutex_);
    }

    bool anyOk = false;
    if (SUCCEEDED(hrTemp) && ret == 1) {
        uint32_t raw = static_cast<uint32_t>(smnVal);
        float t = static_cast<float>((raw >> 21) & 0x7FF) * 0.125f;
        if (raw & (1u << 19)) {
            t -= 49.0f;
        }
        t -= amdTctlOffset_;
        if (t > 5.0f && t < 130.0f) {
            out.hasCpuTemp = true;
            out.cpuTempC = t;
            out.cpuTempSource = L"PawnIO (AMD)";
            anyOk = true;
        }
    }

    // 2. MSR_PKG_ENERGY_STAT (0xC001029B) for Package Power (W)
    if (energyUnitJoules_ > 0.0) {
        ULONG64 msr = 0xC001029BULL, val = 0;
        SIZE_T mret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &msr, 1, &val, 1, &mret)) && mret == 1) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            uint32_t curRaw = static_cast<uint32_t>(val & 0xFFFFFFFFULL);
            if (prevEnergyQpc_ > 0) {
                double dt = static_cast<double>(now.QuadPart - prevEnergyQpc_) / qpcFreq_;
                if (dt > 0.05) {
                    uint32_t delta = curRaw - prevEnergyRaw_; // unsigned wrap-safe
                    double watts = (static_cast<double>(delta) * energyUnitJoules_) / dt;
                    if (watts >= 0.0 && watts < 600.0) {
                        out.hasCpuPower = true;
                        out.cpuPowerW = static_cast<float>(watts);
                    }
                }
            }
            prevEnergyRaw_ = curRaw;
            prevEnergyQpc_ = now.QuadPart;
        }
    }

    return anyOk;
}

bool CpuProvider::PollPawnIoIntel(TelemetrySnapshot& out) {
    if (!pawnHandle_ || !g_pawn.execute) return false;

    bool anyOk = false;
    // Try Package Therm Status (0x1B1), fallback to Core Therm Status (0x19C)
    for (ULONG64 msr : {0x1B1ULL, 0x19CULL}) {
        ULONG64 val = 0;
        SIZE_T ret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &msr, 1, &val, 1, &ret)) && ret == 1) {
            bool valid = (msr == 0x1B1ULL) ? true : ((val & (1ULL << 31)) != 0);
            if (valid) {
                int delta = static_cast<int>((val >> 16) & 0x7F);
                float t = static_cast<float>(intelTjMax_ - delta);
                if (t > 5.0f && t < 130.0f) {
                    out.hasCpuTemp = true;
                    out.cpuTempC = t;
                    out.cpuTempSource = L"PawnIO (Intel)";
                    anyOk = true;
                    break;
                }
            }
        }
    }

    // RAPL Package Energy (0x611)
    if (energyUnitJoules_ > 0.0) {
        ULONG64 msr = 0x611ULL, val = 0;
        SIZE_T ret = 0;
        if (SUCCEEDED(g_pawn.execute(pawnHandle_, "ioctl_read_msr", &msr, 1, &val, 1, &ret)) && ret == 1) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            uint32_t curRaw = static_cast<uint32_t>(val & 0xFFFFFFFFULL);
            if (prevEnergyQpc_ > 0) {
                double dt = static_cast<double>(now.QuadPart - prevEnergyQpc_) / qpcFreq_;
                if (dt > 0.05) {
                    uint32_t delta = curRaw - prevEnergyRaw_;
                    double watts = (static_cast<double>(delta) * energyUnitJoules_) / dt;
                    if (watts >= 0.0 && watts < 600.0) {
                        out.hasCpuPower = true;
                        out.cpuPowerW = static_cast<float>(watts);
                    }
                }
            }
            prevEnergyRaw_ = curRaw;
            prevEnergyQpc_ = now.QuadPart;
        }
    }

    return anyOk;
}

bool CpuProvider::PollHwInfoSharedMem(TelemetrySnapshot& out) {
    HANDLE hMap = OpenFileMappingW(FILE_MAP_READ, FALSE, L"Global\\HWiNFO_SENS_SM2");
    if (!hMap) return false;

    const auto* hdr = reinterpret_cast<const HwInfoSharedHeader*>(MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0));
    if (!hdr) {
        CloseHandle(hMap);
        return false;
    }

    bool foundTemp = false;
    if (hdr->signature == 0x53695748 && hdr->numReadingElements > 0 && hdr->numReadingElements < 4096 &&
        hdr->sizeOfReadingElement >= sizeof(HwInfoReadingElement)) {
        const uint8_t* base = reinterpret_cast<const uint8_t*>(hdr);
        for (DWORD i = 0; i < hdr->numReadingElements; ++i) {
            const auto* el = reinterpret_cast<const HwInfoReadingElement*>(
                base + hdr->offsetOfReadingSection + i * hdr->sizeOfReadingElement);

            if (el->type == 1 && !foundTemp) { // Temperature
                if (ContainsCI(el->labelOrig, "Tctl/Tdie") ||
                    ContainsCI(el->labelOrig, "CPU Package") ||
                    ContainsCI(el->labelOrig, "CPU (Tdie)") ||
                    ContainsCI(el->labelOrig, "Core Max")) {
                    if (el->value > 10.0 && el->value < 130.0) {
                        out.hasCpuTemp = true;
                        out.cpuTempC = static_cast<float>(el->value);
                        out.cpuTempSource = L"HWiNFO64";
                        foundTemp = true;
                    }
                }
            } else if (el->type == 5 && !out.hasCpuPower) { // Power
                if (ContainsCI(el->labelOrig, "CPU Package Power")) {
                    if (el->value >= 0.0 && el->value < 600.0) {
                        out.hasCpuPower = true;
                        out.cpuPowerW = static_cast<float>(el->value);
                    }
                }
            }
        }
    }

    UnmapViewOfFile(hdr);
    CloseHandle(hMap);
    return foundTemp;
}

bool CpuProvider::PollAcpiPdh(TelemetrySnapshot& out) {
    if (!pdhQuery_ || !pdhThermal_ || !pdhPrimed_) return false;

    DWORD bufSize = 0, itemCount = 0;
    if (PdhGetFormattedCounterArrayW(pdhThermal_, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr) != (PDH_STATUS)PDH_MORE_DATA || bufSize == 0) {
        return false;
    }
    std::vector<uint8_t> raw(bufSize);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(raw.data());
    if (PdhGetFormattedCounterArrayW(pdhThermal_, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) != ERROR_SUCCESS) {
        return false;
    }

    double bestC = -1.0;
    for (DWORD i = 0; i < itemCount; ++i) {
        if (items[i].FmtValue.CStatus == ERROR_SUCCESS) {
            double c = items[i].FmtValue.doubleValue - 273.15;
            // Filter out bogus fixed ACPI placeholders (e.g., 290K = 16.85C)
            if (c >= 22.0 && c <= 115.0 && c > bestC) {
                bestC = c;
            }
        }
    }
    if (bestC > 0.0) {
        out.hasCpuTemp = true;
        out.cpuTempC = static_cast<float>(bestC);
        out.cpuTempSource = L"ACPI";
        return true;
    }
    return false;
}

void CpuProvider::PollUsageAndClock(TelemetrySnapshot& out) {
    // 1. CPU Usage (%) via GetSystemTimes
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        uint64_t i = FileTimeToU64(idle);
        uint64_t k = FileTimeToU64(kernel);
        uint64_t u = FileTimeToU64(user);
        if (hasPrevTimes_) {
            uint64_t dIdle = i - prevIdle_;
            uint64_t dKernel = k - prevKernel_;
            uint64_t dUser = u - prevUser_;
            uint64_t dTotal = dKernel + dUser;
            if (dTotal > 0) {
                double busy = static_cast<double>(dTotal > dIdle ? (dTotal - dIdle) : 0);
                out.hasCpuUsage = true;
                out.cpuUsagePct = static_cast<float>(std::clamp(busy * 100.0 / static_cast<double>(dTotal), 0.0, 100.0));
            }
        }
        prevIdle_ = i;
        prevKernel_ = k;
        prevUser_ = u;
        hasPrevTimes_ = true;
    }

    // 2. CPU Clock (MHz) via PDH % Processor Performance * baseClockMhz_
    if (pdhQuery_ && pdhPrimed_) {
        if (PdhCollectQueryData(pdhQuery_) == ERROR_SUCCESS && pdhPerfPct_ && baseClockMhz_ > 0) {
            PDH_FMT_COUNTERVALUE val{};
            if (PdhGetFormattedCounterValue(pdhPerfPct_, PDH_FMT_DOUBLE, nullptr, &val) == ERROR_SUCCESS &&
                val.CStatus == ERROR_SUCCESS) {
                double mhz = static_cast<double>(baseClockMhz_) * (val.doubleValue / 100.0);
                if (mhz > 200.0 && mhz < 9500.0) {
                    out.hasCpuClock = true;
                    out.cpuClockMhz = static_cast<uint32_t>(std::lround(mhz));
                }
            }
        }
    }
}

void CpuProvider::PollRam(TelemetrySnapshot& out) {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
        out.ramTotalGb = static_cast<float>(ms.ullTotalPhys / kGiB);
        out.ramUsedGb = static_cast<float>((ms.ullTotalPhys - ms.ullAvailPhys) / kGiB);
    }
}

void CpuProvider::Poll(TelemetrySnapshot& out) {
    out.cpuName = cpuBrand_;
    out.cpuTempSource = pawnNeedsAdmin_ ? L"PawnIO (wymaga Admin)" : L"Brak";

    PollUsageAndClock(out);
    PollRam(out);

    bool gotTemp = false;
    if (tempSource_ == TempSource::PawnIoAmd) {
        gotTemp = PollPawnIoAmd(out);
    } else if (tempSource_ == TempSource::PawnIoIntel) {
        gotTemp = PollPawnIoIntel(out);
    }

    if (!gotTemp) {
        gotTemp = PollHwInfoSharedMem(out);
    }
    if (!gotTemp) {
        PollAcpiPdh(out);
    }
}

} // namespace hud
