#include "ui/fw/ui.h"
#include "ui/fw/shell.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {
float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

Ptr El::Add(Ptr k) {
    if (!k) return shared_from_this();
    k->parent = this;
    kids.push_back(k);
    return shared_from_this();
}

Ptr El::Add(const Kids& ks) {
    for (auto& k : ks) Add(k);
    return shared_from_this();
}

void El::Clear() {
    kids.clear();
}

D2D1_SIZE_F El::Measure(Renderer& g, float availW, float availH) {
    float inW = (w >= 0 ? w : availW) - pad.l - pad.r;
    float inH = (h >= 0 ? h : availH) - pad.t - pad.b;
    if (inW < 0) inW = 0;
    if (inH < 0) inH = 0;

    float cw = 0, ch = 0;
    if (kids.empty()) {
        // 空元素默认零尺寸：占位/弹簧靠 w/h 显式声明，否则会把父容器撑满
        cw = w >= 0 ? w : (fillHost ? inW : 0.f);
        ch = h >= 0 ? h : (fillHost ? inH : 0.f);
    } else if (axis == Axis::Row) {
        float sum = 0, maxH = 0;
        int vis = 0;
        for (auto& k : kids) {
            if (!k->visible) continue;
            ++vis;
            D2D1_SIZE_F ks = k->Measure(g, inW, inH);
            k->measured = ks;
            sum += k->w >= 0 ? k->w : (k->grow > 0 ? 0.f : ks.width);
            maxH = std::max(maxH, k->h >= 0 ? k->h : ks.height);
        }
        cw = sum + gap * (float)std::max(0, vis - 1);
        ch = maxH;
    } else {
        float sum = 0, maxW = 0;
        int vis = 0;
        for (auto& k : kids) {
            if (!k->visible) continue;
            ++vis;
            D2D1_SIZE_F ks = k->Measure(g, inW, inH);
            k->measured = ks;
            sum += k->h >= 0 ? k->h : (k->grow > 0 ? 0.f : ks.height);
            maxW = std::max(maxW, k->w >= 0 ? k->w : ks.width);
        }
        ch = sum + gap * (float)std::max(0, vis - 1);
        cw = maxW;
    }
    cw += pad.l + pad.r;
    ch += pad.t + pad.b;
    D2D1_SIZE_F res{ w >= 0 ? w : Clamp(cw, minW, maxW), h >= 0 ? h : Clamp(ch, minH, maxH) };
    measured = res;
    return res;
}

void El::Arrange(Renderer& g, D2D1_RECT_F r) {
    frame = r;
    content = D2D1::RectF(r.left + pad.l, r.top + pad.t, r.right - pad.r, r.bottom - pad.b);
    if (content.right < content.left) content.right = content.left;
    if (content.bottom < content.top) content.bottom = content.top;
    if (kids.empty()) return;

    float innerW = content.right - content.left;
    float innerH = content.bottom - content.top;
    int nVis = 0;
    for (auto& k : kids) if (k->visible) ++nVis;
    float gaps = gap * (float)std::max(0, nVis - 1);

    if (axis == Axis::Row) {
        float fixed = 0.f, totalGrow = 0.f;
        for (auto& k : kids) {
            if (!k->visible) continue;
            if (k->w >= 0) fixed += k->w;
            else if (k->grow > 0) totalGrow += k->grow;
            else fixed += k->measured.width;
        }
        float free = innerW - fixed - gaps;
        if (free < 0) free = 0;

        float x = content.left;
        if (main == Main::Center || main == Main::End) {
            float used = fixed + gaps + free;
            if (main == Main::Center) x += (innerW - used) * .5f;
            else x += innerW - used;
            free = 0;
        }
        for (size_t i = 0; i < kids.size(); ++i) {
            auto& k = kids[i];
            if (!k->visible) continue;
            float kw = k->w >= 0 ? k->w : (k->grow > 0 ? (totalGrow > 0 ? free * k->grow / totalGrow : 0)
                                                        : k->measured.width);
            kw = Clamp(kw, k->minW, k->maxW);
            Cross eff = k->align == Cross::Inherit ? cross : k->align;
            float kh = k->h >= 0 ? k->h : k->measured.height;
            if (eff == Cross::Stretch && k->h < 0) kh = std::max(innerH, k->minH);
            kh = Clamp(kh, k->minH, k->maxH);
            float y = content.top;
            if (eff == Cross::Center) y += (innerH - kh) * .5f;
            else if (eff == Cross::End) y += innerH - kh;
            D2D1_RECT_F kr{ x, y, x + kw, y + kh };
            k->Arrange(g, kr);
            x += kw + gap;
        }
    } else {
        float fixed = 0.f, totalGrow = 0.f;
        for (auto& k : kids) {
            if (!k->visible) continue;
            if (k->h >= 0) fixed += k->h;
            else if (k->grow > 0) totalGrow += k->grow;
            else fixed += k->measured.height;
        }
        float free = innerH - fixed - gaps;
        if (free < 0) free = 0;

        float y = content.top;
        if (main == Main::Center || main == Main::End) {
            float used = fixed + gaps + free;
            if (main == Main::Center) y += (innerH - used) * .5f;
            else y += innerH - used;
            free = 0;
        }
        for (auto& k : kids) {
            if (!k->visible) continue;
            float kh = k->h >= 0 ? k->h : (k->grow > 0 ? (totalGrow > 0 ? free * k->grow / totalGrow : 0)
                                                        : k->measured.height);
            kh = Clamp(kh, k->minH, k->maxH);
            Cross eff = k->align == Cross::Inherit ? cross : k->align;
            float kw = k->w >= 0 ? k->w : k->measured.width;
            if (eff == Cross::Stretch && k->w < 0) kw = std::max(innerW, k->minW);
            kw = Clamp(kw, k->minW, k->maxW);
            float x = content.left;
            if (eff == Cross::Center) x += (innerW - kw) * .5f;
            else if (eff == Cross::End) x += innerW - kw;
            D2D1_RECT_F kr{ x, y, x + kw, y + kh };
            k->Arrange(g, kr);
            y += kh + gap;
        }
    }
}

