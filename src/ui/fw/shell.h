#pragma once
#include <functional>
#include <string>

#include "ui/fw/ui.h"

namespace ui {

struct WindowOptions {
    std::wstring title = L"Void Craft Launcher";
    int width = 1180;
    int height = 780;
    int minWidth = 940;
    int minHeight = 600;
};

// 窗口 + 帧循环 + 命中/焦点 + 浮层（烟雾模糊）
class Surface {
public:
    bool Create(const WindowOptions& o);
    void Run();
    void Destroy();

    Renderer& G() { return g_; }
    float W() const { return g_.Width(); }
    float H() const { return g_.Height(); }

    void SetTokens(const Tokens& t);
    void SetBackground(const Background& bg);
    void SetRoot(Ptr root);          // 根：自己负责铺满客户区
    Ptr Root() { return root_; }

    void Invalidate();               // 请求重绘；动画期自动续帧
    void Relayout();                 // 内容树重建后重新测量/排布
    void KickAnim();

    // 浮层：整屏烟雾 + 居中卡片
    Ptr OpenDialog(const std::wstring& title, float w, float h, Ptr body,
                   std::function<void()> onClose = nullptr);
    void CloseDialog();
    bool DialogOpen() const { return dialog_ != nullptr; }

    // 下拉浮层：贴在 anchor 下方，超出屏幕自动上翻
    void OpenMenu(D2D1_RECT_F anchor, const std::vector<std::wstring>& items, int index,
                  std::function<void(int)> cb);
    void CloseMenu();
    bool MenuOpen() const { return menu_ != nullptr; }

    HWND Hwnd() const { return hwnd_; }
    void SetStatusText(const std::wstring& s);

    std::function<void(int, int)> onKey;             // vk, mods
    std::function<void(float)> onFrame;              // 每帧（dt 秒）
    std::function<void(float, float)> onMouseMove;
    std::function<void(float, float)> onMouseDown;
    std::function<void(float, float)> onMouseUp;
    std::function<void(float, float, float)> onWheel;

protected:
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);
    void Layout();
    void Render(float dt);
    void PaintFrame(float dt);
    void UpdateCursor(float x, float y);
    El* HitAt(float x, float y);
    void SetFocusEl(El* e);
    void CycleFocus(bool back);

    HWND hwnd_ = nullptr;
    Renderer g_;
    Ptr root_;
    El* focus_ = nullptr;
    El* hoverEl_ = nullptr;
    El* pressEl_ = nullptr;
    float mx_ = -1, my_ = -1;
    float dt_ = 0;
    ULONGLONG lastTick_ = 0;
    bool needsPaint_ = true;
    bool running_ = true;

    Ptr dialog_;         // 根浮层
    Ptr dialogCard_;
    std::function<void()> dialogClose_;
    Ptr menu_;           // 下拉浮层
    D2D1_RECT_F menuRect_{};
    std::function<void(int)> menuCb_;
};

} // namespace ui
