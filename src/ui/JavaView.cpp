#include "ui/JavaView.h"
#include "ui/fw/shell.h"
#include "ui/fw/icons.h"

#include "core/JavaCatalog.h"
#include "core/JavaRuntime.h"
#include "core/Paths.h"
#include "core/Text.h"

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <atomic>
#include <thread>

namespace vcl {

namespace {

using ui::Ptr;

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return !a.empty() && !b.empty() && Lower(a) == Lower(b);
}

Ptr Lbl(const std::wstring& s, float size, D2D1_COLOR_F c, ui::HAlign ha = ui::HAlign::Left) {
    auto t = std::make_shared<ui::TextBlock>();
    t->text = s;
    t->size = size;
    t->weight = 400;
    t->color = c;
    t->align = ha;
    t->ellipsis = true;
    return t;
}

bool PickJavaExe(std::wstring& out) {
    wchar_t file[2048]{};
    OPENFILENAMEW of{};
    of.lStructSize = sizeof(of);
    of.lpstrFilter = L"Java 可执行文件 (java.exe; javaw.exe)\0java.exe;javaw.exe\0可执行文件 (*.exe)\0*.exe\0\0";
    of.lpstrFile = file;
    of.nMaxFile = 2048;
    of.lpstrTitle = L"选择 java.exe 或 javaw.exe";
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return false;
    out = file;
    return true;
}

bool PickFolder(std::wstring& out) {
    BROWSEINFOW bi{};
    bi.lpszTitle = L"选择 Java 安装目录";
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

bool ExtractZip(const std::wstring& zip, const std::wstring& dir) {
    EnsureDir(dir);
    std::wstring exe = L"C:\\Windows\\System32\\tar.exe";
    if (!FileExists(exe)) exe = L"tar.exe";
    std::wstring cmd = L"\"" + exe + L"\" -xf \"" + zip + L"\" -C \"" + dir + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
}

} // namespace

struct JavaView::State {
    std::vector<JavaRuntime> runtimes;

    Ptr listBody;        // 行容器
    Ptr countText;
    Ptr emptyText;

    // 下载弹窗
    Ptr infoText;
    Ptr dirText;
    Ptr progress;
    Ptr actionBtn;
    Ptr vendorGrid;
    std::vector<Ptr> vendorChips;
    Ptr majorRow;
    Ptr kindRow;
    std::wstring installDir;

    int vendor = 0;
    std::vector<int> majors{ 25, 21, 17, 11, 8 };
    bool kindJdk = true;
    bool loadingMajors = false, loadingRelease = false;
    JavaRelease pending{};
    bool hasPending = false;