void El::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    if (material) {
        Backdrop p;
        p.blur = matBlur >= 0 ? matBlur : t.acrylic.blur;
        p.darken = matDarken >= 0 ? matDarken : t.acrylic.darken;
        p.saturation = t.acrylic.saturation;
        p.noise = matNoise >= 0 ? matNoise : t.acrylic.noise;
        p.tint = matTint >= 0 ? matTint : t.acrylic.tint;
        p.tintColor = bg.a > 0 ? bg : t.acrylic.tintColor;
        p.border = matBorder >= 0 ? matBorder : t.acrylic.border;
        p.borderColor = border.a > 0 ? border : t.strokeStrong;
        g.Material(frame, rad, p);
    } else {
        if (bg.a > 0) {
            if (borderW > 0 && bg.a >= 1.f) g.RRect(frame, rad, bg);
            else g.RRect(frame, rad, bg);
        }
        if (borderW > 0 && border.a > 0) g.RRectStroke(frame, rad, border, borderW);
    }
}

void El::PaintTree(Renderer& g) {
    if (!visible) return;
    PaintSelf(g);
    if (onPaint) onPaint(*this, g);
    bool doClip = clip;
    if (doClip) g.PushClip(frame);
    for (auto& k : kids) k->PaintTree(g);
    if (doClip) g.PopClip();
}

void El::Tick(float dt) {
    const float fast = 0.10f;
    float targetH = hovered ? 1.f : 0.f;
    float targetP = pressed ? 1.f : 0.f;
    hoverT += (targetH - hoverT) * std::min(1.f, dt / fast);
    pressT += (targetP - pressT) * std::min(1.f, dt / fast);
    for (auto& k : kids) k->Tick(dt);
}

El* El::Hit(float x, float y) {
    if (!visible || !Inside(x, y)) return nullptr;
    for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
        El* r = (*it)->Hit(x, y);
        if (r) return r;
    }
    if (hitTest) return this;
    return nullptr;
}

El* El::FindClickable(float x, float y) {
    if (!visible || !Inside(x, y)) return nullptr;
    for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
        El* r = (*it)->FindClickable(x, y);
        if (r) return r;
    }
    if (hitTest && onClick) return this;
    return hitTest ? this : nullptr;
}

Ptr Col(float gap) {
    auto e = std::make_shared<El>();
    e->axis = Axis::Column;
    e->gap = gap;
    return e;
}

Ptr Row(float gap) {
    auto e = std::make_shared<El>();
    e->axis = Axis::Row;
    e->gap = gap;
    return e;
}

Ptr StackBox() {
    auto e = std::make_shared<El>();
    e->axis = Axis::Column;
    e->gap = 0.f;
    return e;
}

Ptr Pad(Ptr e, Insets in) {
    if (e) e->pad = in;
    return e;
}
Ptr Pad(Ptr e, float all) {
    if (e) e->pad = Insets(all);
    return e;
}
Ptr Grow(Ptr e, float v) {
    if (e) e->grow = v;
    return e;
}
Ptr Size(Ptr e, float w, float h) {
    if (e) {
        e->w = w;
        e->h = h;
    }
    return e;
}
Ptr Margin(Ptr e, Insets in) {
    if (e) e->margin = in;
    return e;
}
Ptr Fill(Ptr e) {
    if (e) {
        e->fillHost = true;
        e->grow = 1.f;
    }
    return e;
}

// ---------------------------------------------------------------------------
Ptr MakeCard() {
    auto c = std::make_shared<Card>();
    c->axis = Axis::Column;
    c->radius = -1.f;
    return c;
}

