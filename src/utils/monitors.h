#pragma once

#include <windows.h>
#include <dwrite.h>
#include <vector>
#include <string>
#include <algorithm>
#include <set>

namespace hud {

struct MonitorInfoItem {
    HMONITOR handle = nullptr;
    RECT bounds{};
    bool isPrimary = false;
    std::wstring label;
};

inline std::vector<MonitorInfoItem> EnumerateMonitors() {
    std::vector<MonitorInfoItem> list;
    EnumDisplayMonitors(nullptr, nullptr,
        [](HMONITOR hMon, HDC, LPRECT, LPARAM data) -> BOOL {
            auto* out = reinterpret_cast<std::vector<MonitorInfoItem>*>(data);
            MONITORINFOEXW mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(hMon, &mi)) {
                MonitorInfoItem item{};
                item.handle = hMon;
                item.bounds = mi.rcMonitor;
                item.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
                int w = mi.rcMonitor.right - mi.rcMonitor.left;
                int h = mi.rcMonitor.bottom - mi.rcMonitor.top;
                item.label = L"Monitor " + std::to_wstring(out->size() + 1) +
                             L" (" + std::to_wstring(w) + L"x" + std::to_wstring(h) +
                             (item.isPrimary ? L", Glowny)" : L")");
                out->push_back(item);
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&list));

    // Put primary monitor first so index 0 is always Primary
    std::stable_sort(list.begin(), list.end(), [](const MonitorInfoItem& a, const MonitorInfoItem& b) {
        return a.isPrimary && !b.isPrimary;
    });
    for (size_t i = 0; i < list.size(); ++i) {
        int w = list[i].bounds.right - list[i].bounds.left;
        int h = list[i].bounds.bottom - list[i].bounds.top;
        list[i].label = L"Monitor " + std::to_wstring(i + 1) +
                        L" (" + std::to_wstring(w) + L"x" + std::to_wstring(h) +
                        (list[i].isPrimary ? L", Glowny)" : L")");
    }
    return list;
}

inline std::vector<std::wstring> EnumerateInstalledFonts() {
    std::set<std::wstring> uniqueFonts;
    IDWriteFactory* factory = nullptr;
    if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown**>(&factory))) && factory) {
        IDWriteFontCollection* coll = nullptr;
        if (SUCCEEDED(factory->GetSystemFontCollection(&coll)) && coll) {
            UINT32 count = coll->GetFontFamilyCount();
            for (UINT32 i = 0; i < count; ++i) {
                IDWriteFontFamily* fam = nullptr;
                if (SUCCEEDED(coll->GetFontFamily(i, &fam)) && fam) {
                    IDWriteLocalizedStrings* names = nullptr;
                    if (SUCCEEDED(fam->GetFamilyNames(&names)) && names) {
                        UINT32 idx = 0;
                        BOOL exists = FALSE;
                        names->FindLocaleName(L"en-us", &idx, &exists);
                        if (!exists) idx = 0;
                        UINT32 len = 0;
                        if (SUCCEEDED(names->GetStringLength(idx, &len)) && len > 0) {
                            std::wstring s(len, L'\0');
                            if (SUCCEEDED(names->GetString(idx, s.data(), len + 1))) {
                                uniqueFonts.insert(s);
                            }
                        }
                        names->Release();
                    }
                    fam->Release();
                }
            }
            coll->Release();
        }
        factory->Release();
    }

    // Put curated crisp HUD fonts at the top if installed
    std::vector<std::wstring> preferred = {
        L"Segoe UI Variable",
        L"Segoe UI",
        L"Cascadia Mono",
        L"Cascadia Code",
        L"JetBrains Mono",
        L"Consolas",
        L"Bahnschrift",
        L"Inter",
        L"Roboto",
        L"Arial"
    };

    std::vector<std::wstring> result;
    for (const auto& p : preferred) {
        if (uniqueFonts.count(p)) {
            result.push_back(p);
            uniqueFonts.erase(p);
        }
    }
    for (const auto& f : uniqueFonts) {
        result.push_back(f);
    }
    if (result.empty()) result.push_back(L"Segoe UI");
    return result;
}

} // namespace hud
