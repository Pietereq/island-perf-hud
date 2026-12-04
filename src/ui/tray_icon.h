#pragma once

#include "../config/config.h"
#include "../utils/updater.h"
#include <windows.h>
#include <shellapi.h>
#include <string>

namespace hud {

inline constexpr UINT WM_TRAYICON = WM_APP + 101;

enum TrayCmd : UINT {
    CMD_TOGGLE_VISIBLE = 4001,
    CMD_TOGGLE_MODE,
    CMD_CYCLE_POSITION,
    CMD_RESET_STATS,
    CMD_COPY_BENCHMARK,
    CMD_TOGGLE_AUTOHIDE,
    CMD_OPEN_SETTINGS,
    CMD_OPEN_BUILDER,
    CMD_RESTART_ADMIN,
    CMD_CHECK_UPDATES,
    CMD_INSTALL_UPDATE,
    CMD_EXIT,
    CMD_THEME_OLED,
    CMD_THEME_GLASS,
    CMD_THEME_NEON,
    CMD_THEME_STEALTH,
    CMD_THEME_ISLAND,
    CMD_THEME_RTSS,
    CMD_STYLE_RTSS_FULL,
    CMD_STYLE_HWLIST
};

class TrayIcon {
public:
    TrayIcon() = default;
    ~TrayIcon();

    bool Create(HINSTANCE hInst, HWND ownerHwnd);
    bool ReAdd();
    void Destroy();
    void ShowUpdateBalloon(const std::wstring& latestVer);
    void ShowInfoBalloon(const std::wstring& title, const std::wstring& text);
    UINT ShowContextMenu(HWND ownerHwnd, const AppConfig& cfg, const UpdateInfo& updateInfo);
    HICON GetIcon() const { return icon_; }

private:
    HICON LoadAppIcon(HINSTANCE hInst);

    NOTIFYICONDATAW nid_{};
    HICON icon_ = nullptr;
    bool added_ = false;
};

} // namespace hud
