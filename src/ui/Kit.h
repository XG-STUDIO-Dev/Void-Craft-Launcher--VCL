#pragma once
#include <string>
#include <vector>

#include "ui/fw/shell.h"

namespace vcl {

// 页面公共结构件：标题层、字段行、分组。全部走 Token，不写死数值。
namespace kit {

const ui::Tokens& TK();

// 页头：标题 + 右侧计数/操作
ui::Ptr PageHead(const std::wstring& title, const std::wstring& trailing = L"",
                 ui::Ptr action = nullptr);

// 字段标题（控件上方的小字）
ui::Ptr FieldTitle(const std::wstring& s);
// 说明文字（次要色，自动换行）
ui::Ptr Hint(const std::wstring& s);
// 字段：标题 + 控件 + 可选说明
ui::Ptr Field(const std::wstring& title, ui::Ptr ctl, const std::wstring& hint = L"");
// 两列并排（等宽）
ui::Ptr Pair(ui::Ptr a, ui::Ptr b);
// 开关行：开关 + 标题，下面可跟说明
ui::Ptr CheckLine(const std::wstring& title, ui::Ptr sw, const std::wstring& hint = L"");

// 分组：小标题 + 分割线 + 字段（不用卡片包卡片，靠留白与分割线分层）
ui::Ptr Group(const std::wstring& title, const std::vector<ui::Ptr>& fields);

// 空态提示：居中图标 + 一句话
ui::Ptr Empty(const wchar_t* icon, const std::wstring& text);

// 列表行外壳：高度 hRow，hover 用颜色区分
ui::Ptr RowShell();

} // namespace kit
} // namespace vcl
