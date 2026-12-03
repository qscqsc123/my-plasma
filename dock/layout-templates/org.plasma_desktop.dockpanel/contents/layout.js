// SPDX-License-Identifier: GPL-2.0-or-later

// Plasma「添加面板」菜单：只新建底部 Dock，应用区外观与固定项来自小组件默认值。
// Plasma's Add Panel menu creates a bottom Dock using the widget defaults for the task area's appearance and pinned items.

(function () {
    var dockId = "org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd";
    var panelId = "org.plasma_desktop.dockcontainment";
    if (knownWidgetTypes.indexOf(dockId) < 0 || knownPanelTypes.indexOf(panelId) < 0) {
        print("请先安装 plasma_desktop 应用区和 Dock 面板容器。");
        return;
    }

    var panel = new Panel(panelId);
    if (!panel.id || panel.type !== panelId) {
        print("无法创建 Dock 面板。");
        return;
    }
    panel.location = "bottom";
    panel.alignment = "center";
    // 新建面板默认就可能是居中；同值赋值不一定会保存，需要写入视图配置。
    // A new panel may already be centered. Assigning the same value may skip saving, so write it to the view configuration.
    var views = new ConfigFile("plasmashellrc", "PlasmaViews");
    var view = new ConfigFile(views, "Panel " + panel.id);
    view.writeEntry("alignment", 132); // Qt::AlignCenter — Qt 居中对齐
    panel.lengthMode = "fit";
    panel.floating = true;
    panel.hiding = "dodgewindows";
    panel.height = 100;
    var launcherId = "TahoeLauncher"; // my- Launcher
    var launcher = knownWidgetTypes.indexOf(launcherId) >= 0 ? launcherId : "org.kde.plasma.kickoff";
    try {
        var ids = [launcher, dockId, "org.kde.plasma.trash"].map(function (type) {
            var widget = panel.addWidget(type);
            if (!widget || !widget.id || widget.type !== type) {
                throw new Error("无法添加小组件：" + type);
            }
            return widget.id;
        });
        panel.currentConfigGroup = ["General"];
        panel.writeConfig("AppletOrder", ids.join(";"));
    } catch (error) {
        panel.remove();
        print(String(error));
    }
})();