    bool downloading = false;
    float sinceStart = 0.f;
    std::wstring zipPath, targetDir;
    bool extracting = false;
    std::atomic<bool> extractDone{ false };
    bool extractOk = false;
};

JavaView::JavaView(UiCtx* ctx) : ctx_(ctx) { st_ = std::make_shared<State>(); }

Ptr JavaView::Build() {
    auto st = st_;
    auto self = this;

    auto page = ui::Col(0.f);
    page->grow = 1.f;

    // ---- 页头 ----
    auto head = ui::Row(8.f);
    head->pad = ui::Insets(12.f, 18.f, 10.f, 18.f);
    head->cross = ui::Cross::Center;
    head->Add(Lbl(L"Java 运行时", ctx_->surface->G().T().fBody, ctx_->surface->G().T().text2));
    auto sp = std::make_shared<ui::El>();
    sp->grow = 1.f;
    head->Add(sp);
    st->countText = Lbl(L"", ctx_->surface->G().T().fCaption, ctx_->surface->G().T().text3);
    head->Add(st->countText);
    page->Add(head);

    auto div1 = std::make_shared<ui::Divider>();
    page->Add(div1);

    // ---- 列表（滚动）----
    auto listPad = ui::Col(0.f);
    listPad->pad = ui::Insets(4.f, 8.f);
    st->listBody = ui::Col(0.f);
    auto scroll = ui::Scroll(st->listBody);
    scroll->grow = 1.f;
    listPad->Add(scroll);
    page->Add(ui::Grow(listPad, 1.f));

    auto div2 = std::make_shared<ui::Divider>();
    page->Add(div2);

    // ---- 底部动作 ----
    auto foot = ui::Row(8.f);
    foot->pad = ui::Insets(10.f, 14.f);
    foot->cross = ui::Cross::Center;
    auto scan = ui::Btn2(L"扫描 PATH", ui::Btn::Standard, ui::ic::Search);
    scan->onClick = [self] { self->ScanPath(true); };
    foot->Add(scan);
    auto add = ui::Btn2(L"添加 Java…", ui::Btn::Standard, ui::ic::Plus);
    add->onClick = [self] {
        std::wstring exe;
        if (!PickJavaExe(exe)) return;
        JavaRuntime rt;
        if (!JavaInspect(exe, rt, L"手动添加")) {
            self->ctx_->Say(L"这个文件不是 Java 运行时", Tone::Danger);
            return;
        }
        auto& cfg = *self->ctx_->settings;
        bool known = false;
        for (const auto& p : cfg.javaExtra)
            if (SamePath(p, rt.home)) known = true;
        if (!known) {
            cfg.javaExtra.push_back(rt.home);
            if (self->ctx_->saveSettings) self->ctx_->saveSettings();
        }
        self->ScanPath(false);
        self->ctx_->Say(L"已添加 Java " + rt.version + L"（" + rt.vendor + L"）", Tone::Success);
    };
    foot->Add(add);
    auto dl = ui::Btn2(L"下载 Java", ui::Btn::Primary, ui::ic::Download);
    dl->onClick = [self] { self->OpenDownload(); };
    foot->Add(dl);

    auto spF = std::make_shared<ui::El>();
    spF->grow = 1.f;
    foot->Add(spF);
    auto openDir = ui::Btn2(L"打开 Java 目录", ui::Btn::Standard, ui::ic::Folder);
    openDir->onClick = [self] {
        EnsureDir(JavaInstallDir());
        ShellExecuteW(nullptr, L"open", JavaInstallDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    };
    foot->Add(openDir);
    page->Add(foot);

    ScanPath(false);
    RefreshList();
    return page;
}

void JavaView::ScanPath(bool notify) {
    auto st = st_;
    st->runtimes = JavaScan(ctx_->settings->javaExtra);
    auto& cfg = *ctx_->settings;
    bool found = false;
    for (const auto& rt : st->runtimes)
        if (SamePath(cfg.javaPath, rt.exe)) {
            found = true;
            break;
        }
    if (!found && !st->runtimes.empty()) {
        cfg.javaPath.clear();
        for (const auto& rt : st->runtimes) {
            if (rt.jdk && rt.x64) {
                cfg.javaPath = rt.exe;
                if (ctx_->saveSettings) ctx_->saveSettings();
                break;
            }
        }
    }
    RefreshList();
    if (notify) {
        ctx_->Say(st->runtimes.empty() ? L"PATH 里没有找到 Java"
                                       : WFormat(L"找到 %d 个 Java", (int)st->runtimes.size()),
                  Tone::Info);
        ctx_->surface->Invalidate();
    }
}

void JavaView::RefreshList() {
    auto st = st_;
    if (!st->listBody) return;
    const ui::Tokens& t = ctx_->surface->G().T();
    auto& cfg = *ctx_->settings;
    st->listBody->Clear();

    if (st->runtimes.empty()) {
        auto empty = ui::Col(0.f);
        empty->pad = ui::Insets(12.f, 10.f);
        empty->Add(Lbl(L"PATH 里没有 Java。可以「添加 Java…」指定一个，或「下载 Java」。",
                       t.fCaption, t.text3));
        st->listBody->Add(empty);
    }

    auto self = this;
    for (size_t i = 0; i < st->runtimes.size(); ++i) {
        JavaRuntime rt = st->runtimes[i];
        bool inUse = SamePath(cfg.javaPath, rt.exe);

        auto row = std::make_shared<ui::El>();
        row->axis = ui::Axis::Row;
        row->hitTest = true;
        row->radius = t.rControl;
        row->h = t.hRow + 6.f;
        row->pad = ui::Insets(8.f, 12.f);
        row->gap = 10.f;
        row->cross = ui::Cross::Center;
        row->onPaint = [inUse](ui::El& e, ui::Renderer& g) {
            const ui::Tokens& tt = g.T();
            if (inUse) g.RRect(e.frame, e.Radius(tt), tt.rowSelected);
            else if (e.hoverT > .01f)
                g.RRect(e.frame, e.Radius(tt), ui::Alpha(tt.rowHover, tt.rowHover.a * e.hoverT));
        };

        auto col = ui::Col(2.f);
        col->grow = 1.f;
        col->Add(Lbl(L"Java " + (rt.version.empty() ? std::wstring(L"未知") : rt.version) +
                         (rt.vendor.empty() ? L"" : L" · " + rt.vendor),
                     t.fBodyLg, t.text1));
        col->Add(Lbl(rt.home, t.fCaption, t.text3));
        row->Add(col);

        row->Add(ui::Size(Lbl(rt.jdk ? L"JDK" : L"JRE", t.fCaption, t.text2), 44.f));
        row->Add(ui::Size(Lbl(rt.x64 ? L"x64" : L"x86", t.fCaption, t.text3), 40.f));
        row->Add(ui::Size(Lbl(rt.lts ? L"LTS" : L"", t.fCaption, t.accent), 38.f));
        row->Add(ui::Size(Lbl(inUse ? L"使用中" : L"设为启动", t.fCaption, inUse ? t.accent : t.text3,
                              ui::HAlign::Right),
                          64.f));
        row->onClick = [self, i] {
            auto s = self->st_;
            if (i >= s->runtimes.size()) return;
            auto& c = *self->ctx_->settings;
            if (SamePath(c.javaPath, s->runtimes[i].exe)) return;
            c.javaPath = s->runtimes[i].exe;
            if (self->ctx_->saveSettings) self->ctx_->saveSettings();
            self->RefreshList();
            self->ctx_->Say(L"启动用 Java 已切换为 " + s->runtimes[i].vendor + L" " +
                                s->runtimes[i].version,
                            Tone::Success);
            self->ctx_->surface->Invalidate();
        };
        st->listBody->Add(row);
    }

    if (st->countText) {
        auto* tb = static_cast<ui::TextBlock*>(st->countText.get());
        tb->text = st->runtimes.empty() ? L"" : WFormat(L"%d 个", (int)st->runtimes.size());
    }
}

// ---------------- 下载弹窗 ----------------
void JavaView::OpenDownload() {
    auto st = st_;
    if (!ctx_->surface) return;
    const ui::Tokens& t = ctx_->surface->G().T();
    auto self = this;

    st->installDir = (ctx_->settings && !ctx_->settings->javaDir.empty()) ? ctx_->settings->javaDir
                                                                         : JavaInstallDir();

    auto body = ui::Col(t.s5);

    body->Add(Lbl(L"只列 Windows x64 的 LTS 版本，下载后解压到下面这个目录。", t.fCaption, t.text3));

    // 发行商：网格 chip（7 个）
    auto vcol = ui::Col(t.s2);
    vcol->Add(Lbl(L"发行商", t.fCaption, t.text2));
    auto vendors = JavaVendors();
    st->vendorGrid = ui::GridBox(3, t.s2, t.s2);
    st->vendorChips.clear();
    for (size_t i = 0; i < vendors.size(); ++i) {
        auto chip = ui::ChipBtn(vendors[i].shortName, (int)i == st->vendor, nullptr);
        Ptr c = chip;
        chip->onClick = [self, i] {
            auto s = self->st_;
            if (s->vendor == (int)i) return;
            s->vendor = (int)i;
            for (size_t k = 0; k < s->vendorChips.size(); ++k)
                static_cast<ui::Chip*>(s->vendorChips[k].get())->selected = ((int)k == s->vendor);
            s->hasPending = false;
            const bool hasJre = JavaVendorHasJre(JavaVendors()[i].id);
            if (auto* seg = dynamic_cast<ui::Segmented*>(s->kindRow.get())) {
                if (!hasJre && seg->index != 0) {
                    seg->index = 0;
                    s->kindJdk = true;
                }
            }
            self->LoadMajors();
            self->ctx_->surface->Invalidate();
        };
        st->vendorChips.push_back(c);
        st->vendorGrid->Add(chip);
    }
    vcol->Add(st->vendorGrid);
    body->Add(vcol);

    // 版本：分段
    auto mcol = ui::Col(t.s2);
    mcol->Add(Lbl(L"版本", t.fCaption, t.text2));
    std::vector<std::wstring> mitems;
    for (int m : st->majors) mitems.push_back(std::to_wstring(m));
    st->majorRow = ui::Segs(mitems, 0, [self](int idx) {
        auto s = self->st_;
        if (idx < (int)s->majors.size() && s->majors[idx] != s->pending.major) s->hasPending = false;
        self->FetchRelease();
    });
    mcol->Add(st->majorRow);
    body->Add(mcol);

    // 类型
    auto kcol = ui::Col(t.s2);
    kcol->Add(Lbl(L"类型", t.fCaption, t.text2));
    st->kindRow = ui::Segs({ L"JDK（含编译器）", L"JRE（仅运行环境）" }, st->kindJdk ? 0 : 1,
                           [self](int idx) {
                               auto s = self->st_;
                               s->kindJdk = (idx == 0);
                               s->hasPending = false;
                               self->FetchRelease();
                           });
    kcol->Add(st->kindRow);
    body->Add(kcol);

    // 安装目录
    auto dcol = ui::Col(t.s2);
    dcol->Add(Lbl(L"安装目录", t.fCaption, t.text2));
    auto dline = ui::Row(t.s4);
    dline->cross = ui::Cross::Center;
    st->dirText = Lbl(st->installDir, t.fCaption, t.text3);
    st->dirText->grow = 1.f;
    dline->Add(st->dirText);
    auto browse = ui::Btn2(L"浏览", ui::Btn::Standard, ui::ic::Folder);
    browse->onClick = [self] {
        auto s = self->st_;
        std::wstring picked;
        if (!PickFolder(picked) || picked.empty()) return;
        s->installDir = picked;
        if (auto* tb = dynamic_cast<ui::TextBlock*>(s->dirText.get())) tb->text = picked;
        if (self->ctx_->settings) {
            self->ctx_->settings->javaDir = picked;
            if (self->ctx_->saveSettings) self->ctx_->saveSettings();
        }
        self->ctx_->surface->Invalidate();
    };
    dline->Add(browse);
    dcol->Add(dline);
    body->Add(dcol);

    st->infoText = Lbl(L"", t.fCaption, t.text3);
    static_cast<ui::TextBlock*>(st->infoText.get())->wrap = true;
    body->Add(st->infoText);

    st->progress = ui::Progress(0.f);
    static_cast<ui::ProgressBar*>(st->progress.get())->height = 3.f;
    st->progress->visible = false;
    st->progress->pad = ui::Insets(2.f, 0.f);
    body->Add(st->progress);

    auto actions = ui::Row(t.s4);
    actions->cross = ui::Cross::Center;
    auto spA = std::make_shared<ui::El>();
    spA->grow = 1.f;
    actions->Add(spA);
    auto btn = ui::Btn2(L"下载并安装", ui::Btn::Primary, ui::ic::Download);
    btn->onClick = [self] { self->StartInstall(); };
    st->actionBtn = btn;
    actions->Add(btn);
    body->Add(actions);

    ctx_->surface->OpenDialog(L"下载 Java", 460.f, 560.f, body, nullptr);
    LoadMajors();
}

void JavaView::LoadMajors() {
    auto st = st_;
    if (st->loadingMajors) return;
    const std::wstring vendorId = JavaVendors()[st->vendor].id;
    st->loadingMajors = true;
    if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get())) tb->text = L"正在读取版本…";
    auto self = this;
    JavaFetchMajors(ctx_->http, vendorId,
                    [self](bool ok, std::vector<int> majors, const std::wstring& err) {
                        auto s = self->st_;
                        s->loadingMajors = false;
                        if (!ok) {
                            if (auto* tb = dynamic_cast<ui::TextBlock*>(s->infoText.get()))
                                tb->text = L"版本列表读取失败：" + err;
                            return;
                        }
                        if (majors.empty()) {
                            if (auto* tb = dynamic_cast<ui::TextBlock*>(s->infoText.get()))
                                tb->text = L"没有可下载的 LTS 版本。";
                            return;
                        }
                        s->majors = majors;
                        if (auto* seg = dynamic_cast<ui::Segmented*>(s->majorRow.get())) {
                            seg->items.clear();
                            for (int m : majors) seg->items.push_back(std::to_wstring(m));
                            seg->index = 0;
                        }
                        self->FetchRelease();
                        self->ctx_->surface->Invalidate();
                    });
}