D2D1_SIZE_F Button::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float hgt = height > 0 ? height : (kind == Btn::Subtle ? t.hControlSm : t.hControl);
    float px = kind == Btn::Subtle ? t.fBody : t.fBody;
    float tw = text.empty() ? 0.f : g.TextWidth(text, px, t.wRegular);
    float ic = icon ? t.iconSm + 6.f : 0.f;
    float padX = kind == Btn::Subtle ? t.s4 : t.s6;
    float minW = kind == Btn::Subtle ? 0.f : 0.f;
    D2D1_SIZE_F res{ w >= 0 ? w : std::max(minW, tw + ic + padX * 2.f), hgt };
    measured = res;
    return res;
}

void Button::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float hv = hoverT, pv = pressT;
    float rad = Radius(t);
    D2D1_COLOR_F fill, ink, line{ 0, 0, 0, 0 };
    if (disabled) {
        fill = t.control;
        ink = t.text3;
    } else if (kind == Btn::Primary) {
        fill = Mix(t.accent, t.accentHover, hv);
        fill = Mix(fill, t.accentPress, pv);
        ink = t.onAccent;
    } else if (kind == Btn::Subtle) {
        fill = Alpha(t.control, hv);
        fill = Mix(fill, t.controlHover, hv * .6f);
        ink = t.text1;
    } else {
        fill = Mix(t.control, t.controlHover, hv);
        fill = Mix(fill, t.controlPress, pv);
        ink = t.text1;
        line = t.stroke;
    }
    if (t.ctlMaterial && !disabled && kind == Btn::Standard) {
        Backdrop p;
        p.blur = t.acrylic.blur;
        p.darken = t.acrylic.darken;
        p.saturation = t.acrylic.saturation;
        p.noise = t.acrylic.noise;
        p.tint = t.ctlTint;
        p.tintColor = fill.a > 0 ? fill : t.control;
        p.border = t.acrylic.border;
        p.borderColor = line.a > 0 ? line : t.stroke;
        g.Material(frame, rad, p);
    } else if (fill.a > 0) {
        g.RRect(frame, rad, fill);
    }
    if (line.a > 0) g.RRectStroke(frame, rad, line, t.borderW);
    if (focused && !disabled)
        g.RRectStroke(frame, rad, Alpha(t.accent, .9f), t.focusW);

    float px = t.fBody;
    float tw = g.TextWidth(text, px, t.wRegular);
    float icW = icon ? t.iconSm : 0.f;
    float gapW = icon ? 6.f : 0.f;
    float startX = frame.left + ((frame.right - frame.left) - (tw + icW + gapW)) * .5f;
    if (icon) {
        D2D1_RECT_F ir{ startX, (frame.top + frame.bottom) * .5f - t.iconSm * .5f,
                        startX + t.iconSm, (frame.top + frame.bottom) * .5f + t.iconSm * .5f };
        g.Path(ir, icon, ink, 1.4f);
    }
    D2D1_RECT_F tr{ startX + icW + gapW, frame.top, frame.right, frame.bottom };
    g.Text(tr, text, px, t.wRegular, ink, HAlign::Left, VAlign::Middle);
}

Ptr Btn2(const std::wstring& text, Btn kind, const wchar_t* icon) {
    auto b = std::make_shared<Button>();
    b->text = text;
    b->kind = kind;
    b->icon = icon;
    return b;
}

D2D1_SIZE_F IconBtn::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float s = size > 0 ? size : t.hControl;
    D2D1_SIZE_F res{ s, s };
    measured = res;
    return res;
}

void IconBtn::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    float hv = hoverT, pv = pressT;
    D2D1_COLOR_F fill = Alpha(t.control, 0.f);
    fill = Alpha(t.control, hv * (t.dark ? .10f : .06f));
    if (pv > .01f) fill = Alpha(t.cardPress, pv);
    if (fill.a > 0) g.RRect(frame, rad, fill);
    D2D1_COLOR_F ink = Mix(t.text2, t.text1, hv);
    g.Path(D2D1::RectF(frame.left + (frame.right - frame.left - t.iconMd) * .5f,
                       (frame.top + frame.bottom) * .5f - t.iconMd * .5f,
                       frame.left + (frame.right - frame.left - t.iconMd) * .5f + t.iconMd,
                       (frame.top + frame.bottom) * .5f + t.iconMd * .5f),
            icon, ink, 1.5f);
}

Ptr IconButton(const wchar_t* icon, float size) {
    auto b = std::make_shared<IconBtn>();
    b->icon = icon;
    b->size = size;
    return b;
}

D2D1_SIZE_F TextBlock::Measure(Renderer& g, float aw, float ah) {
    float inW = w >= 0 ? w : aw;
    float tw = 0.f, th = 0.f;
    if (wrap) {
        th = g.TextHeight(text, size, weight, inW);
        tw = inW;
        if (h >= 0) th = h;
    } else {
        tw = g.TextWidth(text, size, weight);
        th = lineH > 0 ? lineH : g.FontLine(size);
        if (w >= 0) tw = w;
    }
    D2D1_SIZE_F res{ w >= 0 ? w : tw, h >= 0 ? h : th };
    measured = res;
    return res;
}

