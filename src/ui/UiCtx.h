#pragma once
#include <functional>
#include <string>

#include "core/AsyncHttp.h"
#include "core/Downloader.h"
#include "core/Settings.h"

namespace ui {
class Surface;
}

namespace vcl {

enum class Tone { Info, Success, Warning, Danger };

// 页面共享上下文（网络、下载、配置、提示）
struct UiCtx {
    ui::Surface* surface = nullptr;
    AsyncHttp* http = nullptr;
    Downloader* dl = nullptr;
    Settings* settings = nullptr;
    std::function<void()> saveSettings;
    std::function<void()> applyUi;
    std::function<void(int, int)> goPage;   // 跳转到某页（page, sub）

    // 提示落到状态栏；tone 决定强调色
    std::function<void(const std::wstring&, Tone)> toast;

    void Say(const std::wstring& text, Tone tone = Tone::Info) const {
        if (toast) toast(text, tone);
    }
};

} // namespace vcl