void JavaView::FetchRelease() {
    auto st = st_;
    if (st->loadingRelease || st->majors.empty()) return;
    int idx = 0;
    if (auto* seg = dynamic_cast<ui::Segmented*>(st->majorRow.get())) idx = seg->index;
    idx = std::clamp(idx, 0, (int)st->majors.size() - 1);
    const int major = st->majors[(size_t)idx];
    const std::wstring vendorId = JavaVendors()[st->vendor].id;
    const bool jdk = st->kindJdk;
    st->loadingRelease = true;
    st->hasPending = false;
    if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
        tb->text = L"正在查询 Java " + std::to_wstring(major) + (jdk ? L" JDK…" : L" JRE…");
    auto self = this;
    JavaFetchRelease(ctx_->http, vendorId, major, jdk,
                     [self, jdk](bool ok, const JavaRelease& rel, const std::wstring& err) {
                         auto s = self->st_;
                         s->loadingRelease = false;
                         if (!ok) {
                             s->hasPending = false;
                             if (auto* tb = dynamic_cast<ui::TextBlock*>(s->infoText.get()))
                                 tb->text = L"没有可用的包：" + err;
                             self->ctx_->surface->Invalidate();
                             return;
                         }
                         s->pending = rel;
                         s->hasPending = true;
                         if (auto* tb = dynamic_cast<ui::TextBlock*>(s->infoText.get()))
                             tb->text = WFormat(L"%s %s · Java %d · %s · %s",
                                                rel.vendorName.c_str(), rel.version.c_str(),
                                                rel.major, jdk ? L"JDK" : L"JRE",
                                                HumanBytes(rel.size).c_str());
                         self->ctx_->surface->Invalidate();
                     });
}

