#include "config.h"

#include <shellapi.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iomanip>

namespace hud {

namespace {

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), len);
    return out;
}

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

bool FindRawValue(const std::string& json, const std::string& key, std::string& outVal, size_t startAt = 0) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle, startAt);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= json.size()) return false;

    if (json[pos] == '"') {
        ++pos;
        std::string val;
        while (pos < json.size()) {
            char c = json[pos++];
            if (c == '\\' && pos < json.size()) {
                char next = json[pos++];
                if (next == 'n') val += '\n';
                else if (next == 't') val += '\t';
                else val += next;
            } else if (c == '"') {
                break;
            } else {
                val += c;
            }
        }
        outVal = val;
        return true;
    }

    size_t end = pos;
    while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ']' && json[end] != '\n' && json[end] != '\r') ++end;
    outVal = json.substr(pos, end - pos);
    while (!outVal.empty() && (outVal.back() == ' ' || outVal.back() == '\t')) outVal.pop_back();
    return !outVal.empty();
}

void ReadBool(const std::string& j, const char* k, bool& v) {
    std::string r;
    if (FindRawValue(j, k, r)) {
        if (r == "true" || r == "1") v = true;
        else if (r == "false" || r == "0") v = false;
    }
}

void ReadInt(const std::string& j, const char* k, int& v, int lo, int hi) {
    std::string r;
    if (FindRawValue(j, k, r)) {
        try { v = std::clamp(std::stoi(r), lo, hi); } catch (...) {}
    }
}

void ReadUint(const std::string& j, const char* k, uint32_t& v) {
    std::string r;
    if (FindRawValue(j, k, r)) {
        try { v = static_cast<uint32_t>(std::stoul(r, nullptr, 0)); } catch (...) {}
    }
}

void ReadFloat(const std::string& j, const char* k, float& v, float lo, float hi) {
    std::string r;
    if (FindRawValue(j, k, r)) {
        try { v = std::clamp(std::stof(r), lo, hi); } catch (...) {}
    }
}

void ReadWStr(const std::string& j, const char* k, std::wstring& v) {
    std::string r;
    if (FindRawValue(j, k, r)) {
        v = Utf8ToWide(r);
    }
}

void ParseCustomItemsArray(const std::string& j, std::vector<CustomHudItem>& outItems) {
    size_t keyPos = j.find("\"customItems\"");
    if (keyPos == std::string::npos) return;
    size_t arrStart = j.find('[', keyPos);
    if (arrStart == std::string::npos) return;

    // Find matching ']'
    int depth = 0;
    bool inStr = false;
    size_t arrEnd = std::string::npos;
    for (size_t i = arrStart; i < j.size(); ++i) {
        char c = j[i];
        if (c == '"' && (i == 0 || j[i - 1] != '\\')) inStr = !inStr;
        if (!inStr) {
            if (c == '[') ++depth;
            else if (c == ']') {
                if (--depth == 0) { arrEnd = i; break; }
            }
        }
    }
    if (arrEnd == std::string::npos) return;

    std::vector<CustomHudItem> parsed;
    size_t pos = arrStart + 1;
    while (pos < arrEnd) {
        size_t objStart = j.find('{', pos);
        if (objStart == std::string::npos || objStart >= arrEnd) break;
        size_t objEnd = objStart + 1;
        bool s = false;
        while (objEnd < arrEnd) {
            char c = j[objEnd];
            if (c == '"' && j[objEnd - 1] != '\\') s = !s;
            else if (!s && c == '}') break;
            ++objEnd;
        }
        if (objEnd >= arrEnd) break;

        std::string obj = j.substr(objStart, objEnd - objStart + 1);
        CustomHudItem item{};
        int k = 0; ReadInt(obj, "k", k, 0, 27); item.kind = static_cast<MetricKind>(k);
        ReadBool(obj, "en", item.enabled);
        ReadBool(obj, "sr", item.sameRowAsPrev);
        int lm = 0; ReadInt(obj, "lm", lm, 0, 3); item.labelMode = static_cast<LabelMode>(lm);
        ReadWStr(obj, "cl", item.customLabel);
        ReadUint(obj, "lc", item.labelColorRgb);
        ReadUint(obj, "vc", item.valueColorRgb);
        ReadBool(obj, "dv", item.dynamicValueColor);
        parsed.push_back(std::move(item));
        pos = objEnd + 1;
    }

    if (!parsed.empty()) {
        outItems = std::move(parsed);
    }
}