void TextBlock::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    D2D1_COLOR_F c = color.a > 0 ? color : t.text1;
    g.Text(frame, text, size, weight, c, align, VAlign::Middle, ellipsis, wrap);
}

D2D1_SIZE_F ProgressBar::Measure(Renderer& g, float aw, float ah) {
    D2D1_SIZE_F res{ aw, height > 0 ? height : 3.f };
    measured = res;
    return res;
}

void ProgressBar::Tick(float dt) {
    El::Tick(dt);
    if (indeterminate) spin += dt * 1.6f;
}

void ProgressBar::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    float hgt = frame.bottom - frame.top;
    if (hgt <= 0) return;
    g.RRect(frame, rad, t.control);
    float v = indeterminate ? .33f : Clamp(value, 0.f, 1.f);
    float w = frame.right - frame.left;
    if (indeterminate) {
        float x = frame.left + (w * .5f) * (1.f + sinf(spin)) * .5f;
        float seg = w * .28f;
        D2D1_RECT_F bar{ x, frame.top, std::min(frame.right, x + seg), frame.bottom };
        g.RRect(bar, rad, t.accent);
    } else if (v > 0) {
        D2D1_RECT_F bar{ frame.left, frame.top, frame.left + w * v, frame.bottom };
        g.RRect(bar, rad, t.accent);
    }
}

Ptr Progress(float value) {
    auto p = std::make_shared<ProgressBar>();
    p->value = value;
    return p;
}

D2D1_SIZE_F Spinner::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float s = size > 0 ? size : t.iconMd;
    D2D1_SIZE_F res{ s, s };
    measured = res;
    return res;
}

void Spinner::Tick(float dt) {
    El::Tick(dt);
    angle += dt * 5.6f;
    if (angle > 6.2831853f) angle -= 6.2831853f;
}

void Spinner::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float r = (frame.right - frame.left) * .5f - 1.f;
    if (r <= 0) return;
    D2D1_POINT_2F c{ (frame.left + frame.right) * .5f, (frame.top + frame.bottom) * .5f };
    g.ArcRing(c, r, angle, 1.7f, t.accent, 2.f);
}

Ptr Spin() {
    return std::make_shared<Spinner>();
}

D2D1_SIZE_F Segmented::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float sum = 0, maxH = 0;
    for (auto& s : items) {
        float tw = g.TextWidth(s, t.fCaption, t.wRegular) + t.s6 * 2;
        sum += std::max(52.f, tw);
        maxH = t.hControlSm + 8.f;
    }
    D2D1_SIZE_F res{ w >= 0 ? w : sum + 4.f, h >= 0 ? h : maxH };
    measured = res;
    return res;
}

void Segmented::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    g.RRect(frame, rad, t.control);
    g.RRectStroke(frame, rad, t.stroke, t.borderW);
    float n = (float)items.size();
    if (n <= 0) return;
    float cellW = (frame.right - frame.left - 4.f) / n;
    for (size_t i = 0; i < items.size(); ++i) {
        D2D1_RECT_F cell{ frame.left + 2.f + cellW * i, frame.top + 2.f,
                          frame.left + 2.f + cellW * (i + 1), frame.bottom - 2.f };
        bool sel = (int)i == index;
        if (sel) {
            g.RRect(cell, rad - 1.f, t.card);
            g.RRectStroke(cell, rad - 1.f, t.stroke, t.borderW);
        }
        D2D1_COLOR_F ink = sel ? t.text1 : t.text2;
        g.Text(cell, items[i], t.fCaption, sel ? t.wSemibold : t.wRegular, ink, HAlign::Center,
               VAlign::Middle, true);
    }
}

El* Segmented::Hit(float x, float y) {
    if (!visible || !Inside(x, y)) return nullptr;
    return this;
}

bool Segmented::MouseDown(float x, float y) {
    float n = (float)items.size();
    if (n <= 0) return false;
    float cellW = (frame.right - frame.left - 4.f) / n;
    int idx = (int)floorf((x - frame.left - 2.f) / std::max(1.f, cellW));
    idx = (int)Clamp((float)idx, 0.f, n - 1.f);
    if (idx != index) {
        index = idx;
        if (onChange) onChange(idx);
    }
    return true;
}

Ptr Segs(const std::vector<std::wstring>& items, int index, std::function<void(int)> cb) {
    auto s = std::make_shared<Segmented>();
    s->items = items;
    s->index = index;
    s->onChange = std::move(cb);
    return s;
}