void JavaView::StartInstall() {
    auto st = st_;
    if (st->downloading || st->extracting) return;
    if (!st->hasPending) {
        ctx_->Say(L"版本信息还没取到，稍等一下", Tone::Warning);
        return;
    }
    const JavaRelease rel = st->pending;
    const std::wstring root = st->installDir.empty() ? JavaInstallDir() : st->installDir;
    std::wstring dlDir = JoinPath(root, L"_download");
    EnsureDir(root);
    EnsureDir(dlDir);
    std::wstring name = rel.filename;
    if (name.empty())
        name = rel.vendor + L"-" + std::to_wstring(rel.major) + (rel.jdk ? L"-jdk" : L"-jre") + L".zip";
    st->zipPath = JoinPath(dlDir, name);
    st->targetDir = JoinPath(root, rel.vendor + L"-" + rel.version + (rel.jdk ? L"-jdk" : L"-jre"));
    if (!ctx_->dl->Enqueue(rel.url, st->zipPath, L"", rel.size)) {
        ctx_->Say(L"下载入队失败", Tone::Danger);
        return;
    }
    st->downloading = true;
    st->sinceStart = 0.f;
    st->extracting = false;
    st->extractDone = false;
    if (st->progress) {
        st->progress->visible = true;
        static_cast<ui::ProgressBar*>(st->progress.get())->value = 0.f;
        static_cast<ui::ProgressBar*>(st->progress.get())->indeterminate = false;
    }
    if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
        tb->text = rel.vendorName + L" " + rel.version + L" · 正在下载…";
    if (auto* b = dynamic_cast<ui::Button*>(st->actionBtn.get())) b->disabled = true;
    ctx_->surface->Invalidate();
}