bool RunHiddenSchtasks(const std::wstring& args, bool elevated) {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = elevated ? L"runas" : L"open";
    sei.lpFile = L"schtasks.exe";
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return false;
    WaitForSingleObject(sei.hProcess, 8000);
    DWORD exitCode = 1;
    GetExitCodeProcess(sei.hProcess, &exitCode);
    CloseHandle(sei.hProcess);
    return exitCode == 0;
}

} // namespace

std::wstring ShortenHardwareName(const std::wstring& fullName) {
    if (fullName.empty()) return {};
    std::wstring s = fullName;

    auto eraseAll = [&](const wchar_t* tok) {
        size_t len = wcslen(tok);
        while (true) {
            size_t p = s.find(tok);
            if (p == std::wstring::npos) break;
            s.erase(p, len);
        }
    };

    eraseAll(L"(R)");
    eraseAll(L"(TM)");
    eraseAll(L"NVIDIA GeForce ");
    eraseAll(L"NVIDIA ");
    eraseAll(L"AMD Radeon ");
    eraseAll(L"AMD ");
    eraseAll(L"Intel ");
    eraseAll(L"12th Gen ");
    eraseAll(L"13th Gen ");
    eraseAll(L"14th Gen ");
    eraseAll(L" Processor");
    eraseAll(L" CPU");

    // Strip trailing "8-Core", "16-Core", etc.
    size_t corePos = s.find(L"-Core");
    if (corePos != std::wstring::npos) {
        size_t sp = s.rfind(L' ', corePos);
        if (sp != std::wstring::npos) s.erase(sp);
    }
    size_t atPos = s.find(L" @");
    if (atPos != std::wstring::npos) s.erase(atPos);

    // Trim spaces
    size_t a = s.find_first_not_of(L" \t");
    if (a == std::wstring::npos) return fullName;
    size_t b = s.find_last_not_of(L" \t");
    s = s.substr(a, b - a + 1);
    if (s.size() > 22) s = s.substr(0, 22);
    return s;
}

std::wstring GetMetricDefaultLabel(MetricKind kind) {
    switch (kind) {
        case MetricKind::CpuUsage:       return L"CPU";
        case MetricKind::CpuTemp:        return L"CPU Temp";
        case MetricKind::CpuClock:       return L"CPU Clock";
        case MetricKind::CpuPower:       return L"CPU Power";
        case MetricKind::RamMb:          return L"RAM Usage";
        case MetricKind::RamGb:          return L"RAM";
        case MetricKind::GpuUsage:       return L"GPU";
        case MetricKind::GpuTemp:        return L"GPU Temp";
        case MetricKind::GpuHotspot:     return L"GPU Hotspot";
        case MetricKind::GpuClock:       return L"GPU Clock";
        case MetricKind::GpuMemClock:    return L"VRAM Clock";
        case MetricKind::GpuPower:       return L"GPU Power";
        case MetricKind::GpuVramMb:      return L"VRAM Usage";
        case MetricKind::GpuVramGb:      return L"VRAM";
        case MetricKind::GpuFan:         return L"GPU Fan";
        case MetricKind::Fps:            return L"FPS";
        case MetricKind::AvgFps:         return L"Avg";
        case MetricKind::Fps1Low:        return L"1% Low";
        case MetricKind::Fps01Low:       return L"0.1% Low";
        case MetricKind::FrametimeMs:    return L"Frametime";
        case MetricKind::FrametimeGraph: return L"Wykres FT";
        case MetricKind::ProcessName:    return L"Gra";
        case MetricKind::Clock:          return L"Zegar";
        case MetricKind::SessionTime:    return L"Sesja";
        case MetricKind::Battery:        return L"Bateria";
        case MetricKind::Bottleneck:     return L"Limit";
        case MetricKind::Spacer:         return L"--- Odstep ---";
        case MetricKind::CategoryHeader: return L"Kategoria";
    }
    return L"Metryka";
}

