#include "settings_window.h"
#include "../utils/monitors.h"
#include "../version.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hud {

namespace {

constexpr COLORREF kColBg      = RGB(15, 19, 26);
constexpr COLORREF kColPanel   = RGB(23, 29, 40);
constexpr COLORREF kColInput   = RGB(30, 38, 52);
constexpr COLORREF kColBtn     = RGB(32, 41, 56);
constexpr COLORREF kColBtnAct  = RGB(24, 52, 46);
constexpr COLORREF kColBorder  = RGB(52, 65, 85);
constexpr COLORREF kColAccent  = RGB(52, 211, 153);
constexpr COLORREF kColText    = RGB(238, 244, 250);
constexpr COLORREF kColMuted   = RGB(148, 163, 184);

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
    ID_CMB_FTSCALES,
    ID_CMB_HUDHZ,
    ID_SLD_SCALE,
    ID_LBL_SCALE,
    ID_SLD_OPACITY,
    ID_LBL_OPACITY,
    ID_SLD_RADIUS,
    ID_LBL_RADIUS,
    ID_SLD_BRIGHT,
    ID_LBL_BRIGHT,
    ID_CHK_RTSSLBL,
    ID_CHK_OLED,
    ID_CHK_GLOW,
    ID_CHK_DIVIDERS,
    ID_CHK_LABELS,
    ID_CHK_UNITS,

    // Tab 1: Metrics & Profiles
    ID_BTN_PRESET_COMP = 1201,
    ID_BTN_PRESET_GAME,
    ID_BTN_PRESET_RTSS,
    ID_BTN_PRESET_ALL,
    ID_BTN_EXPORT_PROF,
    ID_BTN_IMPORT_PROF,
    ID_CHK_M_FPS = 1210,
    ID_CHK_M_AVGFPS,
    ID_CHK_M_1LOW,
    ID_CHK_M_01LOW,
    ID_CHK_M_FT,
    ID_CHK_M_GRAPH,
    ID_CHK_M_PROC,
    ID_CHK_M_CLOCK,
    ID_CHK_M_SESSION,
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
    ID_CHK_M_BATTERY,
    ID_CHK_M_BOTTLENECK,

    // Tab 2: Position & Alerts
    ID_CMB_ANCHOR = 1301,
    ID_CMB_MONITOR,
    ID_BTN_RESET_POS,
    ID_CHK_AUTOHIDE,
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
    ID_CHK_AUTOSTART_ELEV,
    ID_BTN_COPY_BENCH,
    ID_BTN_CHECK_UPDATE,
    ID_LBL_UPDATE_STATUS,
    ID_LBL_HWINFO,

    // Footer
    ID_BTN_RESET_DEFAULTS = 1501,
    ID_BTN_CLOSE
};

void ApplyDarkTitlebar(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
}

bool CopyUtf8ToClipboard(HWND owner, const std::string& s) {
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return false;
    std::wstring w(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), len);
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (hMem) {
        void* p = GlobalLock(hMem);
        memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    }
    CloseClipboard();
    return hMem != nullptr;
}

