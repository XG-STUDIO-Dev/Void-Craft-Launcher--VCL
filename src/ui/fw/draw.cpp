#include "ui/fw/draw.h"

#include <dwrite_3.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace ui {

namespace {
const wchar_t* kUiFont = L"Segoe UI Variable Text";
const wchar_t* kIconFont = L"Segoe Fluent Icons";

ID2D1Factory1* gFactoryForText = nullptr;
IDWriteFactory* gDWrite = nullptr;

bool EnsureDWrite() {
    if (gDWrite) return true;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   (IUnknown**)&gDWrite)))
        return false;
    return true;
}
} // namespace

struct Renderer::TextFmt {
    IDWriteTextFormat* fmt = nullptr;
    float px = 0;
    ~TextFmt() {
        if (fmt) fmt->Release();
    }
};

struct Renderer::Bitmap {
    ID2D1Bitmap1* bmp = nullptr;
    float w = 0, h = 0;
    ~Bitmap() {
        if (bmp) bmp->Release();
    }
};

bool Renderer::Init(HWND hwnd, float dpi) {
    hwnd_ = hwnd;
    dpi_ = dpi > 0 ? dpi : 96.f;
    D2D1_FACTORY_OPTIONS fo{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo,
                                 (void**)&factory_))) { return false; }
    gFactoryForText = factory_;
    if (!EnsureDWrite()) { return false; }
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&wic_));
    if (!CreateDevice()) { return false; }
    if (!CreateSwapChain()) { return false; }
    Resize();
    return Valid();
}

void Renderer::Release() {
    DropBackdrop();
    for (auto& kv : fmts_) delete kv.second;
    fmts_.clear();
    images_.clear();
    if (noiseBrush_) noiseBrush_->Release();
    if (noise_) noise_->Release();
    if (fxMat_) fxMat_->Release();
    if (fxSat_) fxSat_->Release();
    if (fxBlur_) fxBlur_->Release();
    if (brush_) brush_->Release();
    if (swapBmp_) swapBmp_->Release();
    if (layer_) layer_->Release();
    if (dc2_) dc2_->Release();
    if (dc_) dc_->Release();
    if (d2dDevice_) d2dDevice_->Release();
    if (swap_) swap_->Release();
    if (d3d_) d3d_->Release();
    if (factory_) factory_->Release();
    if (wic_) wic_->Release();
    hwnd_ = nullptr;
    d3d_ = nullptr;
    swap_ = nullptr;
    factory_ = nullptr;
    d2dDevice_ = nullptr;
    dc_ = nullptr;
    dc2_ = nullptr;
    layer_ = nullptr;
    swapBmp_ = nullptr;
    brush_ = nullptr;
    noise_ = nullptr;
    noiseBrush_ = nullptr;
    fxBlur_ = fxSat_ = fxMat_ = nullptr;
    wic_ = nullptr;
}

bool Renderer::CreateDevice() {
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                   D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 4,
                                   D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 4,
                               D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    if (FAILED(hr)) return false;
    ComPtr<IDXGIDevice> dxgi;
    if (FAILED(d3d_->QueryInterface(IID_PPV_ARGS(&dxgi)))) return false;
    if (FAILED(factory_->CreateDevice(dxgi.Get(), &d2dDevice_))) return false;
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_)))
        return false;
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc2_)))
        return false;
    dc_->SetDpi(dpi_, dpi_);
    dc2_->SetDpi(dpi_, dpi_);
    dc_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    dc2_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    dc_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    dc2_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

bool Renderer::CreateSwapChain() {
    ComPtr<IDXGIDevice> dxgiDev;
    if (FAILED(d3d_->QueryInterface(IID_PPV_ARGS(&dxgiDev)))) return false;
    ComPtr<IDXGIAdapter> adapter;
    dxgiDev->GetAdapter(&adapter);
    ComPtr<IDXGIFactory2> dxgiFactory;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&dxgiFactory)))) return false;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UINT pxW = (UINT)std::max(1L, rc.right - rc.left);
    UINT pxH = (UINT)std::max(1L, rc.bottom - rc.top);

    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = pxW;
    d.Height = pxH;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    return SUCCEEDED(dxgiFactory->CreateSwapChainForHwnd(d3d_, hwnd_, &d, nullptr, nullptr, &swap_));
}

