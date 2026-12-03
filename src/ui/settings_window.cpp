#include "settings_window.h"
#include "../utils/monitors.h"
#include "../version.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hud {

namespace {

constexpr COLORREF kColBg     = RGB(17, 21, 28);
constexpr COLORREF kColPanel  = RGB(25, 31, 42);
constexpr COLORREF kColInput  = RGB(32, 40, 54);
constexpr COLORREF kColText   = RGB(236, 242, 248);
constexpr COLORREF kColMuted  = RGB(148, 163, 184);

enum CtrlId : int {
    ID_TAB_APPEARANCE = 1001,
    ID_TAB_METRICS,
    ID_TAB_POSITION,
    ID_TAB_HOTKEYS,

    // Tab 0: Appearance & Fonts
    ID_CMB_THEME = 1101,
    ID_CMB_LAYOUT,
    ID_CMB_VIEWMODE,
    ID_BTN_QUICK_RTSS,
    ID_CMB_COLORMODE,
    ID_BTN_PICKCOLOR,
    ID_CMB_FONT,
    ID_CMB_WEIGHT,
    ID_SLD_SCALE,
    ID_LBL_SCALE,
    ID_SLD_OPACITY,
    ID_LBL_OPACITY,
    ID_SLD_RADIUS,
    ID_LBL_RADIUS,
    ID_SLD_BORDER,
    ID_LBL_BORDER,
    ID_CHK_GLOW,
    ID_CHK_DIVIDERS,
    ID_CHK_LABELS,
    ID_CHK_UNITS,

    // Tab 1: Metrics
    ID_BTN_PRESET_MINI = 1201,
    ID_BTN_PRESET_GAME,
    ID_BTN_PRESET_ALL,
    ID_CHK_M_FPS = 1210,
    ID_CHK_M_AVGFPS,
    ID_CHK_M_1LOW,
    ID_CHK_M_01LOW,
    ID_CHK_M_FT,
    ID_CHK_M_GRAPH,
    ID_CHK_M_PROC,
    ID_CHK_M_GPUTEMP,
    ID_CHK_M_GPUHOT,
    ID_CHK_M_GPUUSE,
    ID_CHK_M_GPUCLK,
    ID_CHK_M_GPUPWR,
    ID_CHK_M_GPUVRAM,
    ID_CHK_M_GPUFAN,
    ID_CHK_M_CPUTEMP,
    ID_CHK_M_CPUUSE,
    ID_CHK_M_CPUCLK,
    ID_CHK_M_CPUPWR,
    ID_CHK_M_RAM,

    // Tab 2: Position & Alerts
    ID_CMB_ANCHOR = 1301,
    ID_CMB_MONITOR,
    ID_SLD_MARGINX,
    ID_LBL_MARGINX,
    ID_SLD_MARGINY,
    ID_LBL_MARGINY,
    ID_SLD_GPUWARN,
    ID_LBL_GPUWARN,
    ID_SLD_GPUCRIT,
    ID_LBL_GPUCRIT,
    ID_SLD_CPUWARN,
    ID_LBL_CPUWARN,
    ID_SLD_CPUCRIT,
    ID_LBL_CPUCRIT,
    ID_SLD_FPSWARN,
    ID_LBL_FPSWARN,
    ID_CMB_POLL,

    // Tab 3: Hotkeys & System
    ID_BTN_HK_VIS = 1401,
    ID_BTN_HK_MODE,
    ID_BTN_HK_POS,
    ID_BTN_HK_RESET,
    ID_CHK_AUTOSTART,
    ID_BTN_CHECK_UPDATE,
    ID_LBL_UPDATE_STATUS,
    ID_LBL_HWINFO,

    // Footer
    ID_BTN_RESET_DEFAULTS = 1501,
    ID_BTN_CLOSE
};

void ApplyDarkTitlebar(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    DWORD corner = 2 /* DWMWCP_ROUND */;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
}

} // namespace

SettingsWindow::~SettingsWindow() {
    Close();
}

void SettingsWindow::Open(HINSTANCE hInst, HICON hIcon, const AppConfig& currentCfg,
                          const TelemetrySnapshot& hwInfo, OnConfigChangedFn onChange,
                          OnCheckUpdateFn onCheckUpdate) {
    cfg_ = currentCfg;
    hwInfo_ = hwInfo;
    onChange_ = std::move(onChange);
    onCheckUpdate_ = std::move(onCheckUpdate);

    if (IsOpen()) {
        PopulateFromConfig();
        ShowWindow(hwnd_, SW_RESTORE);
        SetForegroundWindow(hwnd_);
        return;
    }

    hInst_ = hInst;
    HICON bigIcon = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    HICON smIcon = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    if (!bigIcon) bigIcon = hIcon;
    if (!smIcon) smIcon = hIcon;
    installedFonts_ = EnumerateInstalledFonts();
    auto mons = EnumerateMonitors();
    monitorLabels_.clear();
    for (const auto& m : mons) monitorLabels_.push_back(m.label);
    if (monitorLabels_.empty()) monitorLabels_.push_back(L"Monitor 1 (Glowny)");

    brBg_ = CreateSolidBrush(kColBg);
    brPanel_ = CreateSolidBrush(kColPanel);
    brInput_ = CreateSolidBrush(kColInput);

    fontUi_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    fontBold_ = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    fontSmall_ = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &SettingsWindow::StaticWndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = brBg_;
    wc.hIcon = bigIcon;
    wc.hIconSm = smIcon;
    wc.lpszClassName = L"IslandPerfHudSettingsClass";
    RegisterClassExW(&wc);

    constexpr int W = 620, H = 560;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"Island Performance HUD v" HUD_VERSION_STR_W L" — Ustawienia",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                            sx, sy, W, H, nullptr, nullptr, hInst_, this);
    if (!hwnd_) return;

    SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon));
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smIcon));

    ApplyDarkTitlebar(hwnd_);
    CreateControls();
    PopulateFromConfig();
    SwitchTab(0);
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
}

