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

constexpr uint32_t kQuickPalette[8] = {
    0xF8FAFC, // Bialy
    0x26B04A, // Zielony GPU
    0x1E90E8, // Niebieski CPU
    0xD69090, // Rozowy FPS
    0xF5E02E, // Zolty wartosci
    0xF5841A, // Pomaranczowy RTSS
    0x34D399, // Szmaragd
    0x38BDF8  // Cyjan
};

enum CtrlId : int {
    ID_TAB_APPEARANCE = 1001,
    ID_TAB_BUILDER,
    ID_TAB_METRICS,
    ID_TAB_POSITION,
    ID_TAB_HOTKEYS,

    // Tab 0: Appearance & Fonts
    ID_CMB_THEME = 1101,
    ID_CMB_LAYOUT,
    ID_CMB_VIEWMODE,
    ID_BTN_QUICK_RTSS,
    ID_BTN_QUICK_HWLIST,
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

    // Tab 1: Kreator HUD (Drag & Drop Builder)
    ID_BTN_B_TPL_HW = 1601,
    ID_BTN_B_TPL_BAR,
    ID_BTN_B_TPL_RTSS,
    ID_BTN_B_ACTIVATE,
    ID_BTN_B_ADD_METRIC,
    ID_BTN_B_ADD_SPACER,
    ID_BTN_B_ADD_CAT,
    ID_BTN_B_DUP,
    ID_BTN_B_DEL,
    ID_CMB_B_KIND,
    ID_CMB_B_LBLMODE,
    ID_EDT_B_CUSTOMLBL,
    ID_CHK_B_SAMEROW,
    ID_BTN_B_LBLCOLOR,
    ID_BTN_B_VALCOLOR,
    ID_CHK_B_DYNVAL,
    ID_BTN_B_SWATCH_L0 = 1630, // 8 quick swatches for label color (1630..1637)
    ID_BTN_B_SWATCH_V0 = 1640, // 8 quick swatches for value color (1640..1647)

    // Tab 2: Metrics & Profiles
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

    // Tab 3: Position & Alerts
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

    // Tab 4: Hotkeys & System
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

bool PickColorDialog(HWND owner, uint32_t& inOutRgb) {
    static COLORREF custom[16] = {
        RGB(248, 250, 252), RGB(38, 176, 74), RGB(30, 144, 232), RGB(214, 144, 144),
        RGB(245, 224, 46), RGB(245, 132, 26), RGB(52, 211, 153), RGB(56, 189, 248),
        RGB(251, 76, 86), RGB(168, 85, 247), RGB(244, 114, 182), RGB(148, 163, 184)
    };
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.lpCustColors = custom;
    cc.rgbResult = RgbToColorRef(inOutRgb);
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) {
        inOutRgb = (static_cast<uint32_t>(GetRValue(cc.rgbResult)) << 16) |
                   (static_cast<uint32_t>(GetGValue(cc.rgbResult)) << 8) |
                   static_cast<uint32_t>(GetBValue(cc.rgbResult));
        return true;
    }
    return false;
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
                          OnCopyBenchmarkFn onCopyBenchmark,
                          int initialTab) {
    cfg_ = currentCfg;
    if (cfg_.customItems.empty()) cfg_.customItems = MakeBuilderPresetHardwareList();
    hwInfo_ = hwInfo;
    onChange_ = std::move(onChange);
    onCheckUpdate_ = std::move(onCheckUpdate);
    onCopyBenchmark_ = std::move(onCopyBenchmark);

    if (IsOpen()) {
        PopulateFromConfig();
        SwitchTab(initialTab);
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

    constexpr int W = 796, H = 640;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"Island Performance HUD v" HUD_VERSION_STR_W L" — Studio Ustawien",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                            sx, sy, W, H, nullptr, nullptr, hInst_, this);
    if (!hwnd_) return;

    SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon));
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smIcon));
    ApplyDarkTitlebar(hwnd_);
    CreateControls();
    PopulateFromConfig();
    SwitchTab(initialTab);
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
}

