#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ui/fw/draw.h"

namespace ui {

class El;
using Ptr = std::shared_ptr<El>;
using Kids = std::vector<Ptr>;

enum class Axis { Row, Column };
enum class Cross { Start, Center, End, Stretch, Inherit };
enum class Main { Start, Center, End, Between, Around };

struct Insets {
    float l = 0, t = 0, r = 0, b = 0;
    Insets() = default;
    Insets(float all) : l(all), t(all), r(all), b(all) {}
    Insets(float vert, float hor) : l(hor), t(vert), r(hor), b(vert) {}
    Insets(float left, float top, float right, float bottom)
        : l(left), t(top), r(right), b(bottom) {}
};

// ---------------------------------------------------------------------------
// 元素：自己的 Flex 盒模型（主轴/交叉轴、gap、grow、测量+排布两趟）。
// 所有视觉参数来自 Tokens；这里只有结构。
// ---------------------------------------------------------------------------
class El : public std::enable_shared_from_this<El> {
public:
    virtual ~El() = default;

    // 布局
    Axis axis = Axis::Column;
    float gap = 0.f;
    Insets pad{}, margin{};
    float w = -1.f, h = -1.f;                    // -1 = 由内容决定
    float minW = 0.f, minH = 0.f;
    float maxW = 1e7f, maxH = 1e7f;
    float grow = 0.f;
    Cross cross = Cross::Stretch;      // 容器：子元素在交叉轴上的默认对齐
    Cross align = Cross::Inherit;      // 自己：在父容器交叉轴上的对齐（Inherit 跟随父）
    Main main = Main::Start;
    bool clip = false;
    bool fillHost = false;                       // 充满父容器

    // 状态
    bool visible = true;
    bool hitTest = false;                        // 自己吃鼠标
    bool focusable = false;
    bool hovered = false, pressed = false, selected = false, disabled = false, focused = false;
    float opacity = 1.f;
    float hoverT = 0.f, pressT = 0.f;

    // 外观（背景 + 边线）
    bool material = false;                       // 亚克力材质
    float matBlur = -1.f, matDarken = -1.f, matTint = -1.f, matBorder = -1.f, matNoise = -1.f;
    D2D1_COLOR_F bg{ 0, 0, 0, 0 };
    D2D1_COLOR_F border{ 0, 0, 0, 0 };
    float borderW = 0.f;
    float radius = -1.f;

    // 计算后的 frame
    D2D1_RECT_F frame{};
    D2D1_RECT_F content{};
    D2D1_SIZE_F measured{ 0, 0 };

    // 回调
    std::function<void(El&, Renderer&)> onPaint;    // 自绘（背景之后、子元素之前）
    std::function<void()> onClick;
    std::function<void()> onDoubleClick;
    std::function<void()> onHoverIn, onHoverOut;

    // 树
    Kids kids;
    El* parent = nullptr;

    Ptr Add(Ptr k);
    Ptr Add(const Kids& ks);
    void Clear();

    // 布局
    virtual D2D1_SIZE_F Measure(Renderer& g, float availW, float availH);
    virtual void Arrange(Renderer& g, D2D1_RECT_F r);
    D2D1_RECT_F Frame() const { return frame; }
    D2D1_RECT_F Content() const { return content; }

    // 绘制 / 命中
    virtual void PaintSelf(Renderer& g);
    void PaintTree(Renderer& g);
    virtual void Tick(float dt);
    virtual void DragTo(float x, float y) {}   // 按住鼠标时跟随（滑块）
    El* Hit(float x, float y);
    El* FindClickable(float x, float y);