void SettingsWindow::Close() {
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
    if (fontUi_) { DeleteObject(fontUi_); fontUi_ = nullptr; }
    if (fontBold_) { DeleteObject(fontBold_); fontBold_ = nullptr; }
    if (fontSmall_) { DeleteObject(fontSmall_); fontSmall_ = nullptr; }
    if (brBg_) { DeleteObject(brBg_); brBg_ = nullptr; }
    if (brPanel_) { DeleteObject(brPanel_); brPanel_ = nullptr; }
    if (brInput_) { DeleteObject(brInput_); brInput_ = nullptr; }
}

void SettingsWindow::SyncFromConfig(const AppConfig& cfg) {
    cfg_ = cfg;
    if (IsOpen()) {
        PopulateFromConfig();
    }
}

void SettingsWindow::SetUpdateStatusText(const std::wstring& statusText) {
    updateStatusText_ = statusText;
    if (IsOpen()) {
        SetDlgItemTextW(hwnd_, ID_LBL_UPDATE_STATUS, updateStatusText_.c_str());
    }
}

void SettingsWindow::CreateControls() {
    for (auto& v : tabControls_) v.clear();

    auto add = [&](int tab, HWND h, HFONT f = nullptr) -> HWND {
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f ? f : fontUi_), TRUE);
        if (tab >= 0 && tab < 4) tabControls_[tab].push_back(h);
        return h;
    };

    auto mkLabel = [&](int tab, const wchar_t* text, int x, int y, int w, int h, int id = 0, HFONT f = nullptr) {
        return add(tab, CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                                        x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr), f);
    };

    auto mkCombo = [&](int tab, int id, int x, int y, int w, int h) {
        return add(tab, CreateWindowExW(0, L"COMBOBOX", nullptr,
                                        WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST,
                                        x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
    };

    auto mkCheck = [&](int tab, int id, const wchar_t* text, int x, int y, int w, int h) {
        return add(tab, CreateWindowExW(0, L"BUTTON", text,
                                        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                        x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
    };

    auto mkBtn = [&](int tab, int id, const wchar_t* text, int x, int y, int w, int h) {
        return add(tab, CreateWindowExW(0, L"BUTTON", text,
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
    };

    auto mkSlider = [&](int tab, int id, int x, int y, int w, int minV, int maxV) {
        HWND s = add(tab, CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
                                          WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                                          x, y, w, 24, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
        SendMessageW(s, TBM_SETRANGE, TRUE, MAKELPARAM(minV, maxV));
        return s;
    };

    // --- Header hardware status bar ---
    std::wstring hwBanner = L"GPU: " + (hwInfo_.gpuName.empty() ? L"Wykrywanie..." : hwInfo_.gpuName) +
                            L" [" + (hwInfo_.gpuBackend.empty() ? L"..." : hwInfo_.gpuBackend) + L"]   |   CPU: " +
                            (hwInfo_.cpuName.empty() ? L"Wykrywanie..." : hwInfo_.cpuName) +
                            L" [" + (hwInfo_.cpuTempSource.empty() ? L"..." : hwInfo_.cpuTempSource) + L"]";
    mkLabel(-1, hwBanner.c_str(), 18, 12, 570, 20, ID_LBL_HWINFO, fontSmall_);

    // --- Top Tab Buttons ---
    mkBtn(-1, ID_TAB_APPEARANCE, L"Wyglad i Czcionki", 18, 38, 138, 30);
    mkBtn(-1, ID_TAB_METRICS,    L"Metryki HUD",       162, 38, 138, 30);
    mkBtn(-1, ID_TAB_POSITION,   L"Pozycja i Alerty",  306, 38, 138, 30);
    mkBtn(-1, ID_TAB_HOTKEYS,    L"Skroty i System",   450, 38, 138, 30);

    // =========================================================================
    // TAB 0: WYGLAD & CZCIONKI
    // =========================================================================
    int y = 84;
    mkLabel(0, L"Motyw UI:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbTheme = mkCombo(0, ID_CMB_THEME, 145, y, 210, 200);
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic OLED (Domyslny)"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Frosted Glass"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Cyber Neon"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Minimal Stealth"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic Island Sync"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic RTSS (Afterburner)"));

    mkLabel(0, L"Tryb:", 372, y + 3, 55, 22, 0, fontBold_);
    HWND cmbView = mkCombo(0, ID_CMB_VIEWMODE, 430, y, 155, 120);
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Mini-pigulka"));
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Rozszerzony"));

    y += 36;
    mkLabel(0, L"Uklad HUD:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbLay = mkCombo(0, ID_CMB_LAYOUT, 145, y, 210, 180);
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pigulka 1-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Karta 2-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pionowy pasek"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic OSD (Tabela RTSS)"));
    mkBtn(0, ID_BTN_QUICK_RTSS, L"1-klik: Classic RTSS", 372, y - 1, 213, 26);

    y += 36;
    mkLabel(0, L"Kolorystyka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbCol = mkCombo(0, ID_CMB_COLORMODE, 145, y, 250, 160);
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamiczna (Wydajnosc i Temp)"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Staly kolor akcentu"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Sync z Dynamic Island"));
    mkBtn(0, ID_BTN_PICKCOLOR, L"Wybierz kolor...", 408, y - 1, 177, 26);

    y += 38;
    mkLabel(0, L"Czcionka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbFont = mkCombo(0, ID_CMB_FONT, 145, y, 250, 260);
    for (const auto& f : installedFonts_) {
        SendMessageW(cmbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(f.c_str()));
    }
    HWND cmbWt = mkCombo(0, ID_CMB_WEIGHT, 408, y, 177, 160);
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Regular (400)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Medium (500)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"SemiBold (600)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Bold (700)"));

    y += 42;
    mkLabel(0, L"Skala HUD:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_SCALE, 145, y, 360, 70, 180);
    mkLabel(0, L"100%", 515, y + 2, 70, 22, ID_LBL_SCALE);

    y += 34;
    mkLabel(0, L"Krycie tla:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_OPACITY, 145, y, 360, 0, 100);
    mkLabel(0, L"88%", 515, y + 2, 70, 22, ID_LBL_OPACITY);

    y += 34;
    mkLabel(0, L"Zaokraglenie:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_RADIUS, 145, y, 360, 0, 28);
    mkLabel(0, L"18 px", 515, y + 2, 70, 22, ID_LBL_RADIUS);

    y += 34;
    mkLabel(0, L"Ramka (obrys):", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_BORDER, 145, y, 360, 0, 100);
    mkLabel(0, L"85%", 515, y + 2, 70, 22, ID_LBL_BORDER);

    y += 38;
    mkCheck(0, ID_CHK_GLOW,     L"Poswiata (Glow)",       20,  y, 135, 24);
    mkCheck(0, ID_CHK_DIVIDERS, L"Separatory",            165, y, 120, 24);
    mkCheck(0, ID_CHK_LABELS,   L"Etykiety (GPU/CPU)",    295, y, 150, 24);
    mkCheck(0, ID_CHK_UNITS,    L"Jednostki (°C/W/MHz)",  450, y, 145, 24);

    // =========================================================================
    // TAB 1: METRYKI HUD
    // =========================================================================
    y = 84;
    mkLabel(1, L"Szybkie presety:", 20, y + 4, 120, 22, 0, fontBold_);
    mkBtn(1, ID_BTN_PRESET_MINI, L"Minimal (FPS + Temp)",  145, y, 145, 26);
    mkBtn(1, ID_BTN_PRESET_GAME, L"Gaming (Zalecany)",     298, y, 140, 26);
    mkBtn(1, ID_BTN_PRESET_ALL,  L"Pelna telemetria",      446, y, 140, 26);

    y += 42;
    mkLabel(1, L"KLATKI I WYDAJNOSC (ETW)", 20, y, 185, 20, 0, fontBold_);
    mkLabel(1, L"KARTA GRAFICZNA (GPU)",    215, y, 185, 20, 0, fontBold_);
    mkLabel(1, L"PROCESOR (CPU) I RAM",     415, y, 180, 20, 0, fontBold_);

    y += 28;
    int step = 28;
    // Column 1: Frames
    mkCheck(1, ID_CHK_M_FPS,     L"FPS (biezace)",          20, y + step * 0, 180, 24);
    mkCheck(1, ID_CHK_M_AVGFPS,  L"Srednie FPS (Avg)",      20, y + step * 1, 180, 24);
    mkCheck(1, ID_CHK_M_1LOW,    L"1% Low FPS",             20, y + step * 2, 180, 24);
    mkCheck(1, ID_CHK_M_01LOW,   L"0.1% Low FPS",           20, y + step * 3, 180, 24);
    mkCheck(1, ID_CHK_M_FT,      L"Frametime (ms)",         20, y + step * 4, 180, 24);
    mkCheck(1, ID_CHK_M_GRAPH,   L"Wykres Frametime",       20, y + step * 5, 180, 24);
    mkCheck(1, ID_CHK_M_PROC,    L"Nazwa aktywnej gry",     20, y + step * 6, 180, 24);

    // Column 2: GPU
    mkCheck(1, ID_CHK_M_GPUTEMP, L"Temperatura GPU (°C)",   215, y + step * 0, 185, 24);
    mkCheck(1, ID_CHK_M_GPUHOT,  L"Hotspot GPU (°C)",       215, y + step * 1, 185, 24);
    mkCheck(1, ID_CHK_M_GPUUSE,  L"Obciazenie GPU (%)",     215, y + step * 2, 185, 24);
    mkCheck(1, ID_CHK_M_GPUCLK,  L"Taktowanie GPU (MHz)",   215, y + step * 3, 185, 24);
    mkCheck(1, ID_CHK_M_GPUPWR,  L"Pobor mocy GPU (W)",     215, y + step * 4, 185, 24);
    mkCheck(1, ID_CHK_M_GPUVRAM, L"Pamiec VRAM (GB)",       215, y + step * 5, 185, 24);
    mkCheck(1, ID_CHK_M_GPUFAN,  L"Wentylator GPU (%)",     215, y + step * 6, 185, 24);

    // Column 3: CPU & RAM
    mkCheck(1, ID_CHK_M_CPUTEMP, L"Temperatura CPU (°C)",   415, y + step * 0, 175, 24);
    mkCheck(1, ID_CHK_M_CPUUSE,  L"Obciazenie CPU (%)",     415, y + step * 1, 175, 24);
    mkCheck(1, ID_CHK_M_CPUCLK,  L"Taktowanie CPU (MHz)",   415, y + step * 2, 175, 24);
    mkCheck(1, ID_CHK_M_CPUPWR,  L"Pobor mocy CPU (W)",     415, y + step * 3, 175, 24);
    mkCheck(1, ID_CHK_M_RAM,     L"Pamiec RAM (GB)",        415, y + step * 4, 175, 24);

    mkLabel(1, L"Wskazowka: czujniki nieobslugiwane na danym PC sa automatycznie ukrywane.", 20, y + step * 8 + 10, 565, 20, 0, fontSmall_);

    // =========================================================================
    // TAB 2: POZYCJA & ALERTY
    // =========================================================================
    y = 84;
    mkLabel(2, L"Pozycja na ekranie:", 20, y + 3, 145, 22, 0, fontBold_);
    HWND cmbAnc = mkCombo(2, ID_CMB_ANCHOR, 170, y, 185, 200);
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Prawo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Prawo"));

    mkLabel(2, L"Monitor:", 368, y + 3, 60, 22, 0, fontBold_);
    HWND cmbMon = mkCombo(2, ID_CMB_MONITOR, 432, y, 155, 160);
    for (const auto& ml : monitorLabels_) {
        SendMessageW(cmbMon, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ml.c_str()));
    }

    y += 38;
    mkLabel(2, L"Margines poziomy X:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_MARGINX, 170, y, 335, 0, 260);
    mkLabel(2, L"18 px", 515, y + 2, 70, 22, ID_LBL_MARGINX);

    y += 32;
    mkLabel(2, L"Margines pionowy Y:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_MARGINY, 170, y, 335, 0, 260);
    mkLabel(2, L"18 px", 515, y + 2, 70, 22, ID_LBL_MARGINY);

    y += 40;
    mkLabel(2, L"PROGI KOLOROW DYNAMICZNYCH (CIEPLO / ALERT)", 20, y, 420, 22, 0, fontBold_);

    y += 28;
    mkLabel(2, L"GPU Cieplo (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_GPUWARN, 170, y, 335, 50, 90);
    mkLabel(2, L"70 °C", 515, y + 2, 70, 22, ID_LBL_GPUWARN);

    y += 30;
    mkLabel(2, L"GPU Alert (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_GPUCRIT, 170, y, 335, 60, 100);
    mkLabel(2, L"82 °C", 515, y + 2, 70, 22, ID_LBL_GPUCRIT);

    y += 30;
    mkLabel(2, L"CPU Cieplo (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_CPUWARN, 170, y, 335, 55, 95);
    mkLabel(2, L"75 °C", 515, y + 2, 70, 22, ID_LBL_CPUWARN);

    y += 30;
    mkLabel(2, L"CPU Alert (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_CPUCRIT, 170, y, 335, 65, 105);
    mkLabel(2, L"88 °C", 515, y + 2, 70, 22, ID_LBL_CPUCRIT);

    y += 30;
    mkLabel(2, L"Alert niskiego FPS:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_FPSWARN, 170, y, 335, 20, 144);
    mkLabel(2, L"60 FPS", 515, y + 2, 70, 22, ID_LBL_FPSWARN);

    y += 36;
    mkLabel(2, L"Odswiezanie czujnikow:", 20, y + 3, 145, 22);
    HWND cmbPoll = mkCombo(2, ID_CMB_POLL, 170, y, 160, 140);
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"250 ms (Szybkie)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"500 ms (Zalecane)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1000 ms (Eko)"));

    // =========================================================================
    // TAB 3: SKROTY & SYSTEM
    // =========================================================================
    y = 90;
    mkLabel(3, L"Kliknij przycisk skrotu, a nastepnie wcisnij kombinacje (np. Alt+H lub Ctrl+Shift+O):", 20, y, 565, 22, 0, fontSmall_);

    y += 34;
    mkLabel(3, L"Pokaz / Ukryj HUD:", 20, y + 5, 240, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_VIS, L"Alt+F9", 270, y, 200, 28);

    y += 40;
    mkLabel(3, L"Przelacz tryb (Mini / Rozszerzony):", 20, y + 5, 240, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_MODE, L"Alt+F10", 270, y, 200, 28);

    y += 40;
    mkLabel(3, L"Zmien pozycje na ekranie:", 20, y + 5, 240, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_POS, L"Alt+F11", 270, y, 200, 28);

    y += 40;
    mkLabel(3, L"Resetuj statystyki (Avg / 1% / 0.1%):", 20, y + 5, 240, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_RESET, L"Alt+F12", 270, y, 200, 28);

    y += 46;
    mkCheck(3, ID_CHK_AUTOSTART, L"Uruchamiaj Island Performance HUD automatycznie ze startem Windows", 20, y, 540, 24);

    y += 34;
    mkBtn(3, ID_BTN_CHECK_UPDATE, L"Sprawdz aktualizacje (GitHub)", 20, y, 220, 28);
    std::wstring initUpd = updateStatusText_.empty() ? L"Wersja: v" HUD_VERSION_STR_W L" (Pietereq/island-perf-hud)" : updateStatusText_;
    mkLabel(3, initUpd.c_str(), 252, y + 5, 335, 22, ID_LBL_UPDATE_STATUS, fontSmall_);

    y += 40;
    std::wstring statusInfo = L"Status ETW (FPS/Frametime): " +
        std::wstring(hwInfo_.etwAvailable ? L"AKTYWNY (bez wstrzykiwania DLL, bezpieczny z Riot Vanguard)"
                                          : L"NIEDOSTEPNY (uruchom jako Admin lub dodaj konto do 'Performance Log Users')") +
        L"\r\nZrodlo temp. CPU: " + (hwInfo_.cpuTempSource.empty() ? L"Brak" : hwInfo_.cpuTempSource) +
        L"  (Obsluguje: PawnIO AMD/Intel, HWiNFO64 Shared Memory, ACPI)";
    mkLabel(3, statusInfo.c_str(), 20, y, 565, 50, 0, fontSmall_);

    // --- Footer ---
    mkBtn(-1, ID_BTN_RESET_DEFAULTS, L"Przywroc domyslne", 18, 476, 155, 32);
    mkBtn(-1, ID_BTN_CLOSE,          L"Zapisz i zamknij",  440, 476, 148, 32);
}

void SettingsWindow::SwitchTab(int tabIdx) {
    activeTab_ = std::clamp(tabIdx, 0, 3);
    for (int t = 0; t < 4; ++t) {
        int show = (t == activeTab_) ? SW_SHOW : SW_HIDE;
        for (HWND h : tabControls_[t]) {
            ShowWindow(h, show);
        }
    }
    // Highlight active tab button font
    for (int t = 0; t < 4; ++t) {
        HWND btn = GetDlgItem(hwnd_, ID_TAB_APPEARANCE + t);
        if (btn) {
            SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(t == activeTab_ ? fontBold_ : fontUi_), TRUE);
        }
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void SettingsWindow::PopulateFromConfig() {
    if (!hwnd_) return;
    syncing_ = true;

    auto setCmb = [&](int id, int idx) { SendDlgItemMessageW(hwnd_, id, CB_SETCURSEL, idx, 0); };
    auto setChk = [&](int id, bool v) { CheckDlgButton(hwnd_, id, v ? BST_CHECKED : BST_UNCHECKED); };
    auto setSld = [&](int id, int v) { SendDlgItemMessageW(hwnd_, id, TBM_SETPOS, TRUE, v); };

    // Tab 0
    setCmb(ID_CMB_THEME, static_cast<int>(cfg_.theme));
    setCmb(ID_CMB_LAYOUT, static_cast<int>(cfg_.layout));
    setCmb(ID_CMB_VIEWMODE, static_cast<int>(cfg_.viewMode));
    setCmb(ID_CMB_COLORMODE, static_cast<int>(cfg_.colorMode));

    int fontIdx = 0;
    for (size_t i = 0; i < installedFonts_.size(); ++i) {
        if (installedFonts_[i] == cfg_.fontFamily) { fontIdx = static_cast<int>(i); break; }
    }
    setCmb(ID_CMB_FONT, fontIdx);

    int wtIdx = 2;
    if (cfg_.fontWeight <= 450) wtIdx = 0;
    else if (cfg_.fontWeight <= 550) wtIdx = 1;
    else if (cfg_.fontWeight <= 650) wtIdx = 2;
    else wtIdx = 3;
    setCmb(ID_CMB_WEIGHT, wtIdx);

    int sc = static_cast<int>(std::lround(cfg_.scale * 100.0f));
    int op = static_cast<int>(std::lround(cfg_.bgOpacity * 100.0f));
    int rad = static_cast<int>(std::lround(cfg_.cornerRadius));
    int bor = static_cast<int>(std::lround(cfg_.borderIntensity * 100.0f));

    setSld(ID_SLD_SCALE, sc);   SetDlgItemTextW(hwnd_, ID_LBL_SCALE, (std::to_wstring(sc) + L"%").c_str());
    setSld(ID_SLD_OPACITY, op); SetDlgItemTextW(hwnd_, ID_LBL_OPACITY, (std::to_wstring(op) + L"%").c_str());
    setSld(ID_SLD_RADIUS, rad); SetDlgItemTextW(hwnd_, ID_LBL_RADIUS, (std::to_wstring(rad) + L" px").c_str());
    setSld(ID_SLD_BORDER, bor); SetDlgItemTextW(hwnd_, ID_LBL_BORDER, (std::to_wstring(bor) + L"%").c_str());

    setChk(ID_CHK_GLOW, cfg_.glowEffect);
    setChk(ID_CHK_DIVIDERS, cfg_.showDividers);
    setChk(ID_CHK_LABELS, cfg_.showLabels);
    setChk(ID_CHK_UNITS, cfg_.showUnits);

    // Tab 1
    setChk(ID_CHK_M_FPS, cfg_.metrics.showFps);
    setChk(ID_CHK_M_AVGFPS, cfg_.metrics.showAvgFps);
    setChk(ID_CHK_M_1LOW, cfg_.metrics.showFps1Low);
    setChk(ID_CHK_M_01LOW, cfg_.metrics.showFps01Low);
    setChk(ID_CHK_M_FT, cfg_.metrics.showFrametime);
    setChk(ID_CHK_M_GRAPH, cfg_.metrics.showFrametimeGraph);
    setChk(ID_CHK_M_PROC, cfg_.metrics.showProcessName);

    setChk(ID_CHK_M_GPUTEMP, cfg_.metrics.showGpuTemp);
    setChk(ID_CHK_M_GPUHOT, cfg_.metrics.showGpuHotspot);
    setChk(ID_CHK_M_GPUUSE, cfg_.metrics.showGpuUsage);
    setChk(ID_CHK_M_GPUCLK, cfg_.metrics.showGpuClock);
    setChk(ID_CHK_M_GPUPWR, cfg_.metrics.showGpuPower);
    setChk(ID_CHK_M_GPUVRAM, cfg_.metrics.showGpuVram);
    setChk(ID_CHK_M_GPUFAN, cfg_.metrics.showGpuFan);

    setChk(ID_CHK_M_CPUTEMP, cfg_.metrics.showCpuTemp);
    setChk(ID_CHK_M_CPUUSE, cfg_.metrics.showCpuUsage);
    setChk(ID_CHK_M_CPUCLK, cfg_.metrics.showCpuClock);
    setChk(ID_CHK_M_CPUPWR, cfg_.metrics.showCpuPower);
    setChk(ID_CHK_M_RAM, cfg_.metrics.showRam);

    // Tab 2
    setCmb(ID_CMB_ANCHOR, static_cast<int>(cfg_.anchor));
    setCmb(ID_CMB_MONITOR, std::clamp(cfg_.monitorIndex, 0, static_cast<int>(monitorLabels_.size()) - 1));
    setSld(ID_SLD_MARGINX, cfg_.marginX); SetDlgItemTextW(hwnd_, ID_LBL_MARGINX, (std::to_wstring(cfg_.marginX) + L" px").c_str());
    setSld(ID_SLD_MARGINY, cfg_.marginY); SetDlgItemTextW(hwnd_, ID_LBL_MARGINY, (std::to_wstring(cfg_.marginY) + L" px").c_str());

    int gw = static_cast<int>(std::lround(cfg_.gpuWarnTemp));
    int gc = static_cast<int>(std::lround(cfg_.gpuCritTemp));
    int cw = static_cast<int>(std::lround(cfg_.cpuWarnTemp));
    int cc = static_cast<int>(std::lround(cfg_.cpuCritTemp));
    int fw = static_cast<int>(std::lround(cfg_.fpsWarnThreshold));

    setSld(ID_SLD_GPUWARN, gw); SetDlgItemTextW(hwnd_, ID_LBL_GPUWARN, (std::to_wstring(gw) + L" °C").c_str());
    setSld(ID_SLD_GPUCRIT, gc); SetDlgItemTextW(hwnd_, ID_LBL_GPUCRIT, (std::to_wstring(gc) + L" °C").c_str());
    setSld(ID_SLD_CPUWARN, cw); SetDlgItemTextW(hwnd_, ID_LBL_CPUWARN, (std::to_wstring(cw) + L" °C").c_str());
    setSld(ID_SLD_CPUCRIT, cc); SetDlgItemTextW(hwnd_, ID_LBL_CPUCRIT, (std::to_wstring(cc) + L" °C").c_str());
    setSld(ID_SLD_FPSWARN, fw); SetDlgItemTextW(hwnd_, ID_LBL_FPSWARN, (std::to_wstring(fw) + L" FPS").c_str());

    int pollIdx = (cfg_.pollIntervalMs <= 300) ? 0 : (cfg_.pollIntervalMs <= 700 ? 1 : 2);
    setCmb(ID_CMB_POLL, pollIdx);

    // Tab 3
    SetDlgItemTextW(hwnd_, ID_BTN_HK_VIS, FormatHotkey(cfg_.hkToggleVisible).c_str());
    SetDlgItemTextW(hwnd_, ID_BTN_HK_MODE, FormatHotkey(cfg_.hkToggleMode).c_str());
    SetDlgItemTextW(hwnd_, ID_BTN_HK_POS, FormatHotkey(cfg_.hkCyclePosition).c_str());
    SetDlgItemTextW(hwnd_, ID_BTN_HK_RESET, FormatHotkey(cfg_.hkResetStats).c_str());
    setChk(ID_CHK_AUTOSTART, cfg_.startWithWindows);

    syncing_ = false;
}

void SettingsWindow::ApplyPreset(int presetId) {
    auto& m = cfg_.metrics;
    if (presetId == 0) { // Minimal
        cfg_.viewMode = ViewMode::Mini;
        m.showFps = true; m.showAvgFps = false; m.showFps1Low = false; m.showFps01Low = false;
        m.showFrametime = false; m.showFrametimeGraph = false; m.showProcessName = false;
        m.showGpuTemp = true; m.showGpuHotspot = false; m.showGpuUsage = false; m.showGpuClock = false;
        m.showGpuPower = false; m.showGpuVram = false; m.showGpuFan = false;
        m.showCpuTemp = true; m.showCpuUsage = false; m.showCpuClock = false; m.showCpuPower = false;
        m.showRam = false;
    } else if (presetId == 1) { // Gaming recommended
        cfg_.viewMode = ViewMode::Extended;
        m.showFps = true; m.showAvgFps = false; m.showFps1Low = true; m.showFps01Low = true;
        m.showFrametime = true; m.showFrametimeGraph = true; m.showProcessName = false;
        m.showGpuTemp = true; m.showGpuHotspot = false; m.showGpuUsage = true; m.showGpuClock = false;
        m.showGpuPower = true; m.showGpuVram = true; m.showGpuFan = false;
        m.showCpuTemp = true; m.showCpuUsage = true; m.showCpuClock = false; m.showCpuPower = true;
        m.showRam = true;
    } else { // Full Telemetry
        cfg_.viewMode = ViewMode::Extended;
        m.showFps = true; m.showAvgFps = true; m.showFps1Low = true; m.showFps01Low = true;
        m.showFrametime = true; m.showFrametimeGraph = true; m.showProcessName = true;
        m.showGpuTemp = true; m.showGpuHotspot = true; m.showGpuUsage = true; m.showGpuClock = true;
        m.showGpuPower = true; m.showGpuVram = true; m.showGpuFan = true;
        m.showCpuTemp = true; m.showCpuUsage = true; m.showCpuClock = true; m.showCpuPower = true;
        m.showRam = true;
    }
    PopulateFromConfig();
    NotifyChanged(false);
}

void SettingsWindow::NotifyChanged(bool hotkeysChanged) {
    if (syncing_) return;
    SaveConfig(cfg_);
    if (onChange_) onChange_(cfg_, hotkeysChanged);
}

void SettingsWindow::BeginCaptureHotkey(int slot) {
    capturingSlot_ = slot;
    int btnId = ID_BTN_HK_VIS + slot;
    SetDlgItemTextW(hwnd_, btnId, L"Wcisnij kombinacje...");
    SetFocus(hwnd_);
}

void SettingsWindow::FinishCaptureHotkey(UINT vk) {
    if (capturingSlot_ < 0 || capturingSlot_ > 3) return;
    if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) {
        return; // Wait for non-modifier key
    }
    if (vk == VK_ESCAPE) {
        capturingSlot_ = -1;
        PopulateFromConfig();
        return;
    }

    UINT mod = 0;
    if (GetKeyState(VK_CONTROL) & 0x8000) mod |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) & 0x8000)    mod |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) & 0x8000)   mod |= MOD_SHIFT;

    HotkeySpec spec{mod, vk};
    if (capturingSlot_ == 0) cfg_.hkToggleVisible = spec;
    else if (capturingSlot_ == 1) cfg_.hkToggleMode = spec;
    else if (capturingSlot_ == 2) cfg_.hkCyclePosition = spec;
    else if (capturingSlot_ == 3) cfg_.hkResetStats = spec;

    capturingSlot_ = -1;
    PopulateFromConfig();
    NotifyChanged(true);
}

LRESULT CALLBACK SettingsWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->WndProc(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);
            int id = GetDlgCtrlID(ctrl);
            SetTextColor(hdc, (id == ID_LBL_HWINFO) ? kColMuted : kColText);
            SetBkColor(hdc, kColBg);
            return reinterpret_cast<LRESULT>(brBg_);
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, kColText);
            SetBkColor(hdc, kColInput);
            return reinterpret_cast<LRESULT>(brInput_);
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (capturingSlot_ >= 0) {
                FinishCaptureHotkey(static_cast<UINT>(wParam));
                return 0;
            }
            break;
        }
        case WM_HSCROLL: {
            if (syncing_) break;
            HWND sld = reinterpret_cast<HWND>(lParam);
            int id = GetDlgCtrlID(sld);
            int pos = static_cast<int>(SendMessageW(sld, TBM_GETPOS, 0, 0));
            switch (id) {
                case ID_SLD_SCALE:
                    cfg_.scale = static_cast<float>(pos) / 100.0f;
                    SetDlgItemTextW(hwnd, ID_LBL_SCALE, (std::to_wstring(pos) + L"%").c_str());
                    break;
                case ID_SLD_OPACITY:
                    cfg_.bgOpacity = static_cast<float>(pos) / 100.0f;
                    SetDlgItemTextW(hwnd, ID_LBL_OPACITY, (std::to_wstring(pos) + L"%").c_str());
                    break;
                case ID_SLD_RADIUS:
                    cfg_.cornerRadius = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_RADIUS, (std::to_wstring(pos) + L" px").c_str());
                    break;
                case ID_SLD_BORDER:
                    cfg_.borderIntensity = static_cast<float>(pos) / 100.0f;
                    SetDlgItemTextW(hwnd, ID_LBL_BORDER, (std::to_wstring(pos) + L"%").c_str());
                    break;
                case ID_SLD_MARGINX:
                    cfg_.marginX = pos;
                    SetDlgItemTextW(hwnd, ID_LBL_MARGINX, (std::to_wstring(pos) + L" px").c_str());
                    break;
                case ID_SLD_MARGINY:
                    cfg_.marginY = pos;
                    SetDlgItemTextW(hwnd, ID_LBL_MARGINY, (std::to_wstring(pos) + L" px").c_str());
                    break;
                case ID_SLD_GPUWARN:
                    cfg_.gpuWarnTemp = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_GPUWARN, (std::to_wstring(pos) + L" °C").c_str());
                    break;
                case ID_SLD_GPUCRIT:
                    cfg_.gpuCritTemp = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_GPUCRIT, (std::to_wstring(pos) + L" °C").c_str());
                    break;
                case ID_SLD_CPUWARN:
                    cfg_.cpuWarnTemp = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_CPUWARN, (std::to_wstring(pos) + L" °C").c_str());
                    break;
                case ID_SLD_CPUCRIT:
                    cfg_.cpuCritTemp = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_CPUCRIT, (std::to_wstring(pos) + L" °C").c_str());
                    break;
                case ID_SLD_FPSWARN:
                    cfg_.fpsWarnThreshold = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_FPSWARN, (std::to_wstring(pos) + L" FPS").c_str());
                    break;
                default:
                    return 0;
            }
            NotifyChanged(false);
            return 0;
        }
        case WM_COMMAND: {
            if (syncing_) break;
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            // Tabs
            if (id >= ID_TAB_APPEARANCE && id <= ID_TAB_HOTKEYS) {
                SwitchTab(id - ID_TAB_APPEARANCE);
                return 0;
            }

            // Combos
            if (code == CBN_SELCHANGE) {
                int sel = static_cast<int>(SendDlgItemMessageW(hwnd, id, CB_GETCURSEL, 0, 0));
                if (sel < 0) break;
                switch (id) {
                    case ID_CMB_THEME: cfg_.theme = static_cast<UiTheme>(sel); break;
                    case ID_CMB_LAYOUT: cfg_.layout = static_cast<LayoutStyle>(sel); break;
                    case ID_CMB_VIEWMODE: cfg_.viewMode = static_cast<ViewMode>(sel); break;
                    case ID_CMB_COLORMODE: cfg_.colorMode = static_cast<ColorMode>(sel); break;
                    case ID_CMB_FONT:
                        if (sel < static_cast<int>(installedFonts_.size())) cfg_.fontFamily = installedFonts_[sel];
                        break;
                    case ID_CMB_WEIGHT: {
                        static constexpr int kW[4] = {400, 500, 600, 700};
                        cfg_.fontWeight = kW[std::clamp(sel, 0, 3)];
                        break;
                    }
                    case ID_CMB_ANCHOR: cfg_.anchor = static_cast<Anchor>(sel); break;
                    case ID_CMB_MONITOR: cfg_.monitorIndex = sel; break;
                    case ID_CMB_POLL: {
                        static constexpr int kP[3] = {250, 500, 1000};
                        cfg_.pollIntervalMs = kP[std::clamp(sel, 0, 2)];
                        break;
                    }
                }
                NotifyChanged(false);
                return 0;
            }

            // Buttons & Checkboxes
            if (code == BN_CLICKED) {
                auto chk = [&](int cid) { return IsDlgButtonChecked(hwnd, cid) == BST_CHECKED; };
                switch (id) {
                    case ID_BTN_QUICK_RTSS:
                        cfg_.theme = UiTheme::ClassicRtss;
                        cfg_.layout = LayoutStyle::ClassicOsd;
                        cfg_.viewMode = ViewMode::Extended;
                        cfg_.fontFamily = L"Bahnschrift";
                        cfg_.fontWeight = 700;
                        cfg_.bgOpacity = 0.0f;
                        cfg_.cornerRadius = 6.0f;
                        cfg_.metrics.showFrametimeGraph = true;
                        PopulateFromConfig();
                        NotifyChanged(false);
                        return 0;

                    case ID_BTN_PICKCOLOR: {
                        static COLORREF custom[16] = {
                            RGB(52, 211, 153), RGB(56, 189, 248), RGB(168, 85, 247), RGB(251, 191, 36),
                            RGB(251, 76, 86), RGB(244, 114, 182), RGB(248, 250, 252), RGB(99, 102, 241)
                        };
                        CHOOSECOLORW cc{};
                        cc.lStructSize = sizeof(cc);
                        cc.hwndOwner = hwnd;
                        cc.lpCustColors = custom;
                        cc.rgbResult = RGB((cfg_.staticAccentRgb >> 16) & 0xFF,
                                           (cfg_.staticAccentRgb >> 8) & 0xFF,
                                           cfg_.staticAccentRgb & 0xFF);
                        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
                        if (ChooseColorW(&cc)) {
                            cfg_.staticAccentRgb = (static_cast<uint32_t>(GetRValue(cc.rgbResult)) << 16) |
                                                   (static_cast<uint32_t>(GetGValue(cc.rgbResult)) << 8) |
                                                   static_cast<uint32_t>(GetBValue(cc.rgbResult));
                            cfg_.colorMode = ColorMode::StaticAccent;
                            PopulateFromConfig();
                            NotifyChanged(false);
                        }
                        return 0;
                    }
                    case ID_CHK_GLOW: cfg_.glowEffect = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_DIVIDERS: cfg_.showDividers = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_LABELS: cfg_.showLabels = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_UNITS: cfg_.showUnits = chk(id); NotifyChanged(); return 0;

                    case ID_BTN_PRESET_MINI: ApplyPreset(0); return 0;
                    case ID_BTN_PRESET_GAME: ApplyPreset(1); return 0;
                    case ID_BTN_PRESET_ALL:  ApplyPreset(2); return 0;

                    case ID_CHK_M_FPS:     cfg_.metrics.showFps = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_AVGFPS:  cfg_.metrics.showAvgFps = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_1LOW:    cfg_.metrics.showFps1Low = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_01LOW:   cfg_.metrics.showFps01Low = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_FT:      cfg_.metrics.showFrametime = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GRAPH:   cfg_.metrics.showFrametimeGraph = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_PROC:    cfg_.metrics.showProcessName = chk(id); NotifyChanged(); return 0;

                    case ID_CHK_M_GPUTEMP: cfg_.metrics.showGpuTemp = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUHOT:  cfg_.metrics.showGpuHotspot = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUUSE:  cfg_.metrics.showGpuUsage = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUCLK:  cfg_.metrics.showGpuClock = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUPWR:  cfg_.metrics.showGpuPower = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUVRAM: cfg_.metrics.showGpuVram = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUFAN:  cfg_.metrics.showGpuFan = chk(id); NotifyChanged(); return 0;

                    case ID_CHK_M_CPUTEMP: cfg_.metrics.showCpuTemp = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUUSE:  cfg_.metrics.showCpuUsage = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUCLK:  cfg_.metrics.showCpuClock = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUPWR:  cfg_.metrics.showCpuPower = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_RAM:     cfg_.metrics.showRam = chk(id); NotifyChanged(); return 0;

                    case ID_BTN_HK_VIS:   BeginCaptureHotkey(0); return 0;
                    case ID_BTN_HK_MODE:  BeginCaptureHotkey(1); return 0;
                    case ID_BTN_HK_POS:   BeginCaptureHotkey(2); return 0;
                    case ID_BTN_HK_RESET: BeginCaptureHotkey(3); return 0;

                    case ID_CHK_AUTOSTART:
                        cfg_.startWithWindows = chk(id);
                        SetStartWithWindows(cfg_.startWithWindows);
                        NotifyChanged(false);
                        return 0;

                    case ID_BTN_CHECK_UPDATE:
                        SetDlgItemTextW(hwnd, ID_LBL_UPDATE_STATUS, L"Sprawdzanie GitHub Releases...");
                        if (onCheckUpdate_) onCheckUpdate_();
                        return 0;

                    case ID_BTN_RESET_DEFAULTS:
                        cfg_ = AppConfig{};
                        cfg_.startWithWindows = IsStartWithWindowsEnabled();
                        PopulateFromConfig();
                        NotifyChanged(true);
                        return 0;

                    case ID_BTN_CLOSE:
                        SaveConfig(cfg_);
                        DestroyWindow(hwnd);
                        return 0;
                }
            }
            break;
        }
        case WM_DESTROY:
            hwnd_ = nullptr;
            capturingSlot_ = -1;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace hud
