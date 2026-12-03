#include "config/config.h"
#include "telemetry/telemetry_hub.h"
#include "ui/overlay_window.h"
#include "ui/tray_icon.h"
#include "ui/settings_window.h"
#include "utils/updater.h"
#include "version.h"

#include <windows.h>
#include <commctrl.h>
#include <cstdio>
#include <thread>
#include <mutex>

namespace {

enum HotkeyId : int {
    HK_TOGGLE_VISIBLE = 1,
    HK_TOGGLE_MODE = 2,
    HK_CYCLE_POSITION = 3,
    HK_RESET_STATS = 4,
    HK_OPEN_SETTINGS = 5
};

constexpr UINT_PTR kRenderTimerId = 10;
constexpr UINT WM_PILL_RCLICK = WM_APP + 102;
constexpr UINT WM_PILL_LCLICK = WM_APP + 103;
constexpr UINT WM_UPDATE_CHECK_DONE = WM_APP + 104;

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND msgHwnd = nullptr;
    UINT wmTaskbarCreated = 0;
    bool menuOpen = false;
    bool manualUpdateCheck = false;
    hud::AppConfig cfg{};
    hud::TelemetryHub telemetry;
    hud::OverlayWindow overlay;
    hud::TrayIcon tray;
    hud::SettingsWindow settings;
    std::mutex updateMutex;
    hud::UpdateInfo updateInfo{};
};

AppState* g_app = nullptr;

void StartAsyncUpdateCheck(AppState& app, bool manual) {
    app.manualUpdateCheck = manual;
    HWND target = app.msgHwnd;
    std::thread([&app, target, manual]() {
        if (!manual) Sleep(2500);
        hud::UpdateInfo info{};
        hud::CheckForGitHubUpdate(info);
        {
            std::lock_guard<std::mutex> lk(app.updateMutex);
            app.updateInfo = info;
        }
        if (target && IsWindow(target)) {
            PostMessageW(target, WM_UPDATE_CHECK_DONE, manual ? 1 : 0, 0);
        }
    }).detach();
}

void TriggerInstallUpdate(AppState& app) {
    hud::UpdateInfo copy;
    {
        std::lock_guard<std::mutex> lk(app.updateMutex);
        copy = app.updateInfo;
    }
    if (!copy.updateAvailable) return;
    std::wstring prompt = L"Dostepna jest nowa wersja Island Performance HUD v" + copy.latestVersion +
                          L" (obecna: v" + copy.currentVersion + L").\n\n" +
                          (copy.installerUrl.empty()
                               ? L"Czy chcesz otworzyc strone wydania na GitHubie?"
                               : L"Czy chcesz automatycznie pobrac i uruchomic nowy instalator?");
    if (MessageBoxW(nullptr, prompt.c_str(), L"Aktualizacja Island Performance HUD",
                    MB_YESNO | MB_ICONINFORMATION | MB_TOPMOST) == IDYES) {
        bool launchedInstaller = false;
        hud::LaunchUpdateAction(copy, launchedInstaller);
        if (launchedInstaller) {
            PostQuitMessage(0);
        }
    }
}

void RegisterAllHotkeys(AppState& app) {
    UnregisterHotKey(app.msgHwnd, HK_TOGGLE_VISIBLE);
    UnregisterHotKey(app.msgHwnd, HK_TOGGLE_MODE);
    UnregisterHotKey(app.msgHwnd, HK_CYCLE_POSITION);
    UnregisterHotKey(app.msgHwnd, HK_RESET_STATS);
    UnregisterHotKey(app.msgHwnd, HK_OPEN_SETTINGS);

    auto reg = [&](int id, const hud::HotkeySpec& hk) {
        if (hk.vk != 0) {
            RegisterHotKey(app.msgHwnd, id, hk.modifiers | MOD_NOREPEAT, hk.vk);
        }
    };
    reg(HK_TOGGLE_VISIBLE, app.cfg.hkToggleVisible);
    reg(HK_TOGGLE_MODE, app.cfg.hkToggleMode);
    reg(HK_CYCLE_POSITION, app.cfg.hkCyclePosition);
    reg(HK_RESET_STATS, app.cfg.hkResetStats);
    RegisterHotKey(app.msgHwnd, HK_OPEN_SETTINGS, MOD_ALT | MOD_NOREPEAT, VK_F8);
}