bool Renderer::CreateTargets() {
    if (swapBmp_) { swapBmp_->Release(); swapBmp_ = nullptr; }
    if (layer_) { layer_->Release(); layer_ = nullptr; }
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UINT pxW = (UINT)std::max(1L, rc.right - rc.left);
    UINT pxH = (UINT)std::max(1L, rc.bottom - rc.top);
    w_ = pxW * 96.f / dpi_;
    h_ = pxH * 96.f / dpi_;

    ComPtr<IDXGISurface> surf;
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surf)))) return false;
    D2D1_BITMAP_PROPERTIES1 bp{};
    bp.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    bp.dpiX = bp.dpiY = dpi_;
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    if (FAILED(dc_->CreateBitmapFromDxgiSurface(surf.Get(), nullptr, &swapBmp_))) return false;

    D2D1_BITMAP_PROPERTIES1 lp{};
    lp.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    lp.dpiX = lp.dpiY = dpi_;
    lp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
    if (FAILED(dc_->CreateBitmap(D2D1::SizeU(pxW, pxH), nullptr, 0, &lp, &layer_))) return false;

    if (!brush_) dc_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0), &brush_);
    return true;
}

void Renderer::Resize() {
    if (!swap_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UINT pxW = (UINT)std::max(1L, rc.right - rc.left);
    UINT pxH = (UINT)std::max(1L, rc.bottom - rc.top);
    if (pxW == 0 || pxH == 0) return;
    if (swapBmp_) { swapBmp_->Release(); swapBmp_ = nullptr; }
    if (layer_) { layer_->Release(); layer_ = nullptr; }
    dc_->SetTarget(nullptr);
    swap_->ResizeBuffers(0, pxW, pxH, DXGI_FORMAT_UNKNOWN, 0);
    CreateTargets();
    MarkBackdropDirty();
}

void Renderer::SetTokens(const Tokens& t) {
    tok_ = t;
    MarkBackdropDirty();
}

void Renderer::SetBackground(const Background& bg) {
    bg_ = bg;
    if (bg_.image != imgPath_) {
        imgPath_ = bg_.image;
        if (imgBmp_) { imgBmp_->Release(); imgBmp_ = nullptr; }

        if (!bg_.image.empty()) {
            auto img = LoadBitmap(bg_.image);
            if (img && img->bmp) {
                img->bmp->AddRef();
                imgBmp_ = img->bmp;
            }
        }
    }
    MarkBackdropDirty();
}

void Renderer::MarkBackdropDirty() {
    backdropDirty_ = true;
}

void Renderer::DropBackdrop() {
    if (bgBase_) { bgBase_->Release(); bgBase_ = nullptr; }
    if (bgBlur_) { bgBlur_->Release(); bgBlur_ = nullptr; }
}

bool Renderer::BuildBackdrop() {
    if (!dc2_) return false;
    DropBackdrop();
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UINT pxW = (UINT)std::max(1L, rc.right - rc.left);
    UINT pxH = (UINT)std::max(1L, rc.bottom - rc.top);
    if (!pxW || !pxH) return false;

    D2D1_BITMAP_PROPERTIES1 bp{};
    bp.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    bp.dpiX = bp.dpiY = dpi_;
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;

    if (FAILED(dc2_->CreateBitmap(D2D1::SizeU(pxW, pxH), nullptr, 0, &bp, &bgBase_))) return false;
    dc2_->SetTarget(bgBase_);
    dc2_->BeginDraw();
    dc2_->SetTransform(D2D1::Matrix3x2F::Identity());
    if (bg_.kind == BgKind::Image && imgBmp_) {
        D2D1_COLOR_F base = tok_.bgBase;
        dc2_->Clear(base);
        D2D1_SIZE_F is = imgBmp_->GetSize();
        float sx = w_ / std::max(1.f, is.width), sy = h_ / std::max(1.f, is.height);
        float s = std::max(sx, sy);
        float dw = is.width * s, dh = is.height * s;
        D2D1_RECT_F dst{ (w_ - dw) * .5f, (h_ - dh) * .5f, (w_ - dw) * .5f + dw,
                         (h_ - dh) * .5f + dh };
        dc2_->DrawBitmap(imgBmp_, dst, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        if (bg_.imageDim > 0.f) {
            ComPtr<ID2D1SolidColorBrush> dimBrush;
            dc2_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, bg_.imageDim), &dimBrush);
            if (dimBrush) dc2_->FillRectangle(D2D1::RectF(0, 0, w_, h_), dimBrush.Get());
        }
    } else if (bg_.kind == BgKind::Gradient) {
        ComPtr<ID2D1GradientStopCollection> stops;
        D2D1_GRADIENT_STOP gs[2] = { { 0.f, bg_.from }, { 1.f, bg_.to } };
        dc2_->CreateGradientStopCollection(gs, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stops);
        ComPtr<ID2D1LinearGradientBrush> gb;
        dc2_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, h_)),
            stops.Get(), &gb);
        dc2_->FillRectangle(D2D1::RectF(0, 0, w_, h_), gb.Get());
    } else {
        dc2_->Clear(bg_.solid);
    }
    dc2_->EndDraw();

    // 模糊 + 饱和度一次成型，材质都从这张图采样（不再在帧中间读回目标）
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
    if (FAILED(dc2_->CreateBitmap(D2D1::SizeU(pxW, pxH), nullptr, 0, &bp, &bgBlur_))) return false;
    if (!fxBlur_) dc2_->CreateEffect(CLSID_D2D1GaussianBlur, &fxBlur_);
    if (!fxSat_) dc2_->CreateEffect(CLSID_D2D1Saturation, &fxSat_);
    if (!fxBlur_ || !fxSat_) return false;
    fxBlur_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, tok_.acrylic.blur * .5f);
    fxBlur_->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, (UINT)D2D1_BORDER_MODE_HARD);
    fxBlur_->SetInput(0, bgBase_);
    fxSat_->SetValue(D2D1_SATURATION_PROP_SATURATION, 1.f + tok_.acrylic.saturation);
    fxSat_->SetInputEffect(0, fxBlur_);

    dc2_->SetTarget(bgBlur_);
    dc2_->BeginDraw();
    dc2_->Clear(D2D1::ColorF(0, 0, 0, 0));
    dc2_->DrawImage(fxSat_, D2D1::Point2F(0, 0));
    dc2_->EndDraw();
    dc2_->SetTarget(nullptr);

    // 噪点贴图
    if (!noise_) {
        const int N = 64;
        std::vector<uint32_t> px((size_t)N * N);
        uint32_t seed = 0x9E3779B9u;
        for (auto& v : px) {
            seed = seed * 1664525u + 1013904223u;
            uint32_t g8 = (seed >> 24) & 0xFFu;
            v = 0xFF000000u | (g8 << 16) | (g8 << 8) | g8;
        }
        D2D1_BITMAP_PROPERTIES1 nb{};
        nb.pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
        nb.dpiX = nb.dpiY = dpi_;
        nb.bitmapOptions = D2D1_BITMAP_OPTIONS_NONE;
        dc_->CreateBitmap(D2D1::SizeU(N, N), px.data(), (UINT)(N * 4), &nb, &noise_);
        if (noise_) {
            D2D1_BITMAP_BRUSH_PROPERTIES bbp{ D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
                                              D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR };
            D2D1_BRUSH_PROPERTIES brp{};
            brp.opacity = 1.f;
            dc_->CreateBitmapBrush(noise_, bbp, brp, &noiseBrush_);
        }
    }
    backdropDirty_ = false;
    return true;
}

