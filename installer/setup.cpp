#include "../src/version.h"
#include "../src/utils/updater.h"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include <commctrl.h>

#include <string>
#include <thread>
#include <vector>

namespace {

constexpr COLORREF kBgCol    = RGB(15, 19, 26);
constexpr COLORREF kInputCol = RGB(28, 35, 48);
constexpr COLORREF kTextCol  = RGB(238, 244, 250);
constexpr COLORREF kAccentCol = RGB(52, 211, 153);

constexpr UINT WM_SETUP_UPD_DONE = WM_APP + 201;

enum SetupCtrl : int {
    ID_EDT_PATH = 2001,
    ID_BTN_BROWSE,
    ID_CHK_DESKTOP,
    ID_CHK_STARTMENU,
    ID_CHK_AUTOSTART,
    ID_CHK_LAUNCH,
    ID_LBL_UPDATE,
    ID_BTN_GET_NEW,
    ID_BTN_INSTALL,
    ID_BTN_CANCEL
};

HINSTANCE g_hInst = nullptr;
HWND g_hwnd = nullptr;
HFONT g_fTitle = nullptr, g_fBold = nullptr, g_fUi = nullptr, g_fSmall = nullptr;
HBRUSH g_brBg = nullptr, g_brInput = nullptr;
HICON g_bigIcon = nullptr, g_smIcon = nullptr;
hud::UpdateInfo g_updInfo{};
bool g_isUpdateMode = false;

std::wstring GetKnownFolder(REFKNOWNFOLDERID fid) {
    PWSTR p = nullptr;
    std::wstring res;
    if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) {
        res = p;
        CoTaskMemFree(p);
    }
    return res;
}

std::wstring GetDefaultInstallDir() {
    std::wstring local = GetKnownFolder(FOLDERID_LocalAppData);
    if (local.empty()) return L"C:\\IslandPerfHud";
    return local + L"\\IslandPerfHud";
}

void StopRunningHud() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"IslandPerfHud.exe") == 0) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (h) {
                    TerminateProcess(h, 0);
                    WaitForSingleObject(h, 2000);
                    CloseHandle(h);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    Sleep(250);
}

bool CreateShortcut(const std::wstring& lnkPath, const std::wstring& targetExe,
                    const std::wstring& workDir, const std::wstring& desc) {
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, reinterpret_cast<void**>(&psl))) || !psl) {
        return false;
    }
    psl->SetPath(targetExe.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(desc.c_str());
    psl->SetIconLocation(targetExe.c_str(), 0);

    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf))) && ppf) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

bool ExtractPayloadExe(const std::wstring& destPath) {
    HRSRC hRes = FindResourceW(g_hInst, MAKEINTRESOURCEW(IDR_PAYLOAD_EXE), RT_RCDATA);
    if (!hRes) return false;
    HGLOBAL hMem = LoadResource(g_hInst, hRes);
    if (!hMem) return false;
    DWORD sz = SizeofResource(g_hInst, hRes);
    const void* data = LockResource(hMem);
    if (!data || sz == 0) return false;

    HANDLE hf = CreateFileW(destPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(hf, data, sz, &written, nullptr);
    CloseHandle(hf);
    return ok && written == sz;
}

void RegisterAutostart(const std::wstring& exePath, bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        if (enable) {
            std::wstring cmd = L"\"" + exePath + L"\"";
            RegSetValueExW(key, L"IslandPerfHud", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(cmd.c_str()),
                           static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(key, L"IslandPerfHud");
        }
        RegCloseKey(key);
    }
}

void RegisterUninstallEntry(const std::wstring& installDir, const std::wstring& exePath, const std::wstring& uninstExe) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
                        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\IslandPerfHud",
                        0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        auto setStr = [&](const wchar_t* name, const std::wstring& val) {
            RegSetValueExW(key, name, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(val.c_str()),
                           static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
        };
        setStr(L"DisplayName", L"Island Performance HUD");
        setStr(L"DisplayVersion", HUD_VERSION_STR_W);
        setStr(L"Publisher", L"Pietereq");
        setStr(L"InstallLocation", installDir);
        setStr(L"DisplayIcon", exePath + L",0");
        setStr(L"URLInfoAbout", L"https://github.com/" HUD_GITHUB_OWNER_W L"/" HUD_GITHUB_REPO_W);
        setStr(L"UninstallString", L"\"" + uninstExe + L"\" --uninstall");
        DWORD noMod = 1, estSize = 2048;
        RegSetValueExW(key, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noMod), sizeof(noMod));
        RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&noMod), sizeof(noMod));
        RegSetValueExW(key, L"EstimatedSize", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&estSize), sizeof(estSize));
        RegCloseKey(key);
    }
}

