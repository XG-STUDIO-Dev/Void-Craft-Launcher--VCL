#include "ui/DownloadView.h"

#include <shellapi.h>
#include <windows.h>

#include <algorithm>
#include <fstream>

#include "core/Markdown.h"
#include "core/McApi.h"
#include "core/ModWiki.h"
#include "core/ModrinthApi.h"
#include "core/Paths.h"
#include "core/Text.h"
#include "ui/Kit.h"
#include "ui/UiCtx.h"
#include "ui/fw/icons.h"

namespace vcl {

namespace {

using ui::Ptr;

int PageSizeFor(int sub) { return sub == 0 ? 30 : 20; }

const wchar_t* const kVerPreset[9] = { L"1.21.4", L"1.21.1", L"1.20.6", L"1.20.1",
                                      L"1.19.4", L"1.18.2", L"1.16.5", L"1.12.2", L"1.7.10" };

std::shared_ptr<ui::TextBlock> Txt(const std::wstring& s, float size, int weight,
                                   D2D1_COLOR_F c) {
    auto t = std::make_shared<ui::TextBlock>();
    t->text = s;
    t->size = size;
    t->weight = weight;
    t->color = c;
    return t;
}

Ptr Divider() {
    const ui::Tokens& t = kit::TK();
    auto d = std::make_shared<ui::Divider>();
    d->bg = t.stroke;
    d->borderW = 0.f;
    return d;
}

// 汉化标题形如「实体渲染机制优化 (Entity Culling)」：括号里的原名单独拆出来
void SplitTitle(const std::wstring& s, std::wstring& main, std::wstring* bracket) {
    main = s;
    if (!bracket) return;
    bracket->clear();
    size_t b = s.find_last_of(L"（(");
    if (b == std::wstring::npos || b == 0) return;
    size_t e = s.find_last_of(L"）)");
    if (e == std::wstring::npos || e != s.size() - 1 || e <= b + 1) return;
    std::wstring tail = s.substr(b);
    if (tail.size() < 6) return;
    main = s.substr(0, b);
    while (!main.empty() && (main.back() == L' ' || main.back() == L'\t')) main.pop_back();
    if (main.empty()) { main = s; return; }
    *bracket = tail;
}

std::wstring DisplayTitle(UiCtx* ctx, const MrHit& h) {
    if (ctx && ctx->wiki) {
        if (const std::wstring* zh = ctx->wiki->Zh(h.slug))
            if (!zh->empty()) return *zh;
    }
    return h.title.empty() ? h.slug : h.title;
}

std::wstring ModrinthPageUrl(const MrHit& h) {
    std::wstring kind = L"mod";
    if (h.projectType == L"modpack") kind = L"modpack";
    else if (h.projectType == L"resourcepack") kind = L"resourcepack";
    else if (h.projectType == L"shader") kind = L"shader";
    else if (h.projectType == L"datapack") kind = L"datapack";
    return L"https://modrinth.com/" + kind + L"/" + (h.slug.empty() ? h.id : h.slug);
}

void OpenUrl(const std::wstring& url) {
    if (url.empty()) return;
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// 相对时间（按本地日期算天数）
long long DaysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

std::wstring RelTime(const std::wstring& iso) {
    if (iso.size() < 10) return L"";
    int y = 0, m = 0, d = 0;
    if (swscanf_s(iso.c_str(), L"%d-%d-%d", &y, &m, &d) != 3) return L"";
    std::time_t now = std::time(nullptr);
    std::tm lt{};
    localtime_s(&lt, &now);
    long long days =
        DaysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) - DaysFromCivil(y, m, d);
    if (days < 0) days = 0;
    if (days == 0) return L"今天";
    if (days == 1) return L"昨天";
    if (days < 30) return std::to_wstring(days) + L" 天前";
    if (days < 365) return std::to_wstring(days / 30) + L" 个月前";
    return std::to_wstring(days / 365) + L" 年前";
}

std::wstring CountText(long long n) {
    if (n >= 1000000) return WFormat(L"%.1fM", (double)n / 1e6);
    if (n >= 1000) return WFormat(L"%.1fk", (double)n / 1e3);
    return std::to_wstring(n);
}

std::vector<std::wstring> MrFacetGroups(const std::wstring& type, int loaderIdx, int shaderIdx,
                                        int verIdx, const std::wstring& verCustom) {
    std::vector<std::wstring> g;
    if (type == L"mod" || type == L"modpack") {
        static const wchar_t* loaders[] = { nullptr, L"fabric", L"forge", L"neoforge", L"quilt" };
        if (loaderIdx > 0 && loaderIdx < 5) {
            std::vector<std::wstring> group{ std::wstring(L"categories:") + loaders[loaderIdx] };
            g.push_back(group.front());
        }
    }
    if (type == L"shader") {
        static const wchar_t* shaders[] = { nullptr, L"iris", L"optifine" };
        if (shaderIdx > 0 && shaderIdx < 3)
            g.push_back(std::wstring(L"categories:") + shaders[shaderIdx]);
    }
    std::wstring ver;
    if (verIdx >= 1 && verIdx <= 9) ver = kVerPreset[verIdx - 1];
    else if (verIdx == 10) ver = verCustom;
    if (!ver.empty()) g.push_back(L"versions:" + ver);
    return g;
}

// 游戏行左侧的分类图标：一个圆角方块 + 矢量图形
Ptr TypeIcon(const wchar_t* path, D2D1_COLOR_F ink) {
    const ui::Tokens& t = kit::TK();
    auto box = std::make_shared<ui::El>();
    box->w = t.hControlSm + t.s2;
    box->h = t.hControlSm + t.s2;
    box->radius = t.rControl;
    D2D1_COLOR_F col = ink;
    box->onPaint = [path, col](ui::El& e, ui::Renderer& g) {
        const ui::Tokens& tt = g.T();
        g.RRect(e.frame, e.Radius(tt), ui::Alpha(tt.accent, .10f));
        D2D1_RECT_F ir = e.frame;
        ir.left += tt.s1;
        ir.top += tt.s1;
        ir.right -= tt.s1;
        ir.bottom -= tt.s1;
        g.Path(ir, path, col, 1.4f);
    };
    return box;
}

} // namespace

// ---------------------------------------------------------------------------
struct DownloadView::State {
    int sub = 0;
    std::wstring type;      // Modrinth 的 project_type
    std::wstring filter;
    int chan = 0;

