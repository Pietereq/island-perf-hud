#include "tray_icon.h"
#include "../version.h"
#include <cstring>

namespace hud {

TrayIcon::~TrayIcon() {
    Destroy();
}

HICON TrayIcon::LoadAppIcon(HINSTANCE hInst) {
    HICON h = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                            LR_DEFAULTCOLOR));
    if (h) return h;
    return LoadIconW(nullptr, IDI_APPLICATION);
}

bool TrayIcon::Create(HINSTANCE hInst, HWND ownerHwnd) {
    icon_ = LoadAppIcon(hInst);
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = ownerHwnd;
    nid_.uID = 1;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAYICON;
    nid_.hIcon = icon_;
    wcsncpy(nid_.szTip, L"Island Performance HUD v" HUD_VERSION_STR_W, _countof(nid_.szTip) - 1);

    added_ = (Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE);
    return added_;
}

bool TrayIcon::ReAdd() {
    if (!nid_.hWnd || !icon_) return false;
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    added_ = (Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE);
    return added_;
}

void TrayIcon::ShowInfoBalloon(const std::wstring& title, const std::wstring& text) {
    if (!added_) return;
    NOTIFYICONDATAW info = nid_;
    info.uFlags = NIF_INFO;
    info.dwInfoFlags = NIIF_INFO;
    wcsncpy(info.szInfoTitle, title.c_str(), _countof(info.szInfoTitle) - 1);
    wcsncpy(info.szInfo, text.c_str(), _countof(info.szInfo) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &info);
}

void TrayIcon::ShowUpdateBalloon(const std::wstring& latestVer) {
    ShowInfoBalloon(L"Aktualizacja Island Performance HUD",
                    L"Dostepna nowa wersja v" + latestVer + L" na GitHubie! Kliknij, aby pobrac i zainstalowac.");
}

void TrayIcon::Destroy() {
    if (added_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        added_ = false;
    }
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
}

UINT TrayIcon::ShowContextMenu(HWND ownerHwnd, const AppConfig& cfg, const UpdateInfo& updateInfo) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return 0;

    if (updateInfo.updateAvailable) {
        std::wstring updTxt = L"Pobierz aktualizacje v" + updateInfo.latestVersion + L" (GitHub)";
        AppendMenuW(menu, MF_STRING, CMD_INSTALL_UPDATE, updTxt.c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }

    std::wstring visTxt = (cfg.visible ? L"Ukryj HUD (" : L"Pokaz HUD (") + FormatHotkey(cfg.hkToggleVisible) + L")";
    std::wstring modeTxt = (cfg.viewMode == ViewMode::Mini ? L"Tryb Rozszerzony (" : L"Tryb Mini-pigulka (") + FormatHotkey(cfg.hkToggleMode) + L")";
    std::wstring posTxt = L"Zmien pozycje (" + FormatHotkey(cfg.hkCyclePosition) + L")";
    std::wstring rstTxt = L"Resetuj statystyki 1%/0.1% (" + FormatHotkey(cfg.hkResetStats) + L")";

    AppendMenuW(menu, MF_STRING, CMD_OPEN_BUILDER, L"★ Kreator ukladu HUD (Drag & Drop)...");
    AppendMenuW(menu, MF_STRING, CMD_OPEN_SETTINGS, L"Ustawienia i personalizacja... (Alt+F8)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_TOGGLE_VISIBLE, visTxt.c_str());
    AppendMenuW(menu, MF_STRING, CMD_TOGGLE_MODE, modeTxt.c_str());
    AppendMenuW(menu, MF_STRING | (cfg.autoHideDesktop ? MF_CHECKED : 0), CMD_TOGGLE_AUTOHIDE, L"Auto-ukrywanie na pulpicie (tylko gry)");
    AppendMenuW(menu, MF_STRING, CMD_CYCLE_POSITION, posTxt.c_str());
    AppendMenuW(menu, MF_STRING, CMD_RESET_STATS, rstTxt.c_str());
    AppendMenuW(menu, MF_STRING, CMD_COPY_BENCHMARK, L"Kopiuj wynik benchmarku (Discord)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU themeSub = CreatePopupMenu();
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::DynamicOled ? MF_CHECKED : 0), CMD_THEME_OLED, L"Dynamic OLED");
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::FrostedGlass ? MF_CHECKED : 0), CMD_THEME_GLASS, L"Frosted Glass");
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::CyberNeon ? MF_CHECKED : 0), CMD_THEME_NEON, L"Cyber Neon");
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::MinimalStealth ? MF_CHECKED : 0), CMD_THEME_STEALTH, L"Minimal Stealth");
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::IslandSync ? MF_CHECKED : 0), CMD_THEME_ISLAND, L"Dynamic Island Sync");
    AppendMenuW(themeSub, MF_STRING | (cfg.theme == UiTheme::ClassicRtss ? MF_CHECKED : 0), CMD_THEME_RTSS, L"Classic RTSS (Kolory Afterburner)");
    AppendMenuW(themeSub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(themeSub, MF_STRING | ((cfg.theme == UiTheme::ClassicRtss && cfg.layout == LayoutStyle::ClassicOsd) ? MF_CHECKED : 0),
                CMD_STYLE_RTSS_FULL, L"Pelny styl Classic RTSS (Tabela + Wykres)");
    AppendMenuW(themeSub, MF_STRING | (cfg.layout == LayoutStyle::CustomBuilder ? MF_CHECKED : 0),
                CMD_STYLE_HWLIST, L"★ Wlasny Kreator (Lista podzespolow)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(themeSub), L"Motyw UI");

    if (!IsProcessElevated()) {
        AppendMenuW(menu, MF_STRING, CMD_RESTART_ADMIN, L"Uruchom jako Administrator (temp. CPU PawnIO)");
    }
    AppendMenuW(menu, MF_STRING, CMD_CHECK_UPDATES, L"Sprawdz aktualizacje (v" HUD_VERSION_STR_W L")");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_EXIT, L"Zamknij");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(ownerHwnd);
    UINT cmd = TrackPopupMenuEx(menu,
                                TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
                                pt.x, pt.y, ownerHwnd, nullptr);
    PostMessageW(ownerHwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return cmd;
}

} // namespace hud
