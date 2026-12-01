// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QStringView>

namespace KOS
{

// Mime owns the Windows client's complete frame, including transparent margins
// and any client-drawn corners/shadows. Its SDL windows start as "mime"; an
// AppUserModelID changes that to "mime.<id>". Match identifiers, not captions or
// arbitrary substrings ("mimetype-editor" is not a Mime window).
// KWin exposes X11 WM_CLASS as "instance class", so inspect each whitespace-
// separated token as well as the single Wayland app ID, without per-frame
// allocations. Glass and Bridge must agree on this ownership boundary.
// Mime 负责 Windows 客户端的完整边框，包括透明边距及客户端自行绘制的圆角和阴影。其 SDL 窗口的标识符起初为 `mime`，设置 AppUserModelID 后变为 `mime.<id>`。应匹配标识符，不能匹配标题或任意子串（例如 `mimetype-editor` 不是 Mime 窗口）。
// KWin 将 X11 的 WM_CLASS 表示为 `instance class`，因此除了单一的 Wayland 应用 ID，也要检查被空白分隔的每个字段，同时避免每帧分配内存。Glass 和 Bridge 必须采用相同的外观归属规则。
inline bool keepsClientAppearance(QStringView windowClass)
{
    qsizetype start = 0;
    while (start < windowClass.size()) {
        while (start < windowClass.size() && windowClass[start].isSpace()) {
            ++start;
        }
        qsizetype end = start;
        while (end < windowClass.size() && !windowClass[end].isSpace()) {
            ++end;
        }
        const auto token = windowClass.sliced(start, end - start);
        if (token.compare(u"mime", Qt::CaseInsensitive) == 0
            || (token.size() > 5 && token.startsWith(u"mime.", Qt::CaseInsensitive))) {
            return true;
        }
        start = end;
    }
    return false;
}

} // namespace KOS