std::wstring GetMetricFriendlyName(MetricKind kind) {
    switch (kind) {
        case MetricKind::CpuUsage:       return L"CPU — Obciazenie (%)";
        case MetricKind::CpuTemp:        return L"CPU — Temperatura (°C)";
        case MetricKind::CpuClock:       return L"CPU — Taktowanie (MHz)";
        case MetricKind::CpuPower:       return L"CPU — Pobor mocy (W)";
        case MetricKind::RamMb:          return L"RAM — Zuzycie (MB)";
        case MetricKind::RamGb:          return L"RAM — Zuzycie (GB)";
        case MetricKind::GpuUsage:       return L"GPU — Obciazenie (%)";
        case MetricKind::GpuTemp:        return L"GPU — Temperatura (°C)";
        case MetricKind::GpuHotspot:     return L"GPU — Hotspot (°C)";
        case MetricKind::GpuClock:       return L"GPU — Taktowanie (MHz)";
        case MetricKind::GpuMemClock:    return L"GPU — Taktowanie VRAM (MHz)";
        case MetricKind::GpuPower:       return L"GPU — Pobor mocy (W)";
        case MetricKind::GpuVramMb:      return L"GPU — Pamiec VRAM (MB)";
        case MetricKind::GpuVramGb:      return L"GPU — Pamiec VRAM (GB)";
        case MetricKind::GpuFan:         return L"GPU — Wentylator (%)";
        case MetricKind::Fps:            return L"FPS (biezace)";
        case MetricKind::AvgFps:         return L"FPS — Srednie (Avg)";
        case MetricKind::Fps1Low:        return L"FPS — 1% Low";
        case MetricKind::Fps01Low:       return L"FPS — 0.1% Low";
        case MetricKind::FrametimeMs:    return L"Frametime (ms)";
        case MetricKind::FrametimeGraph: return L"Wykres Frametime";
        case MetricKind::ProcessName:    return L"Nazwa gry / aplikacji";
        case MetricKind::Clock:          return L"Zegar (HH:MM)";
        case MetricKind::SessionTime:    return L"Czas sesji";
        case MetricKind::Battery:        return L"Bateria laptopa (%)";
        case MetricKind::Bottleneck:     return L"Wskaznik GPU/CPU-LIM";
        case MetricKind::Spacer:         return L"[Pusty odstep miedzy blokami]";
        case MetricKind::CategoryHeader: return L"[Naglowek kategorii / wlasny napis]";
    }
    return L"Metryka";
}

// Exact grouped hardware-list style inspired by user's reference screenshot:
// Ryzen ... 90% / CPU Temp 79C / RAM Usage 12578MB / [gap] / RTX ... 89% / GPU Temp 69C / VRAM Usage 6881MB / [gap] / FPS / Avg / 1% Low
std::vector<CustomHudItem> MakeBuilderPresetHardwareList() {
    constexpr uint32_t kWhite  = 0xF8FAFC;
    constexpr uint32_t kGreen  = 0x26B04A;
    constexpr uint32_t kRose   = 0xD69090;
    constexpr uint32_t kYellow = 0xF5E02E;

    return {
        {MetricKind::CpuUsage,  true, false, LabelMode::HardwareName, L"",           kWhite, kYellow, false},
        {MetricKind::CpuTemp,   true, false, LabelMode::Default,      L"CPU Temp",   kWhite, kYellow, false},
        {MetricKind::RamMb,     true, false, LabelMode::Default,      L"RAM Usage",  kWhite, kYellow, false},
        {MetricKind::Spacer,    true, false, LabelMode::Hidden,       L"",           kWhite, kWhite,  false},
        {MetricKind::GpuUsage,  true, false, LabelMode::HardwareName, L"",           kGreen, kYellow, false},
        {MetricKind::GpuTemp,   true, false, LabelMode::Default,      L"GPU Temp",   kGreen, kYellow, false},
        {MetricKind::GpuVramMb, true, false, LabelMode::Default,      L"VRAM Usage", kGreen, kYellow, false},
        {MetricKind::Spacer,    true, false, LabelMode::Hidden,       L"",           kWhite, kWhite,  false},
        {MetricKind::Fps,       true, false, LabelMode::Default,      L"FPS",        kRose,  kWhite,  false},
        {MetricKind::AvgFps,    true, false, LabelMode::Default,      L"Avg",        kRose,  kWhite,  false},
        {MetricKind::Fps1Low,   true, false, LabelMode::Default,      L"1% Low",     kRose,  kWhite,  false},
    };
}