    float Radius(const Tokens& t) const { return radius >= 0 ? radius : t.rCard; }
    bool Inside(float x, float y) const {
        return x >= frame.left && x < frame.right && y >= frame.top && y < frame.bottom;
    }
    void MarkLayout() {}
};

// 布局容器
Ptr Col(float gap = 0.f);
Ptr Row(float gap = 0.f);
Ptr StackBox();   // 无方向，子元素各自占位（用于叠放）

// 常用修饰
Ptr Pad(Ptr e, Insets in);
Ptr Pad(Ptr e, float all);
Ptr Grow(Ptr e, float v = 1.f);
Ptr Size(Ptr e, float w, float h = -1.f);
Ptr Margin(Ptr e, Insets in);
Ptr Fill(Ptr e);

// ---------------------------------------------------------------------------
// 控件
// ---------------------------------------------------------------------------
Ptr Label(const std::wstring& s, float size, int weight, D2D1_COLOR_F color,
          HAlign ha = HAlign::Left);

class Card : public El {
public:
    Card() { axis = Axis::Column; radius = -1.f; }
};

Ptr MakeCard();

enum class Btn { Standard, Primary, Subtle };

class Button : public El {
public:
    std::wstring text;
    const wchar_t* icon = nullptr;   // SVG 路径（24 格），不依赖图标字体
    Btn kind = Btn::Standard;
    float height = -1.f;
    Button() {
        hitTest = true;
        focusable = true;
        radius = -1.f;
        axis = Axis::Row;
        cross = Cross::Center;
        gap = 6.f;
    }
    D2D1_SIZE_F Measure(Renderer& g, float availW, float availH) override;
    void PaintSelf(Renderer& g) override;
};

Ptr Btn2(const std::wstring& text, Btn kind = Btn::Standard, const wchar_t* icon = nullptr);

class IconBtn : public El {
public:
    const wchar_t* icon = nullptr;
    float size = -1.f;
    IconBtn() { hitTest = true; focusable = true; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

Ptr IconButton(const wchar_t* icon, float size = -1.f);

class TextBlock : public El {
public:
    std::wstring text;
    float size;
    int weight;
    D2D1_COLOR_F color{ 0, 0, 0, 0 };
    bool wrap = false, ellipsis = false;
    HAlign align = HAlign::Left;
    float lineH = 0.f;
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

class Divider : public El {
public:
    Divider() { h = 1.f; }
};

class ProgressBar : public El {
public:
    float value = 0.f;     // 0~1
    float height = -1.f;
    bool indeterminate = false;
    float spin = 0.f;
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    void Tick(float dt) override;
};

Ptr Progress(float value = 0.f);

class Spinner : public El {
public:
    float size = -1.f;
    float angle = 0.f;
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    void Tick(float dt) override;
};

Ptr Spin();

// 分段选择（Fluent2 的 Segmented / 单选组）
class Segmented : public El {
public:
    std::vector<std::wstring> items;
    int index = 0;
    std::function<void(int)> onChange;
    Segmented() { axis = Axis::Row; gap = 0.f; hitTest = true; radius = -1.f; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    El* Hit(float x, float y);
    bool MouseDown(float x, float y);
};

Ptr Segs(const std::vector<std::wstring>& items, int index, std::function<void(int)> cb);

// 网格：等宽列 + 自动行高（子元素按顺序流式填入）
class Grid : public El {
public:
    int cols = 2;
    float rowGap = -1.f;
    Grid() { axis = Axis::Column; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void Arrange(Renderer& g, D2D1_RECT_F r) override;
};

Ptr GridBox(int cols, float gap, float rowGap = -1.f);

// 小标签按钮（单选组 / 发行商筛选）
class Chip : public El {
public:
    std::wstring text;
    bool selected = false;
    Chip() { hitTest = true; radius = -1.f; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

Ptr ChipBtn(const std::wstring& text, bool selected, std::function<void()> cb);

// 滚动容器：裁剪 + 滚轮 + 细滚动条
class ScrollBox : public El {
public:
    float offset = 0.f;
    float contentH = 0.f;
    float innerW_ = 0.f;     // 扣掉滚动条后的可用宽度
    ScrollBox() { clip = true; fillHost = true; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void Arrange(Renderer& g, D2D1_RECT_F r) override;
    void PaintSelf(Renderer& g) override;
    bool Wheel(float dy, float x, float y);
    Ptr body;
    void ScrollBy(float dy);
};

Ptr Scroll(Ptr content);

// 虚拟列表：只建视口内的行，上千条也不卡（详情页文件列表就靠它）
class VirtualList : public El {
public:
    float rowH = 48.f, gap = 0.f;
    int count = 0;
    float offset = 0.f;
    std::function<Ptr(int)> build;      // 第 i 行的内容（会按 index 缓存）
    VirtualList() { clip = true; fillHost = true; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void Arrange(Renderer& g, D2D1_RECT_F r) override;
    void PaintSelf(Renderer& g) override;
    bool Wheel(float dy, float x, float y);
    void ScrollBy(float dy);
    void Reset();
private:
    std::unordered_map<int, Ptr> cache_;
};

// 输入框（Fluent2 单行，带 caret）
class Input : public El {
public:
    std::wstring text, placeholder;
    float height = -1.f;
    bool password = false, numeric = false;
    std::function<void(const std::wstring&)> onChanged;
    std::function<void()> onEnter;
    int caret = 0;
    float blink = 0.f;
    Input() { hitTest = true; focusable = true; axis = Axis::Row; cross = Cross::Center; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    void Tick(float dt) override;
    bool Key(int vk, bool ctrl, wchar_t ch);
    void SetText(const std::wstring& s);
};

Ptr InputBox(const std::wstring& placeholder, float width = -1.f);

// ---------------------------------------------------------------------------
// 交互控件（Fluent 2 语义）
// ---------------------------------------------------------------------------
class Surface;
Surface* Host();   // 当前窗口（下拉菜单等需要浮层时使用）

// 开关：40×20 轨道 + 12 圆钮，开=强调色
class Switch : public El {
public:
    bool on = false;
    std::function<void(bool)> onChange;
    Switch() { hitTest = true; focusable = true; radius = -1.f; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

Ptr Toggle(bool on, std::function<void(bool)> cb);

// 滑块：4px 轨道 + 16 圆钮，点击/拖动都改值
class Slider : public El {
public:
    float min = 0.f, max = 1.f, value = 0.f;
    std::function<void(float)> onChange;
    Slider() { hitTest = true; focusable = true; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    void DragTo(float x, float y) override;
private:
    void SetFromX(float x);
};

Ptr SliderCtl(float min, float max, float value, std::function<void(float)> cb);

// 下拉选择：点击弹出浮层菜单（不撑破布局）
class Dropdown : public El {
public:
    std::vector<std::wstring> items;
    int index = 0;
    std::function<void(int)> onChange;
    Dropdown() { hitTest = true; focusable = true; radius = -1.f; axis = Axis::Row; cross = Cross::Center; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
    int HAlignPx() { return 0; }
};

Ptr Select(const std::vector<std::wstring>& items, int index, std::function<void(int)> cb);

// 徽标 / 胶囊标签
class Badge : public El {
public:
    std::wstring text;
    bool accent = false;
    Badge() { radius = -1.f; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

Ptr Pill(const std::wstring& text, bool accent = false);

// 色板格：选中时描强调色外圈
class Swatch : public El {
public:
    D2D1_COLOR_F color{};
    bool active = false;
    Swatch() { hitTest = true; focusable = true; radius = -1.f; }
    D2D1_SIZE_F Measure(Renderer& g, float aw, float ah) override;
    void PaintSelf(Renderer& g) override;
};

Ptr SwatchBtn(D2D1_COLOR_F c, bool active, std::function<void()> cb);

} // namespace ui