D2D1_SIZE_F Grid::Measure(Renderer& g, float aw, float ah) {
    float inW = (w >= 0 ? w : aw) - pad.l - pad.r;
    if (inW < 0) inW = 0;
    float rg = rowGap >= 0 ? rowGap : gap;
    int rows = cols > 0 ? (int)ceil((float)kids.size() / cols) : 0;
    float cellW = cols > 0 ? (inW - gap * (cols - 1)) / cols : inW;
    float totalH = 0;
    for (int r = 0; r < rows; ++r) {
        float rowH = 0;
        for (int c = 0; c < cols; ++c) {
            size_t i = (size_t)r * cols + c;
            if (i >= kids.size()) continue;
            auto& k = kids[i];
            D2D1_SIZE_F ks = k->Measure(g, cellW, ah);
            k->measured = ks;
            rowH = std::max(rowH, k->h >= 0 ? k->h : ks.height);
        }
        totalH += rowH + (r ? rg : 0.f);
    }
    D2D1_SIZE_F res{ w >= 0 ? w : inW + pad.l + pad.r, h >= 0 ? h : totalH + pad.t + pad.b };
    measured = res;
    return res;
}

void Grid::Arrange(Renderer& g, D2D1_RECT_F r) {
    frame = r;
    content = D2D1::RectF(r.left + pad.l, r.top + pad.t, r.right - pad.r, r.bottom - pad.b);
    float innerW = content.right - content.left;
    float rg = rowGap >= 0 ? rowGap : gap;
    int rows = cols > 0 ? (int)ceil((float)kids.size() / cols) : 0;
    float cellW = cols > 0 ? (innerW - gap * (cols - 1)) / cols : innerW;
    float y = content.top;
    for (int rr = 0; rr < rows; ++rr) {
        float rowH = 0;
        for (int c = 0; c < cols; ++c) {
            size_t i = (size_t)rr * cols + c;
            if (i >= kids.size()) continue;
            auto& k = kids[i];
            rowH = std::max(rowH, k->h >= 0 ? k->h : k->measured.height);
        }
        for (int c = 0; c < cols; ++c) {
            size_t i = (size_t)rr * cols + c;
            if (i >= kids.size()) continue;
            auto& k = kids[i];
            float x = content.left + cellW * c + gap * c;
            float kh = k->h >= 0 ? k->h : rowH;
            D2D1_RECT_F kr{ x, y, x + cellW, y + kh };
            k->Arrange(g, kr);
        }
        y += rowH + rg;
    }
}

Ptr GridBox(int cols, float gap, float rowGap) {
    auto gl = std::make_shared<Grid>();
    gl->cols = cols;
    gl->gap = gap;
    gl->rowGap = rowGap;
    return gl;
}

D2D1_SIZE_F Chip::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float tw = g.TextWidth(text, t.fCaption, t.wMedium);
    D2D1_SIZE_F res{ w >= 0 ? w : tw + t.s6 * 2, h >= 0 ? h : t.hControlSm + 8.f };
    measured = res;
    return res;
}

void Chip::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    float hv = hoverT;
    D2D1_COLOR_F fill = selected ? t.accentSubtle : Mix(Alpha(t.control, 1.f), t.controlHover, hv);
    g.RRect(frame, rad, fill);
    g.RRectStroke(frame, rad, selected ? Alpha(t.accent, .55f) : t.stroke, t.borderW);
    g.Text(frame, text, t.fCaption, selected ? t.wSemibold : t.wRegular,
           selected ? t.accent : t.text2, HAlign::Center, VAlign::Middle, true);
}

Ptr ChipBtn(const std::wstring& text, bool selected, std::function<void()> cb) {
    auto c = std::make_shared<Chip>();
    c->text = text;
    c->selected = selected;
    c->onClick = std::move(cb);
    return c;
}

// ---------------------------------------------------------------------------
D2D1_SIZE_F ScrollBox::Measure(Renderer& g, float aw, float ah) {
    float outerW = w >= 0 ? w : aw;
    float availH = h >= 0 ? h : ah;
    float inW = std::max(0.f, outerW - pad.l - pad.r);
    D2D1_SIZE_F kids = body ? body->Measure(g, inW, 1e6f) : D2D1_SIZE_F{ 0, 0 };
    // 内容超出视口时要扣掉滚动条宽度再量一次，否则换行按错误的宽度算，末行会被切掉
    const Tokens& tk = g.T();
    if (kids.height > availH - pad.t - pad.b && inW > tk.scrollW) {
        inW = std::max(0.f, inW - tk.scrollW);
        kids = body ? body->Measure(g, inW, 1e6f) : D2D1_SIZE_F{ 0, 0 };
    }
    if (body) body->measured = kids;
    contentH = kids.height;
    innerW_ = inW;
    D2D1_SIZE_F res{ outerW, h >= 0 ? h : std::max(0.f, std::min(kids.height, availH)) };
    measured = res;
    return res;
}

void ScrollBox::Arrange(Renderer& g, D2D1_RECT_F r) {
    frame = r;
    content = D2D1::RectF(r.left + pad.l, r.top + pad.t, r.right - pad.r, r.bottom - pad.b);
    float innerW = content.right - content.left;
    float maxOff = std::max(0.f, contentH - (content.bottom - content.top));
    offset = Clamp(offset, 0.f, maxOff);
    if (body) {
        D2D1_RECT_F br{ content.left, content.top - offset, content.left + innerW_,
                        content.top - offset + contentH };
        body->Arrange(g, br);
    }
}

