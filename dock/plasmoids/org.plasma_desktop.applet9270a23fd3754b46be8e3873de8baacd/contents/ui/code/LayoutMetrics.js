/*
    SPDX-FileCopyrightText: 2012-2013 Eike Hein <hein@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// 统一计算任务图标尺寸、间距及布局所需的边距。
// Calculate task icon sizes, spacing, and margins for the layout in one place.
.import org.kde.kirigami as Kirigami

const iconMargin = Math.round(Kirigami.Units.smallSpacing / 4);
const labelMargin = Kirigami.Units.smallSpacing;

function isIconsOnly() {
    return (typeof tasks !== 'undefined' && tasks) ? tasks.iconsOnly : true;
}

function getIconSize() {
    return (typeof tasks !== 'undefined' && tasks && tasks.iconSize) ? tasks.iconSize : 48;
}

function horizontalMargins() {
    if (isIconsOnly()) {
        return 0;
    }
    return (typeof taskFrame !== 'undefined' && taskFrame ? taskFrame.margins.left + taskFrame.margins.right : 0);
}

function verticalMargins() {
    if (isIconsOnly()) {
        return 0;
    }
    return (typeof taskFrame !== 'undefined' && taskFrame ? taskFrame.margins.top + taskFrame.margins.bottom : 0);
}

function adjustMargin(height, margin) {
    const available = height - verticalMargins();

    if (available < Kirigami.Units.iconSizes.small) {
        return Math.floor((margin * (Kirigami.Units.iconSizes.small / available)) / 3);
    }

    return margin;
}

function maxStripes() {
    const length = tasks.vertical ? tasks.width : tasks.height;
    const minimum = tasks.vertical ? preferredMinWidth() : preferredMinHeight();

    return Math.min(tasks.plasmoid.configuration.maxStripes, Math.max(1, Math.floor(length / minimum)));
}

function optimumCapacity(width, height) {
    const length = tasks.vertical ? height : width;
    const maximum = tasks.vertical ? preferredMaxHeight() : preferredMaxWidth();

    if (!tasks.vertical) {
        //  Fit more tasks in this case, that is possible to cut text, before combining tasks.
        // 此时可以截短文字，尽量多容纳几个任务，再考虑合并任务。
        return Math.ceil(length / maximum) * maxStripes() + 1;
    }

    return Math.floor(length / maximum) * maxStripes();
}

function preferredMinWidth() {
    if (isIconsOnly()) {
        return getIconSize();
    }

    let width = preferredMinLauncherWidth();

    if (typeof tasks !== 'undefined' && tasks && !tasks.vertical && !tasks.iconsOnly) {
      width +=
          (Kirigami.Units.smallSpacing * 2) +
          (Kirigami.Units.gridUnit * 8);
    }

    return width;
}

function preferredMaxWidth() {
    if (isIconsOnly()) {
        return getIconSize();
    }

    // Avoid doing a bunch of unnecessary work below in vertical mode
    // 垂直模式可跳过下方一系列不必要的计算。
    if (tasks.vertical) {
        return preferredMinWidth();
    }

    // Visually, a large max item width on a tall panel looks cluttered even
    // with just a task or two open. This clutter is less pronounced on panels
    // lower in height, as there is generally more horizontal space.
    // 较高的面板若允许任务项太宽，即使只打开一两个任务也显得拥挤。较矮的面板通常有更多水平空间，因此这个问题没那么明显。
    //
    // This allows for one default value for max item width where clutter is
    // reduced at low task counts for tall panels, while leaving low height
    // panels less affected (unaffected at 20px).
    // 这样可以共用一个最大宽度默认值，在任务不多时缓解高面板的拥挤，同时尽量少影响较矮的面板（20 像素时完全不受影响）。
    const laneHeight = tasks.height / maxStripes(); // correct for multiple rows — 按多行布局修正高度
    let baseFactor = 1; // sane default in case something goes wrong — 异常时使用稳妥的默认值
    switch (tasks.plasmoid.configuration.taskMaxWidth) {
    case 0: // narrow — 窄
        baseFactor = 1.2;
        break;
    case 1: // medium — 中等
        baseFactor = 1.6;
        break;
    case 2: // wide — 宽
        baseFactor = 2;
        break;
    }
    // For every pixel of height above 20, knock the factor down by 0.01. This
    // produces nice results for 20~50 pixels. Above 50, it suddenly feels like
    // it's shrinking a lot, and above 80 the Medium and Narrow settings would
    // end up setting the same width, so don't apply further reduction above 50.
    // 高度每超过 20 像素 1 像素，系数就减 0.01。20 至 50 像素范围内效果自然，超过 50 像素后缩窄会显得过于明显，超过 80 像素时中等与窄档还会变成同一宽度，因此超过 50 像素的部分不再扣减。
    const factorReduction = (Math.min(50, laneHeight) - 20) * 0.01;
    // Clamp the minimum factor to 1 to ensure max width is always >= min width.
    // and the factor reduction to 0 so we don't ever increase the factor
    // 将系数下限设为 1，保证最大宽度不小于最小宽度。扣减量下限设为 0，避免计算结果反而增大系数。
    const factor = Math.max(1, baseFactor - Math.max(0, factorReduction));
    return Math.floor(preferredMinWidth() * factor);
}

function preferredMinHeight() {
    if (isIconsOnly()) {
        return getIconSize();
    }
    // TODO FIXME UPSTREAM: Port to proper font metrics for descenders once we have access to them.
    // 上游待修复。能够取得实际字体度量后，改用它计算下伸部。
    return Kirigami.Units.iconSizes.sizeForLabels + 4;
}

function preferredMaxHeight() {
    if (isIconsOnly()) {
        return getIconSize();
    }
    if (tasks.vertical) {
        let taskPreferredSize = Math.max(Kirigami.Units.iconSizes.sizeForLabels,
                                         Kirigami.Units.iconSizes.medium);
        return verticalMargins() +
            Math.min(
                tasks.width / maxStripes(),
                taskPreferredSize);
    } else {
        return verticalMargins() +
            Math.min(
                Kirigami.Units.iconSizes.small * 3,
                Kirigami.Units.iconSizes.sizeForLabels * 3);
    }
}

function preferredHeightInPopup() {
    return verticalMargins() + Math.max(Kirigami.Units.iconSizes.sizeForLabels,
                                        Kirigami.Units.iconSizes.medium);
}

function spaceRequiredToShowText() {
    // gridUnit is the height of the default font, but only one isn't enough to
    // show anything but the elision character. 2 is too high and results in
    // text appearing only at excessively high widths.
    // gridUnit 是默认字体的高度。一个单位只够显示省略号，两个单位又太多，导致只有任务项过宽时才出现文字。
    return Math.round(Kirigami.Units.gridUnit * 1.5);
}

function preferredMinLauncherWidth() {
    const baseWidth = tasks.vertical ? preferredMinHeight() : Math.min(tasks.height, Kirigami.Units.iconSizes.small * 3);

    return (baseWidth + horizontalMargins())
        - (adjustMargin(baseWidth, taskFrame.margins.top) + adjustMargin(baseWidth, taskFrame.margins.bottom));
}

function maximumContextMenuTextWidth() {
    return (Kirigami.Units.iconSizes.sizeForLabels * 28);
}

