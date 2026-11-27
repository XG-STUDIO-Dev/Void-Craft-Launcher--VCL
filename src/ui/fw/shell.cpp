#include "ui/fw/shell.h"
#include "ui/fw/icons.h"

#include <algorithm>
#include <cmath>
#include <windowsx.h>
#include <dwmapi.h>

#pragma comment(lib, "dwmapi.lib")

namespace ui {

namespace {
Surface* gSurface = nullptr;
const UINT kTimerId = 1;
const int kFrameMs = 16;

bool IsClickable(const El* e) { return e && e->hitTest; }
} // namespace

bool Surface::Create(const WindowOptions& o) {
    gSurface = this;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = &Surface::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"VCLUiFrame";
    if (!RegisterClassExW(&wc) && !GetClassLongW(0, 0)) {
        // 已注册过就继续
    }

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = o.width, h = o.height;
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    hwnd_ = CreateWindowExW(0, L"VCLUiFrame", o.title.c_str(),
                            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                WS_SYSMENU | WS_CLIPCHILDREN,
                            x, y, w, h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd_) {
        return false;
    }
    // 圆角 + 深色边框由 DWM 负责
    DWORD corner = 2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));
    BOOL dark = FALSE;
    DwmSetWindowAttribute(hwnd_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));

    float dpi = (float)GetDpiForWindow(hwnd_);
    if (!g_.Init(hwnd_, dpi)) return false;
    g_.SetTokens(Tokens{});
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    SetTimer(hwnd_, kTimerId, kFrameMs, nullptr);
    lastTick_ = GetTickCount64();
    return true;
}

void Surface::Destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    g_.Release();
    gSurface = nullptr;
}

void Surface::Run() {
    MSG msg{};
    while (running_ && GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

void Surface::SetTokens(const Tokens& t) {
    g_.SetTokens(t);
    BOOL dark = t.dark;
    if (hwnd_) DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    Invalidate();
}

void Surface::SetBackground(const Background& bg) {
    g_.SetBackground(bg);
    Invalidate();
}

void Surface::SetRoot(Ptr root) {
    root_ = root;
    if (root_) {
        // 顶层根铺满客户区，不参与 measure 的尺寸推导
        D2D1_RECT_F r = D2D1::RectF(0, 0, g_.Width(), g_.Height());
        root_->Arrange(g_, r);
        Layout();
    }
    Invalidate();
}

void Surface::Relayout() {
    // 树可能已经被重建：旧的悬停/按下/焦点指针会变成野指针
    hoverEl_ = nullptr;
    pressEl_ = nullptr;
    focus_ = nullptr;
    Layout();
}

void Surface::Invalidate() {
    needsPaint_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Surface::KickAnim() {
    needsPaint_ = true;
}

void Surface::SetStatusText(const std::wstring&) {}



void Surface::Layout() {
    if (!root_) return;
    D2D1_RECT_F r = D2D1::RectF(0, 0, g_.Width(), g_.Height());
    root_->Measure(g_, g_.Width(), g_.Height());
    root_->Arrange(g_, r);
    needsPaint_ = true;
}

void Surface::Render(float dt) {
    if (!g_.Valid()) return;
    bool animating = false;
    auto hasAnim = [&](auto&& self, Ptr e) -> bool {
        if (!e) return false;
        if (e->hoverT > .001f || e->pressT > .001f) return true;
        if (dynamic_cast<Spinner*>(e.get())) return true;
        for (auto& k : e->kids)
            if (self(self, k)) return true;
        return false;
    };
    animating = hasAnim(hasAnim, root_) || hasAnim(hasAnim, dialog_) || hasAnim(hasAnim, menu_);
    if (!needsPaint_ && !animating) return;
    needsPaint_ = false;

    if (root_) root_->Tick(dt);
    if (dialog_) dialog_->Tick(dt);

    g_.BeginFrame();
    g_.PaintBackground();
    if (root_) root_->PaintTree(g_);
    if (menu_) menu_->PaintTree(g_);
    if (dialog_) {
        g_.PushClip(D2D1::RectF(0, 0, g_.Width(), g_.Height()));
        dialog_->PaintTree(g_);
        g_.PopClip();
    }
    g_.EndFrame();
}

El* Surface::HitAt(float x, float y) {
    if (menu_ && menu_->Hit(x, y)) return menu_->Hit(x, y);
    if (dialog_) return dialog_->Hit(x, y);
    return root_ ? root_->Hit(x, y) : nullptr;
}

void Surface::SetFocusEl(El* e) {
    if (focus_ == e) return;
    if (focus_) focus_->focused = false;
    focus_ = e;
    if (focus_) focus_->focused = true;
    Invalidate();
}

void Surface::CycleFocus(bool back) {
    std::vector<El*> list;
    auto collect = [&](auto&& self, Ptr e) -> void {
        if (!e || !e->visible) return;
        if (e->focusable) list.push_back(e.get());
        for (auto& k : e->kids) self(self, k);
    };
    collect(collect, root_);
    if (list.empty()) return;
    int cur = -1;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == focus_) cur = (int)i;
    int next = back ? (cur <= 0 ? (int)list.size() - 1 : cur - 1)
                    : (cur + 1) % (int)list.size();
    SetFocusEl(list[next]);
}

void Surface::UpdateCursor(float x, float y) {
    El* e = HitAt(x, y);
    if (!e) {
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return;
    }
    if (dynamic_cast<Input*>(e)) {
        SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
    } else if (IsClickable(e)) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
    } else {
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }
}

LRESULT CALLBACK Surface::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Surface* self = gSurface;
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    self->hwnd_ = hwnd;   // 创建期间也要指向真实窗口，否则 DefWindowProc 收到空句柄
    return self->Handle(msg, wp, lp);
}

