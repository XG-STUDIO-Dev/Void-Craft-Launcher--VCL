#include "ui/fw/tokens.h"

namespace ui {

D2D1_COLOR_F Hex(unsigned rgb, float a) {
    return D2D1::ColorF((UINT32)rgb, a);
}

D2D1_COLOR_F Mix(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) {
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                       a.a + (b.a - a.a) * t);
}

D2D1_COLOR_F Alpha(const D2D1_COLOR_F& c, float a) {
    return D2D1::ColorF(c.r, c.g, c.b, a);
}

Tokens MakeTokens(bool dark, const D2D1_COLOR_F& accent) {
    Tokens t;
    t.dark = dark;
    if (!dark) {
        t.bgBase = Hex(0xF3F3F3);
        t.bgLayer = Hex(0xFAFAFA);
        t.card = Hex(0xFFFFFF);
        t.cardHover = Hex(0xF7F7F7);
        t.cardPress = Hex(0xF2F2F2);
        t.cardSubtle = Hex(0xF9F9F9);
        t.titleBg = Hex(0xFAFAFA);
        t.railBg = Hex(0xEDEDED);
        t.stroke = Hex(0xE2E2E2);
        t.strokeStrong = Hex(0xC9C9C9);
        t.control = Hex(0xFFFFFF);
        t.controlHover = Hex(0xF7F7F7);
        t.controlPress = Hex(0xF0F0F0);
        t.text1 = Hex(0x1A1A1A);
        t.text2 = Hex(0x595959);
        t.text3 = Hex(0x8A8A8A);
        t.textInv = Hex(0xFFFFFF);
        t.accent = accent;
        t.accentHover = Mix(accent, Hex(0x000000), .10f);
        t.accentPress = Mix(accent, Hex(0x000000), .22f);
        t.accentSubtle = Alpha(accent, .10f);
        t.onAccent = Hex(0xFFFFFF);
        t.smoke = Hex(0x000000, .28f);
        t.shadow = Hex(0x000000, .18f);
        t.overlay = Hex(0x000000, .04f);
        t.rowHover = Hex(0x000000, .035f);
        t.rowSelected = Alpha(accent, .10f);
    } else {
        t.bgBase = Hex(0x1C1C1C);
        t.bgLayer = Hex(0x232323);
        t.card = Hex(0x2A2A2A);
        t.cardHover = Hex(0x2F2F2F);
        t.cardPress = Hex(0x262626);
        t.cardSubtle = Hex(0x262626);
        t.titleBg = Hex(0x1F1F1F);
        t.railBg = Hex(0x242424);
        t.stroke = Hex(0x3A3A3A);
        t.strokeStrong = Hex(0x4A4A4A);
        t.control = Hex(0x2E2E2E);
        t.controlHover = Hex(0x343434);
        t.controlPress = Hex(0x272727);
        t.text1 = Hex(0xFFFFFF);
        t.text2 = Hex(0xC6C6C6);
        t.text3 = Hex(0x909090);
        t.textInv = Hex(0x101010);
        t.accent = Mix(accent, Hex(0xFFFFFF), .18f);
        t.accentHover = Mix(t.accent, Hex(0xFFFFFF), .10f);
        t.accentPress = Mix(t.accent, Hex(0x000000), .12f);
        t.accentSubtle = Alpha(t.accent, .16f);
        t.onAccent = Hex(0x0F0F0F);
        t.smoke = Hex(0x000000, .45f);
        t.shadow = Hex(0x000000, .40f);
        t.overlay = Hex(0xFFFFFF, .05f);
            t.rowHover = Hex(0xFFFFFF, .05f);
        t.rowSelected = Alpha(t.accent, .16f);
    }
    // 背景默认走「随主题的淡渐变」，用户可在设置里换成纯色 / 图片
    t.acrylic.tintColor = t.card;
    return t;
}

} // namespace ui
