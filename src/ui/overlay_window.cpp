#include "overlay_window.h"
#include "custom_item_eval.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hud {

namespace {

template <typename T>
void SafeRelease(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

std::wstring FmtFloat(float v, int decimals) {
    wchar_t buf[32] = {};
    if (decimals <= 0) swprintf(buf, 32, L"%d", static_cast<int>(std::lround(v)));
    else if (decimals == 1) swprintf(buf, 32, L"%.1f", v);
    else swprintf(buf, 32, L"%.2f", v);
    return buf;
}

std::wstring FmtUint(uint32_t v) {
    return std::to_wstring(v);
}

std::wstring FmtSession(uint32_t secs) {
    uint32_t h = secs / 3600;
    uint32_t m = (secs % 3600) / 60;
    uint32_t s = secs % 60;
    wchar_t buf[24] = {};
    if (h > 0) swprintf(buf, 24, L"%u:%02u", h, m);
    else swprintf(buf, 24, L"%02u:%02u", m, s);
    return buf;
}

constexpr float kGlowPad = 14.0f;

} // namespace

OverlayWindow::OverlayWindow() = default;

OverlayWindow::~OverlayWindow() {
    Destroy();
}

LRESULT CALLBACK OverlayWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCHITTEST:
            return (self && (!self->clickThrough_ || self->dragging_)) ? HTCLIENT : HTTRANSPARENT;

        case WM_RBUTTONUP:
            if (self && self->ownerCtrlHwnd_) {
                PostMessageW(self->ownerCtrlHwnd_, WM_PILL_RCLICK, 0, 0);
            }
            return 0;

        case WM_LBUTTONDOWN:
            if (self && !self->clickThrough_) {
                self->dragging_ = true;
                self->dragMoved_ = false;
                GetCursorPos(&self->dragStartCursor_);
                RECT rc{};
                GetWindowRect(hwnd, &rc);
                self->dragStartWinX_ = rc.left;
                self->dragStartWinY_ = rc.top;
                SetCapture(hwnd);
            }
            return 0;

        case WM_MOUSEMOVE:
            if (self && self->dragging_) {
                POINT cur{};
                GetCursorPos(&cur);
                int dx = cur.x - self->dragStartCursor_.x;
                int dy = cur.y - self->dragStartCursor_.y;
                if (!self->dragMoved_ && (std::abs(dx) > 4 || std::abs(dy) > 4)) {
                    self->dragMoved_ = true;
                }
                if (self->dragMoved_) {
                    int nx = self->dragStartWinX_ + dx;
                    int ny = self->dragStartWinY_ + dy;

                    // Magnetic edge snap to nearest monitor edges (14px threshold)
                    HMONITOR hMon = MonitorFromPoint(cur, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoW(hMon, &mi)) {
                        int pad = static_cast<int>(kGlowPad);
                        int pillW = static_cast<int>(std::ceil(self->animPillW_));
                        int pillH = static_cast<int>(std::ceil(self->animPillH_));
                        int pillX = nx + pad;
                        int pillY = ny + pad;
                        constexpr int snap = 14;
                        constexpr int edgeMargin = 12;

                        if (std::abs(pillX - (mi.rcMonitor.left + edgeMargin)) < snap)
                            pillX = mi.rcMonitor.left + edgeMargin;
                        else if (std::abs((pillX + pillW) - (mi.rcMonitor.right - edgeMargin)) < snap)
                            pillX = mi.rcMonitor.right - edgeMargin - pillW;

                        if (std::abs(pillY - (mi.rcMonitor.top + edgeMargin)) < snap)
                            pillY = mi.rcMonitor.top + edgeMargin;
                        else if (std::abs((pillY + pillH) - (mi.rcMonitor.bottom - edgeMargin)) < snap)
                            pillY = mi.rcMonitor.bottom - edgeMargin - pillH;

                        nx = pillX - pad;
                        ny = pillY - pad;
                    }

                    self->cfg_.useCustomPos = true;
                    self->cfg_.customPosX = nx + static_cast<int>(kGlowPad);
                    self->cfg_.customPosY = ny + static_cast<int>(kGlowPad);
                    self->lastWinX_ = nx;
                    self->lastWinY_ = ny;
                    SetWindowPos(hwnd, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                }
            }
            return 0;

        case WM_LBUTTONUP:
            if (self && self->dragging_) {
                ReleaseCapture();
                bool moved = self->dragMoved_;
                self->dragging_ = false;
                self->dragMoved_ = false;
                if (moved) {
                    if (self->ownerCtrlHwnd_) {
                        PostMessageW(self->ownerCtrlHwnd_, WM_PILL_MOVED,
                                     static_cast<WPARAM>(self->cfg_.customPosX),
                                     static_cast<LPARAM>(self->cfg_.customPosY));
                    }
                } else if (self->ownerCtrlHwnd_) {
                    PostMessageW(self->ownerCtrlHwnd_, WM_PILL_LCLICK, 0, 0);
                }
            }
            return 0;

        case WM_CAPTURECHANGED:
            if (self) {
                self->dragging_ = false;
                self->dragMoved_ = false;
            }
            return 0;

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

bool OverlayWindow::Create(HINSTANCE hInst, HWND ownerCtrlHwnd, const AppConfig& cfg) {
    hInst_ = hInst;
    ownerCtrlHwnd_ = ownerCtrlHwnd;
    cfg_ = cfg;
    RefreshMonitors();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &OverlayWindow::StaticWndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
    wc.lpszClassName = L"IslandPerfHudOverlayClass";
    RegisterClassExW(&wc);

    DWORD exStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                    WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;

    hwnd_ = CreateWindowExW(exStyle, wc.lpszClassName, L"Island Performance HUD",
                            WS_POPUP, 20, 20, 400, 100,
                            nullptr, nullptr, hInst_, nullptr);
    if (!hwnd_) return false;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    if (!CreateDeviceResources()) {
        Destroy();
        return false;
    }

    SetVisible(cfg_.visible);
    return true;
}

void OverlayWindow::Destroy() {
    ReleaseDeviceResources();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void OverlayWindow::RefreshMonitors() {
    cachedMonitors_ = EnumerateMonitors();
}

bool OverlayWindow::CreateDeviceResources() {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   levels, _countof(levels), D3D11_SDK_VERSION,
                                   &d3dDevice_, nullptr, nullptr);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               levels, _countof(levels), D3D11_SDK_VERSION,
                               &d3dDevice_, nullptr, nullptr);
    }
    if (FAILED(hr)) return false;

