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
    tmp = (int)cfg.layout; ReadInt(j, "layout", tmp, 0, 3); cfg.layout = (LayoutStyle)tmp;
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
    ReadBool(j, "showClock", cfg.metrics.showClock);
    ReadBool(j, "showSessionTime", cfg.metrics.showSessionTime);
    ReadBool(j, "showBattery", cfg.metrics.showBattery);
    ReadBool(j, "showBottleneck", cfg.metrics.showBottleneck);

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
    ofs << "  \"hkResetStatsVk\": " << cfg.hkResetStats.vk << "\n";
    ofs << "}\n";
    return ofs.str();
}

bool LoadConfig(AppConfig& cfg) {
    std::wstring path = GetConfigPath();
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        cfg.startWithWindows = IsStartWithWindowsEnabled();
        cfg.startElevatedTask = IsElevatedTaskAutostartEnabled();
        return false;
    }
    DWORD sz = GetFileSize(hf, nullptr);
    std::string j;
    if (sz > 0 && sz < 1024 * 1024) {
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

bool IsProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elev{};
    DWORD sz = sizeof(elev);
    bool res = false;
    if (GetTokenInformation(token, TokenElevation, &elev, sz, &sz)) {
        res = (elev.TokenIsElevated != 0);
    }
    CloseHandle(token);
    return res;
}

bool SetElevatedTaskAutostart(bool enable) {
    bool needUac = !IsProcessElevated();
    if (enable) {
        // Avoid duplicate startup with standard HKCU Run
        SetStartWithWindows(false);
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring args = L"/Create /F /TN \"IslandPerfHud\" /SC ONLOGON /RL HIGHEST /TR \"\\\"" +
                            std::wstring(exePath) + L"\\\"\"";
        return RunHiddenSchtasks(args, needUac);
    } else {
        return RunHiddenSchtasks(L"/Delete /F /TN \"IslandPerfHud\"", needUac);
    }
}

bool IsElevatedTaskAutostartEnabled() {
    return RunHiddenSchtasks(L"/Query /TN \"IslandPerfHud\"", false);
}

} // namespace hud
