#include "ui/SettingsView.h"

#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windows.h>

#include "core/Paths.h"
#include "ui/Kit.h"
#include "ui/UiCtx.h"
#include "ui/fw/icons.h"

namespace vcl {

namespace {

using ui::Ptr;

std::wstring ToHex(D2D1_COLOR_F c) {
    auto b = [](float v) {
        int i = (int)(v * 255.f + .5f);
        return i < 0 ? 0 : (i > 255 ? 255 : i);
    };
    wchar_t buf[16]{};
    swprintf_s(buf, L"#%02X%02X%02X", b(c.r), b(c.g), b(c.b));
    return buf;
}

bool PickFolder(std::wstring& out) {
    BROWSEINFOW bi{};
    bi.lpszTitle = L"选择缓存目录";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST id = SHBrowseForFolderW(&bi);
    if (!id) return false;
    wchar_t path[2048]{};
    bool ok = SHGetPathFromIDListW(id, path);
    CoTaskMemFree(id);
    if (!ok) return false;
    out = path;
    return true;
}

bool PickImage(std::wstring& out) {
    wchar_t file[2048]{};
    OPENFILENAMEW of{};
    of.lStructSize = sizeof(of);
    of.lpstrFilter = L"图片 (png; jpg; jpeg; bmp; webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.webp\0所有文件\0*.*\0\0";
    of.lpstrFile = file;
    of.nMaxFile = 2048;
    of.lpstrTitle = L"选择背景图片";
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return false;
    out = file;
    return true;
}

void OpenUrl(const std::wstring& url) {
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace

SettingsView::SettingsView(UiCtx* ctx) : ctx_(ctx) {}

Ptr SettingsView::Build(int sub) {
    const ui::Tokens& t = kit::TK();
    auto page = std::make_shared<ui::ScrollBox>();
    page->fillHost = true;
    auto body = ui::Col(t.s8);
    body->w = -1.f;
    body->pad = ui::Insets(t.s6, t.s6, t.s8, t.s6);
    page->body = body;
    body->parent = page.get();
    page->kids.push_back(body);

    body->Add(sub == 0 ? BuildUi() : BuildGlobal());
    return page;
}

// ---------------- 界面 ----------------
Ptr SettingsView::BuildUi() {
    const ui::Tokens& t = kit::TK();
    Settings& st = *ctx_->settings;
    auto self = this;

    auto save = [self] {
        if (self->ctx_->saveSettings) self->ctx_->saveSettings();
    };
    auto apply = [self] {
        if (self->ctx_->applyUi) self->ctx_->applyUi();
    };

    auto col = ui::Col(t.s8);
    col->w = -1.f;

    // 主题 / 语言
    auto themeSel = ui::Select({ L"跟随系统", L"浅色", L"深色" },
                               st.theme == L"light" ? 1 : (st.theme == L"dark" ? 2 : 0),
                               [self, save, apply](int idx) {
                                   auto& cfg = *self->ctx_->settings;
                                   cfg.theme = idx == 0 ? L"auto" : (idx == 1 ? L"light" : L"dark");
                                   save();
                                   apply();
                               });
    auto langSel = ui::Select({ L"简体中文", L"English" },
                              st.language == L"en-US" ? 1 : 0, [self, save](int idx) {
                                  self->ctx_->settings->language = idx == 1 ? L"en-US" : L"zh-CN";
                                  save();
                              });
    col->Add(kit::Group(L"外观", { kit::Pair(kit::Field(L"主题", themeSel),
                                            kit::Field(L"语言", langSel)) }));

    // 背景：渐变 / 纯色 / 图片
    auto kindSeg = ui::Segs({ L"渐变", L"纯色", L"图片" }, st.bgKind, [self, save, apply](int idx) {
        self->ctx_->settings->bgKind = idx;
        save();
        apply();
    });
    kindSeg->w = 240.f;

    auto pick = ui::Btn2(L"选择图片…", ui::Btn::Standard, ui::ic::Image);
    pick->w = 132.f;
    pick->onClick = [self, save, apply] {
        std::wstring picked;
        if (!PickImage(picked) || picked.empty()) return;
        self->ctx_->settings->bgImage = picked;
        self->ctx_->settings->bgKind = 2;
        save();
        apply();
    };

    auto dimVal = std::make_shared<ui::TextBlock>();
    dimVal->text = std::to_wstring((int)(st.bgDim * 100)) + L"%";
    dimVal->size = t.fCaption;
    dimVal->weight = t.wRegular;
    dimVal->color = t.text3;
    dimVal->w = 40.f;
    dimVal->align = ui::HAlign::Right;
    auto dim = ui::SliderCtl(0.f, 1.f, (float)st.bgDim,
                             [self, save, apply, dimVal](float v) {
                                 self->ctx_->settings->bgDim = v;
                                 dimVal->text = std::to_wstring((int)(v * 100)) + L"%";
                                 save();
                                 apply();
                             });
    dim->grow = 1.f;
    auto dimRow = ui::Row(t.s4);
    dimRow->cross = ui::Cross::Center;
    dimRow->w = -1.f;
    dimRow->Add(dim);
    dimRow->Add(dimVal);

    auto bgFields = std::vector<Ptr>{ kit::Field(L"背景类型", kindSeg),
                                      kit::Field(L"背景图片", pick,
                                                 st.bgImage.empty()
                                                     ? L"选一张本地图片，模糊后会作为卡片/按钮的材质底"
                                                     : st.bgImage),
                                      kit::Field(L"图片压暗", dimRow, L"取值越大越暗，便于叠在上面的文字清晰") };
    col->Add(kit::Group(L"背景", bgFields));

    // 强调色：预设色板 + 当前值
    auto swatchRow = ui::Row(t.s3);
    swatchRow->cross = ui::Cross::Center;
    struct Sw {
        unsigned rgb;
        const wchar_t* hex;
    };
    static const Sw presets[] = { { 0x0071EA, L"#0071EA" }, { 0x00B7C3, L"#00B7C3" },
                                  { 0x107C10, L"#107C10" }, { 0xD97706, L"#D97706" },
                                  { 0xD13438, L"#D13438" }, { 0x8764B8, L"#8764B8" },
                                  { 0xE3008C, L"#E3008C" } };
    for (const auto& p : presets) {
        std::wstring hex = p.hex;
        bool active = _wcsicmp(st.accent.c_str(), hex.c_str()) == 0;
        swatchRow->Add(ui::SwatchBtn(ui::Hex(p.rgb), active, [self, hex, save, apply] {
            self->ctx_->settings->accent = hex;
            save();
            apply();
        }));
    }
    auto accentVal = std::make_shared<ui::TextBlock>();
    accentVal->text = st.accent;
    accentVal->size = t.fCaption;
    accentVal->weight = t.wRegular;
    accentVal->color = t.text3;

    auto accentLine = ui::Row(t.s5);
    accentLine->cross = ui::Cross::Center;
    accentLine->Add(swatchRow);
    accentLine->Add(accentVal);

    col->Add(kit::Group(L"强调色", { kit::Field(L"预设色板", accentLine,
                                               L"按钮、选中态、焦点框都跟着变") }));

    // 视觉与动效
    auto anim = ui::Toggle(st.animations, [self, save](bool on) {
        self->ctx_->settings->animations = on;
        save();
    });
    auto statusAccent = ui::Toggle(st.statusAccent, [self, save, apply](bool on) {
        self->ctx_->settings->statusAccent = on;
        save();
        apply();
    });
    auto zebra = ui::Toggle(st.listZebra, [self, save, apply](bool on) {
        self->ctx_->settings->listZebra = on;
        save();
        apply();
    });

    col->Add(kit::Group(L"视觉与动效",
                        { kit::CheckLine(L"页面过渡动效", anim, L"切页时内容淡入，列表行错峰落下"),
                          kit::CheckLine(L"状态栏使用强调色", statusAccent,
                                         L"关掉则状态栏与内容同底色，只有一条上分割线"),
                          kit::CheckLine(L"列表隔行浅底（斑马纹）", zebra,
                                         L"默认关闭；开启后偶数行铺一层极浅的底色") }));

    return col;
}

// ---------------- 全局 ----------------
Ptr SettingsView::BuildGlobal() {
    const ui::Tokens& t = kit::TK();
    Settings& st = *ctx_->settings;
    auto self = this;

    auto save = [self] {
        if (self->ctx_->saveSettings) self->ctx_->saveSettings();
    };

    auto col = ui::Col(t.s8);
    col->w = -1.f;

    // 顶部动作条
    auto openCfg = ui::Btn2(L"打开配置目录", ui::Btn::Standard, ui::ic::Folder);
    openCfg->onClick = [] {
        std::wstring dir = AppConfigDir();
        EnsureDir(dir);
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    auto saveAll = ui::Btn2(L"立即保存", ui::Btn::Primary);
    saveAll->onClick = [self, save] {
        save();
        self->ctx_->Say(L"已保存到 global.json", Tone::Success);
    };
    auto bar = ui::Row(t.s4);
    bar->cross = ui::Cross::Center;
    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    bar->Add(sp);
    bar->Add(openCfg);
    bar->Add(saveAll);
    col->Add(bar);

    // 下载
    auto mirror = ui::Select({ L"BMCLAPI 镜像", L"Mojang 官方" }, st.mirror == L"mojang" ? 1 : 0,
                             [self, save](int idx) {
                                 self->ctx_->settings->mirror = idx == 0 ? L"bmclapi" : L"mojang";
                                 save();
                                 self->ctx_->Say(L"下载源已切换，重新进入下载页生效", Tone::Info);
                             });
    auto conc = ui::Select({ L"8", L"16", L"24", L"32" },
                           st.concurrency <= 8 ? 0 : (st.concurrency <= 16 ? 1 : (st.concurrency <= 24 ? 2 : 3)),
                           [self, save](int idx) {
                               static const int vals[] = { 8, 16, 24, 32 };
                               self->ctx_->settings->concurrency = vals[idx < 0 || idx > 3 ? 1 : idx];
                               save();
                               self->ctx_->Say(L"并发数将在下次启动生效", Tone::Info);
                           });
    static const int kFileThreads[] = { 1, 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128 };
    std::vector<std::wstring> ftItems;
    int ftSel = 3;
    for (int i = 0; i < 12; ++i) {
        ftItems.push_back(std::to_wstring(kFileThreads[i]));
        if (kFileThreads[i] == st.fileThreads) ftSel = i;
    }
    auto ft = ui::Select(ftItems, ftSel, [self, save](int idx) {
        static const int vals[] = { 1, 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128 };
        int n = (idx < 0 || idx > 11) ? 8 : vals[idx];
        self->ctx_->settings->fileThreads = n;
        save();
        self->ctx_->Say(L"单文件下载线程改为 " + std::to_wstring(n) + L"，下次启动生效", Tone::Info);
    });
    static const int kThresholdKb[] = { 128, 256, 512, 1024, 2048, 4096, 8192 };
    std::vector<std::wstring> thItems;
    int thSel = 3;
    for (int i = 0; i < 7; ++i) {
        int kb = kThresholdKb[i];
        thItems.push_back(kb < 1024 ? std::to_wstring(kb) + L" KB" : std::to_wstring(kb / 1024) + L" MB");
        if (kb == st.chunkThresholdKb) thSel = i;
    }
    auto th = ui::Select(thItems, thSel, [self, save](int idx) {
        static const int vals[] = { 128, 256, 512, 1024, 2048, 4096, 8192 };
        int kb = (idx < 0 || idx > 6) ? 1024 : vals[idx];
        self->ctx_->settings->chunkThresholdKb = kb;
        save();
        self->ctx_->Say(L"分块阈值已更新，下次启动生效", Tone::Info);
    });

    auto cache = std::make_shared<ui::Input>();
    cache->placeholder = L"留空则使用默认缓存目录";
    cache->grow = 1.f;
    cache->text = st.cacheDir.empty() ? AppCacheDir() : st.cacheDir;
    cache->onChanged = [self, save](const std::wstring& v) {
        self->ctx_->settings->cacheDir = v;
        save();
    };
    auto cPick = ui::Btn2(L"选择", ui::Btn::Standard);
    cPick->w = 76.f;
    cPick->onClick = [self, save, cache] {
        std::wstring dir;
        if (!PickFolder(dir)) return;
        cache->SetText(dir);
        self->ctx_->settings->cacheDir = dir;
        save();
    };
    auto crow = ui::Row(t.s4);
    crow->cross = ui::Cross::Center;
    crow->grow = 1.f;
    crow->Add(cache);
    crow->Add(cPick);

    col->Add(kit::Group(L"下载",
                        { kit::Pair(kit::Field(L"游戏下载源", mirror),
                                    kit::Field(L"同时下载任务数", conc)),
                          kit::Pair(kit::Field(L"单文件下载线程", ft),
                                    kit::Field(L"分块阈值", th)),
                          kit::Field(L"缓存目录", crow, L"下载的 jar / 资源文件先落这里，再安装进游戏目录") }));

    // 游戏目录
    auto openGame = ui::Btn2(L"打开游戏目录", ui::Btn::Standard, ui::ic::Folder);
    const std::wstring root = CurrentRootPath(st);
    openGame->onClick = [root] { ShellExecuteW(nullptr, L"open", root.c_str(), nullptr, nullptr, SW_SHOWNORMAL); };
    auto rootVal = std::make_shared<ui::TextBlock>();
    rootVal->text = root;
    rootVal->size = t.fBody;
    rootVal->weight = t.wRegular;
    rootVal->color = t.text2;
    rootVal->ellipsis = true;
    auto rootRow = ui::Row(t.s4);
    rootRow->cross = ui::Cross::Center;
    rootRow->grow = 1.f;
    auto rsp = std::make_shared<ui::El>();
    rsp->grow = 1.f;
    rootRow->Add(rootVal);
    rootRow->Add(rsp);
    rootRow->Add(openGame);
    col->Add(kit::Group(L"游戏目录", { kit::Field(L"当前版本根目录", rootRow) }));

    return col;
}

} // namespace vcl
