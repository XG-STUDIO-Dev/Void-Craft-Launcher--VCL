#include "app/App.h"

#include "core/Paths.h"
#include "core/Text.h"
#include "ui/JavaView.h"
#include "ui/DownloadView.h"
#include "ui/Pages.h"
#include "ui/SettingsView.h"
#include "ui/fw/icons.h"

#include <windows.h>
#include <cstdio>
#include <algorithm>
#include <cmath>

namespace vcl {

namespace {

using ui::Ptr;

// 顶部主导航：选中 = 浅底胶囊 + 文字加重 + 底部 2px 强调条
struct NavButton : ui::El {
    std::wstring text;
    bool selected = false;
    NavButton() {
        hitTest = true;
        focusable = true;
        radius = 4.f;
        h = 34.f;
    }
    D2D1_SIZE_F Measure(ui::Renderer& g, float, float) override {
        const ui::Tokens& t = g.T();
        float tw = g.TextWidth(text, t.fBody, t.wMedium);
        D2D1_SIZE_F r{ tw + t.s6 * 2, h };
        measured = r;
        return r;
    }
    void PaintSelf(ui::Renderer& g) override {
        const ui::Tokens& t = g.T();
        if (selected) g.RRect(frame, Radius(t), t.accentSubtle);
        else if (hoverT > .01f)
            g.RRect(frame, Radius(t), ui::Alpha(t.rowHover, t.rowHover.a * hoverT));
        g.Text(frame, text, t.fBody, selected ? t.wSemibold : t.wRegular,
               selected ? t.accent : t.text2, ui::HAlign::Center, ui::VAlign::Middle);
    }
};

// 侧栏二级导航：选中 = 强调色浅底 + 左侧 3px 竖条
struct RailItem : ui::El {
    std::wstring text;
    const wchar_t* icon = nullptr;
    bool selected = false;
    RailItem() {
        hitTest = true;
        focusable = true;
        radius = 4.f;
        h = 36.f;
        axis = ui::Axis::Row;
        cross = ui::Cross::Center;
        gap = 10.f;
        pad = ui::Insets(0.f, 12.f);
    }
    D2D1_SIZE_F Measure(ui::Renderer& g, float aw, float) override {
        D2D1_SIZE_F r{ aw, h };
        measured = r;
        return r;
    }
    void PaintSelf(ui::Renderer& g) override {
        const ui::Tokens& t = g.T();
        if (selected) g.RRect(frame, Radius(t), t.rowSelected);
        else if (hoverT > .01f)
            g.RRect(frame, Radius(t), ui::Alpha(t.rowHover, t.rowHover.a * hoverT));
        if (selected)
            g.FillRect(D2D1::RectF(frame.left + 1.f, frame.top + 9.f, frame.left + 3.f,
                                   frame.bottom - 9.f),
                       t.accent);
        D2D1_COLOR_F ink = selected ? t.text1 : t.text2;
        float x = frame.left + 12.f;
        if (icon) {
            g.Path(D2D1::RectF(x, (frame.top + frame.bottom) * .5f - t.iconSm * .5f, x + t.iconSm,
                               (frame.top + frame.bottom) * .5f + t.iconSm * .5f),
                   icon, selected ? t.accent : t.text3, 1.4f);
            x += t.iconSm + 10.f;
        }
        g.Text(D2D1::RectF(x, frame.top, frame.right - 8.f, frame.bottom), text, t.fBody,
               selected ? t.wSemibold : t.wRegular, ink, ui::HAlign::Left, ui::VAlign::Middle, true);
    }
};

bool SystemDark() {
    DWORD v = 1, sz = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz);
    return v == 0;
}

} // namespace

App::App() {
    LoadSettings(settings_);
    dl_ = std::make_unique<Downloader>(settings_.concurrency > 0 ? settings_.concurrency : 16,
                                       settings_.fileThreads > 0 ? settings_.fileThreads : 8,
                                       (long long)settings_.chunkThresholdKb * 1024);
    ctx_.http = &http_;
    ctx_.dl = dl_.get();
    ctx_.settings = &settings_;
    ctx_.saveSettings = [this] { Save(); };
    ctx_.toast = [this](const std::wstring& s, Tone t) { Say(s, t); };
    ctx_.goPage = [this](int p, int s) { ShowPage(p, s); };
    ctx_.applyUi = [this] {
        ApplyTheme();
        surface_.Relayout();
        surface_.Invalidate();
    };
    java_ = std::make_shared<JavaView>(&ctx_);
    settingsView_ = std::make_shared<SettingsView>(&ctx_);
    downloadView_ = std::make_shared<DownloadView>(&ctx_);
    wiki_.LoadEmbedded();
    ctx_.wiki = &wiki_;
    ctx_.clearCache = [] {
        ClearTree(HttpCacheDir());
        ClearTree(IconCacheDir());
        EnsureDir(HttpCacheDir());
        EnsureDir(IconCacheDir());
    };
}