    if (FAILED(d3dDevice_->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice_)))) return false;

    D2D1_FACTORY_OPTIONS opts{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts,
                                 reinterpret_cast<void**>(&d2dFactory_)))) return false;

    if (FAILED(d2dFactory_->CreateDevice(dxgiDevice_, &d2dDevice_))) return false;
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dCtx_))) return false;

    // Pre-allocate cached reusable solid brushes (zero per-frame COM allocations!)
    d2dCtx_->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &solidBrush_);
    d2dCtx_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0.92f), &shadowBrush_);

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dwriteFactory_)))) return false;

    if (SUCCEEDED(dwriteFactory_->CreateTypography(&tabularTypography_)) && tabularTypography_) {
        DWRITE_FONT_FEATURE feat{};
        feat.nameTag = DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES;
        feat.parameter = 1;
        tabularTypography_->AddFontFeature(feat);
    }

    IDXGIFactory2* dxgiFactory = nullptr;
    if (FAILED(CreateDXGIFactory2(0, __uuidof(IDXGIFactory2), reinterpret_cast<void**>(&dxgiFactory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.Width = 420;
    scDesc.Height = 120;
    scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scDesc.SampleDesc.Count = 1;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scDesc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    hr = dxgiFactory->CreateSwapChainForComposition(dxgiDevice_, &scDesc, nullptr, &swapChain_);
    dxgiFactory->Release();
    if (FAILED(hr)) return false;

    surfaceW_ = scDesc.Width;
    surfaceH_ = scDesc.Height;

    if (FAILED(DCompositionCreateDevice(dxgiDevice_, __uuidof(IDCompositionDevice),
                                        reinterpret_cast<void**>(&dcompDevice_)))) return false;
    if (FAILED(dcompDevice_->CreateTargetForHwnd(hwnd_, TRUE, &dcompTarget_))) return false;
    if (FAILED(dcompDevice_->CreateVisual(&dcompVisual_))) return false;
    if (FAILED(dcompVisual_->SetContent(swapChain_))) return false;
    if (FAILED(dcompTarget_->SetRoot(dcompVisual_))) return false;
    dcompDevice_->Commit();

    if (!ResizeSwapChain(surfaceW_, surfaceH_)) return false;
    return RecreateTextFormats();
}

void OverlayWindow::ReleaseDeviceResources() {
    SafeRelease(fmtHero_);
    SafeRelease(fmtValue_);
    SafeRelease(fmtLabel_);
    SafeRelease(fmtUnit_);
    SafeRelease(fmtMicro_);
    SafeRelease(fmtOsdBold_);
    SafeRelease(fmtOsdUnit_);
    SafeRelease(fmtOsdSub_);
    SafeRelease(solidBrush_);
    SafeRelease(shadowBrush_);
    SafeRelease(tabularTypography_);
    SafeRelease(dwriteFactory_);
    SafeRelease(d2dTarget_);
    SafeRelease(d2dCtx_);
    SafeRelease(d2dDevice_);
    SafeRelease(d2dFactory_);
    SafeRelease(dcompVisual_);
    SafeRelease(dcompTarget_);
    SafeRelease(dcompDevice_);
    SafeRelease(swapChain_);
    SafeRelease(dxgiDevice_);
    SafeRelease(d3dDevice_);
}

bool OverlayWindow::RecreateTextFormats() {
    if (!dwriteFactory_) return false;
    SafeRelease(fmtHero_);
    SafeRelease(fmtValue_);
    SafeRelease(fmtLabel_);
    SafeRelease(fmtUnit_);
    SafeRelease(fmtMicro_);
    SafeRelease(fmtOsdBold_);
    SafeRelease(fmtOsdUnit_);
    SafeRelease(fmtOsdSub_);

    float s = std::clamp(cfg_.scale, 0.7f, 1.8f);
    DWRITE_FONT_WEIGHT w = static_cast<DWRITE_FONT_WEIGHT>(std::clamp(cfg_.fontWeight, 400, 700));
    DWRITE_FONT_WEIGHT wHero = (w < DWRITE_FONT_WEIGHT_BOLD) ? DWRITE_FONT_WEIGHT_BOLD : w;
    DWRITE_FONT_WEIGHT wLabel = DWRITE_FONT_WEIGHT_SEMI_BOLD;

    const wchar_t* fam = cfg_.fontFamily.empty() ? L"Segoe UI Variable" : cfg_.fontFamily.c_str();

    auto mk = [&](float sz, DWRITE_FONT_WEIGHT wt, IDWriteTextFormat** out,
                  DWRITE_PARAGRAPH_ALIGNMENT pa = DWRITE_PARAGRAPH_ALIGNMENT_CENTER) {
        HRESULT hr = dwriteFactory_->CreateTextFormat(fam, nullptr, wt, DWRITE_FONT_STYLE_NORMAL,
                                                      DWRITE_FONT_STRETCH_NORMAL, sz * s, L"en-us", out);
        if (FAILED(hr)) {
            hr = dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, wt, DWRITE_FONT_STYLE_NORMAL,
                                                  DWRITE_FONT_STRETCH_NORMAL, sz * s, L"en-us", out);
        }
        if (SUCCEEDED(hr) && *out) {
            (*out)->SetParagraphAlignment(pa);
            (*out)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    };

    mk(16.5f, wHero, &fmtHero_);
    mk(13.0f, w, &fmtValue_);
    mk(9.2f, wLabel, &fmtLabel_);
    mk(9.5f, DWRITE_FONT_WEIGHT_NORMAL, &fmtUnit_);
    mk(8.2f, DWRITE_FONT_WEIGHT_SEMI_BOLD, &fmtMicro_);
    mk(15.5f, DWRITE_FONT_WEIGHT_BOLD, &fmtOsdBold_);
    mk(9.0f, DWRITE_FONT_WEIGHT_BOLD, &fmtOsdUnit_, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    mk(8.2f, DWRITE_FONT_WEIGHT_SEMI_BOLD, &fmtOsdSub_, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

    lastFontFamily_ = cfg_.fontFamily;
    lastFontWeight_ = cfg_.fontWeight;
    lastScale_ = cfg_.scale;
    return fmtHero_ && fmtValue_ && fmtLabel_ && fmtUnit_ && fmtMicro_ && fmtOsdBold_ && fmtOsdUnit_ && fmtOsdSub_;
}

bool OverlayWindow::ResizeSwapChain(UINT width, UINT height) {
    if (!swapChain_ || !d2dCtx_) return false;
    width = std::max<UINT>(64, width);
    height = std::max<UINT>(32, height);

    d2dCtx_->SetTarget(nullptr);
    SafeRelease(d2dTarget_);

    if (width != surfaceW_ || height != surfaceH_) {
        HRESULT hr = swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr)) return false;
        surfaceW_ = width;
        surfaceH_ = height;
    }

    IDXGISurface* backBuf = nullptr;
    if (FAILED(swapChain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(&backBuf)))) return false;

    D2D1_BITMAP_PROPERTIES1 bp{};
    bp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bp.dpiX = 96.0f;
    bp.dpiY = 96.0f;
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;

    HRESULT hr = d2dCtx_->CreateBitmapFromDxgiSurface(backBuf, &bp, &d2dTarget_);
    backBuf->Release();
    if (FAILED(hr)) return false;

    d2dCtx_->SetTarget(d2dTarget_);
    return true;
}

void OverlayWindow::ApplyConfig(const AppConfig& cfg) {
    cfg_ = cfg;
    if (cfg_.fontFamily != lastFontFamily_ || cfg_.fontWeight != lastFontWeight_ ||
        std::fabs(cfg_.scale - lastScale_) > 0.005f) {
        RecreateTextFormats();
    }
    SetVisible(cfg_.visible && !autoHidden_);
}

void OverlayWindow::SetVisible(bool visible) {
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
}

D2D1_COLOR_F OverlayWindow::RgbToD2D(uint32_t rgb, float alpha, bool applyBrightness) const {
    float br = applyBrightness ? std::clamp(cfg_.textBrightness, 0.35f, 1.0f) : 1.0f;
    return D2D1::ColorF(
        (static_cast<float>((rgb >> 16) & 0xFF) / 255.0f) * br,
        (static_cast<float>((rgb >> 8) & 0xFF) / 255.0f) * br,
        (static_cast<float>(rgb & 0xFF) / 255.0f) * br,
        alpha);
}

uint32_t OverlayWindow::TempColor(float tempC, float warn, float crit) const {
    if (tempC >= crit) return 0xFB4C56;
    if (tempC >= warn) return 0xFBBF24;
    return 0xF1F5F9;
}

float OverlayWindow::ResolveGraphMaxMs(const TelemetrySnapshot& snap) const {
    switch (cfg_.frametimeScale) {
        case FrametimeScale::Max16Ms: return 16.7f;
        case FrametimeScale::Max33Ms: return 33.4f;
        case FrametimeScale::Max50Ms: return 50.0f;
        case FrametimeScale::Auto:
        default: {
            float mx = 16.7f;
            for (size_t i = 0; i < snap.frametimeCount; ++i) {
                mx = std::max(mx, snap.frametimeHistory[i]);
            }
            return std::clamp(mx * 1.15f, 16.7f, 65.0f);
        }
    }
}

float OverlayWindow::MeasureTextWidth(const std::wstring& txt, IDWriteTextFormat* fmt) {
    if (txt.empty() || !dwriteFactory_ || !fmt) return 0.0f;
    IDWriteTextLayout* layout = nullptr;
    if (FAILED(dwriteFactory_->CreateTextLayout(txt.c_str(), static_cast<UINT32>(txt.size()), fmt, 2000.0f, 100.0f, &layout))) {
        return 0.0f;
    }
    if (tabularTypography_) {
        layout->SetTypography(tabularTypography_, {0, static_cast<UINT32>(txt.size())});
    }
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    layout->Release();
    return std::ceil(m.widthIncludingTrailingWhitespace);
}

void OverlayWindow::DrawTextTabular(const std::wstring& txt, IDWriteTextFormat* fmt,
                                    const D2D1_RECT_F& rect, const D2D1_COLOR_F& color, bool dropShadow) {
    if (txt.empty() || !dwriteFactory_ || !fmt || !d2dCtx_ || !solidBrush_) return;
    IDWriteTextLayout* layout = nullptr;
    float w = std::max(1.0f, rect.right - rect.left);
    float h = std::max(1.0f, rect.bottom - rect.top);
    if (SUCCEEDED(dwriteFactory_->CreateTextLayout(txt.c_str(), static_cast<UINT32>(txt.size()), fmt, w, h, &layout)) && layout) {
        if (tabularTypography_) {
            layout->SetTypography(tabularTypography_, {0, static_cast<UINT32>(txt.size())});
        }
        if (dropShadow && shadowBrush_) {
            d2dCtx_->DrawTextLayout(D2D1::Point2F(rect.left + 1.25f, rect.top + 1.25f), layout, shadowBrush_, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
            d2dCtx_->DrawTextLayout(D2D1::Point2F(rect.left - 0.55f, rect.top + 0.55f), layout, shadowBrush_, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        }
        solidBrush_->SetColor(color);
        d2dCtx_->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout, solidBrush_, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        layout->Release();
    }
}

OverlayWindow::ThemePalette OverlayWindow::BuildPalette(const D2D1_COLOR_F& accent) {
    ThemePalette p{};
    float op = std::clamp(cfg_.bgOpacity, 0.0f, 1.0f);
    float bi = std::clamp(cfg_.borderIntensity, 0.0f, 1.0f);
    float br = std::clamp(cfg_.textBrightness, 0.35f, 1.0f);

    p.textPrimary = D2D1::ColorF(0.96f * br, 0.98f * br, 1.0f * br, 0.98f);
    p.textLabel   = D2D1::ColorF(0.60f * br, 0.66f * br, 0.74f * br, 0.90f);
    p.textUnit    = D2D1::ColorF(0.55f * br, 0.62f * br, 0.70f * br, 0.85f);
    p.divider     = D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.11f);
    p.drawBg      = (op > 0.02f);

    switch (cfg_.theme) {
        case UiTheme::FrostedGlass:
            p.bgTop       = D2D1::ColorF(0.14f, 0.17f, 0.23f, op * 0.90f);
            p.bgBottom    = D2D1::ColorF(0.08f, 0.10f, 0.15f, op * 0.94f);
            p.borderColor = D2D1::ColorF(0.55f + accent.r * 0.45f, 0.58f + accent.g * 0.42f, 0.65f + accent.b * 0.35f, 0.42f * bi);
            p.topSheen    = D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f);
            p.borderWidth = 1.15f;
            p.glowAlpha   = 0.16f;
            break;

        case UiTheme::CyberNeon:
            p.bgTop       = D2D1::ColorF(0.02f, 0.025f, 0.04f, op * 0.96f);
            p.bgBottom    = D2D1::ColorF(0.01f, 0.015f, 0.025f, op * 0.98f);
            p.borderColor = D2D1::ColorF(accent.r, accent.g, accent.b, 0.90f * bi);
            p.topSheen    = D2D1::ColorF(accent.r, accent.g, accent.b, 0.18f);
            p.textLabel   = D2D1::ColorF((accent.r * 0.8f + 0.2f) * br, (accent.g * 0.8f + 0.2f) * br, (accent.b * 0.8f + 0.2f) * br, 0.85f);
            p.borderWidth = 1.5f;
            p.glowAlpha   = 0.36f;
            break;

        case UiTheme::MinimalStealth:
            p.bgTop       = D2D1::ColorF(0.03f, 0.04f, 0.06f, op * 0.38f);
            p.bgBottom    = D2D1::ColorF(0.02f, 0.03f, 0.04f, op * 0.42f);
            p.borderColor = D2D1::ColorF(accent.r, accent.g, accent.b, 0.18f * bi);
            p.topSheen    = D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f);
            p.borderWidth = 0.8f;
            p.glowAlpha   = 0.04f;
            break;

        case UiTheme::ClassicRtss:
            p.bgTop       = D2D1::ColorF(0.02f, 0.025f, 0.035f, op * 0.55f);
            p.bgBottom    = D2D1::ColorF(0.01f, 0.015f, 0.022f, op * 0.62f);
            p.borderColor = D2D1::ColorF(1.0f, 1.0f, 1.0f, op > 0.15f ? 0.10f * bi : 0.0f);
            p.topSheen    = D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f);
            p.borderWidth = 1.0f;
            p.glowAlpha   = 0.0f;
            p.drawBg      = (op > 0.06f);
            break;

        case UiTheme::IslandSync:
        case UiTheme::DynamicOled:
        default:
            p.bgTop       = D2D1::ColorF(0.065f, 0.075f, 0.10f, op * 0.95f);
            p.bgBottom    = D2D1::ColorF(0.03f, 0.035f, 0.05f, op * 0.97f);
            p.borderColor = D2D1::ColorF(accent.r, accent.g, accent.b, 0.55f * bi);
            p.topSheen    = D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f);
            p.borderWidth = 1.15f;
            p.glowAlpha   = 0.22f;
            break;
    }

    p.graphFillTop = D2D1::ColorF(accent.r, accent.g, accent.b, 0.28f);
    p.graphFillBottom = D2D1::ColorF(accent.r, accent.g, accent.b, 0.02f);
    return p;
}

