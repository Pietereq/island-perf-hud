#include "config.h"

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

bool FindRawValue(const std::string& json, const std::string& key, std::string& outVal) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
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
    while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != '\n' && json[end] != '\r') ++end;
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
    if (FindRawValue(j, k, r) && !r.empty()) {
        v = Utf8ToWide(r);
    }
}

} // namespace

std::wstring GetConfigPath() {
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring p(exePath);
    size_t slash = p.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        p = p.substr(0, slash + 1);
    }
    return p + L"config.json";
}

bool LoadConfig(AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    std::ifstream ifs(std::string(WideToUtf8(path)), std::ios::binary);
    if (!ifs.is_open()) {
        cfg.startWithWindows = IsStartWithWindowsEnabled();
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string j = ss.str();

    ReadBool(j, "visible", cfg.visible);
    int tmp = 0;
    tmp = (int)cfg.viewMode; ReadInt(j, "viewMode", tmp, 0, 1); cfg.viewMode = (ViewMode)tmp;
    ReadInt(j, "pollIntervalMs", cfg.pollIntervalMs, 200, 2000);
    ReadBool(j, "startWithWindows", cfg.startWithWindows);

    tmp = (int)cfg.theme; ReadInt(j, "theme", tmp, 0, 5); cfg.theme = (UiTheme)tmp;
    tmp = (int)cfg.layout; ReadInt(j, "layout", tmp, 0, 3); cfg.layout = (LayoutStyle)tmp;
    tmp = (int)cfg.colorMode; ReadInt(j, "colorMode", tmp, 0, 2); cfg.colorMode = (ColorMode)tmp;
    ReadUint(j, "staticAccentRgb", cfg.staticAccentRgb);

    ReadWStr(j, "fontFamily", cfg.fontFamily);
    ReadInt(j, "fontWeight", cfg.fontWeight, 400, 700);
    ReadFloat(j, "scale", cfg.scale, 0.7f, 1.8f);
    ReadFloat(j, "bgOpacity", cfg.bgOpacity, 0.0f, 1.0f);
    ReadFloat(j, "cornerRadius", cfg.cornerRadius, 0.0f, 28.0f);
    ReadFloat(j, "borderIntensity", cfg.borderIntensity, 0.0f, 1.0f);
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

    // Metrics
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

    // Hotkeys
    uint32_t u = 0;
    u = cfg.hkToggleVisible.modifiers; ReadUint(j, "hkToggleVisibleMod", u); cfg.hkToggleVisible.modifiers = u;
    u = cfg.hkToggleVisible.vk; ReadUint(j, "hkToggleVisibleVk", u); cfg.hkToggleVisible.vk = u;

    u = cfg.hkToggleMode.modifiers; ReadUint(j, "hkToggleModeMod", u); cfg.hkToggleMode.modifiers = u;
    u = cfg.hkToggleMode.vk; ReadUint(j, "hkToggleModeVk", u); cfg.hkToggleMode.vk = u;

    u = cfg.hkCyclePosition.modifiers; ReadUint(j, "hkCyclePositionMod", u); cfg.hkCyclePosition.modifiers = u;
    u = cfg.hkCyclePosition.vk; ReadUint(j, "hkCyclePositionVk", u); cfg.hkCyclePosition.vk = u;

    u = cfg.hkResetStats.modifiers; ReadUint(j, "hkResetStatsMod", u); cfg.hkResetStats.modifiers = u;
    u = cfg.hkResetStats.vk; ReadUint(j, "hkResetStatsVk", u); cfg.hkResetStats.vk = u;

    return true;
}

bool SaveConfig(const AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    std::ofstream ofs(std::string(WideToUtf8(path)), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;

    auto b = [](bool v) { return v ? "true" : "false"; };
    ofs << std::fixed << std::setprecision(3);
    ofs << "{\n";
    ofs << "  \"visible\": " << b(cfg.visible) << ",\n";
    ofs << "  \"viewMode\": " << (int)cfg.viewMode << ",\n";
    ofs << "  \"pollIntervalMs\": " << cfg.pollIntervalMs << ",\n";
    ofs << "  \"startWithWindows\": " << b(cfg.startWithWindows) << ",\n";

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

    ofs << "  \"hkToggleVisibleMod\": " << cfg.hkToggleVisible.modifiers << ",\n";
    ofs << "  \"hkToggleVisibleVk\": " << cfg.hkToggleVisible.vk << ",\n";
    ofs << "  \"hkToggleModeMod\": " << cfg.hkToggleMode.modifiers << ",\n";
    ofs << "  \"hkToggleModeVk\": " << cfg.hkToggleMode.vk << ",\n";
    ofs << "  \"hkCyclePositionMod\": " << cfg.hkCyclePosition.modifiers << ",\n";
    ofs << "  \"hkCyclePositionVk\": " << cfg.hkCyclePosition.vk << ",\n";
    ofs << "  \"hkResetStatsMod\": " << cfg.hkResetStats.modifiers << ",\n";
    ofs << "  \"hkResetStatsVk\": " << cfg.hkResetStats.vk << "\n";
    ofs << "}\n";
    return true;
}

std::wstring FormatHotkey(const HotkeySpec& hk) {
    if (hk.vk == 0) return L"Brak";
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
        if (GetKeyNameTextW((LONG)(sc << 16), name, 64) > 0) {
            s += name;
        } else {
            s += L"VK_" + std::to_wstring(hk.vk);
        }
    }
    return s;
}

bool SetStartWithWindows(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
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
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    bool exists = (RegQueryValueExW(key, L"IslandPerfHud", nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
    RegCloseKey(key);
    return exists;
}

} // namespace hud
