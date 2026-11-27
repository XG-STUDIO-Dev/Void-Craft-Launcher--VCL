#pragma once
#include <memory>

#include "ui/UiCtx.h"
#include "ui/fw/ui.h"

namespace vcl {

class JavaView {
public:
    explicit JavaView(UiCtx* ctx);
    ui::Ptr Build();
    void ScanPath(bool notify);
    bool Tick();                 // 下载/解压/请求进行中返回 true
    void OpenDownload();

private:
    struct State;
    std::shared_ptr<State> st_;
    UiCtx* ctx_ = nullptr;

    void RefreshList();
    void LoadMajors();
    void FetchRelease();
    void StartInstall();
    void SyncDialog();
};

} // namespace vcl