ID2D1Bitmap* Renderer::BackdropBitmap() {
    return bgBlur_;
}

void Renderer::BeginFrame() {
    if (!Valid()) return;
    if (backdropDirty_) BuildBackdrop();
    dc_->SetTarget(layer_);
    dc_->BeginDraw();
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());
    dc_->Clear(tok_.bgBase);
}

void Renderer::EndFrame() {
    if (!Valid()) return;
    dc_->EndDraw();
    dc_->SetTarget(swapBmp_);
    dc_->BeginDraw();
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());
    dc_->Clear(tok_.bgBase);
    dc_->DrawBitmap(layer_, D2D1::RectF(0, 0, w_, h_), 1.f,
                    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    dc_->EndDraw();
    dc_->SetTarget(nullptr);
    swap_->Present(1, 0);
}

void Renderer::PaintBackground() {
    if (!bgBase_) return;
    dc_->DrawBitmap(bgBase_, D2D1::RectF(0, 0, w_, h_), 1.f,
                    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

void Renderer::FillRect(D2D1_RECT_F r, D2D1_COLOR_F c) {
    if (c.a <= 0.f) return;
    brush_->SetColor(c);
    dc_->FillRectangle(r, brush_);
}

void Renderer::RRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F c) {
    if (c.a <= 0.f) return;
    brush_->SetColor(c);
    D2D1_ROUNDED_RECT rr{ r, radius, radius };
    dc_->FillRoundedRectangle(rr, brush_);
}

void Renderer::RRectStroke(D2D1_RECT_F r, float radius, D2D1_COLOR_F c, float w) {
    if (c.a <= 0.f || w <= 0.f) return;
    brush_->SetColor(c);
    D2D1_ROUNDED_RECT rr{ r, radius, radius };
    dc_->DrawRoundedRectangle(rr, brush_, w);
}

void Renderer::Line(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_COLOR_F c, float w) {
    brush_->SetColor(c);
    dc_->DrawLine(a, b, brush_, w);
}

void Renderer::Circle(D2D1_POINT_2F c, float radius, D2D1_COLOR_F col) {
    brush_->SetColor(col);
    dc_->FillEllipse(D2D1::Ellipse(c, radius, radius), brush_);
}

void Renderer::ArcRing(D2D1_POINT_2F c, float radius, float from, float sweep, D2D1_COLOR_F col,
                       float w) {
    brush_->SetColor(col);
    ComPtr<ID2D1PathGeometry> path;
    factory_->CreatePathGeometry(&path);
    ComPtr<ID2D1GeometrySink> sink;
    path->Open(&sink);
    sink->BeginFigure(D2D1::Point2F(c.x + radius * cosf(from), c.y + radius * sinf(from)),
                      D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(c.x + radius * cosf(from + sweep), c.y + radius * sinf(from + sweep)),
        D2D1::SizeF(radius, radius), 0.f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
        D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    dc_->DrawGeometry(path.Get(), brush_, w);
}

void Renderer::Material(D2D1_RECT_F r, float radius, const Backdrop& p) {
    if (!bgBlur_) return;
    D2D1_BITMAP_BRUSH_PROPERTIES bbp{ D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                      D2D1_BITMAP_INTERPOLATION_MODE_LINEAR };
    D2D1_BRUSH_PROPERTIES pr{};
    pr.opacity = 1.f;
    ComPtr<ID2D1BitmapBrush> bb;
    dc_->CreateBitmapBrush(bgBlur_, bbp, pr, &bb);
    if (!bb) return;
    bb->SetTransform(D2D1::Matrix3x2F::Translation(-r.left, -r.top));
    D2D1_ROUNDED_RECT rr{ r, radius, radius };
    dc_->FillRoundedRectangle(rr, bb.Get());

    if (p.darken > 0.f)
        FillRect(r, D2D1::ColorF(0, 0, 0, std::min(1.f, p.darken / 100.f)));
    else if (p.darken < 0.f)
        FillRect(r, D2D1::ColorF(1, 1, 1, std::min(1.f, -p.darken / 100.f)));
    if (p.tint > 0.f && p.tintColor.a > 0.f)
        FillRect(r, Alpha(p.tintColor, p.tint * p.tintColor.a));
    if (p.noise > 0.f && noiseBrush_) {
        noiseBrush_->SetOpacity(p.noise);
        dc_->FillRoundedRectangle(rr, noiseBrush_);
    }
    if (p.border > 0.f) RRectStroke(r, radius, p.borderColor, p.border);
}

void Renderer::Shadow(D2D1_RECT_F r, float radius) {
    int steps = 10;
    for (int i = steps; i >= 1; --i) {
        float k = (float)i / steps;
        float spread = tok_.shadowBlur * k;
        D2D1_RECT_F rr{ r.left - spread, r.top - spread + tok_.shadowDy, r.right + spread,
                        r.bottom + spread + tok_.shadowDy };
        RRectStroke(rr, radius + spread, D2D1::ColorF(0, 0, 0, tok_.shadowAlpha * .10f * (1.f - k)),
                    1.6f);
    }
}

Renderer::TextFmt* Renderer::Format(float px, int weight, bool wrap, bool ellipsis) {
    char key[64];
    sprintf_s(key, "%.1f/%d/%d/%d", px, weight, wrap ? 1 : 0, ellipsis ? 1 : 0);
    auto it = fmts_.find(key);
    if (it != fmts_.end()) return it->second;
    if (!EnsureDWrite()) return nullptr;
    auto* f = new TextFmt();
    f->px = px;
    DWRITE_FONT_WEIGHT w = (DWRITE_FONT_WEIGHT)weight;
    if (FAILED(gDWrite->CreateTextFormat(kUiFont, nullptr, w, DWRITE_FONT_STYLE_NORMAL,
                                         DWRITE_FONT_STRETCH_NORMAL, px, L"zh-CN", &f->fmt))) {
        delete f;
        return nullptr;
    }
    f->fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    if (ellipsis) {
        DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        f->fmt->SetTrimming(&trim, nullptr);
    }
    f->fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    f->fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmts_[key] = f;
    return f;
}

void Renderer::Text(D2D1_RECT_F r, const std::wstring& s, float px, int weight, D2D1_COLOR_F c,
                    HAlign ha, VAlign va, bool ellipsis, bool wrap) {
    if (s.empty() || c.a <= 0.f) return;
    TextFmt* f = Format(px, weight, wrap, ellipsis);
    if (!f) return;
    f->fmt->SetTextAlignment(ha == HAlign::Left     ? DWRITE_TEXT_ALIGNMENT_LEADING
                             : ha == HAlign::Center ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                    : DWRITE_TEXT_ALIGNMENT_TRAILING);
    f->fmt->SetParagraphAlignment(va == VAlign::Top     ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR
                                  : va == VAlign::Middle ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                                                         : DWRITE_PARAGRAPH_ALIGNMENT_FAR);
    brush_->SetColor(c);
    dc_->DrawText(s.c_str(), (UINT32)s.size(), f->fmt, r, brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Renderer::TextWidth(const std::wstring& s, float px, int weight) {
    TextFmt* f = Format(px, weight, false, false);
    if (!f || s.empty()) return 0.f;
    IDWriteTextLayout* lay = nullptr;
    if (FAILED(gDWrite->CreateTextLayout(s.c_str(), (UINT32)s.size(), f->fmt, 100000.f, 4000.f,
                                         &lay)))
        return 0.f;
    DWRITE_TEXT_METRICS m{};
    lay->GetMetrics(&m);
    lay->Release();
    return m.width;
}

float Renderer::TextHeight(const std::wstring& s, float px, int weight, float width) {
    TextFmt* f = Format(px, weight, true, false);
    if (!f) return FontLine(px);
    IDWriteTextLayout* lay = nullptr;
    if (FAILED(gDWrite->CreateTextLayout(s.c_str(), (UINT32)s.size(), f->fmt, width, 10000.f,
                                         &lay)))
        return FontLine(px);
    DWRITE_TEXT_METRICS m{};
    lay->GetMetrics(&m);
    lay->Release();
    return m.height;
}

void Renderer::Path(D2D1_RECT_F box, const wchar_t* d, D2D1_COLOR_F c, float stroke) {
    if (!d || c.a <= 0.f) return;
    float bw = box.right - box.left, bh = box.bottom - box.top;
    float s = std::min(bw, bh) / 24.f;
    if (s <= 0.f) return;
    float ox = box.left + (bw - 24.f * s) * .5f;
    float oy = box.top + (bh - 24.f * s) * .5f;

    ComPtr<ID2D1PathGeometry> path;
    if (FAILED(factory_->CreatePathGeometry(&path))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(path->Open(&sink))) return;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);

    float cx = 0, cy = 0;      // 当前点（路径坐标）
    D2D1_POINT_2F start{ 0, 0 };
    bool open = false;
    auto P = [&](float x, float y) {
        return D2D1::Point2F(ox + x * s, oy + y * s);
    };
    auto num = [&](const wchar_t*& p) -> float {
        while (*p == L' ' || *p == L',') ++p;
        wchar_t buf[64]{};
        int n = 0;
        while (*p && ((*p >= L'0' && *p <= L'9') || *p == L'.' || *p == L'-' || *p == L'+') && n < 63)
            buf[n++] = *p++;
        return (float)_wtof(buf);
    };

    const wchar_t* p = d;
    float x1, y1, x2, y2;
    while (*p) {
        while (*p == L' ' || *p == L',') ++p;
        wchar_t cmd = *p;
        if (!cmd || !iswalpha((int)cmd)) break;
        ++p;
        switch (cmd) {
        case L'M':
        case L'm':
            x1 = num(p); y1 = num(p);
            if (open) { sink->EndFigure(D2D1_FIGURE_END_OPEN); open = false; }
            cx = x1; cy = y1;
            start = P(cx, cy);
            sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
            open = true;
            break;
        case L'L':
        case L'l':
            x1 = num(p); y1 = num(p);
            cx = x1; cy = y1;
            sink->AddLine(P(cx, cy));
            break;
        case L'H':
        case L'h':
            cx = num(p);
            sink->AddLine(P(cx, cy));
            break;
        case L'V':
        case L'v':
            cy = num(p);
            sink->AddLine(P(cx, cy));
            break;
        case L'C':
        case L'c':
            x1 = num(p); y1 = num(p);
            x2 = num(p); y2 = num(p);
            cx = num(p); cy = num(p);
            sink->AddBezier(D2D1::BezierSegment(P(x1, y1), P(x2, y2), P(cx, cy)));
            break;
        case L'Z':
        case L'z':
            if (open) {
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                open = false;
            }
            cx = 0; cy = 0;
            break;
        default:
            break;
        }
    }
    if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    brush_->SetColor(c);
    dc_->DrawGeometry(path.Get(), brush_, stroke > 0 ? stroke : 1.4f);
}
void Renderer::PushClip(D2D1_RECT_F r) {
    if (!Valid()) return;
    if (!clipStack_.empty()) {
        D2D1_RECT_F& top = clipStack_.back();
        r.left = std::max(r.left, top.left);
        r.top = std::max(r.top, top.top);
        r.right = std::min(r.right, top.right);
        r.bottom = std::min(r.bottom, top.bottom);
    }
    dc_->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    clipStack_.push_back(r);
}

void Renderer::PopClip() {
    if (clipStack_.empty()) return;
    dc_->PopAxisAlignedClip();
    clipStack_.pop_back();
}

std::shared_ptr<Renderer::Bitmap> Renderer::LoadBitmap(const std::wstring& path) {
    auto it = images_.find(path);
    if (it != images_.end()) return it->second;
    std::shared_ptr<Bitmap> b(new Bitmap());
    if (wic_ && !path.empty()) {
        ComPtr<IWICBitmapDecoder> dec;
        if (SUCCEEDED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                       WICDecodeMetadataCacheOnLoad, &dec))) {
            ComPtr<IWICBitmapFrameDecode> frame;
            if (SUCCEEDED(dec->GetFrame(0, &frame))) {
                ComPtr<IWICFormatConverter> conv;
                wic_->CreateFormatConverter(&conv);
                if (SUCCEEDED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                               WICBitmapDitherTypeNone, nullptr, 0.f,
                                               WICBitmapPaletteTypeCustom))) {
                    D2D1_BITMAP_PROPERTIES1 bp{};
                    bp.pixelFormat =
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
                    bp.dpiX = bp.dpiY = dpi_;
                    ComPtr<ID2D1Bitmap1> bmp;
                    if (SUCCEEDED(dc_->CreateBitmapFromWicBitmap(conv.Get(), bp, &bmp))) {
                        b->bmp = bmp.Detach();
                        D2D1_SIZE_F sz = b->bmp->GetSize();
                        b->w = sz.width;
                        b->h = sz.height;
                    }
                }
            }
        }
    }
    images_[path] = b;
    return b;
}

void Renderer::DrawImage(D2D1_RECT_F r, Bitmap* bmp, float opacity, bool cover) {
    if (!bmp || !bmp->bmp) return;
    if (!cover) {
        dc_->DrawBitmap(bmp->bmp, r, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return;
    }
    float dw = r.right - r.left, dh = r.bottom - r.top;
    float s = std::max(dw / bmp->w, dh / bmp->h);
    float sw = dw / s, sh = dh / s;
    D2D1_RECT_F src{ (bmp->w - sw) * .5f, (bmp->h - sh) * .5f, (bmp->w - sw) * .5f + sw,
                     (bmp->h - sh) * .5f + sh };
    dc_->DrawBitmap(bmp->bmp, r, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
}

} // namespace ui