void OverlayWindow::BuildChips(const TelemetrySnapshot& snap,
                               std::vector<MetricChip>& row1,
                               std::vector<MetricChip>& row2,
                               bool& showGraph) {
    row1.clear();
    row2.clear();
    const auto& m = cfg_.metrics;
    bool mini = (cfg_.viewMode == ViewMode::Mini);
    showGraph = (!mini && m.showFrametimeGraph);

    auto unitStr = [&](const wchar_t* u) -> std::wstring { return cfg_.showUnits ? std::wstring(u) : L""; };
    auto lblStr = [&](const wchar_t* l) -> std::wstring { return cfg_.showLabels ? std::wstring(l) : L""; };

    if (mini) {
        if (m.showFps) {
            row1.push_back({lblStr(L"FPS"), snap.hasFrames ? FmtFloat(snap.fps, 0) : L"--", L"",
                            snap.hasFrames ? snap.dynamicAccentRgb : 0x94A3B8, true, false});
        }
        if (m.showFrametime) {
            row1.push_back({lblStr(L"FT"), snap.hasFrames ? FmtFloat(snap.frametimeMs, 1) : L"--", unitStr(L"ms"), 0xF8FAFC, false, false});
        }
        if (m.showGpuTemp && snap.hasGpuTemp) {
            row1.push_back({lblStr(L"GPU"), FmtFloat(snap.gpuTempC, 0), unitStr(L"°C"),
                            TempColor(snap.gpuTempC, cfg_.gpuWarnTemp, cfg_.gpuCritTemp), false, true});
        } else if (m.showGpuUsage && snap.hasGpuUsage) {
            row1.push_back({lblStr(L"GPU"), FmtFloat(snap.gpuUsagePct, 0), unitStr(L"%"), 0xF8FAFC, false, true});
        }
        if (m.showCpuTemp && snap.hasCpuTemp) {
            row1.push_back({lblStr(L"CPU"), FmtFloat(snap.cpuTempC, 0), unitStr(L"°C"),
                            TempColor(snap.cpuTempC, cfg_.cpuWarnTemp, cfg_.cpuCritTemp), false, true});
        } else if (m.showCpuUsage && snap.hasCpuUsage) {
            row1.push_back({lblStr(L"CPU"), FmtFloat(snap.cpuUsagePct, 0), unitStr(L"%"), 0xF8FAFC, false, true});
        }
        if (m.showClock && !snap.clockText.empty()) {
            row1.push_back({L"", snap.clockText, L"", 0xCBD5E1, false, true});
        }
        if (row1.empty()) row1.push_back({L"HUD", L"ON", L"", 0x34D399, false, false});
        return;
    }

    // Extended Row 1: Frame performance + extras
    if (m.showProcessName && !snap.activeProcess.empty()) {
        std::wstring pn = snap.activeProcess.size() > 14 ? (snap.activeProcess.substr(0, 13) + L"…") : snap.activeProcess;
        row1.push_back({lblStr(L"APP"), pn, L"", 0xCBD5E1, false, false});
    }
    if (m.showFps) {
        row1.push_back({lblStr(L"FPS"), snap.hasFrames ? FmtFloat(snap.fps, 0) : L"--", L"",
                        snap.hasFrames ? snap.dynamicAccentRgb : 0x94A3B8, true, false});
    }
    if (m.showAvgFps) {
        row1.push_back({lblStr(L"AVG"), snap.hasFrames ? FmtFloat(snap.avgFps, 0) : L"--", L"", 0xF8FAFC, false, false});
    }
    if (m.showFps1Low) {
        row1.push_back({lblStr(L"1%"), snap.hasFrames ? FmtFloat(snap.fps1Low, 0) : L"--", L"",
                        (snap.hasFrames && snap.fps1Low < cfg_.fpsWarnThreshold * 0.75f) ? 0xFBBF24u : 0xE2E8F0u, false, false});
    }
    if (m.showFps01Low) {
        row1.push_back({lblStr(L"0.1%"), snap.hasFrames ? FmtFloat(snap.fps01Low, 0) : L"--", L"",
                        (snap.hasFrames && snap.fps01Low < cfg_.fpsWarnThreshold * 0.55f) ? 0xFB4C56u : 0xCBD5E1u, false, false});
    }
    if (m.showFrametime) {
        row1.push_back({lblStr(L"FT"), snap.hasFrames ? FmtFloat(snap.frametimeMs, 1) : L"--", unitStr(L"ms"), 0xF8FAFC, false, false});
    }
    if (m.showBottleneck && !snap.bottleneckTag.empty()) {
        uint32_t bc = (snap.bottleneckTag == L"GPU-LIM") ? 0xFBBF24 : 0x38BDF8;
        row1.push_back({L"", snap.bottleneckTag, L"", bc, false, true});
    }
    if (m.showSessionTime) {
        row1.push_back({lblStr(L"SES"), FmtSession(snap.sessionSeconds), L"", 0xCBD5E1, false, true});
    }
    if (m.showClock && !snap.clockText.empty()) {
        row1.push_back({L"", snap.clockText, L"", 0x94A3B8, false, true});
    }

    // Extended Row 2: Hardware telemetry
    bool firstGpu = true;
    auto pushGpu = [&](const wchar_t* lbl, const std::wstring& val, const wchar_t* u, uint32_t col = 0xF8FAFC) {
        row2.push_back({firstGpu ? lblStr(L"GPU") : lblStr(lbl), val, unitStr(u), col, false, firstGpu});
        firstGpu = false;
    };
    if (m.showGpuTemp && snap.hasGpuTemp) pushGpu(L"TEMP", FmtFloat(snap.gpuTempC, 0), L"°C", TempColor(snap.gpuTempC, cfg_.gpuWarnTemp, cfg_.gpuCritTemp));
    if (m.showGpuHotspot && snap.hasGpuHotspot) pushGpu(L"HOT", FmtFloat(snap.gpuHotspotC, 0), L"°C", TempColor(snap.gpuHotspotC, cfg_.gpuWarnTemp + 12.0f, cfg_.gpuCritTemp + 14.0f));
    if (m.showGpuUsage && snap.hasGpuUsage) pushGpu(L"USE", FmtFloat(snap.gpuUsagePct, 0), L"%");
    if (m.showGpuClock && snap.hasGpuClock) pushGpu(L"CLK", FmtUint(snap.gpuClockMhz), L"MHz");
    if (m.showGpuPower && snap.hasGpuPower) pushGpu(L"PWR", FmtFloat(snap.gpuPowerW, 0), L"W");
    if (m.showGpuVram && snap.hasGpuVram) pushGpu(L"VRAM", FmtFloat(snap.gpuVramUsedGb, 1), L"GB");
    if (m.showGpuFan && snap.hasGpuFan) pushGpu(L"FAN", FmtUint(snap.gpuFanPct), L"%");

    bool firstCpu = true;
    auto pushCpu = [&](const wchar_t* lbl, const std::wstring& val, const wchar_t* u, uint32_t col = 0xF8FAFC) {
        row2.push_back({firstCpu ? lblStr(L"CPU") : lblStr(lbl), val, unitStr(u), col, false, firstCpu});
        firstCpu = false;
    };
    if (m.showCpuTemp && snap.hasCpuTemp) pushCpu(L"TEMP", FmtFloat(snap.cpuTempC, 0), L"°C", TempColor(snap.cpuTempC, cfg_.cpuWarnTemp, cfg_.cpuCritTemp));
    if (m.showCpuUsage && snap.hasCpuUsage) pushCpu(L"USE", FmtFloat(snap.cpuUsagePct, 0), L"%");
    if (m.showCpuClock && snap.hasCpuClock) pushCpu(L"CLK", FmtUint(snap.cpuClockMhz), L"MHz");
    if (m.showCpuPower && snap.hasCpuPower) pushCpu(L"PWR", FmtFloat(snap.cpuPowerW, 0), L"W");

    if (m.showRam && snap.ramTotalGb > 0.1f) {
        row2.push_back({lblStr(L"RAM"), FmtFloat(snap.ramUsedGb, 1), unitStr(L"GB"), 0xF8FAFC, false, true});
    }
    if (m.showBattery && snap.hasBattery) {
        std::wstring bv = (snap.batteryCharging ? L"+" : L"") + std::to_wstring(snap.batteryPct);
        uint32_t bc = (snap.batteryPct <= 20 && !snap.batteryCharging) ? 0xFB4C56 : 0x6EE7B7;
        row2.push_back({lblStr(L"BAT"), bv, unitStr(L"%"), bc, false, true});
    }

    if (row1.empty() && !row2.empty()) {
        row1 = std::move(row2);
        row2.clear();
    }
}