    Ptr root;               // 整页容器
    Ptr toolbar;
    std::shared_ptr<ui::TextBlock> status;
    Ptr spin;               // Spinner
    Ptr listScroll;         // Modrinth 结果列表（20 条以内，普通滚动）
    Ptr listBody;
    Ptr gameList;           // 版本列表（虚拟）
    Ptr gameEmpty;          // 空态
    std::vector<McVersion> shown;
    Ptr body;               // 列表 ↔ 详情
    Ptr detail;
    Ptr foot;
    Ptr prev, next;
    std::shared_ptr<ui::TextBlock> pageInfo;

    std::shared_ptr<ui::Input> query;
    Ptr channel;

    int loaderIdx = 0, shaderIdx = 0, verIdx = 0;
    std::wstring verCustom;
    bool bmclOk = true;

    std::vector<McVersion> versions;
    int page = 0, pages = 1;
    long long total = 0;
    size_t gen = 0, detailGen = 0;
    MrHit current;

    std::shared_ptr<ui::Input> verInput;
    int detailTab = 0;
    Ptr verPane, introPane, verStatus, introStatus, introBody;
    Ptr verList;                 // 文件列表（虚拟）
    std::vector<MrFile> dfiles;
};

DownloadView::DownloadView(UiCtx* ctx) : ctx_(ctx) {}

Ptr DownloadView::Build(int sub) {
    st_ = std::make_shared<State>();
    st_->sub = sub;
    st_->root = ui::Col(0.f);
    st_->root->grow = 1.f;
    if (sub == 0) BuildGame();
    else BuildModrinth();
    return st_->root;
}

// ---------------- 游戏 ----------------

void DownloadView::BuildGame() {
    const ui::Tokens& t = kit::TK();
    auto s = st_;

    st_->status = Txt(L"", t.fCaption, t.wRegular, t.text3);
    st_->status->grow = 1.f;
    st_->spin = ui::Spin();
    st_->spin->visible = false;

    auto bar = ui::Row(t.s4);
    bar->cross = ui::Cross::Center;
    bar->pad = ui::Insets(t.s5, t.s6, t.s5, t.s6);
    auto q = std::make_shared<ui::Input>();
    q->placeholder = L"过滤版本号，例如 1.20.1";
    q->w = 260.f;
    st_->query = q;
    bar->Add(q);
    auto refresh = ui::Btn2(L"刷新", ui::Btn::Standard);
    bar->Add(refresh);
    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    bar->Add(sp);
    bar->Add(Txt(ctx_->settings->mirror == L"mojang" ? L"源：Mojang 官方" : L"源：BMCLAPI",
                 t.fCaption, t.wRegular, t.text3));
    st_->toolbar = bar;
    st_->root->Add(bar);
    st_->root->Add(Divider());

    auto chanRow = ui::Row(t.s5);
    chanRow->cross = ui::Cross::Center;
    chanRow->pad = ui::Insets(0.f, t.s6, t.s5, t.s6);
    auto seg = ui::Segs({ L"正式", L"快照", L"远古" }, 0, [this](int idx) {
        st_->chan = idx;
        RenderVersions();
    });
    chanRow->Add(seg);
    st_->channel = seg;
    chanRow->Add(st_->spin);
    chanRow->Add(st_->status);
    st_->root->Add(chanRow);
    st_->root->Add(Divider());

    // 版本列表：上千条也只建视口内那几行
    auto vl = std::make_shared<ui::VirtualList>();
    vl->rowH = t.hRow;
    vl->gap = 0.f;
    vl->build = [this](int i) -> Ptr {
        auto s2 = st_;
        if (i < 0 || i >= (int)s2->shown.size()) return nullptr;
        const McVersion v = s2->shown[(size_t)i];
        const ui::Tokens& t2 = kit::TK();
        auto row = kit::RowShell();
        bool rel = v.type == L"release";
        row->Add(TypeIcon(rel ? ui::ic::Box : ui::ic::Grid2,
                          rel ? t2.accent : ui::Alpha(t2.text2, .9f)));

        std::wstring bt = rel                ? L"正式版"
                          : v.type == L"snapshot"  ? L"快照"
                          : v.type == L"old_beta"  ? L"远古 β"
                          : v.type == L"old_alpha" ? L"远古 α"
                                                   : L"版本";
        auto badgePad = std::make_shared<ui::El>();
        badgePad->axis = ui::Axis::Row;
        badgePad->w = 90.f;
        badgePad->cross = ui::Cross::Center;
        badgePad->pad = ui::Insets(0.f, t2.s2);
        auto bw = std::make_shared<ui::El>();
        bw->w = 64.f;
        bw->h = t2.hControlSm * .8f;
        bw->radius = t2.rMicro;
        bw->onPaint = [bt, rel](ui::El& e, ui::Renderer& g) {
            const ui::Tokens& tt = g.T();
            g.RRect(e.frame, e.Radius(tt),
                    rel ? tt.accentSubtle : ui::Alpha(tt.control, 1.f));
            g.Text(e.frame, bt, tt.fCaption, tt.wMedium, rel ? tt.accent : tt.text2,
                   ui::HAlign::Center, ui::VAlign::Middle, true);
        };
        badgePad->Add(bw);
        row->Add(badgePad);

        auto name = Txt(v.id, t2.fBody, t2.wMedium, t2.text1);
        name->grow = 1.f;
        name->ellipsis = true;
        row->Add(name);

        auto date = Txt(IsoDateOnly(v.releaseTime), t2.fCaption, t2.wRegular, t2.text3);
        date->w = 92.f;
        row->Add(date);

        auto btn = ui::Btn2(L"安装", ui::Btn::Standard, ui::ic::Download);
        btn->w = 84.f;
        btn->h = t2.hControlSm + t2.s2;
        btn->onClick = [this, v] { InstallGame(v); };
        row->Add(btn);
        return row;
    };
    st_->gameList = vl;
    st_->root->Add(vl);

    auto empty = ui::Col(0.f);
    empty->grow = 1.f;
    empty->visible = false;
    empty->Add(ui::Grow(kit::Empty(ui::ic::List, L"没有匹配的版本")));
    st_->gameEmpty = empty;
    st_->root->Add(empty);

    q->onChanged = [this, q](const std::wstring& v) {
        st_->filter = v;
        RenderVersions();
    };
    refresh->onClick = [this] {
        if (ctx_->clearCache) ctx_->clearCache();
        LoadManifest();
    };

    LoadManifest();
}

void DownloadView::RenderVersions() {
    auto s = st_;
    std::wstring key = ToLower(Trim(s->filter));

    auto pass = [](const McVersion& v, int chan) {
        if (chan == 0) return v.type == L"release";
        if (chan == 1) return v.type == L"snapshot";
        return v.type == L"old_beta" || v.type == L"old_alpha";
    };

    s->shown.clear();
    for (const auto& v : s->versions) {
        if (!pass(v, s->chan)) continue;
        if (!key.empty() && ToLower(v.id).find(key) == std::wstring::npos) continue;
        s->shown.push_back(v);
    }

    if (auto* vl = dynamic_cast<ui::VirtualList*>(s->gameList.get())) {
        vl->count = (int)s->shown.size();
        vl->Reset();
        vl->visible = !s->shown.empty();
    }
    if (s->gameEmpty) s->gameEmpty->visible = s->shown.empty();

    s->total = (long long)s->shown.size();
    s->page = 0;
    s->pages = 1;
    if (s->spin) s->spin->visible = false;
    if (s->status)
        s->status->text = WFormat(L"%lld 个版本%s", s->total, key.empty() ? L"" : L"（筛选）");

    if (ctx_->surface) {
        ctx_->surface->Relayout();
        ctx_->surface->Invalidate();
    }
}
void DownloadView::LoadManifest() {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    static_cast<ui::TextBlock*>(s->status.get())->text = L"正在获取版本清单…";
    if (s->spin) s->spin->visible = true;
    if (_wgetenv(L"VCL_UI_LOADING")) return;

    bool bmcl = ctx_->settings->mirror != L"mojang";
    size_t gen = ++s->gen;
    if (ctx_->surface) ctx_->surface->Invalidate();

    ctx_->http->Get(McManifestUrl(bmcl),
                    [this, s, bmcl, gen](bool ok, const std::string& body, const std::string& err) {
                        if (s->gen != gen) return;
                        if (!ok) {
                            if (bmcl) {
                                s->bmclOk = false;
                                static_cast<ui::TextBlock*>(s->status.get())->text =
                                    L"BMCLAPI 不可达，已回退 Mojang 官方源…";
                                size_t g2 = ++s->gen;
                                ctx_->http->Get(
                                    McManifestUrl(false),
                                    [this, s, g2](bool ok2, const std::string& body2,
                                                  const std::string& err2) {
                                        if (s->gen != g2) return;
                                        if (!ok2) {
                                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                                L"版本清单获取失败：" + Utf8ToWide(err2);
                                            if (s->spin) s->spin->visible = false;
                                            if (ctx_->surface) ctx_->surface->Invalidate();
                                            return;
                                        }
                                        std::string pe;
                                        if (!ParseMcManifest(body2, s->versions, &pe)) {
                                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                                L"清单解析失败：" + Utf8ToWide(pe);
                                            return;
                                        }
                                        RenderVersions();
                                        static_cast<ui::TextBlock*>(s->status.get())->text =
                                            WFormat(L"%lld 个版本（Mojang）", s->total);
                                    },
                                    {}, 25000);
                                return;
                            }
                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                L"版本清单获取失败：" + Utf8ToWide(err);
                            if (s->spin) s->spin->visible = false;
                            return;
                        }
                        s->bmclOk = bmcl;
                        std::string pe;
                        if (!ParseMcManifest(body, s->versions, &pe)) {
                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                L"清单解析失败：" + Utf8ToWide(pe);
                            if (s->spin) s->spin->visible = false;
                            return;
                        }
                        if (bmcl)
                            for (auto& v : s->versions) v.url = MirrorUrl(v.url, true);
                        RenderVersions();
                        static_cast<ui::TextBlock*>(s->status.get())->text =
                            WFormat(L"%lld 个版本（%s）", s->total, bmcl ? L"BMCLAPI" : L"Mojang");
                    },
                    {}, bmcl ? 8000 : 25000);
}

void DownloadView::InstallGame(const McVersion& v) {
    auto s = st_;
    static_cast<ui::TextBlock*>(s->status.get())->text =
        L"正在读取 " + v.id + L" 的版本元数据…";
    if (s->spin) s->spin->visible = true;
    if (ctx_->surface) ctx_->surface->Invalidate();

    McVersion ver = v;
    ctx_->http->Get(v.url, [this, s, ver](bool ok, const std::string& body, const std::string& err) {
        if (!ok) {
            static_cast<ui::TextBlock*>(s->status.get())->text =
                L"版本元数据获取失败：" + Utf8ToWide(err);
            if (s->spin) s->spin->visible = false;
            if (ctx_->surface) ctx_->surface->Invalidate();
            return;
        }
        McClientFile f;
        std::string pe;
        if (!ParseMcVersionJson(body, f, &pe)) {
            static_cast<ui::TextBlock*>(s->status.get())->text =
                L"版本元数据不完整：" + Utf8ToWide(pe);
            if (s->spin) s->spin->visible = false;
            return;
        }

        std::wstring root = CurrentRootPath(*ctx_->settings);
        std::wstring dir = JoinPath(JoinPath(root, L"versions"), ver.id);
        EnsureDir(dir);

        std::wstring jsonPath = JoinPath(dir, ver.id + L".json");
        {
            std::ofstream out(jsonPath, std::ios::binary | std::ios::trunc);
            if (out) out.write(body.data(), (std::streamsize)body.size());
        }

        std::wstring jarPath = JoinPath(dir, ver.id + L".jar");
        std::wstring official = f.url;
        std::wstring mirrored = MirrorUrl(f.url, true);
        std::wstring primary = s->bmclOk ? mirrored : official;
        std::wstring fallback = s->bmclOk ? official : mirrored;
        std::vector<std::wstring> mirrors;
        if (fallback != primary) mirrors.push_back(fallback);

        bool queued = ctx_->dl->Enqueue(primary, jarPath, f.sha1, f.size, mirrors);
        static_cast<ui::TextBlock*>(s->status.get())->text =
            queued ? WFormat(L"已加入队列：%s · client.jar %s", ver.id.c_str(),
                             HumanBytes(f.size).c_str())
                   : L"入队失败（目标文件可能正被占用）";
        if (queued) ctx_->Say(L"开始下载 " + ver.id, Tone::Success);
        if (s->spin) s->spin->visible = false;
        if (ctx_->surface) ctx_->surface->Invalidate();
    });
}

// ---------------- Modrinth ----------------

void DownloadView::BuildModrinth() {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    static const wchar_t* types[] = { L"", L"mod", L"modpack", L"resourcepack", L"shader",
                                      L"datapack" };
    s->type = types[s->sub < 6 ? s->sub : 1];

    // 状态与分页节点先建好，回调里要写
    s->status = Txt(L"", t.fCaption, t.wRegular, t.text3);
    s->status->grow = 1.f;
    s->spin = ui::Spin();
    s->spin->visible = false;
    s->pageInfo = Txt(L"", t.fCaption, t.wRegular, t.text3);
    s->pageInfo->w = 110.f;
    s->pageInfo->align = ui::HAlign::Center;
    auto prevB = ui::Btn2(L"上一页", ui::Btn::Subtle, ui::ic::Back);
    auto nextB = ui::Btn2(L"下一页", ui::Btn::Subtle, ui::ic::Forward);
    s->prev = prevB;
    s->next = nextB;

    // 工具行
    auto bar = ui::Row(t.s4);
    bar->cross = ui::Cross::Center;
    bar->pad = ui::Insets(t.s5, t.s6, t.s5, t.s6);

    auto q = std::make_shared<ui::Input>();
    q->placeholder = L"搜索" + MrTypeName(s->type);
    q->w = 300.f;
    s->query = q;
    bar->Add(q);

    auto order = ui::Select({ L"相关度", L"下载量", L"关注数" }, 0, [this](int idx) {
        if (ctx_->clearCache) ctx_->clearCache();
        LoadSearch(0);
    });
    order->w = 112.f;
    bar->Add(order);

    if (s->type == L"mod" || s->type == L"modpack") {
        auto ldr = ui::Select({ L"全部加载器", L"Fabric", L"Forge", L"NeoForge", L"Quilt" }, 0,
                              [this](int idx) {
                                  st_->loaderIdx = idx;
                                  if (ctx_->clearCache) ctx_->clearCache();
                                  LoadSearch(0);
                              });
        ldr->w = 142.f;
        bar->Add(ldr);
    }
    if (s->type == L"shader") {
        auto sh = ui::Select({ L"全部加载器", L"Iris", L"OptiFine" }, 0, [this](int idx) {
            st_->shaderIdx = idx;
            if (ctx_->clearCache) ctx_->clearCache();
            LoadSearch(0);
        });
        sh->w = 140.f;
        bar->Add(sh);
    }

    std::vector<std::wstring> verItems{ L"全部版本" };
    for (int i = 0; i < 9; ++i) verItems.push_back(kVerPreset[i]);
    verItems.push_back(L"自定义");
    auto verSel = ui::Select(verItems, 0, [this, q](int idx) {
        st_->verIdx = idx;
        bool custom = idx == 10;
        if (st_->verInput) st_->verInput->visible = custom;
        q->w = custom ? 210.f : 300.f;
        if (ctx_->surface) {
            ctx_->surface->Relayout();
            ctx_->surface->Invalidate();
        }
        if (!custom) {
            if (ctx_->clearCache) ctx_->clearCache();
            LoadSearch(0);
        }
    });
    verSel->w = 122.f;
    bar->Add(verSel);

    auto vin = std::make_shared<ui::Input>();
    vin->placeholder = L"如 1.21.4";
    vin->w = 104.f;
    vin->visible = false;
    s->verInput = vin;
    bar->Add(vin);

    auto go = ui::Btn2(L"搜索", ui::Btn::Primary, ui::ic::Search);
    go->onClick = [this] {
        if (ctx_->clearCache) ctx_->clearCache();
        LoadSearch(0);
    };
    bar->Add(go);
    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    bar->Add(sp);
    bar->Add(s->spin);
    s->toolbar = bar;
    s->root->Add(bar);
    s->root->Add(Divider());

    // 列表 / 详情共用内容区
    auto body = ui::Col(0.f);
    body->grow = 1.f;
    s->body = body;

    auto listWrap = ui::Col(0.f);
    s->listBody = listWrap;
    s->listScroll = ui::Scroll(listWrap);
    s->listScroll->grow = 1.f;
    body->Add(s->listScroll);

    s->detail = ui::Col(t.s4);
    s->detail->grow = 1.f;
    s->detail->visible = false;
    s->detail->pad = ui::Insets(t.s4, t.s6, t.s2, t.s6);
    body->Add(s->detail);

    s->root->Add(body);
    s->root->Add(Divider());

    // 底部分页
    auto foot = ui::Row(t.s4);
    foot->cross = ui::Cross::Center;
    foot->pad = ui::Insets(t.s3, t.s6, t.s3, t.s6);
    foot->Add(s->status);
    foot->Add(s->prev);
    foot->Add(s->pageInfo);
    foot->Add(s->next);
    s->foot = foot;
    s->root->Add(foot);

    prevB->onClick = [this] { GoPage(-1); };
    nextB->onClick = [this] { GoPage(+1); };

    q->onEnter = [this] {
        if (ctx_->clearCache) ctx_->clearCache();
        LoadSearch(0);
    };
    vin->onEnter = [this, vin] {
        std::wstring v = Trim(vin->text);
        if (v.empty()) {
            static_cast<ui::TextBlock*>(st_->status.get())->text = L"先填一个版本号，例如 1.21.4";
            if (ctx_->surface) ctx_->surface->Invalidate();
            return;
        }
        st_->verCustom = v;
        st_->verIdx = 10;
        if (ctx_->clearCache) ctx_->clearCache();
        LoadSearch(0);
    };

    if (const wchar_t* v = _wgetenv(L"VCL_UI_QUERY"))
        if (*v) q->text = v;

    LoadSearch(0);
}

void DownloadView::LoadSearch(int pageIdx) {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    int size = PageSizeFor(s->sub);
    static_cast<ui::TextBlock*>(s->status.get())->text = L"正在查询 Modrinth…";
    if (s->spin) s->spin->visible = true;
    s->listBody->Clear();
    s->listBody->Add(ui::Pad(kit::Empty(ui::ic::Search, L"正在加载…"), ui::Insets(t.s8, 0.f)));
    if (ctx_->surface) {
        ctx_->surface->Relayout();
        ctx_->surface->Invalidate();
    }
    if (_wgetenv(L"VCL_UI_LOADING")) return;

    size_t gen = ++s->gen;
    std::wstring typed = Trim(s->query ? s->query->text : L"");
    std::wstring remoteQ = typed;
    std::vector<std::wstring> zhSlugs;
    bool zhSearch = ModWiki::HasCjk(typed) && ctx_->wiki && ctx_->wiki->Loaded();
    if (zhSearch) {
        std::wstring en;
        ctx_->wiki->ResolveZh(typed, zhSlugs, en);
        if (!en.empty()) remoteQ = en;
        else if (!zhSlugs.empty()) remoteQ = zhSlugs.front();
        if (zhSlugs.empty()) {
            static_cast<ui::TextBlock*>(s->status.get())->text =
                L"汉化表里没有这个词，试试英文名或缩写";
            s->listBody->Clear();
            if (s->spin) s->spin->visible = false;
            s->total = 0;
            UpdatePager();
            if (ctx_->surface) {
                ctx_->surface->Relayout();
                ctx_->surface->Invalidate();
            }
            return;
        }
    }

    int fetchSize = zhSearch ? (std::min)(100, (int)zhSlugs.size() * 3 + 10) : size;
    ctx_->http->Get(MrSearchUrl(s->type, remoteQ, L"relevance", fetchSize,
                                zhSearch ? 0 : pageIdx * size,
                                MrFacetGroups(s->type, s->loaderIdx, s->shaderIdx, s->verIdx,
                                              s->verCustom)),
                    [this, s, gen, pageIdx, size, zhSearch, zhs = std::move(zhSlugs)](
                        bool ok, const std::string& body, const std::string& err) {
                        if (s->gen != gen) return;
                        const ui::Tokens& t = kit::TK();
                        if (!ok) {
                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                L"Modrinth 查询失败：" + Utf8ToWide(err);
                            s->listBody->Clear();
                            if (s->spin) s->spin->visible = false;
                            if (ctx_->surface) {
                                ctx_->surface->Relayout();
                                ctx_->surface->Invalidate();
                            }
                            return;
                        }
                        std::vector<MrHit> hits;
                        long long total = 0;
                        std::string pe;
                        if (!ParseMrSearch(body, hits, &pe, &total)) {
                            static_cast<ui::TextBlock*>(s->status.get())->text =
                                L"响应解析失败：" + Utf8ToWide(pe);
                            s->listBody->Clear();
                            if (s->spin) s->spin->visible = false;
                            return;
                        }
                        if (s->spin) s->spin->visible = false;
                        if (!zhs.empty()) {
                            std::vector<MrHit> keep;
                            for (const auto& h : hits)
                                if (std::find(zhs.begin(), zhs.end(), ToLower(h.slug)) != zhs.end())
                                    keep.push_back(h);
                            if (!keep.empty()) {
                                hits.swap(keep);
                                total = (long long)hits.size();
                            }
                        }
                        s->page = zhSearch ? 0 : pageIdx;
                        s->total = total;
                        s->pages = zhSearch ? 1
                                            : (total > 0 ? (int)((total + size - 1) / size) : 1);
                        if (s->page >= s->pages) s->page = s->pages - 1;

                        s->listBody->Clear();
                        if (hits.empty()) {
                            s->listBody->Add(
                                ui::Pad(kit::Empty(ui::ic::Search, L"没有找到匹配的项目"),
                                        ui::Insets(t.s8, 0.f)));
                        }
                        for (const auto& h : hits) {
                            auto row = kit::RowShell();
                            row->h = t.hRow + t.s9;

                            std::wstring tMain, tBr;
                            SplitTitle(DisplayTitle(ctx_, h), tMain, &tBr);

                            auto col = ui::Col(t.s1);
                            col->grow = 1.f;

                            auto titleRow = ui::Row(t.s2);
                            titleRow->cross = ui::Cross::Center;
                            auto title = Txt(tMain, t.fBodyLg, t.wSemibold, t.text1);
                            title->ellipsis = true;
                            titleRow->Add(title);
                            if (!tBr.empty()) titleRow->Add(Txt(tBr, t.fCaption, t.wRegular, t.text3));
                            col->Add(titleRow);

                            auto desc = Txt(h.description, t.fCaption, t.wRegular, t.text3);
                            desc->ellipsis = true;
                            col->Add(desc);

                            auto meta = ui::Row(t.s5);
                            meta->cross = ui::Cross::Center;
                            meta->Add(Txt(L"↓ " + CountText(h.downloads), t.fCaption,
                                          t.wRegular, t.text3));
                            meta->Add(Txt(L"@" + (h.author.empty() ? L"unknown" : h.author),
                                          t.fCaption, t.wRegular, t.text3));
                            auto rel = RelTime(h.updated);
                            if (!rel.empty())
                                meta->Add(Txt(L"更新于 " + rel, t.fCaption, t.wRegular, t.text3));
                            col->Add(meta);
                            row->Add(col);

                            auto ch = ui::Btn2(L"详情", ui::Btn::Standard, ui::ic::Forward);
                            ch->w = 84.f;
                            ch->h = t.hControlSm + t.s2;
                            MrHit hit = h;
                            ch->onClick = [this, hit] { ShowDetail(hit); };
                            row->Add(ch);

                            s->listBody->Add(row);
                        }

                        static_cast<ui::TextBlock*>(s->status.get())->text =
                            (!zhs.empty() && !hits.empty())
                                ? WFormat(L"共 %lld 条 · 中文检索命中", s->total)
                                : WFormat(L"共 %lld 条结果", s->total);
                        UpdatePager();
                        if (ctx_->surface) {
                            ctx_->surface->Relayout();
                            ctx_->surface->Invalidate();
                        }
                    });
}

void DownloadView::UpdatePager() {
    auto s = st_;
    static_cast<ui::TextBlock*>(s->pageInfo.get())->text =
        WFormat(L"第 %d / %d 页", s->page + 1, s->pages > 0 ? s->pages : 1);
    if (auto* b = dynamic_cast<ui::Button*>(s->prev.get())) b->disabled = s->page <= 0;
    if (auto* b = dynamic_cast<ui::Button*>(s->next.get()))
        b->disabled = s->page + 1 >= s->pages;
}

void DownloadView::GoPage(int delta) {
    int target = st_->page + delta;
    if (target < 0 || target >= st_->pages) return;
    LoadSearch(target);
}

// ---------------- 详情 ----------------

void DownloadView::ShowList() {
    auto s = st_;
    ++s->detailGen;
    s->detail->visible = false;
    s->listScroll->visible = true;
    s->toolbar->visible = true;
    s->foot->visible = true;
    if (ctx_->surface) {
        ctx_->surface->Relayout();
        ctx_->surface->Invalidate();
    }
}

void DownloadView::ShowDetail(const MrHit& hit) {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    s->current = hit;
    s->detail->Clear();
    s->detail->visible = true;
    s->listScroll->visible = false;
    s->toolbar->visible = false;
    s->foot->visible = false;
    size_t gen = ++s->detailGen;

    // 头部：返回 + 标题 + 元信息 + 外链
    auto head = ui::Row(t.s4);
    head->cross = ui::Cross::Center;
    auto back = ui::IconButton(ui::ic::Back, t.hControl);
    back->radius = t.rControl;
    back->onClick = [this] { ShowList(); };
    head->Add(back);

    auto col = ui::Col(t.s1);
    col->grow = 1.f;
    std::wstring tMain, tBr;
    SplitTitle(DisplayTitle(ctx_, hit), tMain, &tBr);
    auto titleRow = ui::Row(t.s2);
    titleRow->cross = ui::Cross::Center;
    auto title = Txt(tMain, t.fTitle, t.wSemibold, t.text1);
    title->ellipsis = true;
    titleRow->Add(title);
    if (!tBr.empty()) titleRow->Add(Txt(tBr, t.fCaption, t.wRegular, t.text3));
    col->Add(titleRow);

    std::wstring sub = L"@" + (hit.author.empty() ? std::wstring(L"unknown") : hit.author);
    sub += L" · " + MrTypeName(hit.projectType);
    sub += L" · " + CountText(hit.downloads) + L" 次下载";
    auto rel = RelTime(hit.updated);
    if (!rel.empty()) sub += L" · 更新于 " + rel;
    col->Add(Txt(sub, t.fCaption, t.wRegular, t.text3));
    head->Add(col);

    auto mr = ui::Btn2(L"Modrinth", ui::Btn::Standard, ui::ic::Globe);
    MrHit h2 = hit;
    mr->onClick = [h2] { OpenUrl(ModrinthPageUrl(h2)); };
    head->Add(mr);
    const int mcmod = ctx_->wiki ? ctx_->wiki->Mcmod(hit.slug) : 0;
    if (mcmod > 0) {
        auto mc = ui::Btn2(L"MC百科", ui::Btn::Standard, ui::ic::Globe);
        mc->onClick = [mcmod] { OpenUrl(L"https://www.mcmod.cn/class/" + std::to_wstring(mcmod) + L"/"); };
        head->Add(mc);
    }
    s->detail->Add(head);
    s->detail->Add(Divider());

    // 页签
    auto tabRow = ui::Row(0.f);
    tabRow->cross = ui::Cross::Center;
    auto tabsHolder = std::make_shared<ui::El>();
    auto tabs = ui::Segs({ L"版本", L"介绍" }, 0, [this](int idx) {
        if (!st_->detail) return;
        st_->detailTab = idx;
        if (auto* v = dynamic_cast<ui::El*>(st_->verPane.get())) v->visible = idx == 0;
        if (auto* i = dynamic_cast<ui::El*>(st_->introPane.get())) i->visible = idx == 1;
        if (ctx_->surface) {
            ctx_->surface->Relayout();
            ctx_->surface->Invalidate();
        }
    });
    tabs->w = 200.f;
    tabRow->Add(tabs);
    s->detail->Add(tabRow);

    auto panes = ui::Col(0.f);
    panes->grow = 1.f;

    // 版本页
    auto vPane = ui::Col(t.s2);
    vPane->grow = 1.f;
    auto vStatus = Txt(L"正在获取版本列表…", t.fCaption, t.wRegular, t.text3);
    vStatus->grow = 1.f;
    auto vHead = ui::Row(t.s3);
    vHead->cross = ui::Cross::Center;
    vHead->Add(vStatus);
    vPane->Add(vHead);
    auto vList = std::make_shared<ui::VirtualList>();
    vList->rowH = t.hRow + t.s3;
    vList->build = [this](int i) -> Ptr {
        auto s2 = st_;
        if (i < 0 || i >= (int)s2->dfiles.size()) return nullptr;
        const MrFile f = s2->dfiles[(size_t)i];
        const ui::Tokens& t2 = kit::TK();
        auto row = kit::RowShell();
        row->h = t2.hRow + t2.s6;

        auto col = ui::Col(t2.s1);
        col->grow = 1.f;
        auto nm = Txt(f.name, t2.fBody, t2.wMedium, t2.text1);
        nm->ellipsis = true;
        col->Add(nm);
        auto meta = Txt(WFormat(L"%s · %s · %s", f.versionName.c_str(), f.loaders.c_str(),
                                f.gameVersions.c_str()),
                        t2.fCaption, t2.wRegular, t2.text3);
        meta->ellipsis = true;
        col->Add(meta);
        row->Add(col);

        auto sz = Txt(HumanBytes(f.size), t2.fCaption, t2.wRegular, t2.text3);
        sz->w = 90.f;
        sz->align = ui::HAlign::Right;
        row->Add(sz);

        std::wstring selfType = s2->type;
        MrFile file = f;
        auto dl = ui::Btn2(L"下载", ui::Btn::Standard, ui::ic::Download);
        dl->w = 84.f;
        dl->h = t2.hControlSm + t2.s2;
        dl->onClick = [this, selfType, file] {
            std::wstring root = CurrentRootPath(*ctx_->settings);
            std::wstring path = JoinPath(JoinPath(root, MrTargetFolder(selfType)), file.name);
            if (ctx_->dl->Enqueue(file.url, path, file.sha1, file.size))
                ctx_->Say(L"已加入下载：" + file.name, Tone::Success);
            else
                ctx_->Say(L"入队失败：" + file.name, Tone::Danger);
        };
        row->Add(dl);
        return row;
    };
    vPane->Add(vList);
    s->verPane = vPane;
    s->verStatus = vStatus;
    s->verList = vList;

    // 介绍页
    auto iPane = ui::Col(t.s2);
    iPane->grow = 1.f;
    iPane->visible = false;
    auto iStatus = Txt(L"正在获取项目介绍…", t.fCaption, t.wRegular, t.text3);
    auto iHead = ui::Row(t.s3);
    iHead->cross = ui::Cross::Center;
    iHead->Add(iStatus);
    iPane->Add(iHead);
    auto iBody = ui::Col(t.s4);
    iBody->w = -1.f;
    auto iScroll = ui::Scroll(iBody);
    iScroll->grow = 1.f;
    iPane->Add(iScroll);
    s->introPane = iPane;
    s->introStatus = iStatus;
    s->introBody = iBody;

    panes->Add(vPane);
    panes->Add(iPane);
    s->detail->Add(panes);

    LoadDetailVersions(gen);
    LoadDetailIntro(gen);

    if (ctx_->surface) {
        ctx_->surface->Relayout();
        ctx_->surface->Invalidate();
    }
}

void DownloadView::LoadDetailVersions(size_t gen) {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    auto selfType = s->type;
    ctx_->http->Get(MrVersionsUrl(s->current.id),
                    [this, s, gen, selfType](bool ok, const std::string& body, const std::string& err) {
                        if (s->detailGen != gen) return;
                        const ui::Tokens& t = kit::TK();
                        auto st = static_cast<ui::TextBlock*>(s->verStatus.get());
                        if (!ok) {
                            st->text = L"获取失败：" + Utf8ToWide(err);
                            if (ctx_->surface) ctx_->surface->Invalidate();
                            return;
                        }
                        std::vector<MrFile> files;
                        std::string pe;
                        if (!ParseMrVersions(body, files, &pe)) {
                            st->text = L"解析失败：" + Utf8ToWide(pe);
                            return;
                        }
                        st->text = WFormat(L"%zu 个文件（按发布时间倒序）", files.size());

                        s->dfiles = files;
                        if (auto* vl = dynamic_cast<ui::VirtualList*>(s->verList.get())) {
                            vl->count = (int)s->dfiles.size();
                            vl->Reset();
                        }                        if (ctx_->surface) {
                            ctx_->surface->Relayout();
                            ctx_->surface->Invalidate();
                        }
                    });
}

void DownloadView::LoadDetailIntro(size_t gen) {
    const ui::Tokens& t = kit::TK();
    auto s = st_;
    auto fallback = s->current.description;
    ctx_->http->Get(MrProjectUrl(s->current.id),
                    [this, s, gen, fallback](bool ok, const std::string& body, const std::string& err) {
                        if (s->detailGen != gen) return;
                        const ui::Tokens& t = kit::TK();
                        auto st = static_cast<ui::TextBlock*>(s->introStatus.get());
                        if (!ok) {
                            st->text = L"介绍获取失败：" + Utf8ToWide(err);
                            s->introBody->Add(ui::Pad(
                                Txt(fallback, t.fBody, t.wRegular, t.text2), ui::Insets(0.f, 0.f)));
                            if (ctx_->surface) ctx_->surface->Invalidate();
                            return;
                        }
                        MrProject p;
                        std::string pe;
                        if (!ParseMrProject(body, p, &pe)) {
                            st->text = L"介绍解析失败：" + Utf8ToWide(pe);
                            return;
                        }
                        std::wstring md = p.bodyMd.empty() ? fallback : p.bodyMd;
                        auto blocks = ParseMarkdown(md);

                        s->introBody->Clear();
                        if (blocks.empty())
                            s->introBody->Add(Txt(L"这个项目没有填写介绍。", t.fBody, t.wRegular,
                                                  t.text3));
                        for (const auto& b : blocks) {
                            float size = t.fBody;
                            int weight = t.wRegular;
                            D2D1_COLOR_F c = t.text2;
                            switch (b.kind) {
                            case MdKind::Heading:
                                size = b.level <= 1 ? t.fSubtitle : (b.level == 2 ? t.fBodyLg : t.fBody);
                                weight = t.wSemibold;
                                c = t.text1;
                                break;
                            case MdKind::Bullet: {
                                auto row = ui::Row(t.s2);
                                row->cross = ui::Cross::Start;
                                row->Add(Txt(L"•", t.fBody, t.wRegular, t.text3));
                                auto tx = Txt(b.text, size, weight, c);
                                tx->wrap = true;
                                tx->grow = 1.f;
                                row->Add(tx);
                                row->pad = ui::Insets(0.f, 0.f, 0.f, b.indent * t.s5);
                                s->introBody->Add(row);
                                continue;
                            }
                            case MdKind::Ordered: {
                                auto row = ui::Row(t.s2);
                                row->cross = ui::Cross::Start;
                                row->Add(Txt(std::to_wstring(b.level) + L".", t.fBody,
                                             t.wRegular, t.text3));
                                auto tx = Txt(b.text, size, weight, c);
                                tx->wrap = true;
                                tx->grow = 1.f;
                                row->Add(tx);
                                row->pad = ui::Insets(0.f, 0.f, 0.f, b.indent * t.s5);
                                s->introBody->Add(row);
                                continue;
                            }
                            case MdKind::Quote:
                                c = t.text3;
                                break;
                            case MdKind::Code: {
                                auto box = std::make_shared<ui::El>();
                                box->pad = ui::Insets(t.s4);
                                box->bg = ui::Alpha(t.control, 1.f);
                                box->radius = t.rControl;
                                auto tx = Txt(b.text, t.fCaption, t.wRegular, t.text2);
                                tx->wrap = true;
                                box->Add(tx);
                                s->introBody->Add(box);
                                continue;
                            }
                            case MdKind::Rule:
                                s->introBody->Add(Divider());
                                continue;
                            default:
                                break;
                            }
                            auto tx = Txt(b.text, size, weight, c);
                            tx->wrap = true;
                            s->introBody->Add(tx);
                        }

                        std::wstring info = WFormat(L"%zu 段介绍", blocks.size());
                        if (!p.license.empty()) info += L" · 许可证 " + p.license;
                        st->text = info;
                        if (ctx_->surface) {
                            ctx_->surface->Relayout();
                            ctx_->surface->Invalidate();
                        }
                    });
}

} // namespace vcl
