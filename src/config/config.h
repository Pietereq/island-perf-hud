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

    // System
    bool showRam = true;
    bool showProcessName = false;
};

struct AppConfig {
    // General & Mode
    bool visible = true;
    ViewMode viewMode = ViewMode::Extended;
    int pollIntervalMs = 500;
    bool startWithWindows = false;

    // Appearance & UI Style
    UiTheme theme = UiTheme::DynamicOled;
    LayoutStyle layout = LayoutStyle::TwoRowCard;
    ColorMode colorMode = ColorMode::PerformanceDynamic;
    uint32_t staticAccentRgb = 0x38BDF8; // Sky cyan

    // Typography & Geometry
    std::wstring fontFamily = L"Segoe UI Variable";
    int fontWeight = 600; // 400, 500, 600, 700
    float scale = 1.0f;
    float bgOpacity = 0.88f;
    float cornerRadius = 18.0f;
    float borderIntensity = 0.85f;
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

    // Metrics
    MetricToggles metrics;

    // Hotkeys
    HotkeySpec hkToggleVisible{MOD_ALT, VK_F9};
    HotkeySpec hkToggleMode{MOD_ALT, VK_F10};
    HotkeySpec hkCyclePosition{MOD_ALT, VK_F11};
    HotkeySpec hkResetStats{MOD_ALT, VK_F12};
};

std::wstring GetConfigPath();
bool LoadConfig(AppConfig& cfg);
bool SaveConfig(const AppConfig& cfg);
std::wstring FormatHotkey(const HotkeySpec& hk);
bool SetStartWithWindows(bool enable);
bool IsStartWithWindowsEnabled();

} // namespace hud
