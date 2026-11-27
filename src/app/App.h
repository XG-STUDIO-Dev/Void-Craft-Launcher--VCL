#pragma once
#include <memory>
#include <string>
#include <vector>

#include "core/AsyncHttp.h"
#include "core/Downloader.h"
#include "core/ModWiki.h"
#include "core/Settings.h"
#include "ui/UiCtx.h"
#include "ui/fw/shell.h"

namespace vcl {

class JavaView;
class SettingsView;
class DownloadView;

class App {
public:
    App();
    ~App();

    int Run();

private:
    void BuildShell();
    void ApplyTheme();
    void ShowPage(int page, int sub);
    void RebuildRail();
    void RebuildContent();
    void Save();
    void Say(const std::wstring& text, Tone tone);

    ui::Ptr BuildTitleBar();
    ui::Ptr BuildRail();
    ui::Ptr BuildContentHost();
    ui::Ptr BuildStatusBar();
    ui::Ptr BuildPlaceholder(const std::wstring& title, const std::wstring& note);

    Settings settings_;
    AsyncHttp http_;
    std::unique_ptr<Downloader> dl_;
    ui::Surface surface_;
    ui::Tokens tk_{};
    UiCtx ctx_{};

    std::shared_ptr<JavaView> java_;
    std::shared_ptr<SettingsView> settingsView_;
    std::shared_ptr<DownloadView> downloadView_;
    ModWiki wiki_;

    ui::Ptr root_, titleBar_, rail_, railList_, contentHost_, contentCard_, statusBar_;
    ui::Ptr winMin_, winMax_, winClose_;
    ui::Ptr statusText_, statusUser_, statusTask_, statusDir_;
    std::vector<ui::Ptr> navBtns_;

    int page_ = 2;   // 0 主页 / 1 版本 / 2 下载 / 3 管理 / 4 设置 / 5 更多
    int sub_ = 0;

    std::wstring toastText_;
    Tone toastTone_ = Tone::Info;
    float toastLife_ = 0.f;
    std::wstring baseStatus_ = L"就绪";
};

} // namespace vcl
