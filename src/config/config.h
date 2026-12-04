#pragma once

#include <windows.h>
#include <string>
#include <vector>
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
    ClassicOsd = 3,
    CustomBuilder = 4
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

enum class MetricKind : int {
    CpuUsage = 0,
    CpuTemp = 1,
    CpuClock = 2,
    CpuPower = 3,
    RamMb = 4,
    RamGb = 5,
    GpuUsage = 6,
    GpuTemp = 7,
    GpuHotspot = 8,
    GpuClock = 9,
    GpuMemClock = 10,
    GpuPower = 11,
    GpuVramMb = 12,
    GpuVramGb = 13,
    GpuFan = 14,
    Fps = 15,
    AvgFps = 16,
    Fps1Low = 17,
    Fps01Low = 18,
    FrametimeMs = 19,
    FrametimeGraph = 20,
    ProcessName = 21,
    Clock = 22,
    SessionTime = 23,
    Battery = 24,
    Bottleneck = 25,
    Spacer = 26,
    CategoryHeader = 27
};

enum class LabelMode : int {
    Default = 0,
    HardwareName = 1,
    Custom = 2,
    Hidden = 3
};

struct CustomHudItem {
    MetricKind kind = MetricKind::Fps;
    bool enabled = true;
    bool sameRowAsPrev = false;
    LabelMode labelMode = LabelMode::Default;
    std::wstring customLabel;
    uint32_t labelColorRgb = 0xFFFFFF;
    uint32_t valueColorRgb = 0xF5E22E;
    bool dynamicValueColor = false;
};

struct HotkeySpec {
    UINT modifiers = MOD_ALT;
    UINT vk = VK_F9;
};

struct MetricToggles {
    bool showFps = true;
    bool showAvgFps = false;
    bool showFps1Low = true;
    bool showFps01Low = true;
    bool showFrametime = true;
    bool showFrametimeGraph = true;

    bool showGpuTemp = true;
    bool showGpuHotspot = false;
    bool showGpuUsage = true;
    bool showGpuClock = true;
    bool showGpuPower = true;
    bool showGpuVram = true;
    bool showGpuFan = false;

    bool showCpuTemp = true;
    bool showCpuUsage = true;
    bool showCpuClock = true;
    bool showCpuPower = true;

    bool showRam = true;
    bool showProcessName = false;
    bool showClock = false;
    bool showSessionTime = false;
    bool showBattery = false;
    bool showBottleneck = false;
};

struct AppConfig {
    bool visible = true;
    ViewMode viewMode = ViewMode::Extended;
    int pollIntervalMs = 500;
    int hudRefreshHz = 30;
    bool autoHideDesktop = false;
    bool startWithWindows = false;
    bool startElevatedTask = false;

    UiTheme theme = UiTheme::DynamicOled;
    LayoutStyle layout = LayoutStyle::TwoRowCard;
    ColorMode colorMode = ColorMode::PerformanceDynamic;
    uint32_t staticAccentRgb = 0x38BDF8;

    std::wstring fontFamily = L"Segoe UI Variable";
    int fontWeight = 600;
    float scale = 1.0f;
    float bgOpacity = 0.88f;
    float cornerRadius = 18.0f;
    float borderIntensity = 0.85f;
    float textBrightness = 1.0f;
    FrametimeScale frametimeScale = FrametimeScale::Auto;
    bool rtssColumnLabels = true;
    bool oledPixelShift = false;
    bool showDividers = true;
    bool showUnits = true;
    bool showLabels = true;
    bool glowEffect = true;

    float gpuWarnTemp = 70.0f;
    float gpuCritTemp = 82.0f;
    float cpuWarnTemp = 75.0f;
    float cpuCritTemp = 88.0f;
    float fpsWarnThreshold = 60.0f;

    Anchor anchor = Anchor::TopLeft;
    int monitorIndex = 0;
    int marginX = 18;
    int marginY = 18;
    bool useCustomPos = false;
    int customPosX = 18;
    int customPosY = 18;

    MetricToggles metrics;
    std::vector<CustomHudItem> customItems;

    HotkeySpec hkToggleVisible{MOD_ALT, VK_F9};
    HotkeySpec hkToggleMode{MOD_ALT, VK_F10};
    HotkeySpec hkCyclePosition{MOD_ALT, VK_F11};
    HotkeySpec hkResetStats{MOD_ALT, VK_F12};
};

// Builder helpers & starter templates
std::vector<CustomHudItem> MakeBuilderPresetHardwareList(); // Exact clean grouped look (Ryzen/RTX + Temps + RAM + FPS/Avg/1%)
std::vector<CustomHudItem> MakeBuilderPresetInlineBar();    // Compact single-line inline pill
std::vector<CustomHudItem> MakeBuilderPresetRtssFull();     // Multi-row grouped RTSS telemetry + graph

std::wstring GetMetricDefaultLabel(MetricKind kind);
std::wstring GetMetricFriendlyName(MetricKind kind);
std::wstring ShortenHardwareName(const std::wstring& fullName);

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