void OverlayWindow::BuildClassicOsdRows(const TelemetrySnapshot& snap,
                                        std::vector<OsdRow>& rows,
                                        bool& showGraph) {
    rows.clear();
    const auto& m = cfg_.metrics;
    bool mini = (cfg_.viewMode == ViewMode::Mini);
    showGraph = (!mini && m.showFrametimeGraph);

    bool rtssColors = (cfg_.theme == UiTheme::ClassicRtss);
    uint32_t colGpuLbl = rtssColors ? 0x26B04A : 0x34D399;
    uint32_t colCpuLbl = rtssColors ? 0x1E90E8 : 0x38BDF8;
    uint32_t colFpsLbl = rtssColors ? 0xD69090 : snap.dynamicAccentRgb;
    uint32_t colSysLbl = rtssColors ? 0x94A3B8 : 0x94A3B8;
    uint32_t colVal    = rtssColors ? 0xF5841A : 0xF1F5F9;
    uint32_t colFpsVal = 0xFFFFFF;

    auto u = [&](const wchar_t* s) -> std::wstring { return cfg_.showUnits ? std::wstring(s) : L""; };
    auto tempCol = [&](float t, float w, float c) -> uint32_t {
        if (!rtssColors) return TempColor(t, w, c);
        return (t >= c) ? 0xFF4D4D : colVal;
    };

    // Row 1: GPU (explicit micro-caption on EVERY cell so nothing is ever ambiguous!)
    {
        OsdRow r;
        r.label = L"GPU";
        r.labelColorRgb = colGpuLbl;
        if (m.showGpuTemp && snap.hasGpuTemp)
            r.cells.push_back({L"TEMP", FmtFloat(snap.gpuTempC, 0), u(L"°C"), tempCol(snap.gpuTempC, cfg_.gpuWarnTemp, cfg_.gpuCritTemp)});
        if (!mini && m.showGpuUsage && snap.hasGpuUsage)
            r.cells.push_back({L"USE", FmtFloat(snap.gpuUsagePct, 0), u(L"%"), colVal});
        if (!mini && m.showGpuClock && snap.hasGpuClock)
            r.cells.push_back({L"CLOCK", FmtUint(snap.gpuClockMhz), u(L"MHz"), colVal});
        if (!mini && m.showGpuPower && snap.hasGpuPower)
            r.cells.push_back({L"POWER", FmtFloat(snap.gpuPowerW, 1), u(L"W"), colVal});
        if (!mini && m.showGpuFan && snap.hasGpuFan)
            r.cells.push_back({L"FAN", FmtUint(snap.gpuFanPct), u(L"%"), colVal});
        if (!r.cells.empty()) rows.push_back(std::move(r));
    }

    // Row 2: GPU Hotspot
    if (!mini && m.showGpuHotspot && snap.hasGpuHotspot) {
        OsdRow r;
        r.label = L"HOT";
        r.labelColorRgb = colGpuLbl;
        r.cells.push_back({L"HOTSPOT", FmtFloat(snap.gpuHotspotC, 0), u(L"°C"), tempCol(snap.gpuHotspotC, cfg_.gpuWarnTemp + 12.0f, cfg_.gpuCritTemp + 14.0f)});
        rows.push_back(std::move(r));
    }

    // Row 3: MEM (VRAM MB + Mem Clock MHz)
    if (!mini && m.showGpuVram && snap.hasGpuVram) {
        OsdRow r;
        r.label = L"MEM";
        r.labelColorRgb = colGpuLbl;
        uint32_t vramMb = static_cast<uint32_t>(std::lround(snap.gpuVramUsedGb * 1024.0f));
        r.cells.push_back({L"VRAM", FmtUint(vramMb), u(L"MB"), colVal});
        if (snap.hasGpuMemClock) {
            r.cells.push_back({L"MCLK", FmtUint(snap.gpuMemClockMhz), u(L"MHz"), colVal});
        }
        rows.push_back(std::move(r));
    }

    // Row 4: CPU
    {
        OsdRow r;
        r.label = L"CPU";
        r.labelColorRgb = colCpuLbl;
        if (m.showCpuTemp && snap.hasCpuTemp)
            r.cells.push_back({L"TEMP", FmtFloat(snap.cpuTempC, 0), u(L"°C"), tempCol(snap.cpuTempC, cfg_.cpuWarnTemp, cfg_.cpuCritTemp)});
        if (!mini && m.showCpuUsage && snap.hasCpuUsage)
            r.cells.push_back({L"USE", FmtFloat(snap.cpuUsagePct, 0), u(L"%"), colVal});
        if (!mini && m.showCpuClock && snap.hasCpuClock)
            r.cells.push_back({L"CLOCK", FmtUint(snap.cpuClockMhz), u(L"MHz"), colVal});
        if (!mini && m.showCpuPower && snap.hasCpuPower)
            r.cells.push_back({L"POWER", FmtFloat(snap.cpuPowerW, 1), u(L"W"), colVal});
        if (!r.cells.empty()) rows.push_back(std::move(r));
    }

    // Row 5: RAM
    if (!mini && m.showRam && snap.ramTotalGb > 0.1f) {
        OsdRow r;
        r.label = L"RAM";
        r.labelColorRgb = colCpuLbl;
        uint32_t ramMb = static_cast<uint32_t>(std::lround(snap.ramUsedGb * 1024.0f));
        r.cells.push_back({L"USED", FmtUint(ramMb), u(L"MB"), colVal});
        rows.push_back(std::move(r));
    }

    // Row 6: DXGI / FPS + Frametime + Avg / 1% / 0.1%
    {
        OsdRow r;
        if (m.showProcessName && !snap.activeProcess.empty()) {
            r.label = snap.activeProcess.size() > 6 ? snap.activeProcess.substr(0, 6) : snap.activeProcess;
            for (auto& ch : r.label) ch = towupper(ch);
        } else {
            r.label = L"DXGI";
        }
        r.labelColorRgb = colFpsLbl;
        if (m.showFps)
            r.cells.push_back({L"FPS", snap.hasFrames ? FmtFloat(snap.fps, 0) : L"--", u(L"FPS"), colFpsVal});
        if (m.showFrametime)
            r.cells.push_back({L"FRAME", snap.hasFrames ? FmtFloat(snap.frametimeMs, 1) : L"--", u(L"ms"), colFpsVal});
        if (!mini && m.showAvgFps)
            r.cells.push_back({L"AVG", snap.hasFrames ? FmtFloat(snap.avgFps, 0) : L"--", u(L"FPS"), 0xE2E8F0});
        if (!mini && m.showFps1Low)
            r.cells.push_back({L"1% LOW", snap.hasFrames ? FmtFloat(snap.fps1Low, 0) : L"--", u(L"FPS"), 0xFBBF24});
        if (!mini && m.showFps01Low)
            r.cells.push_back({L"0.1% LOW", snap.hasFrames ? FmtFloat(snap.fps01Low, 0) : L"--", u(L"FPS"), 0xFB7185});
        if (!r.cells.empty()) rows.push_back(std::move(r));
    }

    // Optional Row 7: SYS (Clock / Session / Battery / Bottleneck)
    if (!mini && (m.showClock || m.showSessionTime || (m.showBattery && snap.hasBattery) || (m.showBottleneck && !snap.bottleneckTag.empty()))) {
        OsdRow r;
        r.label = L"SYS";
        r.labelColorRgb = colSysLbl;
        if (m.showClock && !snap.clockText.empty())
            r.cells.push_back({L"TIME", snap.clockText, L"", 0xE2E8F0});
        if (m.showSessionTime)
            r.cells.push_back({L"SESSION", FmtSession(snap.sessionSeconds), L"", 0xCBD5E1});
        if (m.showBattery && snap.hasBattery)
            r.cells.push_back({L"BATTERY", (snap.batteryCharging ? L"+" : L"") + std::to_wstring(snap.batteryPct), u(L"%"), 0x6EE7B7});
        if (m.showBottleneck && !snap.bottleneckTag.empty())
            r.cells.push_back({L"LIMIT", snap.bottleneckTag, L"", (snap.bottleneckTag == L"GPU-LIM") ? 0xFBBF24u : 0x38BDF8u});
        if (!r.cells.empty()) rows.push_back(std::move(r));
    }
}

void OverlayWindow::DrawFrametimeGraph(const TelemetrySnapshot& snap,
                                       const D2D1_RECT_F& rect,
                                       const D2D1_COLOR_F& accent,
                                       const ThemePalette& pal) {
    float w = rect.right - rect.left;
    float h = rect.bottom - rect.top;
    if (w < 20.0f || h < 10.0f || !solidBrush_) return;

    solidBrush_->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.24f));
    d2dCtx_->FillRoundedRectangle(D2D1::RoundedRect(rect, 5.0f, 5.0f), solidBrush_);

    float maxFt = ResolveGraphMaxMs(snap);
    float padX = 3.0f, padY = 3.0f;
    float usableW = w - padX * 2.0f;
    float usableH = h - padY * 2.0f;

    // Reference 16.6ms (60 FPS) or 8.3ms (120 FPS) hairline
    float refMs = (maxFt <= 17.5f) ? 8.33f : 16.67f;
    float refNorm = std::clamp(refMs / maxFt, 0.05f, 0.95f);
    float refY = rect.bottom - padY - refNorm * usableH;
    solidBrush_->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.11f));
    d2dCtx_->DrawLine(D2D1::Point2F(rect.left + 3, refY), D2D1::Point2F(rect.right - 3, refY), solidBrush_, 0.75f);

    // Top-right micro max-scale label
    std::wstring scaleLbl = FmtFloat(maxFt, 0) + L"ms";
    float slw = MeasureTextWidth(scaleLbl, fmtMicro_);
    DrawTextTabular(scaleLbl, fmtMicro_,
                    D2D1::RectF(rect.right - slw - 4.0f, rect.top + 1.0f, rect.right - 2.0f, rect.top + 11.0f),
                    D2D1::ColorF(0.75f, 0.80f, 0.88f, 0.50f), false);

    if (!snap.hasFrames || snap.frametimeCount < 2) {
        solidBrush_->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.35f));
        float y = rect.bottom - h * 0.35f;
        d2dCtx_->DrawLine(D2D1::Point2F(rect.left + 4, y), D2D1::Point2F(rect.right - 4, y), solidBrush_, 1.2f);
        return;
    }

    ID2D1PathGeometry* lineGeo = nullptr;
    ID2D1PathGeometry* fillGeo = nullptr;
    d2dFactory_->CreatePathGeometry(&lineGeo);
    d2dFactory_->CreatePathGeometry(&fillGeo);
    if (!lineGeo || !fillGeo) {
        SafeRelease(lineGeo);
        SafeRelease(fillGeo);
        return;
    }

    ID2D1GeometrySink* lineSink = nullptr;
    ID2D1GeometrySink* fillSink = nullptr;
    lineGeo->Open(&lineSink);
    fillGeo->Open(&fillSink);

    size_t n = snap.frametimeCount;
    for (size_t i = 0; i < n; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, n - 1));
        float x = rect.left + padX + t * usableW;
        float norm = std::clamp(snap.frametimeHistory[i] / maxFt, 0.0f, 1.0f);
        float y = rect.bottom - padY - norm * usableH;
        D2D1_POINT_2F pt = D2D1::Point2F(x, y);
        if (i == 0) {
            lineSink->BeginFigure(pt, D2D1_FIGURE_BEGIN_HOLLOW);
            fillSink->BeginFigure(D2D1::Point2F(x, rect.bottom - 1.5f), D2D1_FIGURE_BEGIN_FILLED);
            fillSink->AddLine(pt);
        } else {
            lineSink->AddLine(pt);
            fillSink->AddLine(pt);
        }
        if (i + 1 == n) fillSink->AddLine(D2D1::Point2F(x, rect.bottom - 1.5f));
    }

    lineSink->EndFigure(D2D1_FIGURE_END_OPEN);
    fillSink->EndFigure(D2D1_FIGURE_END_CLOSED);
    lineSink->Close(); fillSink->Close();
    lineSink->Release(); fillSink->Release();

    D2D1_GRADIENT_STOP stops[2] = { { 0.0f, pal.graphFillTop }, { 1.0f, pal.graphFillBottom } };
    ID2D1GradientStopCollection* stopColl = nullptr;
    if (SUCCEEDED(d2dCtx_->CreateGradientStopCollection(stops, 2, &stopColl)) && stopColl) {
        ID2D1LinearGradientBrush* gradBrush = nullptr;
        if (SUCCEEDED(d2dCtx_->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.left, rect.top), D2D1::Point2F(rect.left, rect.bottom)),
                stopColl, &gradBrush)) && gradBrush) {
            d2dCtx_->FillGeometry(fillGeo, gradBrush);
            gradBrush->Release();
        }
        stopColl->Release();
    }

    solidBrush_->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.95f));
    d2dCtx_->DrawGeometry(lineGeo, solidBrush_, 1.5f);

    lineGeo->Release();
    fillGeo->Release();
}