std::vector<CustomHudItem> MakeBuilderPresetInlineBar() {
    constexpr uint32_t kMuted = 0x94A3B8;
    constexpr uint32_t kWhite = 0xF8FAFC;
    constexpr uint32_t kMint  = 0x34D399;
    constexpr uint32_t kSky   = 0x38BDF8;
    return {
        {MetricKind::Fps,      true, false, LabelMode::Default,      L"FPS", kMint,  kMint,  true},
        {MetricKind::Fps1Low,  true, true,  LabelMode::Default,      L"1%",  kMuted, kWhite, false},
        {MetricKind::GpuUsage, true, true,  LabelMode::HardwareName, L"",    kMint,  kWhite, false},
        {MetricKind::GpuTemp,  true, true,  LabelMode::Hidden,       L"",    kMuted, kWhite, true},
        {MetricKind::CpuUsage, true, true,  LabelMode::HardwareName, L"",    kSky,   kWhite, false},
        {MetricKind::CpuTemp,  true, true,  LabelMode::Hidden,       L"",    kMuted, kWhite, true},
        {MetricKind::RamGb,    true, true,  LabelMode::Default,      L"RAM", kMuted, kWhite, false},
    };
}

std::vector<CustomHudItem> MakeBuilderPresetRtssFull() {
    constexpr uint32_t kGreen  = 0x26B04A;
    constexpr uint32_t kBlue   = 0x1E90E8;
    constexpr uint32_t kRose   = 0xD69090;
    constexpr uint32_t kOrange = 0xF5841A;
    constexpr uint32_t kWhite  = 0xFFFFFF;
    return {
        {MetricKind::GpuTemp,        true, false, LabelMode::HardwareName, L"",     kGreen, kOrange, false},
        {MetricKind::GpuUsage,       true, true,  LabelMode::Hidden,       L"",     kGreen, kOrange, false},
        {MetricKind::GpuClock,       true, true,  LabelMode::Hidden,       L"",     kGreen, kOrange, false},
        {MetricKind::GpuPower,       true, true,  LabelMode::Hidden,       L"",     kGreen, kOrange, false},
        {MetricKind::GpuVramMb,      true, false, LabelMode::Custom,       L"MEM",  kGreen, kOrange, false},
        {MetricKind::GpuMemClock,    true, true,  LabelMode::Hidden,       L"",     kGreen, kOrange, false},
        {MetricKind::CpuTemp,        true, false, LabelMode::HardwareName, L"",     kBlue,  kOrange, false},
        {MetricKind::CpuUsage,       true, true,  LabelMode::Hidden,       L"",     kBlue,  kOrange, false},
        {MetricKind::CpuClock,       true, true,  LabelMode::Hidden,       L"",     kBlue,  kOrange, false},
        {MetricKind::CpuPower,       true, true,  LabelMode::Hidden,       L"",     kBlue,  kOrange, false},
        {MetricKind::RamMb,          true, false, LabelMode::Custom,       L"RAM",  kBlue,  kOrange, false},
        {MetricKind::Fps,            true, false, LabelMode::Custom,       L"DXGI", kRose,  kWhite,  false},
        {MetricKind::FrametimeMs,    true, true,  LabelMode::Hidden,       L"",     kRose,  kWhite,  false},
        {MetricKind::Fps1Low,        true, true,  LabelMode::Custom,       L"1%",   kRose,  0xFBBF24, false},
        {MetricKind::FrametimeGraph, true, false, LabelMode::Hidden,       L"",     kRose,  kRose,   false},
    };
}

std::wstring GetConfigPath() {
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring p(exePath);
    size_t slash = p.find_last_of(L"\\/");
    if (slash != std::wstring::npos) p = p.substr(0, slash + 1);
    return p + L"config.json";
}