void SettingsWindow::Close() {
    builderList_.Destroy();
    builderPreview_.Destroy();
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

    // Quick color swatch buttons in Builder Inspector!
    if ((id >= ID_BTN_B_SWATCH_L0 && id < ID_BTN_B_SWATCH_L0 + 8) ||
        (id >= ID_BTN_B_SWATCH_V0 && id < ID_BTN_B_SWATCH_V0 + 8)) {
        int idx = (id >= ID_BTN_B_SWATCH_V0) ? (id - ID_BTN_B_SWATCH_V0) : (id - ID_BTN_B_SWATCH_L0);
        HBRUSH sb = CreateSolidBrush(RgbToColorRef(kQuickPalette[idx]));
        HPEN sp = CreatePen(PS_SOLID, 1, RGB(240, 244, 248));
        HGDIOBJ ob = SelectObject(hdc, sb);
        HGDIOBJ op = SelectObject(hdc, sp);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(sb);
        DeleteObject(sp);
        return;
    }

    // Color picker buttons with live color preview square
    if (id == ID_BTN_B_LBLCOLOR || id == ID_BTN_B_VALCOLOR) {
        int sel = builderList_.GetSelected();
        uint32_t col = 0xFFFFFF;
        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
            col = (id == ID_BTN_B_LBLCOLOR) ? cfg_.customItems[sel].labelColorRgb : cfg_.customItems[sel].valueColorRgb;
        }
        HBRUSH br = CreateSolidBrush(kColBtn);
        HPEN pen = CreatePen(PS_SOLID, 1, kColBorder);
        SelectObject(hdc, br);
        SelectObject(hdc, pen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
        DeleteObject(br);
        DeleteObject(pen);

        HBRUSH sw = CreateSolidBrush(RgbToColorRef(col));
        HPEN swp = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
        SelectObject(hdc, sw);
        SelectObject(hdc, swp);
        RoundRect(hdc, rc.left + 6, rc.top + 5, rc.left + 22, rc.bottom - 5, 4, 4);
        DeleteObject(sw);
        DeleteObject(swp);

        wchar_t txt[64] = {};
        GetWindowTextW(dis->hwndItem, txt, 64);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, kColText);
        SelectObject(hdc, fontSmall_);
        RECT tr{rc.left + 26, rc.top, rc.right - 4, rc.bottom};
        DrawTextW(hdc, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    bool isTab = (id >= ID_TAB_APPEARANCE && id <= ID_TAB_HOTKEYS);
    bool isActiveTab = isTab && ((id - ID_TAB_APPEARANCE) == activeTab_);
    bool isPrimary = (id == ID_BTN_CLOSE || id == ID_BTN_QUICK_HWLIST || id == ID_BTN_B_ACTIVATE);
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
        if (tab >= 0 && tab < 5) tabControls_[tab].push_back(h);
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

    auto mkEdit = [&](int tab, int id, const wchar_t* text, int x, int y, int w, int h) {
        HWND e = add(tab, CreateWindowExW(0, L"EDIT", text,
                                          WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                                          x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr));
        SetWindowTheme(e, L"DarkMode_Explorer", nullptr);
        return e;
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
    mkLabel(-1, hwBanner.c_str(), 18, 12, 745, 20, ID_LBL_HWINFO, fontSmall_);

    // 5 Top Tabs
    mkBtn(-1, ID_TAB_APPEARANCE, L"Wyglad i Czcionki", 18,  38, 144, 32);
    mkBtn(-1, ID_TAB_BUILDER,    L"★ Kreator HUD",     168, 38, 144, 32);
    mkBtn(-1, ID_TAB_METRICS,    L"Metryki i Profile", 318, 38, 144, 32);
    mkBtn(-1, ID_TAB_POSITION,   L"Pozycja i Alerty",  468, 38, 144, 32);
    mkBtn(-1, ID_TAB_HOTKEYS,    L"Skroty i System",   618, 38, 144, 32);

    // =========================================================================
    // TAB 0: WYGLAD & CZCIONKI
    // =========================================================================
    int y = 84;
    mkLabel(0, L"Motyw UI:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbTheme = mkCombo(0, ID_CMB_THEME, 145, y, 240, 200);
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic OLED (Domyslny)"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Frosted Glass"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Cyber Neon"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Minimal Stealth"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamic Island Sync"));
    SendMessageW(cmbTheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic RTSS (Afterburner)"));

    mkLabel(0, L"Tryb:", 405, y + 3, 45, 22, 0, fontBold_);
    HWND cmbView = mkCombo(0, ID_CMB_VIEWMODE, 455, y, 305, 120);
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Mini-pigulka"));
    SendMessageW(cmbView, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Rozszerzony"));

    y += 36;
    mkLabel(0, L"Uklad HUD:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbLay = mkCombo(0, ID_CMB_LAYOUT, 145, y, 240, 200);
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pigulka 1-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Karta 2-wierszowa"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Pionowy pasek"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic OSD (Tabela RTSS)"));
    SendMessageW(cmbLay, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"★ Kreator (Wlasny uklad)"));

    mkBtn(0, ID_BTN_QUICK_HWLIST, L"1-klik: Lista podzespolow", 405, y - 1, 180, 27);
    mkBtn(0, ID_BTN_QUICK_RTSS,   L"1-klik: Classic RTSS",      593, y - 1, 167, 27);

    y += 36;
    mkLabel(0, L"Kolorystyka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbCol = mkCombo(0, ID_CMB_COLORMODE, 145, y, 360, 160);
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dynamiczna (Wydajnosc i Temp)"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Staly kolor akcentu"));
    SendMessageW(cmbCol, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Sync z Dynamic Island"));
    mkBtn(0, ID_BTN_PICKCOLOR, L"Wybierz kolor akcentu...", 520, y - 1, 240, 27);

    y += 36;
    mkLabel(0, L"Czcionka:", 20, y + 3, 120, 22, 0, fontBold_);
    HWND cmbFont = mkCombo(0, ID_CMB_FONT, 145, y, 360, 260);
    for (const auto& f : installedFonts_) SendMessageW(cmbFont, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(f.c_str()));
    HWND cmbWt = mkCombo(0, ID_CMB_WEIGHT, 520, y, 240, 160);
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Regular (400)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Medium (500)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"SemiBold (600)"));
    SendMessageW(cmbWt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Bold (700)"));

    y += 36;
    mkLabel(0, L"Skala wykresu FT:", 20, y + 3, 125, 22);
    HWND cmbFt = mkCombo(0, ID_CMB_FTSCALES, 145, y, 220, 160);
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto (dynamiczna)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-16.6 ms (60+ FPS)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-33.3 ms (30+ FPS)"));
    SendMessageW(cmbFt, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"0-50 ms (szeroka)"));

    mkLabel(0, L"Odswiezanie HUD (VRR):", 385, y + 3, 160, 22);
    HWND cmbHz = mkCombo(0, ID_CMB_HUDHZ, 550, y, 210, 160);
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"2 Hz (Eko / RTSS)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"5 Hz (Niskie)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"15 Hz (Balans)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"30 Hz (Zalecane)"));
    SendMessageW(cmbHz, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"60 Hz (Ultra plynny)"));

    y += 40;
    mkLabel(0, L"Skala HUD:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_SCALE, 145, y, 520, 70, 180);
    mkLabel(0, L"100%", 680, y + 2, 80, 22, ID_LBL_SCALE);

    y += 32;
    mkLabel(0, L"Krycie tla:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_OPACITY, 145, y, 520, 0, 100);
    mkLabel(0, L"88%", 680, y + 2, 80, 22, ID_LBL_OPACITY);

    y += 32;
    mkLabel(0, L"Zaokraglenie:", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_RADIUS, 145, y, 520, 0, 28);
    mkLabel(0, L"18 px", 680, y + 2, 80, 22, ID_LBL_RADIUS);

    y += 32;
    mkLabel(0, L"Jasnosc (HDR):", 20, y + 2, 120, 22);
    mkSlider(0, ID_SLD_BRIGHT, 145, y, 520, 35, 100);
    mkLabel(0, L"100%", 680, y + 2, 80, 22, ID_LBL_BRIGHT);

    y += 38;
    mkCheck(0, ID_CHK_RTSSLBL,  L"Podpisy kolumn (Classic RTSS)", 20,  y, 240, 24);
    mkCheck(0, ID_CHK_OLED,     L"Ochrona OLED (Pixel-Shift)",    280, y, 230, 24);
    mkCheck(0, ID_CHK_GLOW,     L"Poswiata (Glow)",               530, y, 180, 24);

    y += 30;
    mkCheck(0, ID_CHK_DIVIDERS, L"Separatory",                    20,  y, 180, 24);
    mkCheck(0, ID_CHK_LABELS,   L"Etykiety (GPU/CPU)",            280, y, 200, 24);
    mkCheck(0, ID_CHK_UNITS,    L"Jednostki (°C/W/MHz/MB)",       530, y, 220, 24);

    // =========================================================================
    // TAB 1: KREATOR HUD (DRAG-AND-DROP STUDIO + LIVE PREVIEW)
    // =========================================================================
    mkBtn(1, ID_BTN_B_TPL_HW,   L"Szablon: Lista podzespolow", 18,  80, 186, 27);
    mkBtn(1, ID_BTN_B_TPL_BAR,  L"Szablon: Pasek 1-liniowy",   210, 80, 170, 27);
    mkBtn(1, ID_BTN_B_TPL_RTSS, L"Szablon: RTSS + Wykres",     386, 80, 168, 27);
    mkBtn(1, ID_BTN_B_ACTIVATE, L"Aktywuj uklad Kreatora",     560, 80, 202, 27);

    mkLabel(1, L"Przeciagnij elementy mysza (≡) aby zmienic kolejnosc • kliknij [✓] aby wlaczyc/wylaczyc:", 18, 111, 350, 18, 0, fontSmall_);

    // Left: Interactive Drag-and-Drop List
    builderList_.Create(hInst_, hwnd_, 18, 132, 344, 368, &cfg_, &hwInfo_,
        [this](int sel, bool modified) {
            (void)sel;
            PopulateBuilderInspector();
            if (modified) {
                cfg_.layout = LayoutStyle::CustomBuilder;
                builderPreview_.Invalidate();
                NotifyChanged(false);
            }
        });
    tabControls_[1].push_back(builderList_.GetHwnd());

    // Buttons under Drag-and-Drop List
    mkBtn(1, ID_BTN_B_ADD_METRIC, L"+ Metryka",   18,  506, 76, 27);
    mkBtn(1, ID_BTN_B_ADD_SPACER, L"+ Odstep",    99,  506, 70, 27);
    mkBtn(1, ID_BTN_B_ADD_CAT,    L"+ Kategoria", 174, 506, 80, 27);
    mkBtn(1, ID_BTN_B_DUP,        L"Kopia",       259, 506, 50, 27);
    mkBtn(1, ID_BTN_B_DEL,        L"Usun",        313, 506, 49, 27);

    // Top-Right: Live Visual Preview Canvas!
    builderPreview_.Create(hInst_, hwnd_, 374, 114, 388, 224, &cfg_, &hwInfo_);
    tabControls_[1].push_back(builderPreview_.GetHwnd());

    // Bottom-Right: Selected Item Inspector
    int ix = 374, iy = 346;
    mkLabel(1, L"EDYCJA ZAZNACZONEGO ELEMENTU", ix, iy, 380, 18, 0, fontBold_);

    iy += 22;
    mkLabel(1, L"Metryka:", ix, iy + 3, 82, 20);
    HWND cmbBK = mkCombo(1, ID_CMB_B_KIND, ix + 86, iy, 302, 260);
    for (int k = 0; k <= static_cast<int>(MetricKind::CategoryHeader); ++k) {
        SendMessageW(cmbBK, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(GetMetricFriendlyName(static_cast<MetricKind>(k)).c_str()));
    }

    iy += 31;
    mkLabel(1, L"Tryb nazwy:", ix, iy + 3, 82, 20);
    HWND cmbBL = mkCombo(1, ID_CMB_B_LBLMODE, ix + 86, iy, 165, 160);
    SendMessageW(cmbBL, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Domyslna"));
    SendMessageW(cmbBL, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Nazwa podzespolu"));
    SendMessageW(cmbBL, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Wlasna nazwa"));
    SendMessageW(cmbBL, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Ukryj nazwe"));
    mkEdit(1, ID_EDT_B_CUSTOMLBL, L"", ix + 258, iy, 130, 24);

    iy += 30;
    mkCheck(1, ID_CHK_B_SAMEROW, L"W tej samej linii co poprzedni (→)", ix, iy, 232, 22);
    mkCheck(1, ID_CHK_B_DYNVAL,  L"Dynamiczny kolor",                   ix + 238, iy, 150, 22);

    iy += 28;
    mkLabel(1, L"Kolor nazwy:", ix, iy + 4, 86, 20, 0, fontSmall_);
    mkBtn(1, ID_BTN_B_LBLCOLOR, L"Wybierz...", ix + 86, iy, 96, 24);
    for (int i = 0; i < 8; ++i) {
        mkBtn(1, ID_BTN_B_SWATCH_L0 + i, L"", ix + 188 + i * 25, iy + 1, 21, 22);
    }

    iy += 30;
    mkLabel(1, L"Kolor wart.:", ix, iy + 4, 86, 20, 0, fontSmall_);
    mkBtn(1, ID_BTN_B_VALCOLOR, L"Wybierz...", ix + 86, iy, 96, 24);
    for (int i = 0; i < 8; ++i) {
        mkBtn(1, ID_BTN_B_SWATCH_V0 + i, L"", ix + 188 + i * 25, iy + 1, 21, 22);
    }

    // =========================================================================
    // TAB 2: METRYKI & PROFILE
    // =========================================================================
    y = 84;
    mkLabel(2, L"Profile:", 20, y + 4, 62, 22, 0, fontBold_);
    mkBtn(2, ID_BTN_PRESET_COMP, L"Competitive",       88,  y, 150, 27);
    mkBtn(2, ID_BTN_PRESET_GAME, L"Gaming (Zalecany)", 246, y, 165, 27);
    mkBtn(2, ID_BTN_PRESET_RTSS, L"Classic RTSS",      419, y, 165, 27);
    mkBtn(2, ID_BTN_PRESET_ALL,  L"Pelna telemetria",  592, y, 168, 27);

    y += 40;
    mkLabel(2, L"KLATKI I CZAS (ETW)",    20,  y, 230, 20, 0, fontBold_);
    mkLabel(2, L"KARTA GRAFICZNA (GPU)",  270, y, 230, 20, 0, fontBold_);
    mkLabel(2, L"CPU, RAM I SYSTEM",      520, y, 230, 20, 0, fontBold_);

    y += 28;
    int step = 29;
    mkCheck(2, ID_CHK_M_FPS,        L"FPS (biezace)",        20, y + step * 0, 220, 24);
    mkCheck(2, ID_CHK_M_AVGFPS,     L"Srednie FPS (Avg)",    20, y + step * 1, 220, 24);
    mkCheck(2, ID_CHK_M_1LOW,       L"1% Low FPS",           20, y + step * 2, 220, 24);
    mkCheck(2, ID_CHK_M_01LOW,      L"0.1% Low FPS",         20, y + step * 3, 220, 24);
    mkCheck(2, ID_CHK_M_FT,         L"Frametime (ms)",       20, y + step * 4, 220, 24);
    mkCheck(2, ID_CHK_M_GRAPH,      L"Wykres Frametime",     20, y + step * 5, 220, 24);
    mkCheck(2, ID_CHK_M_PROC,       L"Nazwa aktywnej gry",   20, y + step * 6, 220, 24);
    mkCheck(2, ID_CHK_M_CLOCK,      L"Zegar (HH:MM)",        20, y + step * 7, 220, 24);
    mkCheck(2, ID_CHK_M_SESSION,    L"Czas sesji gry",       20, y + step * 8, 220, 24);

    mkCheck(2, ID_CHK_M_GPUTEMP,    L"Temperatura GPU (°C)", 270, y + step * 0, 220, 24);
    mkCheck(2, ID_CHK_M_GPUHOT,     L"Hotspot GPU (°C)",     270, y + step * 1, 220, 24);
    mkCheck(2, ID_CHK_M_GPUUSE,     L"Obciazenie GPU (%)",   270, y + step * 2, 220, 24);
    mkCheck(2, ID_CHK_M_GPUCLK,     L"Taktowanie GPU (MHz)", 270, y + step * 3, 220, 24);
    mkCheck(2, ID_CHK_M_GPUPWR,     L"Pobor mocy GPU (W)",   270, y + step * 4, 220, 24);
    mkCheck(2, ID_CHK_M_GPUVRAM,    L"VRAM (GB / MB+MCLK)",  270, y + step * 5, 220, 24);
    mkCheck(2, ID_CHK_M_GPUFAN,     L"Wentylator GPU (%)",   270, y + step * 6, 220, 24);

    mkCheck(2, ID_CHK_M_CPUTEMP,    L"Temperatura CPU (°C)", 520, y + step * 0, 220, 24);
    mkCheck(2, ID_CHK_M_CPUUSE,     L"Obciazenie CPU (%)",   520, y + step * 1, 220, 24);
    mkCheck(2, ID_CHK_M_CPUCLK,     L"Taktowanie CPU (MHz)", 520, y + step * 2, 220, 24);
    mkCheck(2, ID_CHK_M_CPUPWR,     L"Pobor mocy CPU (W)",   520, y + step * 3, 220, 24);
    mkCheck(2, ID_CHK_M_RAM,        L"Pamiec RAM (GB/MB)",   520, y + step * 4, 220, 24);
    mkCheck(2, ID_CHK_M_BOTTLENECK, L"Wskaznik GPU/CPU-LIM", 520, y + step * 5, 220, 24);
    mkCheck(2, ID_CHK_M_BATTERY,    L"Bateria laptopa (%)",  520, y + step * 6, 220, 24);

    int py = y + step * 9 + 18;
    mkBtn(2, ID_BTN_EXPORT_PROF, L"Eksportuj caly profil + Kreator do schowka (JSON)", 20,  py, 360, 30);
    mkBtn(2, ID_BTN_IMPORT_PROF, L"Importuj profil ze schowka (JSON)",                 396, py, 364, 30);

    // =========================================================================
    // TAB 3: POZYCJA & ALERTY
    // =========================================================================
    y = 84;
    mkLabel(3, L"Pozycja:", 20, y + 3, 72, 22, 0, fontBold_);
    HWND cmbAnc = mkCombo(3, ID_CMB_ANCHOR, 95, y, 200, 200);
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Gora — Prawo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Lewo"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Srodek"));
    SendMessageW(cmbAnc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dol — Prawo"));

    mkLabel(3, L"Monitor:", 315, y + 3, 62, 22, 0, fontBold_);
    HWND cmbMon = mkCombo(3, ID_CMB_MONITOR, 382, y, 230, 160);
    for (const auto& ml : monitorLabels_) SendMessageW(cmbMon, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ml.c_str()));
    mkBtn(3, ID_BTN_RESET_POS, L"Reset pozycji", 626, y - 1, 134, 27);

    y += 34;
    mkLabel(3, L"Wskazowka: przytrzymaj Alt i przeciagnij HUD mysza w dowolne miejsce (z przyciaganiem do krawedzi).", 20, y, 730, 20, 0, fontSmall_);

    y += 26;
    mkCheck(3, ID_CHK_AUTOHIDE, L"Tryb 'Tylko w grach' — automatycznie ukrywaj HUD na pulpicie i w przegladarkach", 20, y, 700, 24);

    y += 34;
    mkLabel(3, L"Margines poziomy X:", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_MARGINX, 180, y, 485, 0, 260);
    mkLabel(3, L"18 px", 680, y + 2, 80, 22, ID_LBL_MARGINX);

    y += 32;
    mkLabel(3, L"Margines pionowy Y:", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_MARGINY, 180, y, 485, 0, 260);
    mkLabel(3, L"18 px", 680, y + 2, 80, 22, ID_LBL_MARGINY);

    y += 38;
    mkLabel(3, L"PROGI KOLOROW DYNAMICZNYCH (CIEPLO / ALERT)", 20, y, 460, 22, 0, fontBold_);

    y += 28;
    mkLabel(3, L"GPU Cieplo (°C):", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_GPUWARN, 180, y, 485, 50, 90);
    mkLabel(3, L"70 °C", 680, y + 2, 80, 22, ID_LBL_GPUWARN);

    y += 30;
    mkLabel(3, L"GPU Alert (°C):", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_GPUCRIT, 180, y, 485, 60, 100);
    mkLabel(3, L"82 °C", 680, y + 2, 80, 22, ID_LBL_GPUCRIT);

    y += 30;
    mkLabel(3, L"CPU Cieplo (°C):", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_CPUWARN, 180, y, 485, 55, 95);
    mkLabel(3, L"75 °C", 680, y + 2, 80, 22, ID_LBL_CPUWARN);

    y += 30;
    mkLabel(3, L"CPU Alert (°C):", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_CPUCRIT, 180, y, 485, 65, 105);
    mkLabel(3, L"88 °C", 680, y + 2, 80, 22, ID_LBL_CPUCRIT);

    y += 30;
    mkLabel(3, L"Alert niskiego FPS:", 20, y + 2, 155, 22);
    mkSlider(3, ID_SLD_FPSWARN, 180, y, 485, 20, 144);
    mkLabel(3, L"60 FPS", 680, y + 2, 80, 22, ID_LBL_FPSWARN);

    y += 36;
    mkLabel(3, L"Odswiezanie czujnikow:", 20, y + 3, 155, 22);
    HWND cmbPoll = mkCombo(3, ID_CMB_POLL, 180, y, 220, 140);
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"250 ms (Szybkie)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"500 ms (Zalecane)"));
    SendMessageW(cmbPoll, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"1000 ms (Eko)"));

    // =========================================================================
    // TAB 4: SKROTY & SYSTEM
    // =========================================================================
    y = 86;
    mkLabel(4, L"Kliknij przycisk skrotu i wcisnij kombinacje (Delete lub Backspace wylacza dany skrot):", 20, y, 730, 22, 0, fontSmall_);

    y += 32;
    mkLabel(4, L"Pokaz / Ukryj HUD:", 20, y + 5, 290, 22, 0, fontBold_);
    mkBtn(4, ID_BTN_HK_VIS, L"Alt+F9", 320, y, 240, 28);

    y += 40;
    mkLabel(4, L"Przelacz tryb (Mini / Rozszerzony):", 20, y + 5, 290, 22, 0, fontBold_);
    mkBtn(4, ID_BTN_HK_MODE, L"Alt+F10", 320, y, 240, 28);

    y += 40;
    mkLabel(4, L"Zmien pozycje na ekranie:", 20, y + 5, 290, 22, 0, fontBold_);
    mkBtn(4, ID_BTN_HK_POS, L"Alt+F11", 320, y, 240, 28);

    y += 40;
    mkLabel(4, L"Resetuj statystyki (Avg / 1% / 0.1%):", 20, y + 5, 290, 22, 0, fontBold_);
    mkBtn(4, ID_BTN_HK_RESET, L"Alt+F12", 320, y, 240, 28);

    y += 50;
    mkCheck(4, ID_CHK_AUTOSTART,      L"Autostart z Windows (zwykly — bez uprawnien Admin)", 20, y, 650, 24);
    y += 30;
    mkCheck(4, ID_CHK_AUTOSTART_ELEV, L"Autostart bez UAC (Harmonogram Zadan — pelna temp. i moc CPU PawnIO po restarcie!)", 20, y, 720, 24);

    y += 42;
    mkBtn(4, ID_BTN_COPY_BENCH,   L"Kopiuj podsumowanie benchmarku (Discord)", 20,  y, 360, 30);
    mkBtn(4, ID_BTN_CHECK_UPDATE, L"Sprawdz aktualizacje (GitHub)",           396, y, 364, 30);

    y += 40;
    std::wstring initUpd = updateStatusText_.empty() ? L"Wersja: v" HUD_VERSION_STR_W L" (Pietereq/island-perf-hud)" : updateStatusText_;
    mkLabel(4, initUpd.c_str(), 20, y, 730, 20, ID_LBL_UPDATE_STATUS, fontSmall_);

    y += 28;
    std::wstring statusInfo = L"Status ETW: " +
        std::wstring(hwInfo_.etwAvailable ? L"AKTYWNY (bez DLL injection, Riot Vanguard-safe)"
                                          : L"NIEDOSTEPNY (uruchom jako Admin lub dodaj konto do 'Performance Log Users')") +
        L"\r\nZrodlo temp. CPU: " + (hwInfo_.cpuTempSource.empty() ? L"Brak" : hwInfo_.cpuTempSource) +
        L"  |  Uprawnienia: " + (IsProcessElevated() ? L"Administrator" : L"Standardowe");
    mkLabel(4, statusInfo.c_str(), 20, y, 730, 44, 0, fontSmall_);

    // Footer
    mkBtn(-1, ID_BTN_RESET_DEFAULTS, L"Przywroc domyslne", 18,  550, 180, 36);
    mkBtn(-1, ID_BTN_CLOSE,          L"Zapisz i zamknij",  582, 550, 180, 36);
}

void SettingsWindow::SwitchTab(int tabIdx) {
    activeTab_ = std::clamp(tabIdx, 0, 4);
    for (int t = 0; t < 5; ++t) {
        int show = (t == activeTab_) ? SW_SHOW : SW_HIDE;
        for (HWND h : tabControls_[t]) ShowWindow(h, show);
    }
    for (int t = 0; t < 5; ++t) {
        HWND btn = GetDlgItem(hwnd_, ID_TAB_APPEARANCE + t);
        if (btn) InvalidateRect(btn, nullptr, TRUE);
    }
    if (activeTab_ == 1) {
        PopulateBuilderInspector();
        builderList_.Invalidate();
        builderPreview_.Invalidate();
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void SettingsWindow::PopulateBuilderInspector() {
    if (!hwnd_) return;
    syncingInspector_ = true;
    int sel = builderList_.GetSelected();
    bool valid = (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size()));

    EnableWindow(GetDlgItem(hwnd_, ID_CMB_B_KIND), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_CMB_B_LBLMODE), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_EDT_B_CUSTOMLBL), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_CHK_B_SAMEROW), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_CHK_B_DYNVAL), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_BTN_B_LBLCOLOR), valid);
    EnableWindow(GetDlgItem(hwnd_, ID_BTN_B_VALCOLOR), valid);

    if (valid) {
        const auto& it = cfg_.customItems[sel];
        SendDlgItemMessageW(hwnd_, ID_CMB_B_KIND, CB_SETCURSEL, static_cast<int>(it.kind), 0);
        SendDlgItemMessageW(hwnd_, ID_CMB_B_LBLMODE, CB_SETCURSEL, static_cast<int>(it.labelMode), 0);
        SetDlgItemTextW(hwnd_, ID_EDT_B_CUSTOMLBL, it.customLabel.c_str());
        CheckDlgButton(hwnd_, ID_CHK_B_SAMEROW, it.sameRowAsPrev ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hwnd_, ID_CHK_B_DYNVAL, it.dynamicValueColor ? BST_CHECKED : BST_UNCHECKED);

        bool canEditText = (it.labelMode == LabelMode::Custom || it.kind == MetricKind::CategoryHeader);
        EnableWindow(GetDlgItem(hwnd_, ID_EDT_B_CUSTOMLBL), canEditText);
        InvalidateRect(GetDlgItem(hwnd_, ID_BTN_B_LBLCOLOR), nullptr, TRUE);
        InvalidateRect(GetDlgItem(hwnd_, ID_BTN_B_VALCOLOR), nullptr, TRUE);
    }
    syncingInspector_ = false;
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

    // Tab 1: Builder
    builderList_.SetSelected(std::min(builderList_.GetSelected(), std::max(0, static_cast<int>(cfg_.customItems.size()) - 1)));
    PopulateBuilderInspector();
    builderPreview_.Invalidate();

    // Tab 2: Metrics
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

    // Tab 3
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

    // Tab 4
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
    if (presetId == 0) { // Competitive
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
    } else if (presetId == 2) { // Classic RTSS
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
    } else if (presetId == 4) { // Hardware List (Screenshot style!)
        cfg_.theme = UiTheme::ClassicRtss;
        cfg_.layout = LayoutStyle::CustomBuilder;
        cfg_.viewMode = ViewMode::Extended;
        cfg_.fontFamily = L"Segoe UI";
        cfg_.fontWeight = 700;
        cfg_.bgOpacity = 0.0f;
        cfg_.cornerRadius = 8.0f;
        cfg_.customItems = MakeBuilderPresetHardwareList();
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
                    builderPreview_.Invalidate();
                    break;
                case ID_SLD_RADIUS:
                    cfg_.cornerRadius = static_cast<float>(pos);
                    SetDlgItemTextW(hwnd, ID_LBL_RADIUS, (std::to_wstring(pos) + L" px").c_str());
                    builderPreview_.Invalidate();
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

            // Live edit custom label text in Builder Inspector
            if (id == ID_EDT_B_CUSTOMLBL && code == EN_CHANGE && !syncingInspector_) {
                int sel = builderList_.GetSelected();
                if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                    wchar_t buf[128] = {};
                    GetDlgItemTextW(hwnd, ID_EDT_B_CUSTOMLBL, buf, 128);
                    cfg_.customItems[sel].customLabel = buf;
                    cfg_.layout = LayoutStyle::CustomBuilder;
                    builderList_.Invalidate();
                    builderPreview_.Invalidate();
                    NotifyChanged(false);
                }
                return 0;
            }

            if (code == CBN_SELCHANGE) {
                int sel = static_cast<int>(SendDlgItemMessageW(hwnd, id, CB_GETCURSEL, 0, 0));
                if (sel < 0) break;

                // Builder inspector combos
                if (id == ID_CMB_B_KIND || id == ID_CMB_B_LBLMODE) {
                    if (syncingInspector_) return 0;
                    int idx = builderList_.GetSelected();
                    if (idx >= 0 && idx < static_cast<int>(cfg_.customItems.size())) {
                        auto& it = cfg_.customItems[idx];
                        if (id == ID_CMB_B_KIND) {
                            it.kind = static_cast<MetricKind>(sel);
                            if (it.kind == MetricKind::CategoryHeader && it.customLabel.empty()) {
                                it.customLabel = L"MOJA KATEGORIA";
                                it.labelMode = LabelMode::Custom;
                            }
                        } else {
                            it.labelMode = static_cast<LabelMode>(sel);
                            if (it.labelMode == LabelMode::Custom && it.customLabel.empty()) {
                                it.customLabel = GetMetricDefaultLabel(it.kind);
                            }
                        }
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        PopulateBuilderInspector();
                        builderList_.Invalidate();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                    }
                    return 0;
                }

                switch (id) {
                    case ID_CMB_THEME: cfg_.theme = static_cast<UiTheme>(sel); builderPreview_.Invalidate(); break;
                    case ID_CMB_LAYOUT: cfg_.layout = static_cast<LayoutStyle>(sel); break;
                    case ID_CMB_VIEWMODE: cfg_.viewMode = static_cast<ViewMode>(sel); break;
                    case ID_CMB_COLORMODE: cfg_.colorMode = static_cast<ColorMode>(sel); break;
                    case ID_CMB_FONT:
                        if (sel < static_cast<int>(installedFonts_.size())) {
                            cfg_.fontFamily = installedFonts_[sel];
                            builderPreview_.Invalidate();
                        }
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

                // Quick color swatches in Builder Inspector
                if (id >= ID_BTN_B_SWATCH_L0 && id < ID_BTN_B_SWATCH_L0 + 8) {
                    int idx = builderList_.GetSelected();
                    if (idx >= 0 && idx < static_cast<int>(cfg_.customItems.size())) {
                        cfg_.customItems[idx].labelColorRgb = kQuickPalette[id - ID_BTN_B_SWATCH_L0];
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        PopulateBuilderInspector();
                        builderList_.Invalidate();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                    }
                    return 0;
                }
                if (id >= ID_BTN_B_SWATCH_V0 && id < ID_BTN_B_SWATCH_V0 + 8) {
                    int idx = builderList_.GetSelected();
                    if (idx >= 0 && idx < static_cast<int>(cfg_.customItems.size())) {
                        cfg_.customItems[idx].valueColorRgb = kQuickPalette[id - ID_BTN_B_SWATCH_V0];
                        cfg_.customItems[idx].dynamicValueColor = false;
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        PopulateBuilderInspector();
                        builderList_.Invalidate();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                    }
                    return 0;
                }

                switch (id) {
                    case ID_BTN_QUICK_RTSS:   ApplyPreset(2); return 0;
                    case ID_BTN_QUICK_HWLIST: ApplyPreset(4); return 0;

                    // Builder template & list controls
                    case ID_BTN_B_TPL_HW:
                        ApplyPreset(4);
                        return 0;
                    case ID_BTN_B_TPL_BAR:
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        cfg_.theme = UiTheme::DynamicOled;
                        cfg_.bgOpacity = 0.88f;
                        cfg_.cornerRadius = 18.0f;
                        cfg_.customItems = MakeBuilderPresetInlineBar();
                        PopulateFromConfig();
                        NotifyChanged(false);
                        return 0;
                    case ID_BTN_B_TPL_RTSS:
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        cfg_.theme = UiTheme::ClassicRtss;
                        cfg_.bgOpacity = 0.15f;
                        cfg_.cornerRadius = 8.0f;
                        cfg_.customItems = MakeBuilderPresetRtssFull();
                        PopulateFromConfig();
                        NotifyChanged(false);
                        return 0;
                    case ID_BTN_B_ACTIVATE:
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        PopulateFromConfig();
                        NotifyChanged(false);
                        return 0;

                    case ID_BTN_B_ADD_METRIC: {
                        CustomHudItem item{MetricKind::GpuPower, true, false, LabelMode::Default, L"", 0x26B04A, 0xF5E02E, false};
                        int pos = std::clamp(builderList_.GetSelected() + 1, 0, static_cast<int>(cfg_.customItems.size()));
                        cfg_.customItems.insert(cfg_.customItems.begin() + pos, item);
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        builderList_.SetSelected(pos);
                        PopulateBuilderInspector();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                        return 0;
                    }
                    case ID_BTN_B_ADD_SPACER: {
                        CustomHudItem item{MetricKind::Spacer, true, false, LabelMode::Hidden, L"", 0xFFFFFF, 0xFFFFFF, false};
                        int pos = std::clamp(builderList_.GetSelected() + 1, 0, static_cast<int>(cfg_.customItems.size()));
                        cfg_.customItems.insert(cfg_.customItems.begin() + pos, item);
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        builderList_.SetSelected(pos);
                        PopulateBuilderInspector();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                        return 0;
                    }
                    case ID_BTN_B_ADD_CAT: {
                        CustomHudItem item{MetricKind::CategoryHeader, true, false, LabelMode::Custom, L"MOJA SEKCJA", 0x34D399, 0x34D399, false};
                        int pos = std::clamp(builderList_.GetSelected() + 1, 0, static_cast<int>(cfg_.customItems.size()));
                        cfg_.customItems.insert(cfg_.customItems.begin() + pos, item);
                        cfg_.layout = LayoutStyle::CustomBuilder;
                        builderList_.SetSelected(pos);
                        PopulateBuilderInspector();
                        builderPreview_.Invalidate();
                        NotifyChanged(false);
                        return 0;
                    }
                    case ID_BTN_B_DUP: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                            CustomHudItem copy = cfg_.customItems[sel];
                            cfg_.customItems.insert(cfg_.customItems.begin() + sel + 1, copy);
                            cfg_.layout = LayoutStyle::CustomBuilder;
                            builderList_.SetSelected(sel + 1);
                            PopulateBuilderInspector();
                            builderPreview_.Invalidate();
                            NotifyChanged(false);
                        }
                        return 0;
                    }
                    case ID_BTN_B_DEL: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size()) && cfg_.customItems.size() > 1) {
                            cfg_.customItems.erase(cfg_.customItems.begin() + sel);
                            cfg_.layout = LayoutStyle::CustomBuilder;
                            builderList_.SetSelected(std::min(sel, static_cast<int>(cfg_.customItems.size()) - 1));
                            PopulateBuilderInspector();
                            builderPreview_.Invalidate();
                            NotifyChanged(false);
                        }
                        return 0;
                    }
                    case ID_CHK_B_SAMEROW: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                            cfg_.customItems[sel].sameRowAsPrev = chk(id);
                            cfg_.layout = LayoutStyle::CustomBuilder;
                            builderList_.Invalidate();
                            builderPreview_.Invalidate();
                            NotifyChanged(false);
                        }
                        return 0;
                    }
                    case ID_CHK_B_DYNVAL: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                            cfg_.customItems[sel].dynamicValueColor = chk(id);
                            cfg_.layout = LayoutStyle::CustomBuilder;
                            builderPreview_.Invalidate();
                            NotifyChanged(false);
                        }
                        return 0;
                    }
                    case ID_BTN_B_LBLCOLOR: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                            if (PickColorDialog(hwnd, cfg_.customItems[sel].labelColorRgb)) {
                                cfg_.layout = LayoutStyle::CustomBuilder;
                                PopulateBuilderInspector();
                                builderList_.Invalidate();
                                builderPreview_.Invalidate();
                                NotifyChanged(false);
                            }
                        }
                        return 0;
                    }
                    case ID_BTN_B_VALCOLOR: {
                        int sel = builderList_.GetSelected();
                        if (sel >= 0 && sel < static_cast<int>(cfg_.customItems.size())) {
                            if (PickColorDialog(hwnd, cfg_.customItems[sel].valueColorRgb)) {
                                cfg_.customItems[sel].dynamicValueColor = false;
                                cfg_.layout = LayoutStyle::CustomBuilder;
                                PopulateBuilderInspector();
                                builderList_.Invalidate();
                                builderPreview_.Invalidate();
                                NotifyChanged(false);
                            }
                        }
                        return 0;
                    }

                    case ID_BTN_PICKCOLOR: {
                        if (PickColorDialog(hwnd, cfg_.staticAccentRgb)) {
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
                    case ID_CHK_UNITS:    cfg_.showUnits = chk(id); builderPreview_.Invalidate(); NotifyChanged(); return 0;

                    case ID_BTN_PRESET_COMP: ApplyPreset(0); return 0;
                    case ID_BTN_PRESET_GAME: ApplyPreset(1); return 0;
                    case ID_BTN_PRESET_RTSS: ApplyPreset(2); return 0;
                    case ID_BTN_PRESET_ALL:  ApplyPreset(3); return 0;

                    case ID_BTN_EXPORT_PROF: {
                        if (CopyUtf8ToClipboard(hwnd, SerializeConfigToJson(cfg_))) {
                            MessageBoxW(hwnd, L"Caly profil (wraz z ukladem Kreatora HUD i kolorami) zostal skopiowany do schowka!",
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
                                MessageBoxW(hwnd, L"Zaimportowano profil (wraz z ukladem Kreatora HUD) ze schowka!",
                                            L"Import profilu", MB_OK | MB_ICONINFORMATION);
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
                        cfg_.customItems = MakeBuilderPresetHardwareList();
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
            builderList_.Destroy();
            builderPreview_.Destroy();
            hwnd_ = nullptr;
            capturingSlot_ = -1;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace hud