void ScrollBox::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    if (bg.a > 0) g.RRect(frame, Radius(t), bg);
    float innerH = content.bottom - content.top;
    float maxOff = contentH - innerH;
    if (maxOff > 4.f) {
        float track = innerH;
        float bar = std::max(24.f, track * innerH / std::max(1.f, contentH));
        float pos = (track - bar) * (offset / maxOff);
        D2D1_RECT_F sr{ frame.right - t.scrollW - 2.f, content.top + pos,
                        frame.right - 2.f, content.top + pos + bar };
        g.RRect(sr, t.scrollW * .5f, Alpha(t.text3, .35f));
    }
}

bool ScrollBox::Wheel(float dy, float x, float y) {
    if (!Inside(x, y)) return false;
    float maxOff = std::max(0.f, contentH - (content.bottom - content.top));
    if (maxOff <= 0.f) return false;
    ScrollBy(dy);
    return true;
}

void ScrollBox::ScrollBy(float dy) {
    float maxOff = std::max(0.f, contentH - (content.bottom - content.top));
    offset = Clamp(offset + dy, 0.f, maxOff);
}

Ptr Scroll(Ptr content) {
    auto s = std::make_shared<ScrollBox>();
    s->body = content;
    if (content) {
        content->parent = s.get();
        s->kids.push_back(content);
    }
    return s;
}

// ---------------------------------------------------------------------------
D2D1_SIZE_F Input::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float hgt = height > 0 ? height : t.hControl;
    D2D1_SIZE_F res{ w >= 0 ? w : std::max(120.f, aw), hgt };
    measured = res;
    return res;
}

void Input::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    D2D1_COLOR_F fill = disabled ? t.cardSubtle : t.control;
    if (t.ctlMaterial && !disabled) {
        Backdrop p;
        p.blur = t.acrylic.blur;
        p.darken = t.acrylic.darken;
        p.saturation = t.acrylic.saturation;
        p.noise = t.acrylic.noise;
        p.tint = t.ctlTint;
        p.tintColor = fill;
        p.border = 0.f;
        g.Material(frame, rad, p);
    } else {
        g.RRect(frame, rad, fill);
    }
    D2D1_COLOR_F line = focused ? t.accent : (hovered ? t.strokeStrong : t.stroke);
    g.RRectStroke(frame, rad, line, focused ? t.borderW * 1.5f : t.borderW);
    D2D1_RECT_F tr = frame;
    tr.left += t.s5;
    tr.right -= t.s4;
    std::wstring show = text;
    if (password) show.assign(text.size(), L'\u25CF');
    if (show.empty() && !placeholder.empty())
        g.Text(tr, placeholder, t.fBody, t.wRegular, t.text3, HAlign::Left, VAlign::Middle, true);
    else
        g.Text(tr, show, t.fBody, t.wRegular, t.text1, HAlign::Left, VAlign::Middle, true);
    if (focused && blink < .55f) {
        float cx = tr.left + g.TextWidth(show.substr(0, caret), t.fBody, t.wRegular) + 1.f;
        if (cx > tr.right - 2.f) cx = tr.right - 2.f;
        g.FillRect(D2D1::RectF(cx, frame.top + 6.f, cx + 1.f, frame.bottom - 6.f), t.text1);
    }
}

void Input::Tick(float dt) {
    El::Tick(dt);
    blink += dt;
    if (blink > 1.1f) blink = 0.f;
}

bool Input::Key(int vk, bool ctrl, wchar_t ch) {
    if (!focused) return false;
    if (vk == VK_BACK && caret > 0) {
        text.erase(caret - 1, 1);
        --caret;
    } else if (vk == VK_DELETE && caret < (int)text.size()) {
        text.erase(caret, 1);
    } else if (vk == VK_LEFT && caret > 0) {
        --caret;
    } else if (vk == VK_RIGHT && caret < (int)text.size()) {
        ++caret;
    } else if (vk == VK_HOME) {
        caret = 0;
    } else if (vk == VK_END) {
        caret = (int)text.size();
    } else if (vk == VK_RETURN) {
        if (onEnter) onEnter();
        return true;
    } else if (ch >= 32 && !ctrl) {
        if (numeric && (ch < L'0' || ch > L'9') && ch != L'.') return true;
        text.insert(text.begin() + caret, ch);
        ++caret;
    } else {
        return false;
    }
    blink = 0.f;
    if (onChanged) onChanged(text);
    return true;
}

void Input::SetText(const std::wstring& s) {
    text = s;
    caret = (int)text.size();
}

Ptr InputBox(const std::wstring& placeholder, float width) {
    auto in = std::make_shared<Input>();
    in->placeholder = placeholder;
    in->w = width;
    return in;
}