bool ReadUtf8FromClipboard(HWND owner, std::string& out) {
    if (!OpenClipboard(owner)) return false;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    bool ok = false;
    if (hData) {
        const wchar_t* wp = static_cast<const wchar_t*>(GlobalLock(hData));
        if (wp) {
            std::wstring w(wp);
            int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
            if (len > 0) {
                out.resize(len);
                WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
                ok = true;
            }
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return ok;
}

} // namespace

SettingsWindow::~SettingsWindow() {
    Close();
}

void SettingsWindow::Open(HINSTANCE hInst, HICON hIcon, const AppConfig& currentCfg,
                          const TelemetrySnapshot& hwInfo, OnConfigChangedFn onChange,
                          OnCheckUpdateFn onCheckUpdate,
                          OnCopyBenchmarkFn onCopyBenchmark) {
    cfg_ = currentCfg;
    hwInfo_ = hwInfo;
    onChange_ = std::move(onChange);
    onCheckUpdate_ = std::move(onCheckUpdate);
    onCopyBenchmark_ = std::move(onCopyBenchmark);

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

    constexpr int W = 640, H = 600;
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
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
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
    if (IsOpen()) PopulateFromConfig();
}

void SettingsWindow::SetUpdateStatusText(const std::wstring& statusText) {
    updateStatusText_ = statusText;
    if (IsOpen()) SetDlgItemTextW(hwnd_, ID_LBL_UPDATE_STATUS, updateStatusText_.c_str());
}

void SettingsWindow::DrawOwnerButton(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = static_cast<int>(dis->CtlID);
    bool isTab = (id >= ID_TAB_APPEARANCE && id <= ID_TAB_HOTKEYS);
    bool isActiveTab = isTab && ((id - ID_TAB_APPEARANCE) == activeTab_);
    bool isPrimary = (id == ID_BTN_CLOSE || id == ID_BTN_QUICK_RTSS);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;

    COLORREF bg = isActiveTab ? kColBtnAct : (isPrimary ? RGB(22, 68, 56) : kColBtn);
    if (pressed) bg = RGB(45, 58, 76);
    COLORREF border = (isActiveTab || isPrimary) ? kColAccent : kColBorder;

    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);

    if (isActiveTab) {
        HBRUSH ac = CreateSolidBrush(kColAccent);
        RECT line{rc.left + 10, rc.bottom - 3, rc.right - 10, rc.bottom - 1};
        FillRect(hdc, &line, ac);
        DeleteObject(ac);
    }

    wchar_t txt[128] = {};
    GetWindowTextW(dis->hwndItem, txt, 128);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, (isActiveTab || isPrimary) ? RGB(240, 253, 250) : kColText);
    HGDIOBJ oldF = SelectObject(hdc, (isActiveTab || isPrimary) ? fontBold_ : fontUi_);
    DrawTextW(hdc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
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
        HWND c = add(tab, CreateWindowExW(0, L"COMBOBOX", nullptr,
                                          WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST,
                                          x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
        SetWindowTheme(c, L"DarkMode_CFD", nullptr);
        return c;
    };

    auto mkCheck = [&](int tab, int id, const wchar_t* text, int x, int y, int w, int h) {
        HWND c = add(tab, CreateWindowExW(0, L"BUTTON", text,
                                          WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                          x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
        SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
        return c;
    };

    auto mkBtn = [&](int tab, int id, const wchar_t* text, int x, int y, int w, int h) {
        return add(tab, CreateWindowExW(0, L"BUTTON", text,
                                        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                        x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
    };

    auto mkSlider = [&](int tab, int id, int x, int y, int w, int minV, int maxV) {
        HWND s = add(tab, CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
                                          WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                                          x, y, w, 24, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
        SetWindowTheme(s, L"DarkMode_Explorer", nullptr);
        SendMessageW(s, TBM_SETRANGE, TRUE, MAKELPARAM(minV, maxV));
        return s;
    };

    // Header hardware status bar
    std::wstring hwBanner = L"GPU: " + (hwInfo_.gpuName.empty() ? L"Wykrywanie..." : hwInfo_.gpuName) +
                            L" [" + (hwInfo_.gpuBackend.empty() ? L"..." : hwInfo_.gpuBackend) + L"]   |   CPU: " +
                            (hwInfo_.cpuName.empty() ? L"Wykrywanie..." : hwInfo_.cpuName) +
                            L" [" + (hwInfo_.cpuTempSource.empty() ? L"..." : hwInfo_.cpuTempSource) + L"]";
    mkLabel(-1, hwBanner.c_str(), 18, 12, 595, 20, ID_LBL_HWINFO, fontSmall_);

    // Modern dark owner-drawn top tabs
    mkBtn(-1, ID_TAB_APPEARANCE, L"Wyglad i Czcionki", 18, 38, 144, 32);
    mkBtn(-1, ID_TAB_METRICS,    L"Metryki i Profile", 168, 38, 144, 32);
    mkBtn(-1, ID_TAB_POSITION,   L"Pozycja i Alerty",  318, 38, 144, 32);
    mkBtn(-1, ID_TAB_HOTKEYS,    L"Skroty i System",   468, 38, 144, 32);

    // =========================================================================
    // TAB 0: WYGLAD & CZCIONKI
    // =========================================================================
    int y = 84;
    mkLabel(0, L"Motyw UI:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbTheme = mkCombo(0, ID_CMB_THEME, 145, y, 220, 200);
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic OLED (Domyslny)"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Frosted Glass"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Cyber Neon"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Minimal Stealth"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic Island Sync"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic RTSS (Afterburner)"));

    mkLabel(0, L"Tryb:", 380, y + 3, 45, 22, 0, fontBold_);
    HWND cmbView = mkCombo(0, ID_CMB_VIEWMODE, 430, y, 180, 120);
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Mini-pigulka"));
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Rozszerzony"));

    y += 35;
    mkLabel(0, L"Uklad HUD:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbLay = mkCombo(0, ID_CMB_LAYOUT, 145, y, 220, 180);
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pigulka 1-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Karta 2-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pionowy pasek"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic OSD (Tabela RTSS)"));
    mkBtn(0, ID_BTN_QUICK_RTSS, L"1-klik: Classic RTSS", 380, y - 1, 230, 27);

    y += 35;
    mkLabel(0, L"Kolorystyka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbCol = mkCombo(0, ID_CMB_COLORMODE, 145, y, 260, 160);
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamiczna (Wydajnosc i Temp)"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Staly kolor akcentu"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Sync z Dynamic Island"));
    mkBtn(0, ID_BTN_PICKCOLOR, L"Wybierz kolor...", 418, y - 1, 192, 27);

    y += 35;
    mkLabel(0, L"Czcionka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbFont = mkCombo(0, ID_CMB_FONT, 145, y, 260, 260);
    for (const auto& f : installedFonts_) SendMessageW(cmbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(f.c_str()));
    HWND cmbWt = mkCombo(0, ID_CMB_WEIGHT, 418, y, 192, 160);
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Regular (400)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Medium (500)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"SemiBold (600)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Bold (700)"));

    y += 35;
    mkLabel(0, L"Skala wykresu FT:", 20, y + 3, 125, 22);
    HWND cmbFt = mkCombo(0, ID_CMB_FTSCALES, 145, y, 165, 160);
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto (dynamiczna)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-16.6 ms (60+ FPS)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-33.3 ms (30+ FPS)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-50 ms (szeroka)"));

    mkLabel(0, L"Odsw. HUD (VRR):", 322, y + 3, 118, 22);
    HWND cmbHz = mkCombo(0, ID_CMB_HUDHZ, 444, y, 166, 160);
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"2 Hz (Eko / RTSS)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"5 Hz (Niskie)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"15 Hz (Balans)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"30 Hz (Zalecane)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"60 Hz (Ultra plynny)"));

    y += 38;
    mkLabel(0, L"Skala HUD:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_SCALE, 145, y, 385, 70, 180);
    mkLabel(0, L"100%", 540, y + 2, 70, 22, ID_LBL_SCALE);

    y += 31;
    mkLabel(0, L"Krycie tla:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_OPACITY, 145, y, 385, 0, 100);
    mkLabel(0, L"88%", 540, y + 2, 70, 22, ID_LBL_OPACITY);

    y += 31;
    mkLabel(0, L"Zaokraglenie:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_RADIUS, 145, y, 385, 0, 28);
    mkLabel(0, L"18 px", 540, y + 2, 70, 22, ID_LBL_RADIUS);

    y += 31;
    mkLabel(0, L"Jasnosc (HDR):", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_BRIGHT, 145, y, 385, 35, 100);
    mkLabel(0, L"100%", 540, y + 2, 70, 22, ID_LBL_BRIGHT);

    y += 36;
    mkCheck(0, ID_CHK_RTSSLBL,  L"Podpisy kolumn (Classic RTSS)", 20,  y, 215, 24);
    mkCheck(0, ID_CHK_OLED,     L"Ochrona OLED (Pixel-Shift)",    248, y, 200, 24);
    mkCheck(0, ID_CHK_GLOW,     L"Poswiata (Glow)",               460, y, 145, 24);

    y += 28;
    mkCheck(0, ID_CHK_DIVIDERS, L"Separatory",                    20,  y, 130, 24);
    mkCheck(0, ID_CHK_LABELS,   L"Etykiety (GPU/CPU)",            170, y, 160, 24);
    mkCheck(0, ID_CHK_UNITS,    L"Jednostki (°C/W/MHz/MB)",       350, y, 210, 24);

    // =========================================================================
    // TAB 1: METRYKI & PROFILE
    // =========================================================================
    y = 84;
    mkLabel(1, L"Profile:", 20, y + 4, 62, 22, 0, fontBold_);
    mkBtn(1, ID_BTN_PRESET_COMP, L"Competitive",      88,  y, 118, 27);
    mkBtn(1, ID_BTN_PRESET_GAME, L"Gaming (Zalec.)",  212, y, 130, 27);
    mkBtn(1, ID_BTN_PRESET_RTSS, L"Classic RTSS",     348, y, 124, 27);
    mkBtn(1, ID_BTN_PRESET_ALL,  L"Pelna telemetria", 478, y, 134, 27);

    y += 40;
    mkLabel(1, L"KLATKI I CZAS (ETW)",    20,  y, 190, 20, 0, fontBold_);
    mkLabel(1, L"KARTA GRAFICZNA (GPU)",  220, y, 190, 20, 0, fontBold_);
    mkLabel(1, L"CPU, RAM I SYSTEM",      425, y, 185, 20, 0, fontBold_);

    y += 26;
    int step = 27;
    mkCheck(1, ID_CHK_M_FPS,        L"FPS (biezace)",        20, y + step * 0, 185, 24);
    mkCheck(1, ID_CHK_M_AVGFPS,     L"Srednie FPS (Avg)",    20, y + step * 1, 185, 24);
    mkCheck(1, ID_CHK_M_1LOW,       L"1% Low FPS",           20, y + step * 2, 185, 24);
    mkCheck(1, ID_CHK_M_01LOW,      L"0.1% Low FPS",         20, y + step * 3, 185, 24);
    mkCheck(1, ID_CHK_M_FT,         L"Frametime (ms)",       20, y + step * 4, 185, 24);
    mkCheck(1, ID_CHK_M_GRAPH,      L"Wykres Frametime",     20, y + step * 5, 185, 24);
    mkCheck(1, ID_CHK_M_PROC,       L"Nazwa aktywnej gry",   20, y + step * 6, 185, 24);
    mkCheck(1, ID_CHK_M_CLOCK,      L"Zegar (HH:MM)",        20, y + step * 7, 185, 24);
    mkCheck(1, ID_CHK_M_SESSION,    L"Czas sesji gry",       20, y + step * 8, 185, 24);

    mkCheck(1, ID_CHK_M_GPUTEMP,    L"Temperatura GPU (°C)", 220, y + step * 0, 190, 24);
    mkCheck(1, ID_CHK_M_GPUHOT,     L"Hotspot GPU (°C)",     220, y + step * 1, 190, 24);
    mkCheck(1, ID_CHK_M_GPUUSE,     L"Obciazenie GPU (%)",   220, y + step * 2, 190, 24);
    mkCheck(1, ID_CHK_M_GPUCLK,     L"Taktowanie GPU (MHz)", 220, y + step * 3, 190, 24);
    mkCheck(1, ID_CHK_M_GPUPWR,     L"Pobor mocy GPU (W)",   220, y + step * 4, 190, 24);
    mkCheck(1, ID_CHK_M_GPUVRAM,    L"VRAM (GB / MB+MCLK)",  220, y + step * 5, 190, 24);
    mkCheck(1, ID_CHK_M_GPUFAN,     L"Wentylator GPU (%)",   220, y + step * 6, 190, 24);

    mkCheck(1, ID_CHK_M_CPUTEMP,    L"Temperatura CPU (°C)", 425, y + step * 0, 185, 24);
    mkCheck(1, ID_CHK_M_CPUUSE,     L"Obciazenie CPU (%)",   425, y + step * 1, 185, 24);
    mkCheck(1, ID_CHK_M_CPUCLK,     L"Taktowanie CPU (MHz)", 425, y + step * 2, 185, 24);
    mkCheck(1, ID_CHK_M_CPUPWR,     L"Pobor mocy CPU (W)",   425, y + step * 3, 185, 24);
    mkCheck(1, ID_CHK_M_RAM,        L"Pamiec RAM (GB/MB)",   425, y + step * 4, 185, 24);
    mkCheck(1, ID_CHK_M_BOTTLENECK, L"Wskaznik GPU/CPU-LIM", 425, y + step * 5, 185, 24);
    mkCheck(1, ID_CHK_M_BATTERY,    L"Bateria laptopa (%)",  425, y + step * 6, 185, 24);

    int py = y + step * 9 + 14;
    mkBtn(1, ID_BTN_EXPORT_PROF, L"Eksportuj profil do schowka (JSON)", 20, py, 285, 28);
    mkBtn(1, ID_BTN_IMPORT_PROF, L"Importuj profil ze schowka (JSON)",  320, py, 290, 28);

    // =========================================================================
    // TAB 2: POZYCJA & ALERTY
    // =========================================================================
    y = 84;
    mkLabel(2, L"Pozycja:", 20, y + 3, 72, 22, 0, fontBold_);
    HWND cmbAnc = mkCombo(2, ID_CMB_ANCHOR, 95, y, 160, 200);
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Prawo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Prawo"));

    mkLabel(2, L"Monitor:", 266, y + 3, 60, 22, 0, fontBold_);
    HWND cmbMon = mkCombo(2, ID_CMB_MONITOR, 330, y, 165, 160);
    for (const auto& ml : monitorLabels_) SendMessageW(cmbMon, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ml.c_str()));
    mkBtn(2, ID_BTN_RESET_POS, L"Reset pozycji", 505, y - 1, 105, 27);

    y += 34;
    mkLabel(2, L"Wskazowka: przytrzymaj Alt i przeciagnij HUD mysza w dowolne miejsce (z przyciaganiem do krawedzi).", 20, y, 590, 20, 0, fontSmall_);

    y += 24;
    mkCheck(2, ID_CHK_AUTOHIDE, L"Tryb 'Tylko w grach' — automatycznie ukrywaj HUD na pulpicie i w przegladarkach", 20, y, 585, 24);

    y += 32;
    mkLabel(2, L"Margines poziomy X:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_MARGINX, 170, y, 360, 0, 260);
    mkLabel(2, L"18 px", 540, y + 2, 70, 22, ID_LBL_MARGINX);

    y += 30;
    mkLabel(2, L"Margines pionowy Y:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_MARGINY, 170, y, 360, 0, 260);
    mkLabel(2, L"18 px", 540, y + 2, 70, 22, ID_LBL_MARGINY);

    y += 36;
    mkLabel(2, L"PROGI KOLOROW DYNAMICZNYCH (CIEPLO / ALERT)", 20, y, 420, 22, 0, fontBold_);

    y += 26;
    mkLabel(2, L"GPU Cieplo (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_GPUWARN, 170, y, 360, 50, 90);
    mkLabel(2, L"70 °C", 540, y + 2, 70, 22, ID_LBL_GPUWARN);

    y += 28;
    mkLabel(2, L"GPU Alert (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_GPUCRIT, 170, y, 360, 60, 100);
    mkLabel(2, L"82 °C", 540, y + 2, 70, 22, ID_LBL_GPUCRIT);

    y += 28;
    mkLabel(2, L"CPU Cieplo (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_CPUWARN, 170, y, 360, 55, 95);
    mkLabel(2, L"75 °C", 540, y + 2, 70, 22, ID_LBL_CPUWARN);

    y += 28;
    mkLabel(2, L"CPU Alert (°C):", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_CPUCRIT, 170, y, 360, 65, 105);
    mkLabel(2, L"88 °C", 540, y + 2, 70, 22, ID_LBL_CPUCRIT);

    y += 28;
    mkLabel(2, L"Alert niskiego FPS:", 20, y + 2, 145, 22);
    mkSlider(2, ID_SLD_FPSWARN, 170, y, 360, 20, 144);
    mkLabel(2, L"60 FPS", 540, y + 2, 70, 22, ID_LBL_FPSWARN);

    y += 34;
    mkLabel(2, L"Odswiezanie czujnikow:", 20, y + 3, 145, 22);
    HWND cmbPoll = mkCombo(2, ID_CMB_POLL, 170, y, 175, 140);
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"250 ms (Szybkie)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"500 ms (Zalecane)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1000 ms (Eko)"));

    // =========================================================================
    // TAB 3: SKROTY & SYSTEM
    // =========================================================================
    y = 86;
    mkLabel(3, L"Kliknij przycisk skrotu i wcisnij kombinacje (Delete lub Backspace wylacza dany skrot):", 20, y, 590, 22, 0, fontSmall_);

    y += 30;
    mkLabel(3, L"Pokaz / Ukryj HUD:", 20, y + 5, 260, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_VIS, L"Alt+F9", 290, y, 210, 28);

    y += 38;
    mkLabel(3, L"Przelacz tryb (Mini / Rozszerzony):", 20, y + 5, 260, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_MODE, L"Alt+F10", 290, y, 210, 28);

    y += 38;
    mkLabel(3, L"Zmien pozycje na ekranie:", 20, y + 5, 260, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_POS, L"Alt+F11", 290, y, 210, 28);

    y += 38;
    mkLabel(3, L"Resetuj statystyki (Avg / 1% / 0.1%):", 20, y + 5, 260, 22, 0, fontBold_);
    mkBtn(3, ID_BTN_HK_RESET, L"Alt+F12", 290, y, 210, 28);

    y += 46;
    mkCheck(3, ID_CHK_AUTOSTART,      L"Autostart z Windows (zwykly — bez uprawnien Admin)", 20, y, 560, 24);
    y += 28;
    mkCheck(3, ID_CHK_AUTOSTART_ELEV, L"Autostart bez UAC (Harmonogram Zadan — pelna temp. i moc CPU PawnIO po restarcie!)", 20, y, 590, 24);

    y += 38;
    mkBtn(3, ID_BTN_COPY_BENCH,   L"Kopiuj podsumowanie benchmarku (Discord)", 20, y, 310, 28);
    mkBtn(3, ID_BTN_CHECK_UPDATE, L"Sprawdz aktualizacje (GitHub)",           342, y, 268, 28);

    y += 36;
    std::wstring initUpd = updateStatusText_.empty() ? L"Wersja: v" HUD_VERSION_STR_W L" (Pietereq/island-perf-hud)" : updateStatusText_;
    mkLabel(3, initUpd.c_str(), 20, y, 590, 20, ID_LBL_UPDATE_STATUS, fontSmall_);

    y += 26;
    std::wstring statusInfo = L"Status ETW: " +
        std::wstring(hwInfo_.etwAvailable ? L"AKTYWNY (bez DLL injection, Riot Vanguard-safe)"
                                          : L"NIEDOSTEPNY (uruchom jako Admin lub dodaj konto do 'Performance Log Users')") +
        L"\r\nZrodlo temp. CPU: " + (hwInfo_.cpuTempSource.empty() ? L"Brak" : hwInfo_.cpuTempSource) +
        L"  |  Uprawnienia: " + (IsProcessElevated() ? L"Administrator" : L"Standardowe");
    mkLabel(3, statusInfo.c_str(), 20, y, 590, 44, 0, fontSmall_);

    // Footer
    mkBtn(-1, ID_BTN_RESET_DEFAULTS, L"Przywroc domyslne", 18, 514, 165, 34);
    mkBtn(-1, ID_BTN_CLOSE,          L"Zapisz i zamknij",  445, 514, 167, 34);
}

void SettingsWindow::SwitchTab(int tabIdx) {
    activeTab_ = std::clamp(tabIdx, 0, 3);
    for (int t = 0; t < 4; ++t) {
        int show = (t == activeTab_) ? SW_SHOW : SW_HIDE;
        for (HWND h : tabControls_[t]) ShowWindow(h, show);
    }
    for (int t = 0; t < 4; ++t) {
        HWND btn = GetDlgItem(hwnd_, ID_TAB_APPEARANCE + t);
        if (btn) InvalidateRect(btn, nullptr, TRUE);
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

    int wtIdx = (cfg_.fontWeight <= 450) ? 0 : (cfg_.fontWeight <= 550 ? 1 : (cfg_.fontWeight <= 650 ? 2 : 3));
    setCmb(ID_CMB_WEIGHT, wtIdx);
    setCmb(ID_CMB_FTSCALES, static_cast<int>(cfg_.frametimeScale));

    int hzIdx = 3;
    if (cfg_.hudRefreshHz <= 3) hzIdx = 0;
    else if (cfg_.hudRefreshHz <= 8) hzIdx = 1;
    else if (cfg_.hudRefreshHz <= 20) hzIdx = 2;
    else if (cfg_.hudRefreshHz <= 40) hzIdx = 3;
    else hzIdx = 4;
    setCmb(ID_CMB_HUDHZ, hzIdx);

    int sc = static_cast<int>(std::lround(cfg_.scale * 100.0f));
    int op = static_cast<int>(std::lround(cfg_.bgOpacity * 100.0f));
    int rad = static_cast<int>(std::lround(cfg_.cornerRadius));
    int br = static_cast<int>(std::lround(cfg_.textBrightness * 100.0f));

    setSld(ID_SLD_SCALE, sc);   SetDlgItemTextW(hwnd_, ID_LBL_SCALE, (std::to_wstring(sc) + L"%").c_str());
    setSld(ID_SLD_OPACITY, op); SetDlgItemTextW(hwnd_, ID_LBL_OPACITY, (std::to_wstring(op) + L"%").c_str());
    setSld(ID_SLD_RADIUS, rad); SetDlgItemTextW(hwnd_, ID_LBL_RADIUS, (std::to_wstring(rad) + L" px").c_str());
    setSld(ID_SLD_BRIGHT, br);  SetDlgItemTextW(hwnd_, ID_LBL_BRIGHT, (std::to_wstring(br) + L"%").c_str());

    setChk(ID_CHK_RTSSLBL, cfg_.rtssColumnLabels);
    setChk(ID_CHK_OLED, cfg_.oledPixelShift);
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
    setChk(ID_CHK_M_CLOCK, cfg_.metrics.showClock);
    setChk(ID_CHK_M_SESSION, cfg_.metrics.showSessionTime);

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
    setChk(ID_CHK_M_BOTTLENECK, cfg_.metrics.showBottleneck);
    setChk(ID_CHK_M_BATTERY, cfg_.metrics.showBattery);

    // Tab 2
    setCmb(ID_CMB_ANCHOR, static_cast<int>(cfg_.anchor));
    setCmb(ID_CMB_MONITOR, std::clamp(cfg_.monitorIndex, 0, static_cast<int>(monitorLabels_.size()) - 1));
    setChk(ID_CHK_AUTOHIDE, cfg_.autoHideDesktop);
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
    setChk(ID_CHK_AUTOSTART_ELEV, cfg_.startElevatedTask);

    syncing_ = false;
}

void SettingsWindow::ApplyPreset(int presetId) {
    auto& m = cfg_.metrics;
    if (presetId == 0) { // Competitive (ultra clean)
        cfg_.theme = UiTheme::DynamicOled;
        cfg_.layout = LayoutStyle::SingleRow;
        cfg_.viewMode = ViewMode::Mini;
        cfg_.hudRefreshHz = 15;
        m.showFps = true; m.showAvgFps = false; m.showFps1Low = true; m.showFps01Low = false;
        m.showFrametime = false; m.showFrametimeGraph = false; m.showProcessName = false;
        m.showGpuTemp = true; m.showGpuHotspot = false; m.showGpuUsage = false; m.showGpuClock = false;
        m.showGpuPower = false; m.showGpuVram = false; m.showGpuFan = false;
        m.showCpuTemp = true; m.showCpuUsage = false; m.showCpuClock = false; m.showCpuPower = false;
        m.showRam = false; m.showBottleneck = false;
    } else if (presetId == 1) { // Gaming recommended
        cfg_.theme = UiTheme::DynamicOled;
        cfg_.layout = LayoutStyle::TwoRowCard;
        cfg_.viewMode = ViewMode::Extended;
        m.showFps = true; m.showAvgFps = false; m.showFps1Low = true; m.showFps01Low = true;
        m.showFrametime = true; m.showFrametimeGraph = true; m.showProcessName = false;
        m.showGpuTemp = true; m.showGpuHotspot = false; m.showGpuUsage = true; m.showGpuClock = false;
        m.showGpuPower = true; m.showGpuVram = true; m.showGpuFan = false;
        m.showCpuTemp = true; m.showCpuUsage = true; m.showCpuClock = false; m.showCpuPower = true;
        m.showRam = true; m.showBottleneck = true;
    } else if (presetId == 2) { // Classic RTSS crystal-clear table
        cfg_.theme = UiTheme::ClassicRtss;
        cfg_.layout = LayoutStyle::ClassicOsd;
        cfg_.viewMode = ViewMode::Extended;
        cfg_.fontFamily = L"Bahnschrift";
        cfg_.fontWeight = 700;
        cfg_.bgOpacity = 0.25f;
        cfg_.cornerRadius = 8.0f;
        cfg_.rtssColumnLabels = true;
        cfg_.hudRefreshHz = 5;
        m.showFps = true; m.showAvgFps = false; m.showFps1Low = true; m.showFps01Low = true;
        m.showFrametime = true; m.showFrametimeGraph = true;
        m.showGpuTemp = true; m.showGpuUsage = true; m.showGpuClock = true; m.showGpuPower = true; m.showGpuVram = true;
        m.showCpuTemp = true; m.showCpuUsage = true; m.showCpuClock = true; m.showCpuPower = true;
        m.showRam = true;
    } else { // Full Telemetry
        cfg_.viewMode = ViewMode::Extended;
        m.showFps = true; m.showAvgFps = true; m.showFps1Low = true; m.showFps01Low = true;
        m.showFrametime = true; m.showFrametimeGraph = true; m.showProcessName = true;
        m.showClock = true; m.showSessionTime = true; m.showBottleneck = true; m.showBattery = true;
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
    SetDlgItemTextW(hwnd_, ID_BTN_HK_VIS + slot, L"Wcisnij klawisz (Del=Wylacz)...");
    SetFocus(hwnd_);
}

void SettingsWindow::FinishCaptureHotkey(UINT vk) {
    if (capturingSlot_ < 0 || capturingSlot_ > 3) return;
    if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return;
    if (vk == VK_ESCAPE) {
        capturingSlot_ = -1;
        PopulateFromConfig();
        return;
    }

    HotkeySpec spec{0, 0};
    if (vk != VK_DELETE && vk != VK_BACK) {
        UINT mod = 0;
        if (GetKeyState(VK_CONTROL) & 0x8000) mod |= MOD_CONTROL;
        if (GetKeyState(VK_MENU) & 0x8000)    mod |= MOD_ALT;
        if (GetKeyState(VK_SHIFT) & 0x8000)   mod |= MOD_SHIFT;
        spec = {mod, vk};
    }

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
        case WM_DRAWITEM:
            DrawOwnerButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            SetTextColor(hdc, (id == ID_LBL_HWINFO || id == ID_LBL_UPDATE_STATUS) ? kColMuted : kColText);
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
                case ID_SLD_BRIGHT:
                    cfg_.textBrightness = static_cast<float>(pos) / 100.0f;
                    SetDlgItemTextW(hwnd, ID_LBL_BRIGHT, (std::to_wstring(pos) + L"%").c_str());
                    break;
                case ID_SLD_MARGINX:
                    cfg_.useCustomPos = false;
                    cfg_.marginX = pos;
                    SetDlgItemTextW(hwnd, ID_LBL_MARGINX, (std::to_wstring(pos) + L" px").c_str());
                    break;
                case ID_SLD_MARGINY:
                    cfg_.useCustomPos = false;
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

            if (id >= ID_TAB_APPEARANCE && id <= ID_TAB_HOTKEYS) {
                SwitchTab(id - ID_TAB_APPEARANCE);
                return 0;
            }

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
                    case ID_CMB_FTSCALES: cfg_.frametimeScale = static_cast<FrametimeScale>(sel); break;
                    case ID_CMB_HUDHZ: {
                        static constexpr int kHz[5] = {2, 5, 15, 30, 60};
                        cfg_.hudRefreshHz = kHz[std::clamp(sel, 0, 4)];
                        break;
                    }
                    case ID_CMB_ANCHOR:
                        cfg_.useCustomPos = false;
                        cfg_.anchor = static_cast<Anchor>(sel);
                        break;
                    case ID_CMB_MONITOR:
                        cfg_.useCustomPos = false;
                        cfg_.monitorIndex = sel;
                        break;
                    case ID_CMB_POLL: {
                        static constexpr int kP[3] = {250, 500, 1000};
                        cfg_.pollIntervalMs = kP[std::clamp(sel, 0, 2)];
                        break;
                    }
                }
                NotifyChanged(false);
                return 0;
            }

            if (code == BN_CLICKED) {
                auto chk = [&](int cid) { return IsDlgButtonChecked(hwnd, cid) == BST_CHECKED; };
                switch (id) {
                    case ID_BTN_QUICK_RTSS: ApplyPreset(2); return 0;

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
                    case ID_CHK_RTSSLBL:  cfg_.rtssColumnLabels = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_OLED:     cfg_.oledPixelShift = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_GLOW:     cfg_.glowEffect = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_DIVIDERS: cfg_.showDividers = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_LABELS:   cfg_.showLabels = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_UNITS:    cfg_.showUnits = chk(id); NotifyChanged(); return 0;

                    case ID_BTN_PRESET_COMP: ApplyPreset(0); return 0;
                    case ID_BTN_PRESET_GAME: ApplyPreset(1); return 0;
                    case ID_BTN_PRESET_RTSS: ApplyPreset(2); return 0;
                    case ID_BTN_PRESET_ALL:  ApplyPreset(3); return 0;

                    case ID_BTN_EXPORT_PROF: {
                        if (CopyUtf8ToClipboard(hwnd, SerializeConfigToJson(cfg_))) {
                            MessageBoxW(hwnd, L"Profil konfiguracji (JSON) zostal skopiowany do schowka!\nMozesz wyslac go znajomemu na Discordzie.",
                                        L"Eksport profilu", MB_OK | MB_ICONINFORMATION);
                        }
                        return 0;
                    }
                    case ID_BTN_IMPORT_PROF: {
                        std::string clip;
                        if (ReadUtf8FromClipboard(hwnd, clip)) {
                            AppConfig imported = cfg_;
                            if (DeserializeConfigFromJson(clip, imported)) {
                                cfg_ = imported;
                                PopulateFromConfig();
                                NotifyChanged(true);
                                MessageBoxW(hwnd, L"Zaimportowano profil ze schowka!", L"Import profilu", MB_OK | MB_ICONINFORMATION);
                                return 0;
                            }
                        }
                        MessageBoxW(hwnd, L"W schowku nie znaleziono poprawnego profilu JSON Island Performance HUD.",
                                    L"Import profilu", MB_OK | MB_ICONWARNING);
                        return 0;
                    }

                    case ID_CHK_M_FPS:        cfg_.metrics.showFps = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_AVGFPS:     cfg_.metrics.showAvgFps = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_1LOW:       cfg_.metrics.showFps1Low = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_01LOW:      cfg_.metrics.showFps01Low = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_FT:         cfg_.metrics.showFrametime = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GRAPH:      cfg_.metrics.showFrametimeGraph = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_PROC:       cfg_.metrics.showProcessName = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CLOCK:      cfg_.metrics.showClock = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_SESSION:    cfg_.metrics.showSessionTime = chk(id); NotifyChanged(); return 0;

                    case ID_CHK_M_GPUTEMP:    cfg_.metrics.showGpuTemp = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUHOT:     cfg_.metrics.showGpuHotspot = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUUSE:     cfg_.metrics.showGpuUsage = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUCLK:     cfg_.metrics.showGpuClock = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUPWR:     cfg_.metrics.showGpuPower = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUVRAM:    cfg_.metrics.showGpuVram = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_GPUFAN:     cfg_.metrics.showGpuFan = chk(id); NotifyChanged(); return 0;

                    case ID_CHK_M_CPUTEMP:    cfg_.metrics.showCpuTemp = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUUSE:     cfg_.metrics.showCpuUsage = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUCLK:     cfg_.metrics.showCpuClock = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_CPUPWR:     cfg_.metrics.showCpuPower = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_RAM:        cfg_.metrics.showRam = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_BOTTLENECK: cfg_.metrics.showBottleneck = chk(id); NotifyChanged(); return 0;
                    case ID_CHK_M_BATTERY:    cfg_.metrics.showBattery = chk(id); NotifyChanged(); return 0;

                    case ID_BTN_RESET_POS:
                        cfg_.useCustomPos = false;
                        cfg_.anchor = Anchor::TopLeft;
                        cfg_.marginX = 18; cfg_.marginY = 18;
                        PopulateFromConfig();
                        NotifyChanged();
                        return 0;

                    case ID_CHK_AUTOHIDE:
                        cfg_.autoHideDesktop = chk(id);
                        NotifyChanged();
                        return 0;

                    case ID_BTN_HK_VIS:   BeginCaptureHotkey(0); return 0;
                    case ID_BTN_HK_MODE:  BeginCaptureHotkey(1); return 0;
                    case ID_BTN_HK_POS:   BeginCaptureHotkey(2); return 0;
                    case ID_BTN_HK_RESET: BeginCaptureHotkey(3); return 0;

                    case ID_CHK_AUTOSTART:
                        cfg_.startWithWindows = chk(id);
                        SetStartWithWindows(cfg_.startWithWindows);
                        if (cfg_.startWithWindows && cfg_.startElevatedTask) {
                            cfg_.startElevatedTask = false;
                            SetElevatedTaskAutostart(false);
                            PopulateFromConfig();
                        }
                        NotifyChanged(false);
                        return 0;

                    case ID_CHK_AUTOSTART_ELEV: {
                        bool want = chk(id);
                        if (SetElevatedTaskAutostart(want)) {
                            cfg_.startElevatedTask = want;
                            if (want) cfg_.startWithWindows = false;
                        } else {
                            MessageBoxW(hwnd, L"Nie udalo sie skonfigurowac zadania Harmonogramu Zadan (wymagana zgoda UAC).",
                                        L"Autostart bez UAC", MB_OK | MB_ICONWARNING);
                        }
                        PopulateFromConfig();
                        NotifyChanged(false);
                        return 0;
                    }

                    case ID_BTN_COPY_BENCH:
                        if (onCopyBenchmark_) onCopyBenchmark_();
                        return 0;

                    case ID_BTN_CHECK_UPDATE:
                        SetDlgItemTextW(hwnd, ID_LBL_UPDATE_STATUS, L"Sprawdzanie GitHub Releases...");
                        if (onCheckUpdate_) onCheckUpdate_();
                        return 0;

                    case ID_BTN_RESET_DEFAULTS:
                        cfg_ = AppConfig{};
                        cfg_.startWithWindows = IsStartWithWindowsEnabled();
                        cfg_.startElevatedTask = IsElevatedTaskAutostartEnabled();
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
