#pragma once
#include <memory>
#include <string>

#include "ui/fw/ui.h"

namespace vcl {

struct UiCtx;

class SettingsView {
public:
    explicit SettingsView(UiCtx* ctx);
    ui::Ptr Build(int sub);   // 0 = 界面，1 = 全局

private:
    ui::Ptr BuildUi();
    ui::Ptr BuildGlobal();
    UiCtx* ctx_;
};

} // namespace vcl