App::~App() = default;

void App::ApplyTheme() {
    bool dark = settings_.theme == L"dark" || (settings_.theme == L"auto" && SystemDark());
    tk_ = ui::MakeTokens(dark, AccentColor(settings_));
    surface_.SetTokens(tk_);

    ui::Background bg;
    bg.kind = ui::BgKind::Gradient;
    if (dark) {
        bg.from = ui::Hex(0x24272D);
        bg.to = ui::Hex(0x15171B);
        bg.solid = ui::Hex(0x1C1C1C);
    } else {
        bg.from = ui::Hex(0xF7F9FC);
        bg.to = ui::Hex(0xE7EDF5);
        bg.solid = ui::Hex(0xEEF2F7);
    }
    if (settings_.bgKind == 1) bg.kind = ui::BgKind::Solid;
    else if (settings_.bgKind == 2 && !settings_.bgImage.empty()) {
        bg.kind = ui::BgKind::Image;
        bg.image = settings_.bgImage;
        bg.imageDim = (float)settings_.bgDim;
    }
    surface_.SetBackground(bg);
    ctx_.surface = &surface_;
}

int App::Run() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ui::WindowOptions opt;
    opt.title = L"Void Craft Launcher";
    opt.width = 1180;
    opt.height = 780;
    opt.minWidth = 940;
    opt.minHeight = 620;
    if (!surface_.Create(opt)) return 1;

    ApplyTheme();
    BuildShell();

    surface_.onFrame = [this](float dt) {
        // 常驻泵：网络回调、下载进度都靠这里推进（缺了它异步请求永远不落地）
        bool fired = http_.Pump();
        dl_->Tick();
        bool busy = java_ && java_->Tick();
        busy = busy || fired;
        for (auto& ev : dl_->TakeEvents()) {
            busy = true;
            if (ev.kind == xgdl::EventKind::Completed)
                Say(L"下载完成：" + ev.path, Tone::Success);
            else if (ev.kind == xgdl::EventKind::Failed)
                Say(L"下载失败：" + ev.message, Tone::Danger);
        }
        auto prog = dl_->Progress();
        std::wstring taskText = (prog.active || prog.queued)
                                    ? WFormat(L"正在下载 %u 个 · 队列 %u · %s", prog.active,
                                              prog.queued,
                                              (HumanBytes((long long)prog.bytesPerSec) + L"/s")
                                                  .c_str())
                                    : std::wstring(L"任务 0");
        if (auto* tb = dynamic_cast<ui::TextBlock*>(statusTask_.get());
            tb && tb->text != taskText) {
            tb->text = taskText;
            busy = true;
        }
        if (toastLife_ > 0.f) {
            toastLife_ -= dt;
            if (toastLife_ <= 0.f) {
                toastLife_ = 0.f;
                toastText_.clear();
                if (auto* tb = dynamic_cast<ui::TextBlock*>(statusText_.get())) {
                    tb->text = baseStatus_;
                    tb->color = tk_.onAccent;
                }
            }
            surface_.Invalidate();
        }
        if (busy) surface_.Invalidate();
    };

    if (const wchar_t* m = _wgetenv(L"VCL_UI_TEST")) {
        std::wstring mode = m;
        if (mode == L"java") ShowPage(3, 3);
        else if (mode == L"manage") ShowPage(3, 0);
        else if (mode == L"settings") ShowPage(4, 0);
        else if (mode == L"home") ShowPage(0, 0);
        else if (mode == L"version") ShowPage(1, 0);
        else if (mode == L"download") ShowPage(2, 0);
        else if (mode == L"about") ShowPage(5, 0);
    }

    surface_.Run();
    surface_.Destroy();
    CoUninitialize();
    return 0;
}

void App::BuildShell() {
    root_ = ui::Col(0.f);
    root_->grow = 1.f;

    titleBar_ = BuildTitleBar();
    root_->Add(titleBar_);

    auto body = ui::Row(0.f);
    body->grow = 1.f;
    rail_ = BuildRail();
    body->Add(rail_);

    auto host = ui::Col(0.f);
    host->grow = 1.f;
    host->pad = ui::Insets(tk_.s6);
    contentHost_ = BuildContentHost();
    host->Add(ui::Grow(contentHost_, 1.f));
    body->Add(host);
    root_->Add(body);

    statusBar_ = BuildStatusBar();
    root_->Add(statusBar_);

    surface_.SetRoot(ui::Fill(root_));
    RebuildRail();
    RebuildContent();
    surface_.Invalidate();
}

