#pragma once
#include <memory>

#include "ui/fw/ui.h"

namespace vcl {

struct UiCtx;

namespace pages {

// 主页：当前目录 / 下载源 / 快捷入口
ui::Ptr Home(UiCtx* ctx);
// 版本：扫描 .minecraft/versions
ui::Ptr Versions(UiCtx* ctx);
// 管理：实例 / Mod / 存档（尚未接入模块，空态）
ui::Ptr Manage(UiCtx* ctx, int sub);
// 更多：关于 / 许可
ui::Ptr About(UiCtx* ctx, int sub);

} // namespace pages
} // namespace vcl
