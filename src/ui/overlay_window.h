#pragma once

#include "../config/config.h"
#include "../telemetry/telemetry_types.h"
#include "../utils/monitors.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dcomp.h>

#include <string>
#include <vector>

namespace hud {

inline constexpr UINT WM_PILL_RCLICK = WM_APP + 102;
inline constexpr UINT WM_PILL_LCLICK = WM_APP + 103;
inline constexpr UINT WM_PILL_MOVED  = WM_APP + 105; // wParam = x, lParam = y

class OverlayWindow {
public:
    OverlayWindow();
    ~OverlayWindow();

    bool Create(HINSTANCE hInst, HWND ownerCtrlHwnd, const AppConfig& cfg);
    void Destroy();

    void ApplyConfig(const AppConfig& cfg);
    void RefreshMonitors();
    void SetVisible(bool visible);
    void SetPauseTopmost(bool pause) { pauseTopmost_ = pause; }
    bool IsAnimatingOrDragging() const { return dragging_ || isAnimating_; }
    void Render(const TelemetrySnapshot& snap);

    HWND GetHwnd() const { return hwnd_; }

private:
    struct MetricChip {
        std::wstring label;
        std::wstring value;
        std::wstring unit;
        uint32_t valueColorRgb = 0xF8FAFC;
        bool isHero = false;
        bool startNewGroup = false;
    };

    struct OsdCell {
        std::wstring subLabel; // e.g. "TEMP", "USE", "CLK", "PWR", "FAN", "VRAM", "MCLK", "1%"
        std::wstring value;
        std::wstring unit;
        uint32_t colorRgb = 0xF08218;
    };

    struct OsdRow {
        std::wstring label;
        uint32_t labelColorRgb = 0x26A949;
        std::vector<OsdCell> cells;
    };

    struct ThemePalette {
        D2D1_COLOR_F bgTop;
        D2D1_COLOR_F bgBottom;
        D2D1_COLOR_F borderColor;
        D2D1_COLOR_F topSheen;
        D2D1_COLOR_F textPrimary;
        D2D1_COLOR_F textLabel;
        D2D1_COLOR_F textUnit;
        D2D1_COLOR_F divider;
        D2D1_COLOR_F graphFillTop;
        D2D1_COLOR_F graphFillBottom;
        float borderWidth;
        float glowAlpha;
        bool drawBg;
    };

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool CreateDeviceResources();
    void ReleaseDeviceResources();
    bool RecreateTextFormats();
    bool ResizeSwapChain(UINT width, UINT height);

    void BuildChips(const TelemetrySnapshot& snap, std::vector<MetricChip>& row1, std::vector<MetricChip>& row2, bool& showGraph);
    void BuildClassicOsdRows(const TelemetrySnapshot& snap, std::vector<OsdRow>& rows, bool& showGraph);
    ThemePalette BuildPalette(const D2D1_COLOR_F& accent);
    D2D1_COLOR_F RgbToD2D(uint32_t rgb, float alpha = 1.0f, bool applyBrightness = true) const;
    uint32_t TempColor(float tempC, float warn, float crit) const;
    float ResolveGraphMaxMs(const TelemetrySnapshot& snap) const;
    float MeasureTextWidth(const std::wstring& txt, IDWriteTextFormat* fmt);
    void DrawTextTabular(const std::wstring& txt, IDWriteTextFormat* fmt, const D2D1_RECT_F& rect,
                         const D2D1_COLOR_F& color, bool dropShadow = false);
    void DrawFrametimeGraph(const TelemetrySnapshot& snap, const D2D1_RECT_F& rect, const D2D1_COLOR_F& accent, const ThemePalette& pal);
    void DrawClassicFrametimeGraph(const TelemetrySnapshot& snap, const D2D1_RECT_F& rect, const D2D1_COLOR_F& lineColor, float scale);
    void UpdateWindowGeometry(float pillW, float pillH);

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND ownerCtrlHwnd_ = nullptr;
    AppConfig cfg_{};
    bool clickThrough_ = true;
    bool pauseTopmost_ = false;
    bool autoHidden_ = false;
    bool isAnimating_ = false;

    // Alt + Left-Drag state
    bool dragging_ = false;
    bool dragMoved_ = false;
    POINT dragStartCursor_{};
    int dragStartWinX_ = 0;
    int dragStartWinY_ = 0;

    // Cached monitor bounds (refreshed only on WM_DISPLAYCHANGE — zero per-frame Win32 calls!)
    std::vector<MonitorInfoItem> cachedMonitors_;

    // Graphics stack
    ID3D11Device* d3dDevice_ = nullptr;
    IDXGIDevice* dxgiDevice_ = nullptr;
    IDXGISwapChain1* swapChain_ = nullptr;
    ID2D1Factory1* d2dFactory_ = nullptr;
    ID2D1Device* d2dDevice_ = nullptr;
    ID2D1DeviceContext* d2dCtx_ = nullptr;
    ID2D1Bitmap1* d2dTarget_ = nullptr;
    IDWriteFactory* dwriteFactory_ = nullptr;
    IDWriteTypography* tabularTypography_ = nullptr;
    IDCompositionDevice* dcompDevice_ = nullptr;
    IDCompositionTarget* dcompTarget_ = nullptr;
    IDCompositionVisual* dcompVisual_ = nullptr;

    // Cached reusable solid brushes (zero per-frame COM allocations!)
    ID2D1SolidColorBrush* solidBrush_ = nullptr;
    ID2D1SolidColorBrush* shadowBrush_ = nullptr;

    IDWriteTextFormat* fmtHero_ = nullptr;
    IDWriteTextFormat* fmtValue_ = nullptr;
    IDWriteTextFormat* fmtLabel_ = nullptr;
    IDWriteTextFormat* fmtUnit_ = nullptr;
    IDWriteTextFormat* fmtMicro_ = nullptr;
    IDWriteTextFormat* fmtOsdBold_ = nullptr;
    IDWriteTextFormat* fmtOsdUnit_ = nullptr;
    IDWriteTextFormat* fmtOsdSub_ = nullptr;

    UINT surfaceW_ = 1;
    UINT surfaceH_ = 1;
    int lastWinX_ = INT_MIN;
    int lastWinY_ = INT_MIN;

    // Smooth animation state
    float animPillW_ = 280.0f;
    float animPillH_ = 44.0f;
    float animR_ = 0.2f, animG_ = 0.83f, animB_ = 0.6f;
    float pulsePhase_ = 0.0f;
    bool firstFrame_ = true;
    uint64_t lastTopmostMs_ = 0;

    std::wstring lastFontFamily_;
    int lastFontWeight_ = 0;
    float lastScale_ = 0.0f;
};

} // namespace hud