// ---------------------------------------------------------------------------
// 交互控件
// ---------------------------------------------------------------------------
namespace {
const wchar_t* kChevronDown = L"M6 9 L12 15 L18 9";   // 24 格
}

D2D1_SIZE_F Switch::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    D2D1_SIZE_F res{ t.hControl + t.s1 * 2.f, t.hControl * .5f + t.s1 };
    measured = res;
    return res;
}

void Switch::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float onT = on ? 1.f : 0.f;
    float radius = (frame.bottom - frame.top) * .5f;
    D2D1_COLOR_F track = Mix(t.stroke, t.accent, onT);
    if (hovered) track = Mix(track, onT > .5f ? t.accentHover : t.strokeStrong, .35f);
    g.RRect(frame, radius, track);
    float knob = (frame.bottom - frame.top) - t.s3 * 2.f;
    float kx = on ? frame.right - t.s3 - knob : frame.left + t.s3;
    D2D1_RECT_F kn{ kx, frame.top + t.s3, kx + knob, frame.top + t.s3 + knob };
    D2D1_COLOR_F kc = on ? t.onAccent : t.card;
    g.Circle(D2D1::Point2F((kn.left + kn.right) * .5f, (kn.top + kn.bottom) * .5f), knob * .5f, kc);
    if (focused) g.RRectStroke(frame, radius, Alpha(t.accent, .55f), t.focusW);
}

Ptr Toggle(bool on, std::function<void(bool)> cb) {
    auto s = std::make_shared<Switch>();
    s->on = on;
    s->onClick = [s, cb] {
        s->on = !s->on;
        if (cb) cb(s->on);
    };
    return s;
}

D2D1_SIZE_F Slider::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    D2D1_SIZE_F res{ w >= 0 ? w : std::max(120.f, aw), t.hControl };
    measured = res;
    return res;
}

void Slider::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float cy = (frame.top + frame.bottom) * .5f;
    float trackH = t.s1;
    D2D1_RECT_F tr{ frame.left, cy - trackH * .5f, frame.right, cy + trackH * .5f };
    g.RRect(tr, trackH * .5f, t.stroke);
    float k = (value - min) / (max - min) * (frame.right - frame.left);
    if (k > 0) g.RRect(D2D1::RectF(tr.left, tr.top, tr.left + k, tr.bottom), trackH * .5f, t.accent);
    float knob = t.iconSm;
    float cx = frame.left + k;
    D2D1_COLOR_F kc = pressed ? t.accentPress : (hovered ? t.accentHover : t.accent);
    g.Circle(D2D1::Point2F(cx, cy), knob * .5f, kc);
    g.Circle(D2D1::Point2F(cx, cy), knob * .28f, t.onAccent);
    if (focused) g.Circle(D2D1::Point2F(cx, cy), knob * .5f + t.s1, Alpha(t.accent, .5f));
}

void Slider::DragTo(float x, float) { SetFromX(x); }

void Slider::SetFromX(float x) {
    float span = std::max(1.f, frame.right - frame.left);
    float v = Clamp((x - frame.left) / span, 0.f, 1.f);
    float nv = min + v * (max - min);
    if (nv == value) return;
    value = nv;
    if (onChange) onChange(value);
}

Ptr SliderCtl(float min, float max, float value, std::function<void(float)> cb) {
    auto s = std::make_shared<Slider>();
    s->min = min;
    s->max = max;
    s->value = value;
    s->onChange = cb;
    return s;
}

D2D1_SIZE_F Dropdown::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float tw = 0.f;
    for (auto& s : items) tw = std::max(tw, g.TextWidth(s, t.fBody, t.wRegular));
    D2D1_SIZE_F res{ w >= 0 ? w : std::max(tw + t.s6 * 2.f + t.iconSm + t.s4, aw),
                    t.hControl };
    measured = res;
    return res;
}

void Dropdown::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float rad = Radius(t);
    D2D1_COLOR_F fill = Mix(t.control, t.controlHover, hoverT);
    g.RRect(frame, rad, fill);
    g.RRectStroke(frame, rad, hovered ? t.strokeStrong : t.stroke, t.borderW);
    if (focused) g.RRectStroke(frame, rad, Alpha(t.accent, .8f), t.focusW);
    D2D1_RECT_F tr = frame;
    tr.left += t.s5;
    tr.right -= t.iconSm + t.s5;
    std::wstring shown = (index >= 0 && index < (int)items.size()) ? items[index] : L"";
    g.Text(tr, shown, t.fBody, t.wRegular, t.text1, HAlign::Left, VAlign::Middle, true);
    D2D1_RECT_F ir{ frame.right - t.s5 - t.iconSm, (frame.top + frame.bottom) * .5f - t.iconSm * .5f,
                    frame.right - t.s5, (frame.top + frame.bottom) * .5f + t.iconSm * .5f };
    g.Path(ir, kChevronDown, t.text2, 1.6f);
}