bool DeserializeConfigFromJson(const std::string& j, AppConfig& cfg) {
    if (j.find('{') == std::string::npos || j.find('}') == std::string::npos) return false;

    ReadBool(j, "visible", cfg.visible);
    int tmp = 0;
    tmp = (int)cfg.viewMode; ReadInt(j, "viewMode", tmp, 0, 1); cfg.viewMode = (ViewMode)tmp;
    ReadInt(j, "pollIntervalMs", cfg.pollIntervalMs, 200, 2000);
    ReadInt(j, "hudRefreshHz", cfg.hudRefreshHz, 2, 60);
    ReadBool(j, "autoHideDesktop", cfg.autoHideDesktop);
    ReadBool(j, "startWithWindows", cfg.startWithWindows);
    ReadBool(j, "startElevatedTask", cfg.startElevatedTask);

    tmp = (int)cfg.theme; ReadInt(j, "theme", tmp, 0, 5); cfg.theme = (UiTheme)tmp;
    tmp = (int)cfg.layout; ReadInt(j, "layout", tmp, 0, 4); cfg.layout = (LayoutStyle)tmp;
    tmp = (int)cfg.colorMode; ReadInt(j, "colorMode", tmp, 0, 2); cfg.colorMode = (ColorMode)tmp;
    ReadUint(j, "staticAccentRgb", cfg.staticAccentRgb);

    ReadWStr(j, "fontFamily", cfg.fontFamily);
    ReadInt(j, "fontWeight", cfg.fontWeight, 400, 700);
    ReadFloat(j, "scale", cfg.scale, 0.7f, 1.8f);
    ReadFloat(j, "bgOpacity", cfg.bgOpacity, 0.0f, 1.0f);
    ReadFloat(j, "cornerRadius", cfg.cornerRadius, 0.0f, 28.0f);
    ReadFloat(j, "borderIntensity", cfg.borderIntensity, 0.0f, 1.0f);
    ReadFloat(j, "textBrightness", cfg.textBrightness, 0.35f, 1.0f);
    tmp = (int)cfg.frametimeScale; ReadInt(j, "frametimeScale", tmp, 0, 3); cfg.frametimeScale = (FrametimeScale)tmp;
    ReadBool(j, "rtssColumnLabels", cfg.rtssColumnLabels);
    ReadBool(j, "oledPixelShift", cfg.oledPixelShift);
    ReadBool(j, "showDividers", cfg.showDividers);
    ReadBool(j, "showUnits", cfg.showUnits);
    ReadBool(j, "showLabels", cfg.showLabels);
    ReadBool(j, "glowEffect", cfg.glowEffect);

    ReadFloat(j, "gpuWarnTemp", cfg.gpuWarnTemp, 45.0f, 100.0f);
    ReadFloat(j, "gpuCritTemp", cfg.gpuCritTemp, 55.0f, 105.0f);
    ReadFloat(j, "cpuWarnTemp", cfg.cpuWarnTemp, 45.0f, 100.0f);
    ReadFloat(j, "cpuCritTemp", cfg.cpuCritTemp, 55.0f, 105.0f);
    ReadFloat(j, "fpsWarnThreshold", cfg.fpsWarnThreshold, 15.0f, 240.0f);

    tmp = (int)cfg.anchor; ReadInt(j, "anchor", tmp, 0, 5); cfg.anchor = (Anchor)tmp;
    ReadInt(j, "monitorIndex", cfg.monitorIndex, 0, 16);
    ReadInt(j, "marginX", cfg.marginX, 0, 400);
    ReadInt(j, "marginY", cfg.marginY, 0, 400);
    ReadBool(j, "useCustomPos", cfg.useCustomPos);
    ReadInt(j, "customPosX", cfg.customPosX, -8000, 16000);
    ReadInt(j, "customPosY", cfg.customPosY, -8000, 16000);

    ReadBool(j, "showFps", cfg.metrics.showFps);
    ReadBool(j, "showAvgFps", cfg.metrics.showAvgFps);
    ReadBool(j, "showFps1Low", cfg.metrics.showFps1Low);
    ReadBool(j, "showFps01Low", cfg.metrics.showFps01Low);
    ReadBool(j, "showFrametime", cfg.metrics.showFrametime);
    ReadBool(j, "showFrametimeGraph", cfg.metrics.showFrametimeGraph);

    ReadBool(j, "showGpuTemp", cfg.metrics.showGpuTemp);
    ReadBool(j, "showGpuHotspot", cfg.metrics.showGpuHotspot);
    ReadBool(j, "showGpuUsage", cfg.metrics.showGpuUsage);
    ReadBool(j, "showGpuClock", cfg.metrics.showGpuClock);
    ReadBool(j, "showGpuPower", cfg.metrics.showGpuPower);
    ReadBool(j, "showGpuVram", cfg.metrics.showGpuVram);
    ReadBool(j, "showGpuFan", cfg.metrics.showGpuFan);

    ReadBool(j, "showCpuTemp", cfg.metrics.showCpuTemp);
    ReadBool(j, "showCpuUsage", cfg.metrics.showCpuUsage);
    ReadBool(j, "showCpuClock", cfg.metrics.showCpuClock);
    ReadBool(j, "showCpuPower", cfg.metrics.showCpuPower);

    ReadBool(j, "showRam", cfg.metrics.showRam);
    ReadBool(j, "showProcessName", cfg.metrics.showProcessName);
    ReadBool(j, "showClock", cfg.metrics.showClock);
    ReadBool(j, "showSessionTime", cfg.metrics.showSessionTime);
    ReadBool(j, "showBattery", cfg.metrics.showBattery);
    ReadBool(j, "showBottleneck", cfg.metrics.showBottleneck);

    uint32_t u = 0;
    u = cfg.hkToggleVisible.modifiers; ReadUint(j, "hkToggleVisibleMod", u); cfg.hkToggleVisible.modifiers = u;
    u = cfg.hkToggleVisible.vk; ReadUint(j, "hkToggleVisibleVk", u); cfg.hkToggleVisible.vk = u;

    u = cfg.hkToggleMode.modifiers; ReadUint(j, "hkToggleModeMod", u); cfg.hkToggleMode.modifiers = u;
    u = cfg.hkToggleMode.vk; ReadUint(j, "hkToggleModeVk", u); cfg.hkToggleMode.vk = u;

    u = cfg.hkCyclePosition.modifiers; ReadUint(j, "hkCyclePositionMod", u); cfg.hkCyclePosition.modifiers = u;
    u = cfg.hkCyclePosition.vk; ReadUint(j, "hkCyclePositionVk", u); cfg.hkCyclePosition.vk = u;

    u = cfg.hkResetStats.modifiers; ReadUint(j, "hkResetStatsMod", u); cfg.hkResetStats.modifiers = u;
    u = cfg.hkResetStats.vk; ReadUint(j, "hkResetStatsVk", u); cfg.hkResetStats.vk = u;

    ParseCustomItemsArray(j, cfg.customItems);
    if (cfg.customItems.empty()) {
        cfg.customItems = MakeBuilderPresetHardwareList();
    }
    return true;
}

