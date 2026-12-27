# VCL 交接说明

VCL（Void Craft Launcher）已停止由 XG-cyhilu 维护，后续交由 XG STUDIO 团队继续推进。

- 仓库：XG-STUDIO-Dev/Void-Craft-Launcher--VCL
- 接手维护者：XAM2333、mmmawa-114514
- 默认分支：NativeEdition

## 分支

| 分支 | 状态 | 说明 |
|---|---|---|
| `NativeEdition` | 主开发线 | C++17 + Direct2D + VCUI，自绘 Fluent 2 UI；当前最完整的实现 |
| `WebEdition` | 存档 | Web 版基线（`chore: reset WebEdition baseline`），未继续开发 |
| `ui-rewrite` | WIP | 自建 Fluent 2 前端、移除 VCUI 依赖的重写线，未完成 |
| `ui-tokens-radius` | 存档 | 早先的圆角 Token 备份分支，内容已包含在 `NativeEdition`，可删除 |

## 构建

- 工具链：MSVC x64 + CMake，C++17。
- Release 构建：`cmake --build .build --config Release --target vcl`。
- `third_party/lighty/lib/x64/Release/lighty_capi.lib` 被 `.gitignore` 排除，clone 后需要自行放入（精简要用 LightyLauncherLib 的 `release-small` profile 编 `lighty-capi`），否则链接失败。
- `resource/modwiki/ModWiki.tsv` 为紧凑汉化表（约 512 KB），旧 `ModWiki.json` / `.idx` 不再嵌入 exe。
- 当前 exe 约 5.93 MB（精简 Lighty 库 + TSV 资源）。

## 当前完成度 / 遗留

- 已完成：Token 化配色与圆角、全局圆角倍率（0~350%，默认 50%，5% 步长，设置页滑条）、胶囊控件、高对比度模式、微软设备码登录、版本扫描与版本页、Modrinth 下载页、下载页顶部可拖动。
- 未完成：版本页「启动」仍是占位提示，尚未接 `lighty_job_launch`；「安装」只下载版本 json 与 client.jar，libraries / assets / natives / 加载器安装未接。
- Lighty 登录/启动 C ABI 见 `third_party/lighty/include/lighty_capi.h`。
- 配置路径：`%APPDATA%\XGStudio\VoidCraftLauncher\global.json`。