void OverlayWindow::DrawClassicFrametimeGraph(const TelemetrySnapshot& snap,
                                              const D2D1_RECT_F& rect,
                                              const D2D1_COLOR_F& lineColor,
                                              float s) {
    float w = rect.right - rect.left;
    float h = rect.bottom - rect.top;
    if (w < 60.0f || h < 20.0f || !solidBrush_) return;

    float maxFt = ResolveGraphMaxMs(snap);
    float capH = 13.0f * s;
    std::wstring capTxt = L"Frametime (0-" + FmtFloat(maxFt, 0) + L" ms)";
    DrawTextTabular(capTxt, fmtLabel_, D2D1::RectF(rect.left, rect.top, rect.left + 170.0f * s, rect.top + capH), lineColor, true);

    std::wstring ftTxt = (snap.hasFrames ? FmtFloat(snap.frametimeMs, 1) : L"--") + L" ms";
    float rightTxtW = std::max(46.0f * s, MeasureTextWidth(ftTxt, fmtLabel_) + 6.0f * s);
    float waveRight = rect.right - rightTxtW - 6.0f * s;
    float waveTop = rect.top + capH + 3.0f * s;
    float waveBottom = rect.bottom - 2.0f * s;
    float waveW = std::max(20.0f, waveRight - rect.left);
    float waveH = std::max(8.0f, waveBottom - waveTop);

    DrawTextTabular(ftTxt, fmtLabel_, D2D1::RectF(waveRight + 6.0f * s, waveTop, rect.right + 4.0f, waveTop + 15.0f * s), lineColor, true);

    // Subtle 16.6ms (60 FPS) or 8.3ms reference hairline
    float refMs = (maxFt <= 17.5f) ? 8.33f : 16.67f;
    float refY = waveBottom - std::clamp(refMs / maxFt, 0.05f, 0.95f) * waveH;
    solidBrush_->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f));
    d2dCtx_->DrawLine(D2D1::Point2F(rect.left, refY), D2D1::Point2F(waveRight, refY), solidBrush_, 0.75f);

    if (!snap.hasFrames || snap.frametimeCount < 2) {
        float y = waveBottom - waveH * 0.25f;
        if (shadowBrush_) d2dCtx_->DrawLine(D2D1::Point2F(rect.left, y + 1.2f), D2D1::Point2F(waveRight, y + 1.2f), shadowBrush_, 1.5f);
        solidBrush_->SetColor(lineColor);
        d2dCtx_->DrawLine(D2D1::Point2F(rect.left, y), D2D1::Point2F(waveRight, y), solidBrush_, 1.35f);
        return;
    }

    ID2D1PathGeometry* geo = nullptr;
    ID2D1PathGeometry* geoSh = nullptr;
    d2dFactory_->CreatePathGeometry(&geo);
    d2dFactory_->CreatePathGeometry(&geoSh);
    if (geo && geoSh) {
        ID2D1GeometrySink* sink = nullptr;
        ID2D1GeometrySink* sinkSh = nullptr;
        geo->Open(&sink);
        geoSh->Open(&sinkSh);
        size_t n = snap.frametimeCount;
        for (size_t i = 0; i < n; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, n - 1));
            float x = rect.left + t * waveW;
            float norm = std::clamp(snap.frametimeHistory[i] / maxFt, 0.0f, 1.0f);
            float y = waveBottom - norm * waveH;
            if (i == 0) {
                sink->BeginFigure(D2D1::Point2F(x, y), D2D1_FIGURE_BEGIN_HOLLOW);
                sinkSh->BeginFigure(D2D1::Point2F(x + 1.0f, y + 1.2f), D2D1_FIGURE_BEGIN_HOLLOW);
            } else {
                sink->AddLine(D2D1::Point2F(x, y));
                sinkSh->AddLine(D2D1::Point2F(x + 1.0f, y + 1.2f));
            }
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sinkSh->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close(); sinkSh->Close();
        sink->Release(); sinkSh->Release();

        if (shadowBrush_) d2dCtx_->DrawGeometry(geoSh, shadowBrush_, 1.6f);
        solidBrush_->SetColor(lineColor);
        d2dCtx_->DrawGeometry(geo, solidBrush_, 1.35f);
    }
    SafeRelease(geo);
    SafeRelease(geoSh);
}