LRESULT Surface::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCCALCSIZE:
        if (wp) return 0;   // 客户区 = 整个窗口，边框自己画
        break;
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)lp;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        mm->ptMaxPosition.x = work.left;
        mm->ptMaxPosition.y = work.top;
        mm->ptMaxSize.x = work.right - work.left;
        mm->ptMaxSize.y = work.bottom - work.top;
        return 0;
    }
    case WM_NCHITTEST: {
        POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd_, &p);
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        const int edge = 6;
        bool left = p.x < edge, right = p.x > rc.right - edge;
        bool top = p.y < edge, bottom = p.y > rc.bottom - edge;
        if (IsZoomed(hwnd_)) return HTCLIENT;
        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
        return HTCLIENT;
    }
    case WM_SIZE:
        if (g_.Valid() && wp != SIZE_MINIMIZED) {
            g_.Resize();
            Layout();
        }
        return 0;
    case WM_TIMER:
        if (wp == kTimerId) {
            ULONGLONG now = GetTickCount64();
            float dt = (float)(now - lastTick_) / 1000.f;
            lastTick_ = now;
            if (dt > .1f) dt = .1f;
            if (onFrame) onFrame(dt);
            Render(dt);
            return 0;
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd_, &ps);
        Render(0.f);
        EndPaint(hwnd_, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        mx_ = x;
        my_ = y;
        El* hit = HitAt(x, y);
        if (hit != hoverEl_) {
            if (hoverEl_) {
                hoverEl_->hovered = false;
                if (hoverEl_->onHoverOut) hoverEl_->onHoverOut();
            }
            hoverEl_ = hit;
            if (hoverEl_) {
                hoverEl_->hovered = true;
                if (hoverEl_->onHoverIn) hoverEl_->onHoverIn();
            }
            needsPaint_ = true;
        }
        if (pressEl_) {
            El* hit2 = HitAt(x, y);
            if (pressEl_) pressEl_->pressed = (hit2 == pressEl_);
            if (GetKeyState(VK_LBUTTON) & 0x8000) pressEl_->DragTo(x, y);
        }
        UpdateCursor(x, y);
        if (onMouseMove) onMouseMove(x, y);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        if (menu_ && !menu_->Hit(x, y)) CloseMenu();
        El* hit = HitAt(x, y);
        if (!hit) {
            // 顶栏空白处拖动窗口
            RECT rc{};
            GetClientRect(hwnd_, &rc);
            if (y < 44) {
                ReleaseCapture();
                SendMessageW(hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return 0;
            }
        }
        if (hit) {
            SetFocusEl(hit->focusable ? hit : nullptr);
            if (auto* seg = dynamic_cast<Segmented*>(hit)) {
                if (seg->MouseDown(x, y)) {
                    Invalidate();
                    return 0;
                }
            }
            pressEl_ = hit;
            hit->pressed = true;
            hit->DragTo(x, y);
            needsPaint_ = true;
        } else {
            SetFocusEl(nullptr);
        }
        if (onMouseDown) onMouseDown(x, y);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        El* hit = HitAt((float)pt.x, (float)pt.y);
        if (hit && hit->onDoubleClick) hit->onDoubleClick();
        else {
            ReleaseCapture();
            SendMessageW(hwnd_, WM_NCLBUTTONDBLCLK, HTCAPTION, 0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        El* hit = HitAt(x, y);
        El* was = pressEl_;
        if (was) {
            was->pressed = false;
            pressEl_ = nullptr;
            if (was == hit && was->onClick && !was->disabled) was->onClick();
        } else if (hit && hit->onClick && !hit->disabled) {
            hit->onClick();
        }
        needsPaint_ = true;
        if (onMouseUp) onMouseUp(x, y);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd_, &p);
        El* hit = HitAt((float)p.x, (float)p.y);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        El* cur = hit;
        while (cur) {
            if (auto* sb = dynamic_cast<ScrollBox*>(cur)) {
                sb->ScrollBy(-delta * 0.6f);
                needsPaint_ = true;
                Invalidate();
                break;
            }
            if (auto* vl = dynamic_cast<VirtualList*>(cur)) {
                vl->ScrollBy(-delta * 0.6f);
                needsPaint_ = true;
                Invalidate();
                break;
            }
            cur = cur->parent;
        }
        if (onWheel) onWheel((float)p.x, (float)p.y, (float)delta / 120.f);
        return 0;
    }
    case WM_CHAR: {
        if (focus_) {
            if (auto* in = dynamic_cast<Input*>(focus_)) {
                wchar_t ch = (wchar_t)wp;
                if (in->Key(0, false, ch)) {
                    Invalidate();
                }
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (wp == VK_TAB) {
            CycleFocus((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            return 0;
        }
        if (focus_) {
            if (auto* in = dynamic_cast<Input*>(focus_)) {
                if (in->Key((int)wp, ctrl, 0)) {
                    Invalidate();
                    return 0;
                }
            } else if (wp == VK_RETURN || wp == VK_SPACE) {
                if (focus_->onClick) {
                    focus_->onClick();
                    return 0;
                }
            }
        }
        if (onKey) onKey((int)wp, ctrl ? 1 : 0);
        return 0;
    }
    case WM_DPICHANGED: {
        auto* r = (RECT*)lp;
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        float dpi = (float)HIWORD(wp);
        g_.Release();
        g_.Init(hwnd_, dpi);
        Layout();
        return 0;
    }
    case WM_CLOSE:
        running_ = false;
        PostQuitMessage(0);
        return 0;
    case WM_DESTROY:
        running_ = false;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

// ---------------------------------------------------------------------------
Ptr Surface::OpenDialog(const std::wstring& title, float w, float h, Ptr body,
                        std::function<void()> onClose) {
    CloseDialog();
    const Tokens& t = g_.T();

    auto overlay = std::make_shared<El>();
    overlay->axis = Axis::Column;
    overlay->main = Main::Center;
    overlay->cross = Cross::Center;
    overlay->hitTest = true;
    overlay->pad = Insets(t.s8);
    overlay->clip = false;

    auto veil = [](El& e, Renderer& g) {
        const Tokens& tt = g.T();
        Backdrop p;
        p.blur = tt.smokeMat.blur;
        p.darken = 0.f;
        p.saturation = tt.acrylic.saturation;
        p.noise = 0.f;
        p.tint = 1.f;
        p.tintColor = D2D1::ColorF(0, 0, 0, tt.smokeMat.veil);
        p.border = 0.f;
        g.Material(e.frame, 0.f, p);
    };
    overlay->onPaint = veil;
    overlay->onClick = [this] { CloseDialog(); };

    auto card = std::make_shared<Card>();
    card->axis = Axis::Column;
    card->w = w;
    card->h = h;
    card->material = true;
    card->radius = t.rWindow;
    card->matTint = .80f;
    card->matDarken = t.dark ? 55.f : 12.f;
    card->matBorder = t.acrylic.border;
    card->border = Alpha(t.strokeStrong, .9f);
    card->hitTest = true;
    card->onPaint = [](El& e, Renderer& g) { g.Shadow(e.frame, e.Radius(g.T())); };

    auto head = Row(t.s4);
    head->pad = Insets(t.s5, t.s6, t.s5, t.s6);
    head->cross = Cross::Center;
    auto titleText = std::make_shared<TextBlock>();
    titleText->text = title;
    titleText->size = t.fSubtitle;
    titleText->weight = t.wSemibold;
    titleText->color = t.text1;
    head->Add(titleText);
    auto sp = std::make_shared<El>();
    sp->grow = 1.f;
    head->Add(sp);
    auto close = IconButton(ic::Close, t.hControlSm);
    close->onClick = [this] { CloseDialog(); };
    head->Add(close);
    card->Add(head);

    auto div = std::make_shared<Divider>();
    card->Add(div);

    auto content = Col(t.s5);
    content->pad = Insets(t.s6);
    content->grow = 1.f;
    content->Add(body);
    card->Add(content);

    overlay->Add(card);
    dialog_ = overlay;
    Layout();
    dialogCard_ = card;
    dialogClose_ = onClose;
    Invalidate();
    return card;
}

void Surface::CloseDialog() {
    if (!dialog_) return;
    dialog_.reset();
    dialogCard_.reset();
    if (dialogClose_) {
        auto cb = dialogClose_;
        dialogClose_ = nullptr;
        cb();
    }
    hoverEl_ = nullptr;
    pressEl_ = nullptr;
    Invalidate();
}

// ---------------------------------------------------------------------------
// 下拉浮层：卡片 + 阴影，条目行 hover 高亮，选中后关闭
// ---------------------------------------------------------------------------
void Surface::OpenMenu(D2D1_RECT_F anchor, const std::vector<std::wstring>& items, int index,
                       std::function<void(int)> cb) {
    CloseMenu();
    const Tokens& t = g_.T();
    float rowH = t.hControl;
    float wItem = 0.f;
    for (auto& s : items) wItem = std::max(wItem, g_.TextWidth(s, t.fBody, t.wRegular));
    float wMenu = std::max(anchor.right - anchor.left, wItem + t.s8 + t.s5);
    wMenu = std::min(wMenu, 360.f);
    float hMenu = items.size() * rowH + t.s2 * 2.f;

    float x = anchor.left;
    if (x + wMenu > g_.Width() - t.s4) x = g_.Width() - t.s4 - wMenu;
    float y = anchor.bottom + t.s1;
    if (y + hMenu > g_.Height() - t.s4) y = anchor.top - t.s1 - hMenu;
    if (y < t.s4) y = t.s4;

    auto menu = std::make_shared<El>();
    menu->axis = Axis::Column;
    menu->gap = 0.f;
    menu->pad = Insets(t.s2);
    menu->bg = t.card;
    menu->border = t.stroke;
    menu->borderW = t.borderW;
    menu->radius = t.rControl;
    menu->hitTest = true;
    menu->onPaint = [](El& e, Renderer& g) { g.Shadow(e.frame, e.Radius(g.T())); };

    for (size_t i = 0; i < items.size(); ++i) {
        auto row = std::make_shared<El>();
        row->axis = Axis::Row;
        row->cross = Cross::Center;
        row->pad = Insets(0.f, t.s4);
        row->h = rowH;
        row->radius = t.rMicro;
        row->hitTest = true;
        std::wstring label = items[i];
        bool sel = (int)i == index;
        int idx = (int)i;
        row->onPaint = [label, sel](El& e, Renderer& g) {
            const Tokens& tt = g.T();
            if (e.hovered) g.RRect(e.frame, e.Radius(tt), tt.rowHover);
            else if (sel) g.RRect(e.frame, e.Radius(tt), tt.rowSelected);
            g.Text(D2D1::RectF(e.frame.left + tt.s4, e.frame.top, e.frame.right - tt.s4, e.frame.bottom),
                   label, tt.fBody, sel ? tt.wSemibold : tt.wRegular, tt.text1, HAlign::Left,
                   VAlign::Middle, true);
        };
        row->onClick = [this, idx] {
            auto cb2 = menuCb_;
            CloseMenu();
            if (cb2) cb2(idx);
        };
        menu->Add(row);
    }

    menuRect_ = D2D1::RectF(x, y, x + wMenu, y + hMenu);
    menuCb_ = cb;
    menu_ = menu;
    menu->Arrange(g_, menuRect_);
    Invalidate();
}

void Surface::CloseMenu() {
    if (!menu_) return;
    menu_.reset();
    menuCb_ = nullptr;
    hoverEl_ = nullptr;
    Invalidate();
}

Surface* Host() { return gSurface; }

} // namespace ui