Ptr Select(const std::vector<std::wstring>& items, int index, std::function<void(int)> cb) {
    auto d = std::make_shared<Dropdown>();
    d->items = items;
    d->index = index;
    d->onChange = cb;
    d->onClick = [d] {
        if (auto* host = Host())
            host->OpenMenu(d->frame, d->items, d->index, [d](int i) {
                d->index = i;
                if (d->onChange) d->onChange(i);
            });
    };
    return d;
}

D2D1_SIZE_F Badge::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float tw = g.TextWidth(text, t.fCaption, t.wMedium);
    D2D1_SIZE_F res{ tw + t.s5 * 2.f, t.hControlSm * .8f };
    measured = res;
    return res;
}

void Badge::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    D2D1_COLOR_F bgc = accent ? t.accentSubtle : Alpha(t.control, 1.f);
    D2D1_COLOR_F ink = accent ? t.accent : t.text2;
    g.RRect(frame, (frame.bottom - frame.top) * .5f, bgc);
    g.Text(frame, text, t.fCaption, t.wMedium, ink, HAlign::Center, VAlign::Middle);
}

Ptr Pill(const std::wstring& text, bool accent) {
    auto b = std::make_shared<Badge>();
    b->text = text;
    b->accent = accent;
    return b;
}

D2D1_SIZE_F Swatch::Measure(Renderer& g, float aw, float ah) {
    const Tokens& t = g.T();
    float s = t.hControl;
    D2D1_SIZE_F res{ s, s };
    measured = res;
    return res;
}

void Swatch::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    g.RRect(frame, Radius(t), color);
    if (active) g.RRectStroke(frame, Radius(t), t.text1, t.focusW);
    else if (hovered) g.RRectStroke(frame, Radius(t), Alpha(t.text3, .7f), t.borderW);
}

Ptr SwatchBtn(D2D1_COLOR_F c, bool active, std::function<void()> cb) {
    auto s = std::make_shared<Swatch>();
    s->color = c;
    s->active = active;
    s->onClick = cb;
    return s;
}

// ---------------------------------------------------------------------------
D2D1_SIZE_F VirtualList::Measure(Renderer& g, float aw, float ah) {
    D2D1_SIZE_F res{ w >= 0 ? w : aw, h >= 0 ? h : ah };
    measured = res;
    return res;
}

void VirtualList::Arrange(Renderer& g, D2D1_RECT_F r) {
    frame = r;
    content = r;
    float innerW = r.right - r.left;
    float innerH = r.bottom - r.top;
    float step = rowH + gap;
    float total = (float)count * step - (count > 0 ? gap : 0.f);
    float maxOff = std::max(0.f, total - innerH);
    offset = Clamp(offset, 0.f, maxOff);

    kids.clear();
    if (count <= 0 || step <= 0.f) return;
    int first = (int)(offset / step);
    int last = (int)((offset + innerH) / step);
    first = std::max(0, first);
    last = std::min(count - 1, last);
    for (int i = first; i <= last; ++i) {
        Ptr row;
        auto it = cache_.find(i);
        if (it != cache_.end()) row = it->second;
        else if (build) {
            row = build(i);
            if (row) cache_[i] = row;
        }
        if (!row) continue;
        row->parent = this;
        D2D1_SIZE_F ms = row->Measure(g, innerW, step);
        row->measured = ms;
        float y = content.top + (float)i * step - offset;
        row->Arrange(g, D2D1::RectF(content.left, y, content.left + innerW, y + rowH));
        kids.push_back(row);
    }
}

void VirtualList::PaintSelf(Renderer& g) {
    const Tokens& t = g.T();
    float innerH = content.bottom - content.top;
    float step = rowH + gap;
    float total = (float)count * step - (count > 0 ? gap : 0.f);
    float maxOff = total - innerH;
    if (maxOff > 4.f) {
        float bar = std::max(24.f, innerH * innerH / std::max(1.f, total));
        float pos = (innerH - bar) * (offset / maxOff);
        D2D1_RECT_F sr{ frame.right - t.scrollW - 2.f, content.top + pos,
                        frame.right - 2.f, content.top + pos + bar };
        g.RRect(sr, t.scrollW * .5f, Alpha(t.text3, .35f));
    }
}

bool VirtualList::Wheel(float dy, float x, float y) {
    if (!Inside(x, y)) return false;
    float innerH = content.bottom - content.top;
    float step = rowH + gap;
    float total = (float)count * step - (count > 0 ? gap : 0.f);
    if (total - innerH <= 0.f) return false;
    ScrollBy(dy);
    return true;
}

void VirtualList::ScrollBy(float dy) {
    float innerH = content.bottom - content.top;
    float step = rowH + gap;
    float total = (float)count * step - (count > 0 ? gap : 0.f);
    offset = Clamp(offset + dy, 0.f, std::max(0.f, total - innerH));
}

void VirtualList::Reset() {
    cache_.clear();
    kids.clear();
    offset = 0.f;
}} // namespace ui
