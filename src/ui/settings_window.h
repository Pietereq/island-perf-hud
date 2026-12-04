#pragma once

#include "../config/config.h"
#include "../telemetry/telemetry_types.h"
#include "builder_widgets.h"
#include <windows.h>
#include <functional>
#include <vector>
#include <string>

namespace hud {

class SettingsWindow {
public:
    using OnConfigChangedFn = std::function<void(const AppConfig& newCfg, bool hotkeysChanged)>;
    using OnCheckUpdateFn = std::function<void()>;
    using OnCopyBenchmarkFn = std::function<void()>;

    SettingsWindow() = default;
    ~SettingsWindow();

    void Open(HINSTANCE hInst, HICON hIcon, const AppConfig& currentCfg,
              const TelemetrySnapshot& hwInfo, OnConfigChangedFn onChange,
              OnCheckUpdateFn onCheckUpdate = nullptr,
              OnCopyBenchmarkFn onCopyBenchmark = nullptr,
              int initialTab = 0);
    void Close();
    bool IsOpen() const { return hwnd_ != nullptr && IsWindow(hwnd_); }
    void SyncFromConfig(const AppConfig& cfg);
    void SetUpdateStatusText(const std::wstring& statusText);

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    void SwitchTab(int tabIdx);
    void PopulateFromConfig();
    void PopulateBuilderInspector();
    void ApplyPreset(int presetId);
    void NotifyChanged(bool hotkeysChanged = false);
    void BeginCaptureHotkey(int slot);
    void FinishCaptureHotkey(UINT vk);
    void DrawOwnerButton(const DRAWITEMSTRUCT* dis);

    HWND hwnd_ = nullptr;
    HINSTANCE hInst_ = nullptr;
    HFONT fontUi_ = nullptr;
    HFONT fontBold_ = nullptr;
    HFONT fontSmall_ = nullptr;
    HBRUSH brBg_ = nullptr;
    HBRUSH brPanel_ = nullptr;
    HBRUSH brInput_ = nullptr;

    AppConfig cfg_{};
    TelemetrySnapshot hwInfo_{};
    OnConfigChangedFn onChange_;
    OnCheckUpdateFn onCheckUpdate_;
    OnCopyBenchmarkFn onCopyBenchmark_;
    std::wstring updateStatusText_;

    int activeTab_ = 0;
    int capturingSlot_ = -1;
    bool syncing_ = false;
    bool syncingInspector_ = false;

    std::vector<HWND> tabControls_[5];
    std::vector<std::wstring> installedFonts_;
    std::vector<std::wstring> monitorLabels_;

    BuilderListWidget builderList_;
    BuilderPreviewWidget builderPreview_;
};

} // namespace hud