void ApplyConfigEverywhere(AppState& app, bool reRegisterHotkeys) {
    app.telemetry.UpdateConfig(app.cfg);
    app.overlay.ApplyConfig(app.cfg);
    if (reRegisterHotkeys) {
        RegisterAllHotkeys(app);
    }
    hud::SaveConfig(app.cfg);
}

void OpenSettings(AppState& app) {
    auto snap = app.telemetry.GetSnapshot();
    app.settings.Open(app.hInst, app.tray.GetIcon(), app.cfg, snap,
        [&app](const hud::AppConfig& newCfg, bool hkChanged) {
            app.cfg = newCfg;
            ApplyConfigEverywhere(app, hkChanged);
        },
        [&app]() {
            StartAsyncUpdateCheck(app, true);
        });
}

void HandleAction(AppState& app, UINT cmd) {
    switch (cmd) {
        case hud::CMD_TOGGLE_VISIBLE:
            app.cfg.visible = !app.cfg.visible;
            ApplyConfigEverywhere(app, false);
            break;
        case hud::CMD_TOGGLE_MODE:
            app.cfg.viewMode = (app.cfg.viewMode == hud::ViewMode::Mini)
                                   ? hud::ViewMode::Extended
                                   : hud::ViewMode::Mini;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_CYCLE_POSITION:
            app.cfg.anchor = static_cast<hud::Anchor>((static_cast<int>(app.cfg.anchor) + 1) % 6);
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_RESET_STATS:
            app.telemetry.ResetFrameStats();
            break;
        case hud::CMD_THEME_OLED:
            app.cfg.theme = hud::UiTheme::DynamicOled;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_THEME_GLASS:
            app.cfg.theme = hud::UiTheme::FrostedGlass;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_THEME_NEON:
            app.cfg.theme = hud::UiTheme::CyberNeon;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_THEME_STEALTH:
            app.cfg.theme = hud::UiTheme::MinimalStealth;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_THEME_ISLAND:
            app.cfg.theme = hud::UiTheme::IslandSync;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_THEME_RTSS:
            app.cfg.theme = hud::UiTheme::ClassicRtss;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_STYLE_RTSS_FULL:
            app.cfg.theme = hud::UiTheme::ClassicRtss;
            app.cfg.layout = hud::LayoutStyle::ClassicOsd;
            app.cfg.viewMode = hud::ViewMode::Extended;
            app.cfg.fontFamily = L"Bahnschrift";
            app.cfg.fontWeight = 700;
            app.cfg.bgOpacity = 0.0f;
            app.cfg.cornerRadius = 6.0f;
            app.cfg.metrics.showFrametimeGraph = true;
            ApplyConfigEverywhere(app, false);
            if (app.settings.IsOpen()) app.settings.SyncFromConfig(app.cfg);
            break;
        case hud::CMD_OPEN_SETTINGS:
            OpenSettings(app);
            break;
        case hud::CMD_RESTART_ADMIN: {
            wchar_t exePath[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            HINSTANCE res = ShellExecuteW(nullptr, L"runas", exePath, L"--wait-prev", nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<intptr_t>(res) > 32) {
                PostQuitMessage(0);
            }
            break;
        }
        case hud::CMD_CHECK_UPDATES:
            StartAsyncUpdateCheck(app, true);
            break;
        case hud::CMD_INSTALL_UPDATE:
            TriggerInstallUpdate(app);
            break;
        case hud::CMD_EXIT:
            PostQuitMessage(0);
            break;
    }
}

LRESULT CALLBACK ControlWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!g_app) return DefWindowProcW(hwnd, msg, wParam, lParam);
    auto& app = *g_app;

    if (app.wmTaskbarCreated != 0 && msg == app.wmTaskbarCreated) {
        app.tray.ReAdd();
        return 0;
    }

    auto showMenu = [&]() {
        if (app.menuOpen) return;
        app.menuOpen = true;
        app.overlay.SetPauseTopmost(true);
        hud::UpdateInfo updCopy;
        {
            std::lock_guard<std::mutex> lk(app.updateMutex);
            updCopy = app.updateInfo;
        }
        UINT cmd = app.tray.ShowContextMenu(hwnd, app.cfg, updCopy);
        app.overlay.SetPauseTopmost(false);
        app.menuOpen = false;
        if (cmd != 0) {
            HandleAction(app, cmd);
        }
    };

    switch (msg) {
        case WM_TIMER:
            if (wParam == kRenderTimerId && app.cfg.visible) {
                auto snap = app.telemetry.GetSnapshot();
                app.overlay.Render(snap);
            }
            return 0;

        case WM_HOTKEY:
            switch (static_cast<int>(wParam)) {
                case HK_TOGGLE_VISIBLE: HandleAction(app, hud::CMD_TOGGLE_VISIBLE); break;
                case HK_TOGGLE_MODE:    HandleAction(app, hud::CMD_TOGGLE_MODE); break;
                case HK_CYCLE_POSITION: HandleAction(app, hud::CMD_CYCLE_POSITION); break;
                case HK_RESET_STATS:    HandleAction(app, hud::CMD_RESET_STATS); break;
                case HK_OPEN_SETTINGS:  HandleAction(app, hud::CMD_OPEN_SETTINGS); break;
            }
            return 0;

        case hud::WM_TRAYICON: {
            UINT evt = LOWORD(lParam);
            if (evt == WM_RBUTTONUP || evt == WM_CONTEXTMENU) {
                showMenu();
            } else if (evt == WM_LBUTTONUP || evt == WM_LBUTTONDBLCLK) {
                OpenSettings(app);
            } else if (evt == NIN_BALLOONUSERCLICK) {
                TriggerInstallUpdate(app);
            }
            return 0;
        }

        case WM_UPDATE_CHECK_DONE: {
            bool manual = (wParam != 0);
            hud::UpdateInfo info;
            {
                std::lock_guard<std::mutex> lk(app.updateMutex);
                info = app.updateInfo;
            }
            if (info.updateAvailable) {
                app.settings.SetUpdateStatusText(L"Nowa wersja v" + info.latestVersion + L" dostepna!");
                if (manual) {
                    TriggerInstallUpdate(app);
                } else {
                    app.tray.ShowUpdateBalloon(info.latestVersion);
                }
            } else if (manual) {
                if (info.networkError) {
                    app.settings.SetUpdateStatusText(L"Blad polaczenia z GitHub.");
                    MessageBoxW(nullptr, L"Nie udalo sie polaczyc z GitHub Releases. Sprawdz polaczenie z internetem.",
                                L"Island Performance HUD", MB_OK | MB_ICONWARNING);
                } else {
                    app.settings.SetUpdateStatusText(L"Masz najnowsza wersje (v" HUD_VERSION_STR_W L").");
                    MessageBoxW(nullptr, L"Korzystasz juz z najnowszej wersji Island Performance HUD (v" HUD_VERSION_STR_W L")!",
                                L"Island Performance HUD", MB_OK | MB_ICONINFORMATION);
                }
            }
            return 0;
        }

        case WM_PILL_RCLICK:
            showMenu();
            return 0;

        case WM_PILL_LCLICK:
            OpenSettings(app);
            return 0;

        case WM_COMMAND:
            HandleAction(app, LOWORD(wParam));
            return 0;

        case WM_DISPLAYCHANGE:
            app.overlay.ApplyConfig(app.cfg);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    // Optional CLI diagnostic self-test flag (--diag) for automated verification
    bool diagMode = (lpCmdLine && wcsstr(lpCmdLine, L"--diag") != nullptr);

    // Per-monitor DPI awareness for sharp text on 1080p / 1440p / 4K
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Single-instance guard (skip in --diag mode; wait briefly if restarting elevated)
    bool waitPrev = (lpCmdLine && wcsstr(lpCmdLine, L"--wait-prev") != nullptr);
    HANDLE hSingleMutex = nullptr;
    if (!diagMode) {
        for (int attempt = 0; attempt < (waitPrev ? 25 : 1); ++attempt) {
            hSingleMutex = CreateMutexW(nullptr, TRUE, L"Local\\IslandPerfHud_SingleInstance");
            if (GetLastError() != ERROR_ALREADY_EXISTS) break;
            if (hSingleMutex) { CloseHandle(hSingleMutex); hSingleMutex = nullptr; }
            if (!waitPrev) return 0;
            Sleep(120);
        }
        if (!hSingleMutex) return 0;
    }

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    AppState app{};
    app.hInst = hInst;
    g_app = &app;

    hud::LoadConfig(app.cfg);
    app.telemetry.Start(app.cfg);

    if (diagMode) {
        // Wait briefly for first hardware poll & print diagnostics to stdout/file
        Sleep(1200);
        auto s = app.telemetry.GetSnapshot();
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring p(path);
        p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"diag.txt";
        FILE* f = _wfopen(p.c_str(), L"w, ccs=UTF-8");
        if (f) {
            fwprintf(f, L"ETW Active: %ls\n", s.etwAvailable ? L"YES" : L"NO");
            fwprintf(f, L"GPU: %ls [%ls]\n", s.gpuName.c_str(), s.gpuBackend.c_str());
            fwprintf(f, L"GPU Temp: %.1f C (valid=%d), Usage: %.1f%%, Clock: %u MHz, Power: %.1f W, VRAM: %.2f/%.2f GB, Fan: %u%%\n",
                     s.gpuTempC, s.hasGpuTemp, s.gpuUsagePct, s.gpuClockMhz, s.gpuPowerW, s.gpuVramUsedGb, s.gpuVramTotalGb, s.gpuFanPct);
            fwprintf(f, L"CPU: %ls [TempSource=%ls]\n", s.cpuName.c_str(), s.cpuTempSource.c_str());
            fwprintf(f, L"CPU Temp: %.1f C (valid=%d), Usage: %.1f%%, Clock: %u MHz, Power: %.1f W (valid=%d)\n",
                     s.cpuTempC, s.hasCpuTemp, s.cpuUsagePct, s.cpuClockMhz, s.cpuPowerW, s.hasCpuPower);
            fwprintf(f, L"RAM: %.2f / %.2f GB\n", s.ramUsedGb, s.ramTotalGb);
            fwprintf(f, L"Dynamic Island liveArtColor: valid=%d rgb=0x%06X\n", s.islandSyncValid, s.islandSyncRgb);
            fwprintf(f, L"Health: %d (severity=%.2f, accent=0x%06X)\n", static_cast<int>(s.health), s.healthSeverity, s.dynamicAccentRgb);
            fclose(f);
        }
        app.telemetry.Stop();
        return 0;
    }

    // Hidden message-only / control window for tray icon, hotkeys, and render timer
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &ControlWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"IslandPerfHudControlClass";
    RegisterClassExW(&wc);

    app.wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    app.msgHwnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"IslandPerfHudCtrl", WS_POPUP,
                                  0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    if (!app.msgHwnd) {
        app.telemetry.Stop();
        if (hSingleMutex) CloseHandle(hSingleMutex);
        return 1;
    }

    // Allow tray & taskbar messages from Explorer even when running elevated (Admin / PawnIO)
    ChangeWindowMessageFilterEx(app.msgHwnd, hud::WM_TRAYICON, MSGFLT_ALLOW, nullptr);
    if (app.wmTaskbarCreated != 0) {
        ChangeWindowMessageFilterEx(app.msgHwnd, app.wmTaskbarCreated, MSGFLT_ALLOW, nullptr);
    }

    if (!app.overlay.Create(hInst, app.msgHwnd, app.cfg)) {
        MessageBoxW(nullptr, L"Nie udalo sie zainicjalizowac nakladki Direct2D/DirectComposition.",
                    L"Island Performance HUD", MB_ICONERROR);
        app.telemetry.Stop();
        DestroyWindow(app.msgHwnd);
        if (hSingleMutex) CloseHandle(hSingleMutex);
        return 1;
    }

    app.tray.Create(hInst, app.msgHwnd);
    RegisterAllHotkeys(app);
    StartAsyncUpdateCheck(app, false);

    // 60 Hz UI render timer (smooth pill animations & live frametime sparkline)
    SetTimer(app.msgHwnd, kRenderTimerId, 16, nullptr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    KillTimer(app.msgHwnd, kRenderTimerId);
    UnregisterHotKey(app.msgHwnd, HK_TOGGLE_VISIBLE);
    UnregisterHotKey(app.msgHwnd, HK_TOGGLE_MODE);
    UnregisterHotKey(app.msgHwnd, HK_CYCLE_POSITION);
    UnregisterHotKey(app.msgHwnd, HK_RESET_STATS);
    UnregisterHotKey(app.msgHwnd, HK_OPEN_SETTINGS);

    app.settings.Close();
    app.tray.Destroy();
    app.overlay.Destroy();
    app.telemetry.Stop();
    DestroyWindow(app.msgHwnd);
    g_app = nullptr;

    if (hSingleMutex) CloseHandle(hSingleMutex);
    return 0;
}
