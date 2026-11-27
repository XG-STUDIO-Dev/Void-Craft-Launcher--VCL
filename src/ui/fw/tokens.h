#pragma once
#include <d2d1.h>
#include <string>

namespace ui {

// ---------------------------------------------------------------------------
// Token：所有视觉参数唯一出处。控件里禁止出现字面量尺寸/颜色，一律引用 token。
// 命名沿用 Fluent 2 的语义（text/card/stroke/radius/space/dur）。
// ---------------------------------------------------------------------------
struct Color {
    float r = 0, g = 0, b = 0, a = 1;
};

inline bool operator==(const Color& x, const Color& y) {
    return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a;
}

struct Tokens {
    bool dark = false;

    // 层次（Fluent2 的 base / layer / card / overlay）
    D2D1_COLOR_F bgBase{}, bgLayer{}, card{}, cardHover{}, cardPress{}, cardSubtle{};
    D2D1_COLOR_F titleBg{}, railBg{};   // 标题栏 / 二级导航 / 内容区三种底色
    D2D1_COLOR_F stroke{}, strokeStrong{}, control{}, controlHover{}, controlPress{};
    D2D1_COLOR_F text1{}, text2{}, text3{}, textInv{};
    D2D1_COLOR_F accent{}, accentHover{}, accentPress{}, accentSubtle{}, onAccent{};
    D2D1_COLOR_F smoke{}, shadow{}, overlay{};
    D2D1_COLOR_F rowHover{}, rowSelected{};

    // 圆角：用户偏好小圆角
    float rMicro = 2.f;     // 小标记、进度条
    float rControl = 4.f;   // 输入框、按钮、卡片（默认）
    float rCard = 5.f;      // 内容卡片
    float rWindow = 8.f;    // 窗口与浮层
    float rPill = 999.f;    // 胶囊

    // 间距阶（4pt 网格）
    float s1 = 2.f, s2 = 4.f, s3 = 6.f, s4 = 8.f, s5 = 12.f, s6 = 16.f, s7 = 20.f,
          s8 = 24.f, s9 = 32.f, s10 = 40.f;

    // 尺寸
    float hControl = 32.f;
    float titleH = 40.f;        // 标题栏高度   // 标准按钮/输入框
    float hControlSm = 24.f; // 行内小控件
    float hRow = 48.f;       // 列表行
    float hTitleBar = 44.f;
    float hStatusBar = 28.f;
    float navRail = 168.f;
    float borderW = 1.f;
    float focusW = 2.f;
    float iconSm = 16.f;
    float iconMd = 20.f;
    float scrollW = 6.f;

    // 字体（px == DIP）
    float fCaption = 12.f;
    float fBody = 13.f;
    float fBodyLg = 14.f;
    float fSubtitle = 16.f;
    float fTitle = 20.f;
    float fDisplay = 28.f;
    int wRegular = 400;
    int wMedium = 500;
    int wSemibold = 600;
    float lhCaption = 16.f;
    float lhBody = 20.f;
    float lhSubtitle = 22.f;

    // 动效
    float durFast = 0.12f;
    float durBase = 0.18f;
    float durSlow = 0.28f;

    // 材质（Acrylic / Smoke）
    struct {
        float blur = 26.f;        // 高斯标准差基准
        float darken = 42.f;      // 正=暗化 负=亮化，-100~100
        float saturation = .05f;  // +5%
        float noise = .028f;
        float border = 1.2f;
        float tint = .62f;        // 底色不透明度
        D2D1_COLOR_F tintColor{ 1.f, 1.f, 1.f, 1.f };
    } acrylic;

    // 控件级材质：输入框 / 普通按钮也走亚克力，只留一点点透明度，保证字清楚
    bool ctlMaterial = false;
    float ctlTint = .88f;

    struct {
        float blur = 30.f;
        float veil = .26f;
    } smokeMat;

    // 阴影（仅浮层）
    float shadowBlur = 22.f;
    float shadowDy = 8.f;
    float shadowAlpha = .18f;
};

// 强调色 + 明暗 → 完整 token 集（Theme 的唯一构造函数）
Tokens MakeTokens(bool dark, const D2D1_COLOR_F& accent);

D2D1_COLOR_F Hex(unsigned rgb, float a = 1.f);
D2D1_COLOR_F Mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t);
D2D1_COLOR_F Alpha(const D2D1_COLOR_F& c, float a);

} // namespace ui