std::string SerializeConfigToJson(const AppConfig& cfg) {
    std::ostringstream ofs;
    auto b = [](bool v) { return v ? "true" : "false"; };
    ofs << std::fixed << std::setprecision(3);
    ofs << "{\n";
    ofs << "  \"visible\": " << b(cfg.visible) << ",\n";
    ofs << "  \"viewMode\": " << (int)cfg.viewMode << ",\n";
    ofs << "  \"pollIntervalMs\": " << cfg.pollIntervalMs << ",\n";
    ofs << "  \"hudRefreshHz\": " << cfg.hudRefreshHz << ",\n";
    ofs << "  \"autoHideDesktop\": " << b(cfg.autoHideDesktop) << ",\n";
    ofs << "  \"startWithWindows\": " << b(cfg.startWithWindows) << ",\n";
    ofs << "  \"startElevatedTask\": " << b(cfg.startElevatedTask) << ",\n";

    ofs << "  \"theme\": " << (int)cfg.theme << ",\n";
    ofs << "  \"layout\": " << (int)cfg.layout << ",\n";
    ofs << "  \"colorMode\": " << (int)cfg.colorMode << ",\n";
    ofs << "  \"staticAccentRgb\": " << cfg.staticAccentRgb << ",\n";

    ofs << "  \"fontFamily\": \"" << EscapeJson(WideToUtf8(cfg.fontFamily)) << "\",\n";
    ofs << "  \"fontWeight\": " << cfg.fontWeight << ",\n";
    ofs << "  \"scale\": " << cfg.scale << ",\n";
    ofs << "  \"bgOpacity\": " << cfg.bgOpacity << ",\n";
    ofs << "  \"cornerRadius\": " << cfg.cornerRadius << ",\n";
    ofs << "  \"borderIntensity\": " << cfg.borderIntensity << ",\n";
    ofs << "  \"textBrightness\": " << cfg.textBrightness << ",\n";
    ofs << "  \"frametimeScale\": " << (int)cfg.frametimeScale << ",\n";
    ofs << "  \"rtssColumnLabels\": " << b(cfg.rtssColumnLabels) << ",\n";
    ofs << "  \"oledPixelShift\": " << b(cfg.oledPixelShift) << ",\n";
    ofs << "  \"showDividers\": " << b(cfg.showDividers) << ",\n";
    ofs << "  \"showUnits\": " << b(cfg.showUnits) << ",\n";
    ofs << "  \"showLabels\": " << b(cfg.showLabels) << ",\n";
    ofs << "  \"glowEffect\": " << b(cfg.glowEffect) << ",\n";

    ofs << "  \"gpuWarnTemp\": " << cfg.gpuWarnTemp << ",\n";
    ofs << "  \"gpuCritTemp\": " << cfg.gpuCritTemp << ",\n";
    ofs << "  \"cpuWarnTemp\": " << cfg.cpuWarnTemp << ",\n";
    ofs << "  \"cpuCritTemp\": " << cfg.cpuCritTemp << ",\n";
    ofs << "  \"fpsWarnThreshold\": " << cfg.fpsWarnThreshold << ",\n";

    ofs << "  \"anchor\": " << (int)cfg.anchor << ",\n";
    ofs << "  \"monitorIndex\": " << cfg.monitorIndex << ",\n";
    ofs << "  \"marginX\": " << cfg.marginX << ",\n";
    ofs << "  \"marginY\": " << cfg.marginY << ",\n";
    ofs << "  \"useCustomPos\": " << b(cfg.useCustomPos) << ",\n";
    ofs << "  \"customPosX\": " << cfg.customPosX << ",\n";
    ofs << "  \"customPosY\": " << cfg.customPosY << ",\n";

    ofs << "  \"showFps\": " << b(cfg.metrics.showFps) << ",\n";
    ofs << "  \"showAvgFps\": " << b(cfg.metrics.showAvgFps) << ",\n";
    ofs << "  \"showFps1Low\": " << b(cfg.metrics.showFps1Low) << ",\n";
    ofs << "  \"showFps01Low\": " << b(cfg.metrics.showFps01Low) << ",\n";
    ofs << "  \"showFrametime\": " << b(cfg.metrics.showFrametime) << ",\n";
    ofs << "  \"showFrametimeGraph\": " << b(cfg.metrics.showFrametimeGraph) << ",\n";

    ofs << "  \"showGpuTemp\": " << b(cfg.metrics.showGpuTemp) << ",\n";
    ofs << "  \"showGpuHotspot\": " << b(cfg.metrics.showGpuHotspot) << ",\n";
    ofs << "  \"showGpuUsage\": " << b(cfg.metrics.showGpuUsage) << ",\n";
    ofs << "  \"showGpuClock\": " << b(cfg.metrics.showGpuClock) << ",\n";
    ofs << "  \"showGpuPower\": " << b(cfg.metrics.showGpuPower) << ",\n";
    ofs << "  \"showGpuVram\": " << b(cfg.metrics.showGpuVram) << ",\n";
    ofs << "  \"showGpuFan\": " << b(cfg.metrics.showGpuFan) << ",\n";

    ofs << "  \"showCpuTemp\": " << b(cfg.metrics.showCpuTemp) << ",\n";
    ofs << "  \"showCpuUsage\": " << b(cfg.metrics.showCpuUsage) << ",\n";
    ofs << "  \"showCpuClock\": " << b(cfg.metrics.showCpuClock) << ",\n";
    ofs << "  \"showCpuPower\": " << b(cfg.metrics.showCpuPower) << ",\n";

    ofs << "  \"showRam\": " << b(cfg.metrics.showRam) << ",\n";
    ofs << "  \"showProcessName\": " << b(cfg.metrics.showProcessName) << ",\n";
    ofs << "  \"showClock\": " << b(cfg.metrics.showClock) << ",\n";
    ofs << "  \"showSessionTime\": " << b(cfg.metrics.showSessionTime) << ",\n";
    ofs << "  \"showBattery\": " << b(cfg.metrics.showBattery) << ",\n";
    ofs << "  \"showBottleneck\": " << b(cfg.metrics.showBottleneck) << ",\n";

    ofs << "  \"hkToggleVisibleMod\": " << cfg.hkToggleVisible.modifiers << ",\n";
    ofs << "  \"hkToggleVisibleVk\": " << cfg.hkToggleVisible.vk << ",\n";
    ofs << "  \"hkToggleModeMod\": " << cfg.hkToggleMode.modifiers << ",\n";
    ofs << "  \"hkToggleModeVk\": " << cfg.hkToggleMode.vk << ",\n";
    ofs << "  \"hkCyclePositionMod\": " << cfg.hkCyclePosition.modifiers << ",\n";
    ofs << "  \"hkCyclePositionVk\": " << cfg.hkCyclePosition.vk << ",\n";
    ofs << "  \"hkResetStatsMod\": " << cfg.hkResetStats.modifiers << ",\n";
    ofs << "  \"hkResetStatsVk\": " << cfg.hkResetStats.vk << ",\n";

    ofs << "  \"customItems\": [\n";
    const auto& items = cfg.customItems;
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& it = items[i];
        ofs << "    {\"k\":" << static_cast<int>(it.kind)
            << ",\"en\":" << b(it.enabled)
            << ",\"sr\":" << b(it.sameRowAsPrev)
            << ",\"lm\":" << static_cast<int>(it.labelMode)
            << ",\"cl\":\"" << EscapeJson(WideToUtf8(it.customLabel)) << "\""
            << ",\"lc\":" << it.labelColorRgb
            << ",\"vc\":" << it.valueColorRgb
            << ",\"dv\":" << b(it.dynamicValueColor) << "}";
        if (i + 1 < items.size()) ofs << ",";
        ofs << "\n";
    }
    ofs << "  ]\n";
    ofs << "}\n";
    return ofs.str();
}