Ptr App::BuildTitleBar() {
    auto bar = std::make_shared<ui::El>();
    bar->axis = ui::Axis::Row;
    bar->cross = ui::Cross::Center;
    bar->h = 44.f;
    bar->pad = ui::Insets(0.f, tk_.s5, 0.f, tk_.s3);
    bar->gap = tk_.s3;
    bar->hitTest = true;
    bar->onPaint = [](ui::El& e, ui::Renderer& g) {
        const ui::Tokens& t = g.T();
        g.FillRect(D2D1::RectF(e.frame.left, e.frame.bottom - t.borderW, e.frame.right, e.frame.bottom),
                   t.stroke);
    };
    bar->onClick = [this] {
        ReleaseCapture();
        SendMessageW(surface_.Hwnd(), WM_NCLBUTTONDOWN, HTCAPTION, 0);
    };

    auto name = std::make_shared<ui::TextBlock>();
    name->text = L"Void Craft Launcher";
    name->size = tk_.fBody;
    name->weight = tk_.wSemibold;
    name->color = tk_.text1;
    bar->Add(name);

    auto gap = std::make_shared<ui::El>();
    gap->w = tk_.s8;
    bar->Add(gap);

    const wchar_t* labels[6] = { L"主页", L"版本", L"下载", L"管理", L"设置", L"更多" };
    navBtns_.clear();
    auto nav = ui::Row(2.f);
    nav->cross = ui::Cross::Center;
    for (int i = 0; i < 6; ++i) {
        auto b = std::make_shared<NavButton>();
        b->text = labels[i];
        b->onClick = [this, i] { ShowPage(i, 0); };
        navBtns_.push_back(b);
        nav->Add(b);
    }
    bar->Add(nav);

    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    bar->Add(sp);

    auto min = ui::IconButton(ui::ic::Min, 30.f);
    min->onClick = [this] { ShowWindow(surface_.Hwnd(), SW_MINIMIZE); };
    auto max = ui::IconButton(IsZoomed(surface_.Hwnd()) ? ui::ic::Restore : ui::ic::Max, 30.f);
    max->onClick = [this] {
        ShowWindow(surface_.Hwnd(), IsZoomed(surface_.Hwnd()) ? SW_RESTORE : SW_MAXIMIZE);
    };
    auto close = ui::IconButton(ui::ic::Close, 30.f);
    close->onClick = [this] { PostMessageW(surface_.Hwnd(), WM_CLOSE, 0, 0); };
    bar->Add(min);
    bar->Add(max);
    bar->Add(close);
    return bar;
}

Ptr App::BuildRail() {
    auto rail = ui::Col(2.f);
    rail->w = tk_.navRail;
    rail->pad = ui::Insets(tk_.s5, tk_.s2, tk_.s5, tk_.s3);
    rail->onPaint = [](ui::El& e, ui::Renderer& g) {
        const ui::Tokens& t = g.T();
        g.FillRect(D2D1::RectF(e.frame.right - t.borderW, e.frame.top, e.frame.right, e.frame.bottom),
                   t.stroke);
    };
    railList_ = ui::Col(2.f);
    rail->Add(railList_);
    return rail;
}

Ptr App::BuildContentHost() {
    auto card = std::make_shared<ui::Card>();
    card->axis = ui::Axis::Column;
    card->radius = tk_.rCard;
    card->bg = tk_.card;
    card->border = tk_.stroke;
    card->borderW = tk_.borderW;
    card->grow = 1.f;
    contentCard_ = card;
    return card;
}

Ptr App::BuildStatusBar() {
    auto bar = std::make_shared<ui::El>();
    bar->axis = ui::Axis::Row;
    bar->cross = ui::Cross::Center;
    bar->h = 30.f;
    bar->pad = ui::Insets(0.f, tk_.s5);
    bar->gap = tk_.s6;
    bar->bg = tk_.accent;
    bar->onPaint = [](ui::El& e, ui::Renderer& g) {
        if (e.bg.a > 0) g.FillRect(e.frame, e.bg);
    };

    auto mk = [this](const std::wstring& s) {
        auto t = std::make_shared<ui::TextBlock>();
        t->text = s;
        t->size = tk_.fCaption;
        t->weight = tk_.wRegular;
        t->color = tk_.onAccent;
        return t;
    };
    statusText_ = mk(baseStatus_);
    bar->Add(statusText_);
    statusUser_ = mk(L"XGstudio_XG");
    static_cast<ui::TextBlock*>(statusUser_.get())->color = ui::Alpha(tk_.onAccent, .8f);
    bar->Add(statusUser_);
    statusTask_ = mk(L"任务 0");
    static_cast<ui::TextBlock*>(statusTask_.get())->color = ui::Alpha(tk_.onAccent, .8f);
    bar->Add(statusTask_);
    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    bar->Add(sp);
    statusDir_ = mk(L".minecraft");
    static_cast<ui::TextBlock*>(statusDir_.get())->color = ui::Alpha(tk_.onAccent, .8f);
    bar->Add(statusDir_);
    return bar;
}

