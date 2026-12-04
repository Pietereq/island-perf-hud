#pragma once

#include "../config/config.h"
#include "../telemetry/telemetry_types.h"
#include "custom_item_eval.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace hud {

inline COLORREF RgbToColorRef(uint32_t rgb) {
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

// ============================================================================
// Interactive Double-Buffered Drag-and-Drop List Widget for Kreator HUD
// ============================================================================
class BuilderListWidget {
public:
    using OnChangedFn = std::function<void(int selectedIndex, bool itemsModified)>;

    bool Create(HINSTANCE hInst, HWND parent, int x, int y, int w, int h,
                AppConfig* cfg, const TelemetrySnapshot* snap, OnChangedFn onChanged) {
        cfg_ = cfg;
        snap_ = snap;
        onChanged_ = std::move(onChanged);

        fontUi_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        fontBold_ = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        fontTiny_ = CreateFontW(-11, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &BuilderListWidget::StaticProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"IslandHudBuilderListClass";
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(0, wc.lpszClassName, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                x, y, w, h, parent, nullptr, hInst, this);
        return hwnd_ != nullptr;
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        if (fontUi_) { DeleteObject(fontUi_); fontUi_ = nullptr; }
        if (fontBold_) { DeleteObject(fontBold_); fontBold_ = nullptr; }
        if (fontTiny_) { DeleteObject(fontTiny_); fontTiny_ = nullptr; }
    }

    HWND GetHwnd() const { return hwnd_; }
    int GetSelected() const { return selected_; }
    void SetSelected(int idx) {
        if (!cfg_ || cfg_->customItems.empty()) selected_ = -1;
        else selected_ = std::clamp(idx, 0, static_cast<int>(cfg_->customItems.size()) - 1);
        EnsureVisible(selected_);
        Invalidate();
    }
    void Invalidate() { if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE); }

private:
    static constexpr int kRowH = 28;

    int HitIndex(int py) const {
        if (!cfg_ || cfg_->customItems.empty()) return -1;
        int idx = (py + scrollY_ - 4) / kRowH;
        if (idx < 0 || idx >= static_cast<int>(cfg_->customItems.size())) return -1;
        return idx;
    }

    int MaxScroll() const {
        if (!hwnd_ || !cfg_) return 0;
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int contentH = static_cast<int>(cfg_->customItems.size()) * kRowH + 8;
        return std::max<int>(0, contentH - static_cast<int>(rc.bottom - rc.top));
    }

    void EnsureVisible(int idx) {
        if (!hwnd_ || idx < 0) return;
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int viewH = rc.bottom - rc.top;
        int top = idx * kRowH;
        int bot = top + kRowH + 8;
        if (top < scrollY_) scrollY_ = top;
        else if (bot > scrollY_ + viewH) scrollY_ = bot - viewH;
        scrollY_ = std::clamp(scrollY_, 0, MaxScroll());
    }

    void Paint(HDC hdc) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int W = rc.right - rc.left;
        int H = rc.bottom - rc.top;
        if (W <= 0 || H <= 0) return;

        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);

        // Background + crisp border
        HBRUSH bg = CreateSolidBrush(RGB(18, 23, 33));
        FillRect(mem, &rc, bg);
        DeleteObject(bg);

        HPEN bpen = CreatePen(PS_SOLID, 1, RGB(46, 58, 78));
        HGDIOBJ oldP = SelectObject(mem, bpen);
        HGDIOBJ oldB = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, 0, 0, W, H);
        SelectObject(mem, oldB);
        SelectObject(mem, oldP);
        DeleteObject(bpen);

        if (cfg_) {
            SetBkMode(mem, TRANSPARENT);
            const auto& items = cfg_->customItems;
            for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                int ry = 4 + i * kRowH - scrollY_;
                if (ry + kRowH < 0 || ry > H) continue;

                const auto& it = items[i];
                bool isSel = (i == selected_);
                bool isDragSrc = (dragging_ && i == dragSrc_);

                RECT rowRc{4, ry + 1, W - 4, ry + kRowH - 1};
                COLORREF rowBg = isDragSrc ? RGB(28, 44, 58)
                                           : (isSel ? RGB(26, 46, 44) : ((i % 2 == 0) ? RGB(22, 28, 40) : RGB(20, 25, 36)));
                HBRUSH rb = CreateSolidBrush(rowBg);
                HPEN rp = CreatePen(PS_SOLID, 1, isSel ? RGB(52, 211, 153) : RGB(32, 40, 56));
                SelectObject(mem, rb);
                SelectObject(mem, rp);
                RoundRect(mem, rowRc.left, rowRc.top, rowRc.right, rowRc.bottom, 6, 6);
                DeleteObject(rb);
                DeleteObject(rp);

                // Drag handle "::"
                SelectObject(mem, fontBold_);
                SetTextColor(mem, isSel ? RGB(52, 211, 153) : RGB(100, 116, 139));
                RECT hRc{8, ry, 24, ry + kRowH};
                DrawTextW(mem, L"≡", -1, &hRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                // Checkbox [26..40]
                RECT cbRc{26, ry + 7, 40, ry + 21};
                HBRUSH cbb = CreateSolidBrush(it.enabled ? RGB(34, 197, 94) : RGB(30, 38, 52));
                HPEN cbp = CreatePen(PS_SOLID, 1, it.enabled ? RGB(52, 211, 153) : RGB(82, 96, 118));
                SelectObject(mem, cbb);
                SelectObject(mem, cbp);
                RoundRect(mem, cbRc.left, cbRc.top, cbRc.right, cbRc.bottom, 4, 4);
                DeleteObject(cbb);
                DeleteObject(cbp);
                if (it.enabled) {
                    SelectObject(mem, fontTiny_);
                    SetTextColor(mem, RGB(10, 20, 16));
                    DrawTextW(mem, L"✓", -1, &cbRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }

                // Inline/Row/Spacer badge [44..64]
                SelectObject(mem, fontTiny_);
                const wchar_t* badge = (it.kind == MetricKind::Spacer) ? L"—"
                                     : (it.kind == MetricKind::CategoryHeader) ? L"★"
                                     : (it.sameRowAsPrev ? L"→" : L"↵");
                SetTextColor(mem, it.sameRowAsPrev ? RGB(56, 189, 248) : RGB(148, 163, 184));
                RECT bRc{44, ry, 62, ry + kRowH};
                DrawTextW(mem, badge, -1, &bRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                // Resolved display name
                std::wstring title;
                if (it.kind == MetricKind::Spacer) {
                    title = L"— Pusty odstep —";
                } else if (it.kind == MetricKind::CategoryHeader) {
                    title = L"Kategoria: " + (it.customLabel.empty() ? L"KATEGORIA" : it.customLabel);
                } else {
                    std::wstring lbl = snap_ ? ResolveItemLabel(it, *snap_) : GetMetricDefaultLabel(it.kind);
                    if (lbl.empty()) lbl = L"(bez nazwy)";
                    title = lbl + L"  ·  " + GetMetricDefaultLabel(it.kind);
                }
                SelectObject(mem, isSel ? fontBold_ : fontUi_);
                SetTextColor(mem, it.enabled ? RGB(236, 242, 248) : RGB(100, 116, 139));
                RECT tRc{64, ry, W - 46, ry + kRowH};
                DrawTextW(mem, title.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

                // Two color preview dots on right (Label color + Value color)
                if (it.kind != MetricKind::Spacer) {
                    HBRUSH lc = CreateSolidBrush(RgbToColorRef(it.labelColorRgb));
                    HPEN dp = CreatePen(PS_SOLID, 1, RGB(12, 16, 24));
                    SelectObject(mem, lc);
                    SelectObject(mem, dp);
                    Ellipse(mem, W - 38, ry + 9, W - 27, ry + 20);
                    DeleteObject(lc);

                    if (it.kind != MetricKind::CategoryHeader) {
                        HBRUSH vc = CreateSolidBrush(RgbToColorRef(it.valueColorRgb));
                        SelectObject(mem, vc);
                        Ellipse(mem, W - 23, ry + 9, W - 12, ry + 20);
                        DeleteObject(vc);
                    }
                    DeleteObject(dp);
                }
            }

            // Glowing emerald insertion line while dragging!
            if (dragging_ && dragMoved_ && dragInsertIdx_ >= 0) {
                int lineY = 4 + dragInsertIdx_ * kRowH - scrollY_;
                lineY = std::clamp(lineY, 2, H - 3);
                HBRUSH glow = CreateSolidBrush(RGB(52, 211, 153));
                RECT lr{6, lineY - 1, W - 6, lineY + 2};
                FillRect(mem, &lr, glow);
                DeleteObject(glow);
            }
        }

        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
    }

    static LRESULT CALLBACK StaticProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        BuilderListWidget* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = reinterpret_cast<BuilderListWidget*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<BuilderListWidget*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) return self->Proc(hwnd, msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT Proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                Paint(hdc);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                scrollY_ = std::clamp(scrollY_ - (delta / 120) * (kRowH * 2), 0, MaxScroll());
                Invalidate();
                return 0;
            }
            case WM_LBUTTONDOWN: {
                SetFocus(hwnd);
                int px = static_cast<short>(LOWORD(lParam));
                int py = static_cast<short>(HIWORD(lParam));
                int idx = HitIndex(py);
                if (idx >= 0 && cfg_) {
                    selected_ = idx;
                    // Toggle checkbox if clicked inside [24..42]
                    if (px >= 24 && px <= 42) {
                        cfg_->customItems[idx].enabled = !cfg_->customItems[idx].enabled;
                        Invalidate();
                        if (onChanged_) onChanged_(selected_, true);
                        return 0;
                    }
                    dragging_ = true;
                    dragMoved_ = false;
                    dragSrc_ = idx;
                    dragInsertIdx_ = idx;
                    dragStartY_ = py;
                    SetCapture(hwnd);
                    Invalidate();
                    if (onChanged_) onChanged_(selected_, false);
                }
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (dragging_ && cfg_) {
                    int py = static_cast<short>(HIWORD(lParam));
                    if (!dragMoved_ && std::abs(py - dragStartY_) > 5) dragMoved_ = true;
                    if (dragMoved_) {
                        int n = static_cast<int>(cfg_->customItems.size());
                        int ins = std::clamp((py + scrollY_ - 4 + kRowH / 2) / kRowH, 0, n);
                        if (ins != dragInsertIdx_) {
                            dragInsertIdx_ = ins;
                            Invalidate();
                        }
                    }
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (dragging_) {
                    ReleaseCapture();
                    bool moved = false;
                    if (dragMoved_ && cfg_ && dragSrc_ >= 0 && dragSrc_ < static_cast<int>(cfg_->customItems.size())) {
                        int dst = dragInsertIdx_;
                        if (dst > dragSrc_) dst--;
                        dst = std::clamp(dst, 0, static_cast<int>(cfg_->customItems.size()) - 1);
                        if (dst != dragSrc_) {
                            CustomHudItem tmp = cfg_->customItems[dragSrc_];
                            cfg_->customItems.erase(cfg_->customItems.begin() + dragSrc_);
                            cfg_->customItems.insert(cfg_->customItems.begin() + dst, std::move(tmp));
                            selected_ = dst;
                            moved = true;
                        }
                    }
                    dragging_ = false;
                    dragMoved_ = false;
                    dragSrc_ = -1;
                    dragInsertIdx_ = -1;
                    Invalidate();
                    if (moved && onChanged_) onChanged_(selected_, true);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                dragging_ = false;
                dragMoved_ = false;
                Invalidate();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HWND hwnd_ = nullptr;
    AppConfig* cfg_ = nullptr;
    const TelemetrySnapshot* snap_ = nullptr;
    OnChangedFn onChanged_;
    HFONT fontUi_ = nullptr;
    HFONT fontBold_ = nullptr;
    HFONT fontTiny_ = nullptr;

    int selected_ = 0;
    int scrollY_ = 0;
    bool dragging_ = false;
    bool dragMoved_ = false;
    int dragSrc_ = -1;
    int dragInsertIdx_ = -1;
    int dragStartY_ = 0;
};

// ============================================================================
// Live Visual Preview Canvas right inside Settings Window
// ============================================================================
class BuilderPreviewWidget {
public:
    bool Create(HINSTANCE hInst, HWND parent, int x, int y, int w, int h,
                AppConfig* cfg, const TelemetrySnapshot* snap) {
        cfg_ = cfg;
        snap_ = snap;

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &BuilderPreviewWidget::StaticProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"IslandHudBuilderPreviewClass";
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(0, wc.lpszClassName, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                x, y, w, h, parent, nullptr, hInst, this);
        return hwnd_ != nullptr;
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }

    HWND GetHwnd() const { return hwnd_; }
    void Invalidate() { if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE); }

private:
    void Paint(HDC hdc) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int W = rc.right - rc.left;
        int H = rc.bottom - rc.top;
        if (W <= 0 || H <= 0) return;

        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);

        // Dark simulated game scene backdrop
        for (int y = 0; y < H; ++y) {
            int t = y * 100 / std::max(1, H);
            HBRUSH row = CreateSolidBrush(RGB(11 + t / 12, 17 + t / 10, 24 + t / 8));
            RECT r{0, y, W, y + 1};
            FillRect(mem, &r, row);
            DeleteObject(row);
        }
        HPEN bp = CreatePen(PS_SOLID, 1, RGB(46, 58, 78));
        HGDIOBJ op = SelectObject(mem, bp);
        HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, 0, 0, W, H);
        SelectObject(mem, ob);
        SelectObject(mem, op);
        DeleteObject(bp);

        SetBkMode(mem, TRANSPARENT);
        HFONT fCap = CreateFontW(-11, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SelectObject(mem, fCap);
        SetTextColor(mem, RGB(100, 116, 139));
        RECT capRc{10, 6, W - 10, 20};
        DrawTextW(mem, L"PODGLAD NA ZYWO (PRZYKLADOWE DANE + TWOJ SPRZET)", -1, &capRc, DT_LEFT | DT_SINGLELINE);

        if (cfg_ && snap_) {
            const wchar_t* fam = cfg_->fontFamily.empty() ? L"Segoe UI" : cfg_->fontFamily.c_str();
            HFONT fMain = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, fam);
            HFONT fUnit = CreateFontW(-10, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, fam);

            // Group enabled items into rows (identical logic to OverlayWindow!)
            std::vector<std::vector<ResolvedCustomItem>> rows;
            for (const auto& it : cfg_->customItems) {
                if (!it.enabled) continue;
                auto ev = EvaluateCustomItem(it, *snap_, *cfg_, true);
                if (ev.kind == MetricKind::Spacer ||
                    ev.kind == MetricKind::CategoryHeader ||
                    ev.kind == MetricKind::FrametimeGraph ||
                    !ev.sameRowAsPrev || rows.empty() ||
                    rows.back().front().kind == MetricKind::Spacer ||
                    rows.back().front().kind == MetricKind::CategoryHeader ||
                    rows.back().front().kind == MetricKind::FrametimeGraph) {
                    rows.push_back({std::move(ev)});
                } else {
                    rows.back().push_back(std::move(ev));
                }
            }

            // Compute card dimensions
            int rowH = 19, spacerH = 9, graphH = 30;
            int totalH = 16;
            for (const auto& r : rows) {
                if (r.front().kind == MetricKind::Spacer) totalH += spacerH;
                else if (r.front().kind == MetricKind::FrametimeGraph) totalH += graphH;
                else totalH += rowH;
            }
            int cardW = std::min(W - 28, 300);
            int cardH = std::min(H - 30, std::max(36, totalH));
            int cx = (W - cardW) / 2;
            int cy = 24 + std::max(0, (H - 28 - cardH) / 2);

            // Card background (respecting bgOpacity & theme!)
            if (cfg_->bgOpacity > 0.08f) {
                HBRUSH cb = CreateSolidBrush(cfg_->theme == UiTheme::FrostedGlass ? RGB(30, 38, 52) : RGB(10, 13, 20));
                HPEN cp = CreatePen(PS_SOLID, 1, cfg_->theme == UiTheme::ClassicRtss ? RGB(40, 48, 60) : RGB(52, 211, 153));
                SelectObject(mem, cb);
                SelectObject(mem, cp);
                int rad = static_cast<int>(std::min(cfg_->cornerRadius, 18.0f));
                RoundRect(mem, cx, cy, cx + cardW, cy + cardH, rad, rad);
                DeleteObject(cb);
                DeleteObject(cp);
            }

            auto drawShadowTxt = [&](const std::wstring& txt, int x, int y, int rW, int rH, COLORREF col, HFONT f, UINT fmt) {
                SelectObject(mem, f);
                RECT sr{x + 1, y + 1, x + rW + 1, y + rH + 1};
                SetTextColor(mem, RGB(0, 0, 0));
                DrawTextW(mem, txt.c_str(), -1, &sr, fmt);
                RECT tr{x, y, x + rW, y + rH};
                SetTextColor(mem, col);
                DrawTextW(mem, txt.c_str(), -1, &tr, fmt);
            };

            int padX = 12;
            int y = cy + 8;
            for (const auto& r : rows) {
                if (y > cy + cardH - 12) break;
                if (r.front().kind == MetricKind::Spacer) {
                    y += spacerH;
                    continue;
                }
                if (r.front().kind == MetricKind::FrametimeGraph) {
                    HPEN gp = CreatePen(PS_SOLID, 2, RgbToColorRef(r.front().labelColorRgb));
                    SelectObject(mem, gp);
                    int gy = y + graphH / 2 + 4;
                    MoveToEx(mem, cx + padX, gy, nullptr);
                    LineTo(mem, cx + padX + 45, gy - 1);
                    LineTo(mem, cx + padX + 80, gy - 7);
                    LineTo(mem, cx + padX + 100, gy);
                    LineTo(mem, cx + cardW - padX, gy - 1);
                    DeleteObject(gp);
                    y += graphH;
                    continue;
                }
                if (r.front().kind == MetricKind::CategoryHeader) {
                    drawShadowTxt(r.front().label, cx + padX, y, cardW - padX * 2, rowH,
                                  RgbToColorRef(r.front().labelColorRgb), fMain, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                    y += rowH;
                    continue;
                }

                if (r.size() == 1) {
                    const auto& it = r[0];
                    if (!it.label.empty()) {
                        drawShadowTxt(it.label, cx + padX, y, cardW - padX * 2 - 75, rowH,
                                      RgbToColorRef(it.labelColorRgb), fMain, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    }
                    SIZE uSz{0, 0};
                    if (!it.unit.empty()) {
                        SelectObject(mem, fUnit);
                        GetTextExtentPoint32W(mem, it.unit.c_str(), static_cast<int>(it.unit.size()), &uSz);
                        drawShadowTxt(it.unit, cx + cardW - padX - uSz.cx, y + 1, uSz.cx + 4, rowH,
                                      RgbToColorRef(it.valueColorRgb), fUnit, DT_LEFT | DT_SINGLELINE);
                    }
                    int valRight = cx + cardW - padX - (it.unit.empty() ? 0 : (uSz.cx + 3));
                    drawShadowTxt(it.value, cx + padX, y, valRight - (cx + padX), rowH,
                                  RgbToColorRef(it.valueColorRgb), fMain, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                } else {
                    int x = cx + padX;
                    for (size_t i = 0; i < r.size(); ++i) {
                        if (i > 0) x += 10;
                        const auto& it = r[i];
                        if (!it.label.empty()) {
                            SIZE lSz{};
                            SelectObject(mem, fMain);
                            GetTextExtentPoint32W(mem, it.label.c_str(), static_cast<int>(it.label.size()), &lSz);
                            drawShadowTxt(it.label, x, y, lSz.cx + 4, rowH, RgbToColorRef(it.labelColorRgb), fMain, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                            x += lSz.cx + 5;
                        }
                        SIZE vSz{};
                        SelectObject(mem, fMain);
                        GetTextExtentPoint32W(mem, it.value.c_str(), static_cast<int>(it.value.size()), &vSz);
                        drawShadowTxt(it.value, x, y, vSz.cx + 4, rowH, RgbToColorRef(it.valueColorRgb), fMain, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                        x += vSz.cx + 2;
                        if (!it.unit.empty()) {
                            SIZE uSz{};
                            SelectObject(mem, fUnit);
                            GetTextExtentPoint32W(mem, it.unit.c_str(), static_cast<int>(it.unit.size()), &uSz);
                            drawShadowTxt(it.unit, x, y + 1, uSz.cx + 4, rowH, RgbToColorRef(it.valueColorRgb), fUnit, DT_LEFT | DT_SINGLELINE);
                            x += uSz.cx + 2;
                        }
                    }
                }
                y += rowH;
            }

            DeleteObject(fMain);
            DeleteObject(fUnit);
        }

        DeleteObject(fCap);
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
    }

    static LRESULT CALLBACK StaticProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        BuilderPreviewWidget* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = reinterpret_cast<BuilderPreviewWidget*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<BuilderPreviewWidget*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) {
            if (msg == WM_ERASEBKGND) return 1;
            if (msg == WM_PAINT) {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                self->Paint(hdc);
                EndPaint(hwnd, &ps);
                return 0;
            }
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HWND hwnd_ = nullptr;
    AppConfig* cfg_ = nullptr;
    const TelemetrySnapshot* snap_ = nullptr;
};

} // namespace hud
