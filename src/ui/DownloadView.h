#pragma once
#include <memory>

#include "ui/fw/ui.h"

struct MrHit;
struct McVersion;

namespace vcl {
struct UiCtx;

// 下载页：游戏（BMCLAPI/Mojang 清单）与 Modrinth 各分类
class DownloadView {
public:
    explicit DownloadView(UiCtx* ctx);
    ui::Ptr Build(int sub);   // 0 游戏 / 1 模组 / 2 整合包 / 3 资源包 / 4 光影包 / 5 数据包

private:
    struct State;

    void BuildGame();
    void BuildModrinth();
    void LoadManifest();
    void RenderVersions();
    void InstallGame(const McVersion& v);

    void LoadSearch(int pageIdx);
    void UpdatePager();
    void GoPage(int delta);

    void ShowDetail(const MrHit& hit);
    void ShowList();
    void LoadDetailVersions(size_t gen);
    void LoadDetailIntro(size_t gen);

    UiCtx* ctx_;
    std::shared_ptr<State> st_;
};

} // namespace vcl