bool JavaView::Tick() {
    auto st = st_;
    bool busy = false;

    if (st->downloading) {
        busy = true;
        auto prog = ctx_->dl->Progress();
        st->sinceStart += 0.016f;
        if (auto* pb = dynamic_cast<ui::ProgressBar*>(st->progress.get())) {
            if (prog.bytesTotal > 0) {
                pb->indeterminate = false;
                pb->value = std::clamp((float)((double)prog.bytesDone / (double)prog.bytesTotal),
                                       0.f, 1.f);
            } else {
                pb->indeterminate = true;
            }
        }
        if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()); tb && prog.bytesTotal > 0)
            tb->text = WFormat(L"%s / %s · %s/s", HumanBytes((long long)prog.bytesDone).c_str(),
                               HumanBytes((long long)prog.bytesTotal).c_str(),
                               HumanBytes((long long)prog.bytesPerSec).c_str());
        if (!ctx_->dl->Busy() && st->sinceStart > .8f) {
            st->downloading = false;
            if (st->progress) st->progress->visible = false;
            if (FileExists(st->zipPath)) {
                st->extracting = true;
                st->extractDone = false;
                std::wstring zip = st->zipPath, dir = st->targetDir;
                std::atomic<bool>* done = &st->extractDone;
                bool* ok = &st->extractOk;
                std::thread([zip, dir, done, ok] {
                    *ok = ExtractZip(zip, dir);
                    DeleteFileW(zip.c_str());
                    done->store(true);
                }).detach();
                if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
                    tb->text = L"正在解压…";
            } else {
                if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
                    tb->text = L"下载失败，检查网络后重试。";
                if (auto* b = dynamic_cast<ui::Button*>(st->actionBtn.get())) b->disabled = false;
                ctx_->Say(L"Java 下载失败", Tone::Danger);
            }
        }
        ctx_->surface->Invalidate();
    }

    if (st->extracting) {
        busy = true;
        if (st->extractDone.load()) {
            st->extracting = false;
            if (st->extractOk) {
                std::vector<JavaRuntime> before = st->runtimes;
                st->runtimes = JavaScan(ctx_->settings->javaExtra);
                if (!st->runtimes.empty()) {
                    JavaRuntime* best = nullptr;
                    for (auto& rt : st->runtimes) {
                        bool known = false;
                        for (auto& old : before)
                            if (SamePath(old.home, rt.home)) known = true;
                        if (known) continue;
                        if (!best || JavaVersionCompare(rt, *best) > 0) best = &rt;
                    }
                    if (best) {
                        ctx_->settings->javaPath = best->exe;
                        if (ctx_->saveSettings) ctx_->saveSettings();
                        ctx_->Say(L"Java " + best->version + L" 安装完成", Tone::Success);
                    }
                }
                RefreshList();
                if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
                    tb->text = L"安装完成。";
                if (auto* b = dynamic_cast<ui::Button*>(st->actionBtn.get())) b->disabled = false;
            } else {
                if (auto* tb = dynamic_cast<ui::TextBlock*>(st->infoText.get()))
                    tb->text = L"解压失败（安装包可能不完整）。";
                if (auto* b = dynamic_cast<ui::Button*>(st->actionBtn.get())) b->disabled = false;
                ctx_->Say(L"解压失败", Tone::Danger);
            }
            ctx_->surface->Invalidate();
        }
    }

    if (st->loadingMajors || st->loadingRelease) busy = true;
    return busy;
}

void JavaView::SyncDialog() {}

} // namespace vcl