int RunUninstall() {
    if (MessageBoxW(nullptr,
                    L"Czy na pewno chcesz odinstalowac Island Performance HUD?",
                    L"Deinstalacja Island Performance HUD",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return 0;
    }

    StopRunningHud();
    RegisterAutostart(L"", false);

    // Find install location from registry (or current folder)
    std::wstring installDir;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\IslandPerfHud",
                      0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        wchar_t buf[MAX_PATH] = {};
        DWORD sz = sizeof(buf);
        if (RegQueryValueExW(key, L"InstallLocation", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) {
            installDir = buf;
        }
        RegCloseKey(key);
    }
    if (installDir.empty()) installDir = GetDefaultInstallDir();

    // Remove shortcuts
    std::wstring desk = GetKnownFolder(FOLDERID_Desktop);
    if (!desk.empty()) DeleteFileW((desk + L"\\Island Performance HUD.lnk").c_str());
    std::wstring programs = GetKnownFolder(FOLDERID_Programs);
    if (!programs.empty()) DeleteFileW((programs + L"\\Island Performance HUD.lnk").c_str());

    // Remove uninstall entry
    RegDeleteKeyW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\IslandPerfHud");

    // Delete app binary (keep or delete config.json? clean removal of exe)
    DeleteFileW((installDir + L"\\IslandPerfHud.exe").c_str());
    DeleteFileW((installDir + L"\\config.json").c_str());

    // Schedule self-delete of Uninstall.exe & folder via cmd
    wchar_t selfPath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring cmd = L"/C ping 127.0.0.1 -n 2 > nul & del /F /Q \"" + std::wstring(selfPath) +
                       L"\" & rmdir /Q \"" + installDir + L"\"";
    ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), nullptr, SW_HIDE);

    MessageBoxW(nullptr, L"Island Performance HUD zostal pomyslnie odinstalowany.",
                L"Island Performance HUD", MB_OK | MB_ICONINFORMATION);
    return 0;
}

bool PerformInstall(HWND hwnd) {
    wchar_t dirBuf[MAX_PATH] = {};
    GetDlgItemTextW(hwnd, ID_EDT_PATH, dirBuf, MAX_PATH);
    std::wstring installDir(dirBuf);
    while (!installDir.empty() && (installDir.back() == L'\\' || installDir.back() == L'/')) {
        installDir.pop_back();
    }
    if (installDir.empty()) installDir = GetDefaultInstallDir();

    SHCreateDirectoryExW(nullptr, installDir.c_str(), nullptr);
    StopRunningHud();

    std::wstring exePath = installDir + L"\\IslandPerfHud.exe";
    if (!ExtractPayloadExe(exePath)) {
        MessageBoxW(hwnd, L"Nie udalo sie zapisac pliku IslandPerfHud.exe.\nUpewnij sie, ze program nie jest zablokowany i masz uprawnienia do wybranego folderu.",
                    L"Blad instalacji", MB_OK | MB_ICONERROR);
        return false;
    }

    // Copy self as Uninstall.exe
    wchar_t selfPath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring uninstExe = installDir + L"\\Uninstall.exe";
    CopyFileW(selfPath, uninstExe.c_str(), FALSE);

    RegisterUninstallEntry(installDir, exePath, uninstExe);

    bool mkDesk = (IsDlgButtonChecked(hwnd, ID_CHK_DESKTOP) == BST_CHECKED);
    bool mkStart = (IsDlgButtonChecked(hwnd, ID_CHK_STARTMENU) == BST_CHECKED);
    bool autoStart = (IsDlgButtonChecked(hwnd, ID_CHK_AUTOSTART) == BST_CHECKED);
    bool launchNow = (IsDlgButtonChecked(hwnd, ID_CHK_LAUNCH) == BST_CHECKED);

    if (mkDesk) {
        std::wstring desk = GetKnownFolder(FOLDERID_Desktop);
        if (!desk.empty()) {
            CreateShortcut(desk + L"\\Island Performance HUD.lnk", exePath, installDir,
                           L"Ultralekki HUD wydajnosci dla Windows (Vanguard-safe)");
        }
    }
    if (mkStart) {
        std::wstring programs = GetKnownFolder(FOLDERID_Programs);
        if (!programs.empty()) {
            CreateShortcut(programs + L"\\Island Performance HUD.lnk", exePath, installDir,
                           L"Ultralekki HUD wydajnosci dla Windows");
        }
    }

    RegisterAutostart(exePath, autoStart);

    // Notify shell to refresh icons immediately
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);

    if (launchNow) {
        ShellExecuteW(nullptr, L"open", exePath.c_str(), nullptr, installDir.c_str(), SW_SHOWNORMAL);
    }

    MessageBoxW(hwnd,
                (L"Instalacja Island Performance HUD v" HUD_VERSION_STR_W L" zakonczona pomyslnie!\n\nFolder: " + installDir +
                 L"\nSkroty: Alt+F8 (Ustawienia), Alt+F9 (Pokaz/Ukryj), Alt+PPM na pigulce (Menu)").c_str(),
                L"Gotowe — Island Performance HUD", MB_OK | MB_ICONINFORMATION);
    return true;
}

LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            SetTextColor(hdc, (id == ID_LBL_UPDATE) ? kAccentCol : kTextCol);
            SetBkColor(hdc, kBgCol);
            return reinterpret_cast<LRESULT>(g_brBg);
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, kTextCol);
            SetBkColor(hdc, kInputCol);
            return reinterpret_cast<LRESULT>(g_brInput);
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_bigIcon) {
                DrawIconEx(hdc, 22, 18, g_bigIcon, 48, 48, 0, nullptr, DI_NORMAL);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SETUP_UPD_DONE: {
            if (g_updInfo.updateAvailable) {
                std::wstring txt = L"Na GitHubie jest nowsza wersja v" + g_updInfo.latestVersion + L"!";
                SetDlgItemTextW(hwnd, ID_LBL_UPDATE, txt.c_str());
                ShowWindow(GetDlgItem(hwnd, ID_BTN_GET_NEW), SW_SHOW);
            } else if (!g_updInfo.networkError) {
                SetDlgItemTextW(hwnd, ID_LBL_UPDATE, L"Najnowsza wersja v" HUD_VERSION_STR_W L" (zweryfikowano na GitHubie)");
            } else {
                SetDlgItemTextW(hwnd, ID_LBL_UPDATE, L"Wersja instalatora: v" HUD_VERSION_STR_W L" (offline)");
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_BROWSE) {
                BROWSEINFOW bi{};
                bi.hwndOwner = hwnd;
                bi.lpszTitle = L"Wybierz folder instalacji Island Performance HUD";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
                if (pidl) {
                    wchar_t p[MAX_PATH] = {};
                    if (SHGetPathFromIDListW(pidl, p)) {
                        std::wstring s(p);
                        if (s.find(L"IslandPerfHud") == std::wstring::npos) s += L"\\IslandPerfHud";
                        SetDlgItemTextW(hwnd, ID_EDT_PATH, s.c_str());
                    }
                    CoTaskMemFree(pidl);
                }
                return 0;
            }
            if (id == ID_BTN_GET_NEW) {
                bool launched = false;
                hud::LaunchUpdateAction(g_updInfo, launched);
                if (launched) PostQuitMessage(0);
                return 0;
            }
            if (id == ID_BTN_INSTALL) {
                EnableWindow(GetDlgItem(hwnd, ID_BTN_INSTALL), FALSE);
                SetDlgItemTextW(hwnd, ID_BTN_INSTALL, L"Instalowanie...");
                if (PerformInstall(hwnd)) {
                    PostQuitMessage(0);
                } else {
                    EnableWindow(GetDlgItem(hwnd, ID_BTN_INSTALL), TRUE);
                    SetDlgItemTextW(hwnd, ID_BTN_INSTALL, L"Zainstaluj");
                }
                return 0;
            }
            if (id == ID_BTN_CANCEL) {
                PostQuitMessage(0);
                return 0;
            }
            break;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    g_hInst = hInst;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    if (lpCmdLine && wcsstr(lpCmdLine, L"--uninstall") != nullptr) {
        int r = RunUninstall();
        CoUninitialize();
        return r;
    }
    g_isUpdateMode = (lpCmdLine && wcsstr(lpCmdLine, L"--update") != nullptr);

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    g_brBg = CreateSolidBrush(kBgCol);
    g_brInput = CreateSolidBrush(kInputCol);
    g_fTitle = CreateFontW(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_fBold = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_fUi = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_fSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    g_bigIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR));
    g_smIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &SetupWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_brBg;
    wc.hIcon = g_bigIcon;
    wc.hIconSm = g_smIcon;
    wc.lpszClassName = L"IslandPerfHudSetupClass";
    RegisterClassExW(&wc);

    constexpr int W = 520, H = 375;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    g_hwnd = CreateWindowExW(0, wc.lpszClassName,
                             g_isUpdateMode ? L"Aktualizacja — Island Performance HUD" : L"Instalator — Island Performance HUD",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             sx, sy, W, H, nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) {
        CoUninitialize();
        return 1;
    }

    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof(dark));
    DWORD corner = 2;
    DwmSetWindowAttribute(g_hwnd, 33, &corner, sizeof(corner));
    SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_bigIcon));
    SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_smIcon));

    auto mk = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
        HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                                 x, y, w, h, g_hwnd, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
        return c;
    };

    mk(L"STATIC", L"Island Performance HUD v" HUD_VERSION_STR_W, SS_LEFT, 82, 20, 410, 26, 0, g_fTitle);
    mk(L"STATIC", L"Ultralekki HUD wydajnosci dla Windows (100% Vanguard-safe)", SS_LEFT, 82, 48, 410, 20, 0, g_fSmall);

    mk(L"STATIC", L"Sprawdzanie aktualizacji na GitHubie...", SS_LEFT, 22, 82, 345, 20, ID_LBL_UPDATE, g_fSmall);
    HWND btnNew = mk(L"BUTTON", L"Pobierz nowsza", BS_PUSHBUTTON, 372, 78, 120, 24, ID_BTN_GET_NEW, g_fSmall);
    ShowWindow(btnNew, SW_HIDE);

    mk(L"STATIC", L"Folder instalacji:", SS_LEFT, 22, 114, 200, 20, 0, g_fBold);
    mk(L"EDIT", GetDefaultInstallDir().c_str(), WS_BORDER | ES_AUTOHSCROLL, 22, 138, 374, 26, ID_EDT_PATH, g_fUi);
    mk(L"BUTTON", L"Przegladaj...", BS_PUSHBUTTON, 404, 137, 88, 28, ID_BTN_BROWSE, g_fUi);

    HWND c1 = mk(L"BUTTON", L"Utworz skrot na Pulpicie (z ikona)", BS_AUTOCHECKBOX, 22, 178, 440, 24, ID_CHK_DESKTOP, g_fUi);
    HWND c2 = mk(L"BUTTON", L"Utworz skrot w Menu Start", BS_AUTOCHECKBOX, 22, 204, 440, 24, ID_CHK_STARTMENU, g_fUi);
    HWND c3 = mk(L"BUTTON", L"Uruchamiaj automatycznie ze startem Windows", BS_AUTOCHECKBOX, 22, 230, 440, 24, ID_CHK_AUTOSTART, g_fUi);
    HWND c4 = mk(L"BUTTON", L"Uruchom Island Performance HUD po instalacji", BS_AUTOCHECKBOX, 22, 256, 440, 24, ID_CHK_LAUNCH, g_fUi);
    SendMessageW(c1, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(c2, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(c3, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(c4, BM_SETCHECK, BST_CHECKED, 0);

    mk(L"BUTTON", L"Anuluj", BS_PUSHBUTTON, 22, 296, 110, 32, ID_BTN_CANCEL, g_fUi);
    mk(L"BUTTON", g_isUpdateMode ? L"Zaktualizuj teraz" : L"Zainstaluj",
       BS_DEFPUSHBUTTON, 342, 296, 150, 32, ID_BTN_INSTALL, g_fBold);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    // Async GitHub version check inside installer
    HWND targetHwnd = g_hwnd;
    std::thread([targetHwnd]() {
        hud::CheckForGitHubUpdate(g_updInfo);
        if (targetHwnd && IsWindow(targetHwnd)) {
            PostMessageW(targetHwnd, WM_SETUP_UPD_DONE, 0, 0);
        }
    }).detach();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DeleteObject(g_fTitle); DeleteObject(g_fBold); DeleteObject(g_fUi); DeleteObject(g_fSmall);
    DeleteObject(g_brBg); DeleteObject(g_brInput);
    if (g_bigIcon) DestroyIcon(g_bigIcon);
    if (g_smIcon) DestroyIcon(g_smIcon);
    CoUninitialize();
    return 0;
}