void App::RebuildRail() {
    if (!railList_) return;
    railList_->Clear();
    std::vector<std::pair<std::wstring, const wchar_t*>> items;
    if (page_ == 3)
        items = { { L"实例", ui::ic::Box }, { L"Mod", ui::ic::Puzzle }, { L"存档", ui::ic::Folder },
                  { L"Java", ui::ic::Cup } };
    else if (page_ == 4) items = { { L"界面", ui::ic::Image }, { L"全局", ui::ic::Settings } };
    else if (page_ == 5) items = { { L"关于", ui::ic::Info }, { L"许可", ui::ic::Star } };
    else if (page_ == 1) items = { { L"全部版本", ui::ic::List } };
    else if (page_ == 0) items = { { L"概览", ui::ic::Home } };
    else
        items = { { L"游戏版本", ui::ic::List }, { L"模组", ui::ic::Puzzle },
                  { L"整合包", ui::ic::Grid }, { L"光影包", ui::ic::Image } };

    for (size_t i = 0; i < items.size(); ++i) {
        auto it = std::make_shared<RailItem>();
        it->text = items[i].first;
        it->icon = items[i].second;
        it->selected = ((int)i == sub_);
        int idx = (int)i;
        it->onClick = [this, idx] {
            sub_ = idx;
            RebuildRail();
            RebuildContent();
            surface_.Relayout();
            surface_.Invalidate();
        };
        railList_->Add(it);
    }

    for (size_t i = 0; i < navBtns_.size(); ++i)
        if (auto* nb = dynamic_cast<NavButton*>(navBtns_[i].get())) nb->selected = ((int)i == page_);
}

void App::RebuildContent() {
    if (!contentCard_) return;
    contentCard_->Clear();
    if (page_ == 3 && sub_ == 3) {
        contentCard_->Add(java_->Build());
    } else if (page_ == 4) {
        contentCard_->Add(settingsView_->Build(sub_));
    } else if (page_ == 2) {
        contentCard_->Add(downloadView_->Build(sub_));
    } else if (page_ == 0) {
        contentCard_->Add(pages::Home(&ctx_));
    } else if (page_ == 1) {
        contentCard_->Add(pages::Versions(&ctx_));
    } else if (page_ == 3) {
        contentCard_->Add(pages::Manage(&ctx_, sub_));
    } else if (page_ == 5) {
        contentCard_->Add(pages::About(&ctx_, sub_));
    } else {
        contentCard_->Add(BuildPlaceholder(
            page_ == 3 ? L"管理" : page_ == 2 ? L"下载" : page_ == 4 ? L"设置"
                      : page_ == 5 ? L"更多" : page_ == 1 ? L"版本" : L"主页",
            L"这一页正在按新框架重写：控件、排版、材质都会换成自绘实现。"));
    }
    surface_.Relayout();
    surface_.Invalidate();
}

Ptr App::BuildPlaceholder(const std::wstring& title, const std::wstring& note) {
    auto col = ui::Col(tk_.s4);
    col->grow = 1.f;
    col->pad = ui::Insets(tk_.s8);
    auto t1 = std::make_shared<ui::TextBlock>();
    t1->text = title;
    t1->size = tk_.fSubtitle;
    t1->weight = tk_.wSemibold;
    t1->color = tk_.text1;
    col->Add(t1);
    auto t2 = std::make_shared<ui::TextBlock>();
    t2->text = note;
    t2->size = tk_.fBody;
    t2->weight = tk_.wRegular;
    t2->color = tk_.text3;
    t2->wrap = true;
    col->Add(t2);
    return col;
}

void App::ShowPage(int page, int sub) {
    page_ = page;
    sub_ = sub;
    RebuildRail();
    RebuildContent();
    surface_.Relayout();
    surface_.Invalidate();
}

void App::Say(const std::wstring& text, Tone tone) {
    toastText_ = text;
    toastTone_ = tone;
    toastLife_ = 4.5f;
    if (auto* tb = dynamic_cast<ui::TextBlock*>(statusText_.get())) {
        tb->text = text;
        D2D1_COLOR_F c = tk_.onAccent;
        if (tone == Tone::Warning) c = ui::Hex(0xFFE8B0);
        else if (tone == Tone::Danger) c = ui::Hex(0xFFC9C4);
        tb->color = c;
    }
    surface_.Invalidate();
}

void App::Save() {
    SaveSettings(settings_);
}

} // namespace vcl
