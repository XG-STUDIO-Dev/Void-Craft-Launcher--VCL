#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

#include "ui/fw/tokens.h"

namespace ui {

enum class HAlign { Left, Center, Right };
enum class VAlign { Top, Middle, Bottom };

struct Backdrop {
    float blur = 0.f;        // 高斯标准差；0 表示不模糊（退化成直接取背景）
    float darken = 0.f;      // -100 亮化 ~ 100 暗化
    float saturation = 0.f;  // 额外饱和度
    float noise = 0.f;
    float tint = 0.55f;
    D2D1_COLOR_F tintColor{ 1, 1, 1, 1 };
    float border = 1.2f;
    D2D1_COLOR_F borderColor{ 1, 1, 1, .16f };
};

enum class BgKind { Solid, Gradient, Image };

struct Background {
    BgKind kind = BgKind::Gradient;
    D2D1_COLOR_F solid{ .94f, .94f, .94f, 1 };
    D2D1_COLOR_F from{ .96f, .97f, .99f, 1 };
    D2D1_COLOR_F to{ .90f, .93f, .97f, 1 };
    std::wstring image;      // kind == Image 时的本地路径
    float imageDim = .0f;    // 图片上再压一层黑（0~1）
};

// 渲染器：D2D1.1 + D3D11 flip 交换链 + 离屏层。
// 每帧顺序：BeginFrame → PaintBackground → 元素树 → EndFrame。
class Renderer {
public:
    bool Init(HWND hwnd, float dpi);
    void Release();
    void Resize();
    bool Valid() const { return dc_ != nullptr && layer_ != nullptr; }

    float Dpi() const { return dpi_; }
    float Width() const { return w_; }
    float Height() const { return h_; }
    HWND Handle() const { return hwnd_; }

    void BeginFrame();
    void EndFrame();

    // ---- 背景 ----
    void SetTokens(const Tokens& t);
    const Tokens& T() const { return tok_; }
    void SetBackground(const Background& bg);
    const Background& Bg() const { return bg_; }
    void MarkBackdropDirty();               // 背景/尺寸/主题变化后调用

    void PaintBackground();                 // 画进主层，同时刷新 backdrop 源
    ID2D1Bitmap* BackdropBitmap();          // 已模糊的背景（供材质采样）

    // ---- 基础绘制 ----
    void FillRect(D2D1_RECT_F r, D2D1_COLOR_F c);
    void RRect(D2D1_RECT_F r, float radius, D2D1_COLOR_F c);
    void RRectStroke(D2D1_RECT_F r, float radius, D2D1_COLOR_F c, float w);
    void Line(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_COLOR_F c, float w);
    void Circle(D2D1_POINT_2F c, float radius, D2D1_COLOR_F col);
    void ArcRing(D2D1_POINT_2F c, float radius, float from, float sweep, D2D1_COLOR_F col, float w);

    // ---- 材质 ----
    void Material(D2D1_RECT_F r, float radius, const Backdrop& p);
    void Shadow(D2D1_RECT_F r, float radius);

    // ---- 文本 ----
    void Text(D2D1_RECT_F r, const std::wstring& s, float px, int weight,
              D2D1_COLOR_F c, HAlign ha = HAlign::Left, VAlign va = VAlign::Middle,
              bool ellipsis = false, bool wrap = false);
    float TextWidth(const std::wstring& s, float px, int weight);
    float TextHeight(const std::wstring& s, float px, int weight, float width);

    // ---- 矢量图标（SVG 路径，24 格坐标；不依赖任何图标字体） ----
    void Path(D2D1_RECT_F box, const wchar_t* d, D2D1_COLOR_F c, float stroke);

    // ---- 图片 ----
    class Bitmap;
    std::shared_ptr<Bitmap> LoadBitmap(const std::wstring& path);
    void DrawImage(D2D1_RECT_F r, Bitmap* bmp, float opacity = 1.f, bool cover = true);

    // ---- 裁剪 ----
    void PushClip(D2D1_RECT_F r);
    void PopClip();

    float FontLine(float px) const { return px * 1.32f; }

private:
    bool CreateDevice();
    bool CreateSwapChain();
    bool CreateTargets();
    bool BuildBackdrop();        // 背景位图 + 模糊位图
    void DropBackdrop();

    struct TextFmt;
    TextFmt* Format(float px, int weight, bool wrap, bool ellipsis);

    HWND hwnd_ = nullptr;
    float dpi_ = 96.f, w_ = 0, h_ = 0;
    Tokens tok_{};
    Background bg_{};
    bool backdropDirty_ = true;

    ID3D11Device* d3d_ = nullptr;
    IDXGISwapChain1* swap_ = nullptr;
    ID2D1Factory1* factory_ = nullptr;
    ID2D1Device* d2dDevice_ = nullptr;
    ID2D1DeviceContext* dc_ = nullptr;      // 主上下文
    ID2D1DeviceContext* dc2_ = nullptr;     // 背景/材质用的副上下文
    ID2D1Bitmap1* layer_ = nullptr;         // 离屏层
    ID2D1Bitmap1* swapBmp_ = nullptr;

    ID2D1Bitmap1* bgBase_ = nullptr;        // 未模糊的背景
    ID2D1Bitmap1* bgBlur_ = nullptr;        // 模糊后的背景
    ID2D1Effect* fxBlur_ = nullptr;
    ID2D1Effect* fxSat_ = nullptr;
    ID2D1Effect* fxMat_ = nullptr;
    ID2D1Bitmap1* noise_ = nullptr;
    ID2D1BitmapBrush* noiseBrush_ = nullptr;

    ID2D1Bitmap1* imgBmp_ = nullptr;        // 背景图片解码结果
    std::wstring imgPath_;

    ID2D1SolidColorBrush* brush_ = nullptr;
    D2D1_COLOR_F brushColor_{ .0f, .0f, .0f, 0.f };

    std::vector<D2D1_RECT_F> clipStack_;
    std::unordered_map<std::string, TextFmt*> fmts_;
    std::unordered_map<std::wstring, std::shared_ptr<Bitmap>> images_;
    IWICImagingFactory* wic_ = nullptr;
};

} // namespace ui
