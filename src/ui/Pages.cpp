#include "ui/Pages.h"

#include <shellapi.h>
#include <windows.h>

#include <algorithm>
#include <cwchar>

#include "core/Paths.h"
#include "core/Text.h"
#include "ui/Kit.h"
#include "ui/UiCtx.h"
#include "ui/fw/icons.h"

namespace vcl {
namespace pages {

namespace {

using ui::Ptr;

void OpenUrl(const std::wstring& url) {
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

Ptr ScrollWrap(Ptr body) {
    auto sc = std::make_shared<ui::ScrollBox>();
    sc->fillHost = true;
    sc->body = body;
    body->parent = sc.get();
    sc->kids.push_back(body);
    return sc;
}

std::shared_ptr<ui::TextBlock> Text(const std::wstring& s, float size, int weight, D2D1_COLOR_F c) {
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

Ptr KeyValue(const std::wstring& key, const std::wstring& val, Ptr extra = nullptr) {
    const ui::Tokens& t = kit::TK();
    auto row = ui::Row(t.s4);
    row->cross = ui::Cross::Center;
    row->pad = ui::Insets(t.s3, 0.f, t.s3, 0.f);
    row->w = -1.f;
    auto k = Text(key, t.fBody, t.wRegular, t.text2);
    k->w = 140.f;
    row->Add(k);
    auto v = Text(val, t.fBody, t.wMedium, t.text1);
    v->ellipsis = true;
    v->grow = 1.f;
    row->Add(v);
    if (extra) row->Add(extra);
    return row;
}

// 读 .minecraft/versions 下的已安装版本
struct InstalledVersion {
    std::wstring id;
    std::wstring type;
};

std::vector<InstalledVersion> ScanVersions(const std::wstring& root) {
    std::vector<InstalledVersion> out;
    std::wstring dir = JoinPath(root, L"versions");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            std::wstring name = fd.cFileName;
            if (name.empty() || name[0] == L'.') continue;
            InstalledVersion v{ name, L"" };
            // 版本 json 里的 type 字段：release / snapshot / old_beta …
            std::wstring json = JoinPath(JoinPath(dir, name), name + L".json");
            if (HANDLE f = CreateFileW(json.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                       OPEN_EXISTING, 0, nullptr);
                f != INVALID_HANDLE_VALUE) {
                std::string buf;
                DWORD size = GetFileSize(f, nullptr);
                if (size > 0 && size < 4u * 1024u * 1024u) {
                    buf.resize(size);
                    DWORD read = 0;
                    ReadFile(f, buf.data(), size, &read, nullptr);
                    buf.resize(read);
                }
                CloseHandle(f);
                const char* k = "\"type\"";
                size_t p = buf.find(k);
                if (p != std::string::npos) {
                    size_t q = buf.find('"', buf.find(':', p) + 1);
                    size_t r = q == std::string::npos ? std::string::npos : buf.find('"', q + 1);
                    if (q != std::string::npos && r != std::string::npos && r > q + 1)
                        v.type = Utf8ToWide(buf.substr(q + 1, r - q - 1));
                }
            }
            out.push_back(v);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const InstalledVersion& a, const InstalledVersion& b) {
        return _wcsicmp(a.id.c_str(), b.id.c_str()) < 0;
    });
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
Ptr Home(UiCtx* ctx) {
    const ui::Tokens& t = kit::TK();
    Settings& st = *ctx->settings;
    std::wstring root = CurrentRootPath(st);

    auto body = ui::Col(t.s8);
    body->w = -1.f;
    body->pad = ui::Insets(t.s4, t.s6, t.s8, t.s6);

    body->Add(kit::PageHead(L"主页"));
    body->Add(Divider());

    auto openGame = ui::Btn2(L"打开目录", ui::Btn::Standard, ui::ic::Folder);
    openGame->onClick = [root] {
        ShellExecuteW(nullptr, L"open", root.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    auto rootRow = ui::Row(t.s4);
    rootRow->cross = ui::Cross::Center;
    rootRow->w = -1.f;
    auto rv = Text(root, t.fBody, t.wMedium, t.text1);
    rv->ellipsis = true;
    rv->grow = 1.f;
    rootRow->Add(rv);
    rootRow->Add(openGame);

    auto src = st.mirror == L"mojang" ? L"游戏：Mojang 官方；其余类别：Modrinth"
                                      : L"游戏：BMCLAPI 镜像；其余类别：Modrinth";

    auto go = ui::Btn2(L"去下载页", ui::Btn::Primary, ui::ic::Download);
    go->onClick = [ctx] {
        if (ctx->goPage) ctx->goPage(2, 0);
    };
    auto javaBtn = ui::Btn2(L"管理 Java", ui::Btn::Standard, ui::ic::Cup);
    javaBtn->onClick = [ctx] {
        if (ctx->goPage) ctx->goPage(3, 3);
    };
    auto quick = ui::Row(t.s4);
    quick->cross = ui::Cross::Center;
    quick->Add(go);
    quick->Add(javaBtn);

    body->Add(ui::Pad(
        kit::Group(L"当前游戏目录", { kit::Field(L"版本根目录", rootRow, L"实例、Mod、存档都落在这个目录下") }),
        ui::Insets(t.s6, 0.f, 0.f, 0.f)));
    body->Add(ui::Pad(kit::Group(L"下载源", { kit::Field(L"当前策略", Text(src, t.fBody, t.wRegular, t.text1)) }),
                      ui::Insets(t.s6, 0.f, 0.f, 0.f)));
    body->Add(ui::Pad(kit::Group(L"快捷入口", { kit::Field(L"常用操作", quick) }),
                      ui::Insets(t.s6, 0.f, 0.f, 0.f)));
    return ScrollWrap(body);
}

// ---------------------------------------------------------------------------
Ptr Versions(UiCtx* ctx) {
    const ui::Tokens& t = kit::TK();
    std::wstring root = CurrentRootPath(*ctx->settings);
    auto list = ScanVersions(root);

    auto body = ui::Col(0.f);
    body->w = -1.f;
    body->pad = ui::Insets(t.s4, t.s6, t.s6, t.s6);

    auto open = ui::Btn2(L"打开 versions", ui::Btn::Standard, ui::ic::Folder);
    open->onClick = [root] {
        std::wstring dir = JoinPath(root, L"versions");
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    body->Add(kit::PageHead(L"全部版本", std::to_wstring(list.size()) + L" 个", open));
    body->Add(Divider());

    if (list.empty()) {
        body->Add(ui::Grow(kit::Empty(ui::ic::List, L"还没有已安装的版本，去下载页安装一个吧")));
        return body;
    }

    auto rows = ui::Col(0.f);
    rows->w = -1.f;
    rows->pad = ui::Insets(t.s3, 0.f);
    for (auto& v : list) {
        auto row = kit::RowShell();
        auto name = Text(v.id, t.fBody, t.wMedium, t.text1);
        name->grow = 1.f;
        name->ellipsis = true;
        row->Add(name);
        std::wstring type = v.type.empty() ? L"未标注" : v.type;
        bool rel = _wcsicmp(type.c_str(), L"release") == 0;
        row->Add(ui::Pill(rel ? L"正式版" : type, rel));
        rows->Add(row);
    }
    body->Add(ui::Grow(ui::Scroll(rows)));
    return body;
}

// ---------------------------------------------------------------------------
Ptr Manage(UiCtx* ctx, int sub) {
    const ui::Tokens& t = kit::TK();
    const wchar_t* title = sub == 0 ? L"实例" : (sub == 1 ? L"Mod" : L"存档");
    auto body = ui::Col(0.f);
    body->w = -1.f;
    body->pad = ui::Insets(t.s4, t.s6, t.s6, t.s6);
    body->Add(kit::PageHead(title));
    body->Add(Divider());
    body->Add(ui::Grow(kit::Empty(sub == 1 ? ui::ic::Puzzle : (sub == 2 ? ui::ic::Folder : ui::ic::Box),
                           sub == 0   ? L"实例管理还没接入：一目录一实例，装好版本后自动出现"
                           : sub == 1 ? L"Mod 管理还没接入：启用/禁用、依赖检查都在计划里"
                                      : L"存档管理还没接入：备份、导入、导出都在计划里")));
    return body;
}

// ---------------------------------------------------------------------------
Ptr About(UiCtx* ctx, int sub) {
    const ui::Tokens& t = kit::TK();
    auto body = ui::Col(t.s8);
    body->w = -1.f;
    body->pad = ui::Insets(t.s8, t.s6, t.s8, t.s6);
    body->cross = ui::Cross::Stretch;

    if (sub == 0) {
        auto title = Text(L"Void Craft Launcher", t.fDisplay, t.wSemibold, t.text1);
        title->align = ui::HAlign::Center;
        body->Add(title);
        auto ver = Text(L"0.1.0 · XGstudio", t.fBody, t.wRegular, t.text3);
        ver->align = ui::HAlign::Center;
        body->Add(ver);

        auto icon = std::make_shared<ui::El>();
        icon->align = ui::Cross::Center;
        icon->w = 72.f;
        icon->h = 72.f;
        icon->onPaint = [](ui::El& e, ui::Renderer& g) {
            const ui::Tokens& tt = g.T();
            g.RRect(e.frame, tt.rWindow, ui::Alpha(tt.accent, .12f));
            g.Path(D2D1::RectF(e.frame.left + 12.f, e.frame.top + 12.f, e.frame.right - 12.f,
                               e.frame.bottom - 12.f),
                   ui::ic::Box, tt.accent, 2.2f);
        };
        body->Add(icon);

        auto intro = Text(L"一个自己画控件的 Minecraft 启动器：Direct2D 渲染、Fluent 2 布局、"
                          L"亚克力与 Smoke 材质，下载走 XGStudio 的 XGDL。",
                          t.fBody, t.wRegular, t.text2);
        intro->wrap = true;
        intro->align = ui::HAlign::Center;
        intro->w = 560.f;
        body->Add(intro);

        auto links = ui::Row(t.s3);
        links->cross = ui::Cross::Center;
        links->align = ui::Cross::Center;
        auto gh = ui::Btn2(L"GitHub", ui::Btn::Standard, ui::ic::Globe);
        gh->onClick = [] { OpenUrl(L"https://github.com/XG-cyhilu/Void-Craft-Launcher--VCL"); };
        auto docs = ui::Btn2(L"文档站", ui::Btn::Standard, ui::ic::Info);
        docs->onClick = [] { OpenUrl(L"https://xg-cyhilu.github.io/"); };
        links->Add(gh);
        links->Add(docs);
        body->Add(links);

        body->Add(ui::Pad(Divider(), ui::Insets(t.s6, 0.f, 0.f, 0.f)));
        (void)0;
        auto note = Text(L"界面全部自绘，不依赖 VCUI；主题、强调色、背景、材质都可在设置里调整。",
                         t.fCaption, t.wRegular, t.text3);
        note->wrap = true;
        note->align = ui::HAlign::Center;
        note->w = 560.f;
        body->Add(note);
        return ScrollWrap(body);
    }

    // 许可
    body->cross = ui::Cross::Start;
    body->Add(kit::PageHead(L"许可与致谢"));
    body->Add(Divider());

    struct Dep {
        const wchar_t* name;
        const wchar_t* license;
        const wchar_t* url;
        const wchar_t* use;
    };
    static const Dep deps[] = {
        { L"XGStudio-cpp-Core", L"GPL-3.0", L"https://github.com/XG-cyhilu/XGStudio-cpp-Core",
          L"日志 / 下载器 / ZIP / SHA-512" },
        { L"md4c", L"MIT", L"https://github.com/mity/md4c", L"Markdown 解析" },
        { L"libwebp", L"BSD-3-Clause", L"https://chromium.googlesource.com/webm/libwebp", L"WebP 解码" },
        { L"cpploclib", L"MIT", L"https://github.com/urho3d/cpploclib", L"本地化文案" },
        { L"lighty", L"MIT", L"https://github.com/lighty/lighty", L"文件监听" },
    };
    auto rows = ui::Col(0.f);
    rows->w = -1.f;
    for (const auto& d : deps) {
        auto row = kit::RowShell();
        auto nm = Text(d.name, t.fBody, t.wMedium, t.text1);
        nm->w = 200.f;
        row->Add(nm);
        row->Add(ui::Pill(d.license, false));
        auto use = Text(d.use, t.fCaption, t.wRegular, t.text3);
        use->grow = 1.f;
        use->pad = ui::Insets(0.f, t.s5, 0.f, 0.f);
        row->Add(use);
        std::wstring url = d.url;
        auto open = ui::Btn2(L"仓库", ui::Btn::Subtle);
        open->onClick = [url] { OpenUrl(url); };
        row->Add(open);
        rows->Add(row);
    }
    body->Add(rows);

    auto tail = Text(L"本启动器以 GPL-3.0 发布；上面每个依赖的完整许可证见各自仓库的 LICENSE。",
                     t.fCaption, t.wRegular, t.text3);
    tail->wrap = true;
    tail->w = -1.f;
    body->Add(ui::Pad(tail, ui::Insets(t.s6, 0.f, 0.f, 0.f)));
    return ScrollWrap(body);
}

} // namespace pages
} // namespace vcl
