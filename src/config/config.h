#pragma once

#include <windows.h>
#include <string>
#include <cstdint>

namespace hud {

enum class ViewMode : int {
    Mini = 0,
    Extended = 1
};

enum class UiTheme : int {
    DynamicOled = 0,
    FrostedGlass = 1,
    CyberNeon = 2,
    MinimalStealth = 3,
    IslandSync = 4,
    ClassicRtss = 5
};

enum class LayoutStyle : int {
    SingleRow = 0,
    TwoRowCard = 1,
    CompactVertical = 2,
    ClassicOsd = 3
};

enum class ColorMode : int {
    PerformanceDynamic = 0,
    StaticAccent = 1,
    DynamicIslandSync = 2
};

enum class Anchor : int {
    TopLeft = 0,
    TopCenter = 1,
    TopRight = 2,
    BottomLeft = 3,
    BottomCenter = 4,
    BottomRight = 5
};

enum class FrametimeScale : int {
    Auto = 0,
    Max16Ms = 1,
    Max33Ms = 2,
    Max50Ms = 3
};

struct HotkeySpec {
    UINT modifiers = MOD_ALT;
    UINT vk = VK_F9;
};

struct MetricToggles {
    // Frame / Performance
    bool showFps = true;
    bool showAvgFps = false;
    bool showFps1Low = true;
    bool showFps01Low = true;
    bool showFrametime = true;
    bool showFrametimeGraph = true;

    // GPU
    bool showGpuTemp = true;
    bool showGpuHotspot = false;
    bool showGpuUsage = true;
    bool showGpuClock = true;
    bool showGpuPower = true;
    bool showGpuVram = true;
    bool showGpuFan = false;

    // CPU
    bool showCpuTemp = true;
    bool showCpuUsage = true;
    bool showCpuClock = true;
    bool showCpuPower = true;

    // System & Extras (v1.1)
    bool showRam = true;
    bool showProcessName = false;
    bool showClock = false;
    bool showSessionTime = false;
    bool showBattery = false;
    bool showBottleneck = false;
};

struct AppConfig {
    // General & Mode
    bool visible = true;
    ViewMode viewMode = ViewMode::Extended;
    int pollIntervalMs = 500;
    int hudRefreshHz = 30; // 2, 5, 15, 30, 60 (VRR/G-Sync safe!)
    bool autoHideDesktop = false;
    bool startWithWindows = false;
    bool startElevatedTask = false;

    // Appearance & UI Style
    UiTheme theme = UiTheme::DynamicOled;
    LayoutStyle layout = LayoutStyle::TwoRowCard;
    ColorMode colorMode = ColorMode::PerformanceDynamic;
    uint32_t staticAccentRgb = 0x38BDF8;

    // Typography, Readability & OLED/HDR
    std::wstring fontFamily = L"Segoe UI Variable";
    int fontWeight = 600;
    float scale = 1.0f;
    float bgOpacity = 0.88f;
    float cornerRadius = 18.0f;
    float borderIntensity = 0.85f;
    float textBrightness = 1.0f; // 0.35 .. 1.0 (HDR/night dimming)
    FrametimeScale frametimeScale = FrametimeScale::Auto;
    bool rtssColumnLabels = true; // Explicit column captions in Classic RTSS OSD
    bool oledPixelShift = false;  // Subtle periodic pixel shift to prevent OLED burn-in
    bool showDividers = true;
    bool showUnits = true;
    bool showLabels = true;
    bool glowEffect = true;

    // Performance Alert Thresholds
    float gpuWarnTemp = 70.0f;
    float gpuCritTemp = 82.0f;
    float cpuWarnTemp = 75.0f;
    float cpuCritTemp = 88.0f;
    float fpsWarnThreshold = 60.0f;

    // Screen Placement
    Anchor anchor = Anchor::TopLeft;
    int monitorIndex = 0;
    int marginX = 18;
    int marginY = 18;
    bool useCustomPos = false;
    int customPosX = 18;
    int customPosY = 18;

    // Metrics
    MetricToggles metrics;

    // Hotkeys (vk == 0 means disabled)
    HotkeySpec hkToggleVisible{MOD_ALT, VK_F9};
    HotkeySpec hkToggleMode{MOD_ALT, VK_F10};
    HotkeySpec hkCyclePosition{MOD_ALT, VK_F11};
    HotkeySpec hkResetStats{MOD_ALT, VK_F12};
};

std::wstring GetConfigPath();
std::string SerializeConfigToJson(const AppConfig& cfg);
bool DeserializeConfigFromJson(const std::string& json, AppConfig& cfg);
bool LoadConfig(AppConfig& cfg);
bool SaveConfig(const AppConfig& cfg);
std::wstring FormatHotkey(const HotkeySpec& hk);

bool SetStartWithWindows(bool enable);
bool IsStartWithWindowsEnabled();
bool SetElevatedTaskAutostart(bool enable);
bool IsElevatedTaskAutostartEnabled();
bool IsProcessElevated();

} // namespace hud
