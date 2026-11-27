#include "ui/Kit.h"

#include "ui/fw/icons.h"

namespace vcl {
namespace kit {

const ui::Tokens& TK() {
    static ui::Tokens fallback{};
    ui::Surface* h = ui::Host();
    return h ? h->G().T() : fallback;
}

ui::Ptr PageHead(const std::wstring& title, const std::wstring& trailing, ui::Ptr action) {
    const ui::Tokens& t = TK();
    auto row = ui::Row(t.s4);
    row->cross = ui::Cross::Center;
    row->h = t.hRow;
    row->pad = ui::Insets(t.s4, t.s6, t.s4, t.s6);

    auto tt = std::make_shared<ui::TextBlock>();
    tt->text = title;
    tt->size = t.fSubtitle;
    tt->weight = t.wSemibold;
    tt->color = t.text1;
    row->Add(tt);

    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    row->Add(sp);

    if (!trailing.empty()) {
        auto c = std::make_shared<ui::TextBlock>();
        c->text = trailing;
        c->size = t.fCaption;
        c->weight = t.wRegular;
        c->color = t.text3;
        row->Add(c);
    }
    if (action) row->Add(action);
    return row;
}

ui::Ptr FieldTitle(const std::wstring& s) {
    const ui::Tokens& t = TK();
    auto l = std::make_shared<ui::TextBlock>();
    l->text = s;
    l->size = t.fBody;
    l->weight = t.wMedium;
    l->color = t.text2;
    return l;
}

ui::Ptr Hint(const std::wstring& s) {
    const ui::Tokens& t = TK();
    auto l = std::make_shared<ui::TextBlock>();
    l->text = s;
    l->size = t.fCaption;
    l->weight = t.wRegular;
    l->color = t.text3;
    l->wrap = true;
    return l;
}

ui::Ptr Field(const std::wstring& title, ui::Ptr ctl, const std::wstring& hint) {
    const ui::Tokens& t = TK();
    auto col = ui::Col(t.s2);
    col->w = -1.f;
    col->Add(FieldTitle(title));
    if (ctl) col->Add(ctl);
    if (!hint.empty()) col->Add(Hint(hint));
    return col;
}

ui::Ptr Pair(ui::Ptr a, ui::Ptr b) {
    const ui::Tokens& t = TK();
    auto row = ui::Row(t.s5);
    row->w = -1.f;
    row->cross = ui::Cross::Start;
    a->grow = 1.f;
    b->grow = 1.f;
    row->Add(a);
    row->Add(b);
    return row;
}

ui::Ptr CheckLine(const std::wstring& title, ui::Ptr sw, const std::wstring& hint) {
    const ui::Tokens& t = TK();
    auto col = ui::Col(t.s1);
    col->w = -1.f;
    auto line = ui::Row(t.s4);
    line->cross = ui::Cross::Center;
    line->Add(sw);
    auto lb = std::make_shared<ui::TextBlock>();
    lb->text = title;
    lb->size = t.fBody;
    lb->weight = t.wRegular;
    lb->color = t.text1;
    lb->grow = 1.f;
    line->Add(lb);
    col->Add(line);
    if (!hint.empty()) col->Add(Hint(hint));
    return col;
}

ui::Ptr Group(const std::wstring& title, const std::vector<ui::Ptr>& fields) {
    const ui::Tokens& t = TK();
    auto col = ui::Col(t.s6);
    col->w = -1.f;

    auto head = std::make_shared<ui::TextBlock>();
    head->text = title;
    head->size = t.fBody;
    head->weight = t.wSemibold;
    head->color = t.text1;
    col->Add(head);

    auto div = std::make_shared<ui::Divider>();
    div->bg = t.stroke;
    div->borderW = 0.f;
    col->Add(div);

    for (auto& f : fields)
        if (f) col->Add(f);
    return col;
}

ui::Ptr Empty(const wchar_t* icon, const std::wstring& text) {
    const ui::Tokens& t = TK();
    auto col = ui::Col(t.s4);
    col->grow = 1.f;
    col->main = ui::Main::Center;
    col->cross = ui::Cross::Center;
    auto ic = std::make_shared<ui::El>();
    ic->w = t.iconMd * 2.f;
    ic->h = t.iconMd * 2.f;
    ic->onPaint = [icon](ui::El& e, ui::Renderer& g) {
        const ui::Tokens& tt = g.T();
        g.Path(e.frame, icon, ui::Alpha(tt.text3, .8f), 1.6f);
    };
    col->Add(ic);
    auto lb = std::make_shared<ui::TextBlock>();
    lb->text = text;
    lb->size = t.fBody;
    lb->weight = t.wRegular;
    lb->color = t.text3;
    lb->align = ui::HAlign::Center;
    col->Add(lb);
    return col;
}

ui::Ptr RowShell() {
    const ui::Tokens& t = TK();
    auto row = std::make_shared<ui::El>();
    row->axis = ui::Axis::Row;
    row->cross = ui::Cross::Center;
    row->h = t.hRow;
    row->pad = ui::Insets(0.f, t.s5);
    row->hitTest = true;
    row->radius = t.rMicro;
    row->onPaint = [](ui::El& e, ui::Renderer& g) {
        const ui::Tokens& tt = g.T();
        if (e.selected) g.RRect(e.frame, e.Radius(tt), tt.rowSelected);
        else if (e.hovered) g.RRect(e.frame, e.Radius(tt), tt.rowHover);
    };
    return row;
}

} // namespace kit
} // namespace vcl
