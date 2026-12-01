#pragma once

#include <effect/effectwindow.h>

#include "windowrules.h"

namespace KOS
{

// The four things a rule can be matched against, read off a window.
//
// `windowRole()` is empty on Wayland -- KWin's Wayland backend has no window
// role to report (`waylandwindow.cpp`) -- which is why a rule that sets a role
// simply never matches here and why adjustments use the caption as a fallback.
// 从窗口读取规则可匹配的四个字段。KWin 的 Wayland 后端没有窗口角色可报告
// （见 `waylandwindow.cpp`），所以 `windowRole()` 为空，指定角色的规则在这里无法匹配，调整时改用标题。
inline WindowQuery windowQueryFor(const KWin::EffectWindow *window)
{
    WindowQuery query;
    if (!window) {
        return query;
    }
    query.windowClass = window->windowClass();
    query.caption = window->caption();
    query.role = window->windowRole();
    query.type = window->windowTypeInt();
    return query;
}

} // namespace KOS