void OverlayWindow::UpdateWindowGeometry(float pillW, float pillH) {
    if (!hwnd_) return;

    UINT neededW = static_cast<UINT>(std::ceil(pillW + kGlowPad * 2.0f));
    UINT neededH = static_cast<UINT>(std::ceil(pillH + kGlowPad * 2.0f));

    // OLED Burn-In Pixel-Shift (±3px slow Lissajous drift over ~4 minutes — imperceptible to eye)
    int oledOffX = 0, oledOffY = 0;
    if (cfg_.oledPixelShift && !dragging_) {
        double sec = static_cast<double>(GetTickCount64()) / 1000.0;
        oledOffX = static_cast<int>(std::lround(std::sin(sec * 0.025) * 3.0));
        oledOffY = static_cast<int>(std::lround(std::cos(sec * 0.019) * 2.0));
    }

    int pad = static_cast<int>(kGlowPad);
    int winX = 0, winY = 0;

    if (cfg_.useCustomPos) {
        winX = cfg_.customPosX - pad + oledOffX;
        winY = cfg_.customPosY - pad + oledOffY;
    } else {
        RECT mon{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (!cachedMonitors_.empty()) {
            int idx = std::clamp(cfg_.monitorIndex, 0, static_cast<int>(cachedMonitors_.size()) - 1);
            mon = cachedMonitors_[idx].bounds;
        }

        int mx = cfg_.marginX;
        int my = cfg_.marginY;
        int monW = mon.right - mon.left;
        int pillWi = static_cast<int>(std::ceil(pillW));
        int pillHi = static_cast<int>(std::ceil(pillH));

        switch (cfg_.anchor) {
            case Anchor::TopLeft:
                winX = mon.left + mx - pad;
                winY = mon.top + my - pad;
                break;
            case Anchor::TopCenter:
                winX = mon.left + (monW - pillWi) / 2 - pad;
                winY = mon.top + my - pad;
                break;
            case Anchor::TopRight:
                winX = mon.right - mx - pillWi - pad;
                winY = mon.top + my - pad;
                break;
            case Anchor::BottomLeft:
                winX = mon.left + mx - pad;
                winY = mon.bottom - my - pillHi - pad;
                break;
            case Anchor::BottomCenter:
                winX = mon.left + (monW - pillWi) / 2 - pad;
                winY = mon.bottom - my - pillHi - pad;
                break;
            case Anchor::BottomRight:
                winX = mon.right - mx - pillWi - pad;
                winY = mon.bottom - my - pillHi - pad;
                break;
        }
        winX += oledOffX;
        winY += oledOffY;
    }

    bool sizeChanged = (neededW != surfaceW_ || neededH != surfaceH_);
    bool posChanged = (!dragging_ && (winX != lastWinX_ || winY != lastWinY_));

    uint64_t nowMs = GetTickCount64();
    bool reassertTopmost = (!pauseTopmost_ && !dragging_ && (nowMs - lastTopmostMs_ >= 2500));
    if (reassertTopmost) lastTopmostMs_ = nowMs;

    if (sizeChanged || posChanged || reassertTopmost) {
        SetWindowPos(hwnd_, pauseTopmost_ ? HWND_TOP : HWND_TOPMOST,
                     dragging_ ? lastWinX_ : winX, dragging_ ? lastWinY_ : winY,
                     static_cast<int>(neededW), static_cast<int>(neededH),
                     SWP_NOACTIVATE | ((cfg_.visible && !autoHidden_) ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        if (!dragging_) {
            lastWinX_ = winX;
            lastWinY_ = winY;
        }
    }
    if (sizeChanged) {
        ResizeSwapChain(neededW, neededH);
    }

    // Alt + hover enables Alt+RightClick (menu), Alt+LeftClick (settings), and Alt+LeftDrag (move)!
    bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    bool wantInteractive = dragging_;
    if (!wantInteractive && altDown && cfg_.visible && !autoHidden_) {
        POINT pt{};
        if (GetCursorPos(&pt)) {
            RECT rc{};
            if (GetWindowRect(hwnd_, &rc) && PtInRect(&rc, pt)) {
                wantInteractive = true;
            }
        }
    }
    bool wantClickThrough = !wantInteractive;
    if (wantClickThrough != clickThrough_) {
        clickThrough_ = wantClickThrough;
        LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
        if (clickThrough_) ex |= WS_EX_TRANSPARENT;
        else ex &= ~WS_EX_TRANSPARENT;
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
    }
}

void OverlayWindow::Render(const TelemetrySnapshot& snap) {
    if (!d2dCtx_ || !swapChain_ || !solidBrush_) return;

    // Smart Auto-Hide on Desktop (Game-Only mode, zero SHQueryUserNotificationState!)
    bool wantAutoHide = (cfg_.autoHideDesktop && !snap.isGameActive && !dragging_ && !pauseTopmost_);
    if (wantAutoHide != autoHidden_) {
        autoHidden_ = wantAutoHide;
        SetVisible(cfg_.visible && !autoHidden_);
    }
    if (!cfg_.visible || autoHidden_) return;

    float s = std::clamp(cfg_.scale, 0.7f, 1.8f);
    float br = std::clamp(cfg_.textBrightness, 0.35f, 1.0f);

    // 1. Accent color transition
    uint32_t targetRgb = snap.dynamicAccentRgb;
    if (cfg_.theme == UiTheme::IslandSync || cfg_.colorMode == ColorMode::DynamicIslandSync) {
        targetRgb = snap.islandSyncValid ? snap.islandSyncRgb : snap.dynamicAccentRgb;
    } else if (cfg_.colorMode == ColorMode::StaticAccent) {
        targetRgb = cfg_.staticAccentRgb;
    }

    float tr = (static_cast<float>((targetRgb >> 16) & 0xFF) / 255.0f) * br;
    float tg = (static_cast<float>((targetRgb >> 8) & 0xFF) / 255.0f) * br;
    float tb = (static_cast<float>(targetRgb & 0xFF) / 255.0f) * br;

    if (firstFrame_) {
        animR_ = tr; animG_ = tg; animB_ = tb;
    } else {
        animR_ += (tr - animR_) * 0.22f;
        animG_ += (tg - animG_) * 0.22f;
        animB_ += (tb - animB_) * 0.22f;
    }
    D2D1_COLOR_F accent = D2D1::ColorF(animR_, animG_, animB_, 1.0f);
    ThemePalette pal = BuildPalette(accent);

    pulsePhase_ += (snap.health == HealthState::Critical) ? 0.20f : 0.08f;
    if (pulsePhase_ > 6.28318f) pulsePhase_ -= 6.28318f;
    float pulse = 0.5f + 0.5f * std::sin(pulsePhase_);

    // 2. Build layout content
    std::vector<MetricChip> row1, row2;
    std::vector<OsdRow> osdRows;
    std::vector<std::vector<ResolvedCustomItem>> customRows;
    bool showGraph = false;

    LayoutStyle effectiveLayout = cfg_.layout;
    if (cfg_.viewMode == ViewMode::Mini &&
        effectiveLayout != LayoutStyle::ClassicOsd &&
        effectiveLayout != LayoutStyle::CustomBuilder) {
        effectiveLayout = LayoutStyle::SingleRow;
    }

    if (effectiveLayout == LayoutStyle::CustomBuilder) {
        const auto& items = cfg_.customItems;
        for (const auto& it : items) {
            if (!it.enabled) continue;
            auto ev = EvaluateCustomItem(it, snap, cfg_, false);
            if (!ev.available) continue;

            if (ev.kind == MetricKind::Spacer ||
                ev.kind == MetricKind::CategoryHeader ||
                ev.kind == MetricKind::FrametimeGraph ||
                !ev.sameRowAsPrev ||
                customRows.empty() ||
                customRows.back().front().kind == MetricKind::Spacer ||
                customRows.back().front().kind == MetricKind::CategoryHeader ||
                customRows.back().front().kind == MetricKind::FrametimeGraph) {
                customRows.push_back({std::move(ev)});
            } else {
                customRows.back().push_back(std::move(ev));
            }
        }
        if (customRows.empty()) {
            ResolvedCustomItem fallback{};
            fallback.label = L"HUD";
            fallback.value = L"ON";
            fallback.labelColorRgb = 0x34D399;
            fallback.valueColorRgb = 0xFFFFFF;
            customRows.push_back({fallback});
        }
    } else if (effectiveLayout == LayoutStyle::ClassicOsd) {
        BuildClassicOsdRows(snap, osdRows, showGraph);
    } else {
        BuildChips(snap, row1, row2, showGraph);
        if (effectiveLayout == LayoutStyle::SingleRow && !row2.empty()) {
            for (auto& c : row2) row1.push_back(std::move(c));
            row2.clear();
        }
    }

    // 3. Measure target dimensions
    float padX = (effectiveLayout == LayoutStyle::ClassicOsd && cfg_.theme == UiTheme::ClassicRtss) ? (10.0f * s) : (14.0f * s);
    float padY = (effectiveLayout == LayoutStyle::ClassicOsd && cfg_.theme == UiTheme::ClassicRtss) ? (8.0f * s) : (8.0f * s);
    float chipGap = 11.0f * s;
    float groupExtraGap = 10.0f * s;
    float ledSpace = 15.0f * s;
    float graphW = showGraph ? (116.0f * s) : 0.0f;
    float graphH = 25.0f * s;

    // Classic OSD column layout with optional crisp micro-headers per cell
    bool showSubLabels = (effectiveLayout == LayoutStyle::ClassicOsd && cfg_.rtssColumnLabels);
    float osdLabelColW = 54.0f * s;
    float osdSubH = showSubLabels ? (10.5f * s) : 0.0f;
    float osdValH = 19.5f * s;
    float osdRowGap = showSubLabels ? (4.5f * s) : (2.5f * s);
    float osdRowStride = osdSubH + osdValH + osdRowGap;
    float osdColGap = 15.0f * s;
    float osdGraphH = 48.0f * s;
    std::vector<float> osdCellColW;
    std::vector<float> osdValColW;
    std::vector<float> osdUnitColW;

    auto measureChip = [&](const MetricChip& c) -> float {
        float w = 0.0f;
        if (!c.label.empty()) w += MeasureTextWidth(c.label, fmtLabel_) + 4.0f * s;
        w += MeasureTextWidth(c.value, c.isHero ? fmtHero_ : fmtValue_);
        if (!c.unit.empty()) w += 1.5f * s + MeasureTextWidth(c.unit, fmtUnit_);
        return w;
    };

    auto measureRowWidth = [&](const std::vector<MetricChip>& r, bool includeLed, bool includeGraph) -> float {
        float w = padX * 2.0f;
        if (includeLed) w += ledSpace;
        for (size_t i = 0; i < r.size(); ++i) {
            if (i > 0) {
                w += chipGap;
                if (r[i].startNewGroup && cfg_.showDividers) w += groupExtraGap;
            }
            w += measureChip(r[i]);
        }
        if (includeGraph) w += 12.0f * s + graphW;
        return w;
    };

    float targetW = 180.0f * s;
    float targetH = 38.0f * s;

    // CustomBuilder geometry
    float cbRowH = 22.0f * s;
    float cbSpacerH = 11.0f * s;
    float cbGraphH = 46.0f * s;
    float cbMaxLabelW = 0.0f;
    float cbMaxValUnitW = 0.0f;

    if (effectiveLayout == LayoutStyle::CustomBuilder) {
        float maxInlineW = 150.0f * s;
        float totalH = padY * 2.0f;
        for (const auto& r : customRows) {
            if (r.front().kind == MetricKind::Spacer) {
                totalH += cbSpacerH;
                continue;
            }
            if (r.front().kind == MetricKind::FrametimeGraph) {
                totalH += cbGraphH + 4.0f * s;
                maxInlineW = std::max(maxInlineW, 250.0f * s);
                continue;
            }
            if (r.front().kind == MetricKind::CategoryHeader) {
                totalH += cbRowH;
                maxInlineW = std::max(maxInlineW, MeasureTextWidth(r.front().label, fmtOsdBold_) + 12.0f * s);
                continue;
            }
            totalH += cbRowH;
            if (r.size() == 1) {
                const auto& it = r[0];
                float lw = it.label.empty() ? 0.0f : MeasureTextWidth(it.label, fmtOsdBold_);
                float vw = MeasureTextWidth(it.value, fmtOsdBold_);
                float uw = it.unit.empty() ? 0.0f : (2.5f * s + MeasureTextWidth(it.unit, fmtOsdUnit_));
                cbMaxLabelW = std::max(cbMaxLabelW, lw);
                cbMaxValUnitW = std::max(cbMaxValUnitW, vw + uw);
            } else {
                float w = 0.0f;
                for (size_t i = 0; i < r.size(); ++i) {
                    if (i > 0) w += 12.0f * s;
                    if (!r[i].label.empty()) w += MeasureTextWidth(r[i].label, fmtOsdBold_) + 6.0f * s;
                    w += MeasureTextWidth(r[i].value, fmtOsdBold_);
                    if (!r[i].unit.empty()) w += 2.5f * s + MeasureTextWidth(r[i].unit, fmtOsdUnit_);
                }
                maxInlineW = std::max(maxInlineW, w);
            }
        }
        float singleColW = cbMaxLabelW + (cbMaxLabelW > 0.0f ? 24.0f * s : 0.0f) + cbMaxValUnitW;
        targetW = padX * 2.0f + std::max(singleColW, maxInlineW);
        targetH = std::max(36.0f * s, totalH);
    } else if (effectiveLayout == LayoutStyle::ClassicOsd) {
        size_t maxCols = 0;
        for (const auto& r : osdRows) {
            osdLabelColW = std::max(osdLabelColW, MeasureTextWidth(r.label, fmtOsdBold_) + 14.0f * s);
            maxCols = std::max(maxCols, r.cells.size());
        }
        osdValColW.assign(maxCols, 34.0f * s);
        osdUnitColW.assign(maxCols, 18.0f * s);
        osdCellColW.assign(maxCols, 54.0f * s);

        for (const auto& r : osdRows) {
            for (size_t c = 0; c < r.cells.size(); ++c) {
                float vw = MeasureTextWidth(r.cells[c].value, fmtOsdBold_) + 3.0f * s;
                float uw = r.cells[c].unit.empty() ? 0.0f : (MeasureTextWidth(r.cells[c].unit, fmtOsdUnit_) + 5.0f * s);
                float sw = showSubLabels ? (MeasureTextWidth(r.cells[c].subLabel, fmtOsdSub_) + 4.0f * s) : 0.0f;
                osdValColW[c] = std::max(osdValColW[c], vw);
                osdUnitColW[c] = std::max(osdUnitColW[c], uw);
                osdCellColW[c] = std::max(osdCellColW[c], std::max(osdValColW[c] + osdUnitColW[c] + 3.0f * s, sw));
            }
        }
        float colsTotalW = osdLabelColW;
        for (size_t c = 0; c < maxCols; ++c) {
            colsTotalW += osdCellColW[c] + (c + 1 < maxCols ? osdColGap : 0.0f);
        }
        targetW = std::max(showGraph ? 340.0f * s : 200.0f * s, padX * 2.0f + colsTotalW);
        targetH = padY * 2.0f + static_cast<float>(osdRows.size()) * osdRowStride + (showGraph ? (osdGraphH + 6.0f * s) : 0.0f);
    } else if (effectiveLayout == LayoutStyle::CompactVertical) {
        std::vector<MetricChip> all = row1;
        for (const auto& c : row2) all.push_back(c);
        float maxW = 132.0f * s;
        for (const auto& c : all) {
            float lw = c.label.empty() ? 0.0f : (MeasureTextWidth(c.label, fmtLabel_) + 10.0f * s);
            float vw = MeasureTextWidth(c.value, c.isHero ? fmtHero_ : fmtValue_) +
                       (c.unit.empty() ? 0.0f : (2.0f * s + MeasureTextWidth(c.unit, fmtUnit_)));
            maxW = std::max(maxW, lw + vw + padX * 2.0f + 8.0f * s);
        }
        targetW = maxW;
        float lineH = 20.5f * s;
        targetH = padY * 2.0f + static_cast<float>(all.size()) * lineH + (showGraph ? (graphH + 10.0f * s) : 0.0f);
    } else if (effectiveLayout == LayoutStyle::TwoRowCard && !row2.empty()) {
        float w1 = measureRowWidth(row1, true, showGraph);
        float w2 = measureRowWidth(row2, false, false);
        targetW = std::max(w1, w2);
        targetH = padY * 2.0f + 26.0f * s + 7.0f * s + 20.0f * s;
    } else {
        targetW = measureRowWidth(row1, true, showGraph);
        targetH = std::max(36.0f * s, padY * 2.0f + 22.0f * s);
    }

    if (firstFrame_) {
        animPillW_ = targetW;
        animPillH_ = targetH;
        firstFrame_ = false;
        isAnimating_ = false;
    } else {
        animPillW_ += (targetW - animPillW_) * 0.30f;
        animPillH_ += (targetH - animPillH_) * 0.30f;
        if (std::fabs(targetW - animPillW_) < 0.7f) animPillW_ = targetW;
        if (std::fabs(targetH - animPillH_) < 0.7f) animPillH_ = targetH;
        isAnimating_ = (std::fabs(targetW - animPillW_) > 0.7f || std::fabs(targetH - animPillH_) > 0.7f);
    }

    UpdateWindowGeometry(animPillW_, animPillH_);
    if (!d2dTarget_) return;

    // 4. Begin Direct2D draw
    d2dCtx_->BeginDraw();
    d2dCtx_->Clear(D2D1::ColorF(0, 0, 0, 0));
    d2dCtx_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    d2dCtx_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    D2D1_RECT_F pillRect = D2D1::RectF(kGlowPad, kGlowPad, kGlowPad + animPillW_, kGlowPad + animPillH_);
    float maxRadius = std::min(animPillW_, animPillH_) * 0.5f;
    float radius = std::min(cfg_.cornerRadius * s, maxRadius);
    D2D1_ROUNDED_RECT pillRR = D2D1::RoundedRect(pillRect, radius, radius);

    // 4a. Soft outer glow (reusing cached solidBrush_)
    if (cfg_.glowEffect && pal.drawBg && pal.glowAlpha > 0.01f) {
        float alertBoost = (snap.health == HealthState::Critical) ? (0.14f + 0.14f * pulse) : 0.0f;
        float baseGlow = pal.glowAlpha + alertBoost;
        for (int i = 3; i >= 1; --i) {
            float expand = static_cast<float>(i) * 3.0f;
            float a = baseGlow * (0.28f / static_cast<float>(i));
            solidBrush_->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, a));
            D2D1_RECT_F gr = D2D1::RectF(pillRect.left - expand, pillRect.top - expand,
                                         pillRect.right + expand, pillRect.bottom + expand);
            d2dCtx_->FillRoundedRectangle(D2D1::RoundedRect(gr, radius + expand * 0.6f, radius + expand * 0.6f), solidBrush_);
        }
    }

    // 4b. Background gradient + border
    if (pal.drawBg) {
        D2D1_GRADIENT_STOP stops[2] = { {0.0f, pal.bgTop}, {1.0f, pal.bgBottom} };
        ID2D1GradientStopCollection* sc = nullptr;
        if (SUCCEEDED(d2dCtx_->CreateGradientStopCollection(stops, 2, &sc)) && sc) {
            ID2D1LinearGradientBrush* bg = nullptr;
            if (SUCCEEDED(d2dCtx_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(pillRect.left, pillRect.top),
                                                        D2D1::Point2F(pillRect.left, pillRect.bottom)),
                    sc, &bg)) && bg) {
                d2dCtx_->FillRoundedRectangle(pillRR, bg);
                bg->Release();
            }
            sc->Release();
        }

        if (pal.topSheen.a > 0.01f) {
            solidBrush_->SetColor(pal.topSheen);
            float inset = std::min(radius * 0.6f, 14.0f);
            d2dCtx_->DrawLine(D2D1::Point2F(pillRect.left + inset, pillRect.top + 1.0f),
                              D2D1::Point2F(pillRect.right - inset, pillRect.top + 1.0f), solidBrush_, 1.0f);
        }

        if (cfg_.borderIntensity > 0.02f && pal.borderWidth > 0.01f) {
            D2D1_COLOR_F bc = pal.borderColor;
            if (snap.health == HealthState::Critical) bc.a = std::min(1.0f, bc.a + 0.30f * pulse);
            if (dragging_) bc = D2D1::ColorF(0.22f, 0.74f, 0.97f, 0.95f); // Bright cyan highlight while Alt+Dragging!
            solidBrush_->SetColor(bc);
            d2dCtx_->DrawRoundedRectangle(pillRR, solidBrush_, pal.borderWidth);
        }
    } else if (dragging_) {
        solidBrush_->SetColor(D2D1::ColorF(0.22f, 0.74f, 0.97f, 0.85f));
        d2dCtx_->DrawRoundedRectangle(pillRR, solidBrush_, 1.5f);
    }

    auto drawStatusDot = [&](float cx, float cy) {
        float dotR = 3.6f * s;
        float haloAlpha = (snap.health == HealthState::Critical) ? (0.35f + 0.35f * pulse) : 0.25f;
        solidBrush_->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, haloAlpha));
        d2dCtx_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), dotR * 2.1f, dotR * 2.1f), solidBrush_);
        solidBrush_->SetColor(accent);
        d2dCtx_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), dotR, dotR), solidBrush_);
    };

    auto drawHorizontalRow = [&](const std::vector<MetricChip>& r, float rowTop, float rowH, bool withLed, bool withGraph) {
        float x = pillRect.left + padX;
        float midY = rowTop + rowH * 0.5f;
        if (withLed) {
            drawStatusDot(x + 3.5f * s, midY);
            x += ledSpace;
        }
        for (size_t i = 0; i < r.size(); ++i) {
            const auto& c = r[i];
            if (i > 0) {
                if (c.startNewGroup && cfg_.showDividers) {
                    float dx = x + (chipGap + groupExtraGap) * 0.5f - chipGap * 0.1f;
                    solidBrush_->SetColor(pal.divider);
                    d2dCtx_->DrawLine(D2D1::Point2F(dx, rowTop + 4.0f * s),
                                      D2D1::Point2F(dx, rowTop + rowH - 4.0f * s), solidBrush_, 1.0f);
                    x += chipGap + groupExtraGap;
                } else {
                    x += chipGap;
                }
            }
            if (!c.label.empty()) {
                float lw = MeasureTextWidth(c.label, fmtLabel_);
                DrawTextTabular(c.label, fmtLabel_, D2D1::RectF(x, rowTop + 1.0f * s, x + lw + 4.0f, rowTop + rowH), pal.textLabel);
                x += lw + 4.0f * s;
            }
            IDWriteTextFormat* vfmt = c.isHero ? fmtHero_ : fmtValue_;
            float vw = MeasureTextWidth(c.value, vfmt);
            uint32_t col = (c.isHero && snap.hasFrames) ? targetRgb : c.valueColorRgb;
            DrawTextTabular(c.value, vfmt, D2D1::RectF(x, rowTop, x + vw + 4.0f, rowTop + rowH), RgbToD2D(col, 0.98f));
            x += vw;
            if (!c.unit.empty()) {
                x += 1.5f * s;
                float uw = MeasureTextWidth(c.unit, fmtUnit_);
                DrawTextTabular(c.unit, fmtUnit_, D2D1::RectF(x, rowTop + 1.5f * s, x + uw + 4.0f, rowTop + rowH), pal.textUnit);
                x += uw;
            }
        }
        if (withGraph) {
            float gx = pillRect.right - padX - graphW;
            float gy = midY - graphH * 0.5f;
            DrawFrametimeGraph(snap, D2D1::RectF(gx, gy, gx + graphW, gy + graphH), accent, pal);
        }
    };

    // 5. Render layout
    if (effectiveLayout == LayoutStyle::CustomBuilder) {
        bool useShadow = (cfg_.theme == UiTheme::ClassicRtss || cfg_.theme == UiTheme::MinimalStealth || cfg_.bgOpacity < 0.65f);
        float y = pillRect.top + padY;
        float contentLeft = pillRect.left + padX;
        float contentRight = pillRect.right - padX;

        for (const auto& r : customRows) {
            if (r.front().kind == MetricKind::Spacer) {
                y += cbSpacerH;
                continue;
            }
            if (r.front().kind == MetricKind::FrametimeGraph) {
                D2D1_COLOR_F lc = RgbToD2D(r.front().labelColorRgb, 0.96f);
                DrawClassicFrametimeGraph(snap, D2D1::RectF(contentLeft, y, contentRight, y + cbGraphH), lc, s);
                y += cbGraphH + 4.0f * s;
                continue;
            }
            if (r.front().kind == MetricKind::CategoryHeader) {
                const auto& hdr = r.front();
                float lw = MeasureTextWidth(hdr.label, fmtOsdBold_);
                DrawTextTabular(hdr.label, fmtOsdBold_, D2D1::RectF(contentLeft, y, contentRight, y + cbRowH),
                                RgbToD2D(hdr.labelColorRgb, 0.98f), useShadow);
                if (cfg_.showDividers && contentLeft + lw + 10.0f * s < contentRight) {
                    solidBrush_->SetColor(RgbToD2D(hdr.labelColorRgb, 0.28f));
                    d2dCtx_->DrawLine(D2D1::Point2F(contentLeft + lw + 8.0f * s, y + cbRowH * 0.52f),
                                      D2D1::Point2F(contentRight, y + cbRowH * 0.52f), solidBrush_, 1.0f);
                }
                y += cbRowH;
                continue;
            }

            if (r.size() == 1) {
                // Iconic split left-label / right-aligned value + superscript unit (exact uploaded screenshot aesthetic!)
                const auto& it = r[0];
                if (!it.label.empty()) {
                    DrawTextTabular(it.label, fmtOsdBold_,
                                    D2D1::RectF(contentLeft, y, contentRight - cbMaxValUnitW, y + cbRowH),
                                    RgbToD2D(it.labelColorRgb, 0.98f), useShadow);
                }
                float vw = MeasureTextWidth(it.value, fmtOsdBold_);
                float uw = it.unit.empty() ? 0.0f : MeasureTextWidth(it.unit, fmtOsdUnit_);
                float unitW = it.unit.empty() ? 0.0f : (2.5f * s + uw);
                float valX = contentRight - unitW - vw;
                D2D1_COLOR_F vc = RgbToD2D(it.valueColorRgb, 0.98f);
                DrawTextTabular(it.value, fmtOsdBold_, D2D1::RectF(valX, y, valX + vw + 4.0f, y + cbRowH), vc, useShadow);
                if (!it.unit.empty()) {
                    float ux = contentRight - uw;
                    DrawTextTabular(it.unit, fmtOsdUnit_, D2D1::RectF(ux, y + 2.2f * s, ux + uw + 6.0f, y + cbRowH), vc, useShadow);
                }
            } else {
                // Multiple items grouped inline on the same row
                float x = contentLeft;
                for (size_t i = 0; i < r.size(); ++i) {
                    if (i > 0) {
                        if (cfg_.showDividers) {
                            solidBrush_->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f));
                            d2dCtx_->DrawLine(D2D1::Point2F(x + 6.0f * s, y + 4.0f * s),
                                              D2D1::Point2F(x + 6.0f * s, y + cbRowH - 4.0f * s), solidBrush_, 0.9f);
                        }
                        x += 12.0f * s;
                    }
                    const auto& it = r[i];
                    if (!it.label.empty()) {
                        float lw = MeasureTextWidth(it.label, fmtOsdBold_);
                        DrawTextTabular(it.label, fmtOsdBold_, D2D1::RectF(x, y, x + lw + 4.0f, y + cbRowH),
                                        RgbToD2D(it.labelColorRgb, 0.98f), useShadow);
                        x += lw + 6.0f * s;
                    }
                    float vw = MeasureTextWidth(it.value, fmtOsdBold_);
                    D2D1_COLOR_F vc = RgbToD2D(it.valueColorRgb, 0.98f);
                    DrawTextTabular(it.value, fmtOsdBold_, D2D1::RectF(x, y, x + vw + 4.0f, y + cbRowH), vc, useShadow);
                    x += vw;
                    if (!it.unit.empty()) {
                        x += 2.5f * s;
                        float uw = MeasureTextWidth(it.unit, fmtOsdUnit_);
                        DrawTextTabular(it.unit, fmtOsdUnit_, D2D1::RectF(x, y + 2.2f * s, x + uw + 6.0f, y + cbRowH), vc, useShadow);
                        x += uw;
                    }
                }
            }
            y += cbRowH;
        }
    } else if (effectiveLayout == LayoutStyle::ClassicOsd) {
        bool useShadow = (cfg_.theme == UiTheme::ClassicRtss || cfg_.theme == UiTheme::MinimalStealth || cfg_.bgOpacity < 0.55f);
        D2D1_COLOR_F subLblCol = D2D1::ColorF(0.68f * br, 0.74f * br, 0.82f * br, 0.88f);
        float y = pillRect.top + padY;

        for (size_t ri = 0; ri < osdRows.size(); ++ri) {
            const auto& r = osdRows[ri];
            if (ri > 0 && cfg_.showDividers) {
                solidBrush_->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f));
                d2dCtx_->DrawLine(D2D1::Point2F(pillRect.left + padX, y - osdRowGap * 0.45f),
                                  D2D1::Point2F(pillRect.right - padX, y - osdRowGap * 0.45f), solidBrush_, 0.75f);
            }

            float x = pillRect.left + padX;
            // Category label aligned vertically with the value line
            DrawTextTabular(r.label, fmtOsdBold_,
                            D2D1::RectF(x, y + osdSubH, x + osdLabelColW, y + osdSubH + osdValH),
                            RgbToD2D(r.labelColorRgb, 0.98f), useShadow);
            x += osdLabelColW;

            for (size_t c = 0; c < r.cells.size(); ++c) {
                const auto& cell = r.cells[c];
                float colW = osdCellColW[c];
                float vw = MeasureTextWidth(cell.value, fmtOsdBold_);
                float uw = cell.unit.empty() ? 0.0f : MeasureTextWidth(cell.unit, fmtOsdUnit_);
                float valBlockW = vw + (cell.unit.empty() ? 0.0f : (2.5f * s + uw));
                float cellStartX = x;

                // Subtle micro-caption directly above each number (e.g. TEMP, USE, CLOCK, POWER, FAN, VRAM, 1% LOW)
                if (showSubLabels && !cell.subLabel.empty()) {
                    DrawTextTabular(cell.subLabel, fmtOsdSub_,
                                    D2D1::RectF(cellStartX, y, cellStartX + colW + 4.0f, y + osdSubH + 2.0f),
                                    subLblCol, useShadow);
                }

                // Crisp left-aligned under its micro-caption (or right-aligned in pure RTSS no-label mode)
                float valX = showSubLabels ? cellStartX : (x + std::max(0.0f, osdValColW[c] - vw));
                D2D1_COLOR_F vc = RgbToD2D(cell.colorRgb, 0.98f);
                DrawTextTabular(cell.value, fmtOsdBold_,
                                D2D1::RectF(valX, y + osdSubH, valX + vw + 4.0f, y + osdSubH + osdValH),
                                vc, useShadow);
                if (!cell.unit.empty()) {
                    float ux = showSubLabels ? (valX + vw + 2.5f * s) : (x + osdValColW[c] + 3.0f * s);
                    DrawTextTabular(cell.unit, fmtOsdUnit_,
                                    D2D1::RectF(ux, y + osdSubH + 2.2f * s, ux + uw + 6.0f, y + osdSubH + osdValH),
                                    vc, useShadow);
                }
                (void)valBlockW;
                x += colW + osdColGap;
            }
            y += osdRowStride;
        }

        if (showGraph) {
            y += 3.0f * s;
            D2D1_COLOR_F lineCol = (cfg_.theme == UiTheme::ClassicRtss) ? RgbToD2D(0xD69090, 0.95f) : accent;
            DrawClassicFrametimeGraph(snap, D2D1::RectF(pillRect.left + padX, y, pillRect.right - padX, y + osdGraphH), lineCol, s);
        }
    } else if (effectiveLayout == LayoutStyle::CompactVertical) {
        std::vector<MetricChip> all = row1;
        for (const auto& c : row2) all.push_back(c);

        float y = pillRect.top + padY;
        float lineH = 20.5f * s;
        for (size_t i = 0; i < all.size(); ++i) {
            const auto& c = all[i];
            if (i > 0 && c.startNewGroup && cfg_.showDividers) {
                solidBrush_->SetColor(pal.divider);
                d2dCtx_->DrawLine(D2D1::Point2F(pillRect.left + padX, y),
                                  D2D1::Point2F(pillRect.right - padX, y), solidBrush_, 0.8f);
            }
            float leftX = pillRect.left + padX;
            if (i == 0) {
                drawStatusDot(leftX + 3.0f * s, y + lineH * 0.5f);
                leftX += 13.0f * s;
            }
            if (!c.label.empty()) {
                float lw = MeasureTextWidth(c.label, fmtLabel_);
                DrawTextTabular(c.label, fmtLabel_, D2D1::RectF(leftX, y, leftX + lw + 6.0f, y + lineH), pal.textLabel);
            }
            IDWriteTextFormat* vfmt = c.isHero ? fmtHero_ : fmtValue_;
            float vw = MeasureTextWidth(c.value, vfmt);
            float uw = c.unit.empty() ? 0.0f : (2.0f * s + MeasureTextWidth(c.unit, fmtUnit_));
            float rx = pillRect.right - padX - vw - uw;
            uint32_t col = (c.isHero && snap.hasFrames) ? targetRgb : c.valueColorRgb;
            DrawTextTabular(c.value, vfmt, D2D1::RectF(rx, y, rx + vw + 4.0f, y + lineH), RgbToD2D(col, 0.98f));
            if (!c.unit.empty()) {
                DrawTextTabular(c.unit, fmtUnit_, D2D1::RectF(rx + vw + 2.0f * s, y + 1.5f * s, pillRect.right - padX + 4.0f, y + lineH), pal.textUnit);
            }
            y += lineH;
        }
        if (showGraph) {
            y += 5.0f * s;
            DrawFrametimeGraph(snap, D2D1::RectF(pillRect.left + padX, y, pillRect.right - padX, y + graphH), accent, pal);
        }
    } else if (effectiveLayout == LayoutStyle::TwoRowCard && !row2.empty()) {
        float row1Top = pillRect.top + padY;
        float row1H = 26.0f * s;
        drawHorizontalRow(row1, row1Top, row1H, true, showGraph);

        float divY = row1Top + row1H + 3.5f * s;
        if (cfg_.showDividers) {
            solidBrush_->SetColor(pal.divider);
            d2dCtx_->DrawLine(D2D1::Point2F(pillRect.left + padX, divY),
                              D2D1::Point2F(pillRect.right - padX, divY), solidBrush_, 0.85f);
        }
        drawHorizontalRow(row2, divY + 3.5f * s, 20.0f * s, false, false);
    } else {
        drawHorizontalRow(row1, pillRect.top + padY, animPillH_ - padY * 2.0f, true, showGraph);
    }

    HRESULT hr = d2dCtx_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        ReleaseDeviceResources();
        CreateDeviceResources();
        return;
    }

    // Present(0, 0): VRR / G-Sync / FreeSync friendly — never stalls DWM MPO at 60Hz VSync!
    swapChain_->Present(0, 0);
}

} // namespace hud
