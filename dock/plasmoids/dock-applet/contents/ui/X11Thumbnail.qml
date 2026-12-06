/*
    SPDX-FileCopyrightText: 2024 Matt Anis
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

// X11 路径：用窗口 ID 请求 Plasma 窗口缩略图。
// Request a Plasma window thumbnail by window ID on X11.
import QtQuick
import org.kde.plasma.core as PlasmaCore

PlasmaCore.WindowThumbnail {
    id: windowThumbnail
    anchors.fill: parent
    winId: thumbnailSourceItem.winId
}