bool LoadConfig(AppConfig& cfg) {
    if (cfg.customItems.empty()) {
        cfg.customItems = MakeBuilderPresetHardwareList();
    }
    std::wstring path = GetConfigPath();
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        cfg.startWithWindows = IsStartWithWindowsEnabled();
        cfg.startElevatedTask = IsElevatedTaskAutostartEnabled();
        return false;
    }
    DWORD sz = GetFileSize(hf, nullptr);
    std::string j;
    if (sz > 0 && sz < 2 * 1024 * 1024) {
        j.resize(sz);
        DWORD read = 0;
        ReadFile(hf, j.data(), sz, &read, nullptr);
        j.resize(read);
    }
    CloseHandle(hf);
    bool ok = DeserializeConfigFromJson(j, cfg);
    cfg.startWithWindows = IsStartWithWindowsEnabled();
    cfg.startElevatedTask = IsElevatedTaskAutostartEnabled();
    return ok;
}

bool SaveConfig(const AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    std::string data = SerializeConfigToJson(cfg);
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(hf, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(hf);
    return ok && written == data.size();
}

std::wstring FormatHotkey(const HotkeySpec& hk) {
    if (hk.vk == 0) return L"Wylaczony";
    std::wstring s;
    if (hk.modifiers & MOD_CONTROL) s += L"Ctrl+";
    if (hk.modifiers & MOD_ALT) s += L"Alt+";
    if (hk.modifiers & MOD_SHIFT) s += L"Shift+";
    if (hk.modifiers & MOD_WIN) s += L"Win+";

    if (hk.vk >= VK_F1 && hk.vk <= VK_F24) {
        s += L"F" + std::to_wstring(hk.vk - VK_F1 + 1);
    } else if ((hk.vk >= '0' && hk.vk <= '9') || (hk.vk >= 'A' && hk.vk <= 'Z')) {
        s += static_cast<wchar_t>(hk.vk);
    } else {
        UINT sc = MapVirtualKeyW(hk.vk, MAPVK_VK_TO_VSC);
        wchar_t name[64] = {};
        if (GetKeyNameTextW((LONG)(sc << 16), name, 64) > 0) s += name;
        else s += L"VK_" + std::to_wstring(hk.vk);
    }
    return s;
}

bool SetStartWithWindows(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return false;
    bool ok = false;
    if (enable) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exePath) + L"\"";
        ok = (RegSetValueExW(key, L"IslandPerfHud", 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(cmd.c_str()),
                             static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
    } else {
        LONG r = RegDeleteValueW(key, L"IslandPerfHud");
        ok = (r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(key);
    return ok;
}

bool IsStartWithWindowsEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    DWORD type = 0, size = 0;
    bool exists = (RegQueryValueExW(key, L"IslandPerfHud", nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
    RegCloseKey(key);
    return exists;
}

bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elev{};
    DWORD sz = sizeof(elev);
    bool res = false;
    if (GetTokenInformation(token, TokenElevation, &elev, sz, &sz)) res = (elev.TokenIsElevated != 0);
    CloseHandle(token);
    return res;
}

bool SetElevatedTaskAutostart(bool enable) {
    bool needUac = !IsProcessElevated();
    if (enable) {
        SetStartWithWindows(false);
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring args = L"/Create /F /TN \"IslandPerfHud\" /SC ONLOGON /RL HIGHEST /TR \"\\\"" +
                            std::wstring(exePath) + L"\\\"\"";
        return RunHiddenSchtasks(args, needUac);
    }
    return RunHiddenSchtasks(L"/Delete /F /TN \"IslandPerfHud\"", needUac);
}

bool IsElevatedTaskAutostartEnabled() {
    return RunHiddenSchtasks(L"/Query /TN \"IslandPerfHud\"", false);
}

} // namespace hud
