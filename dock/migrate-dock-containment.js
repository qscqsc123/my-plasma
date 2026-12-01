// SPDX-License-Identifier: GPL-2.0-or-later

// 把旧版装在普通面板里的 Dock 搬进专用容器；新机器使用预设，不需要运行本脚本。
// Move Dock instances from legacy standard panels into the dedicated containment. New machines use the preset and can skip this script.

(function () {
    var dockId = "org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd";
    var panelType = "org.plasma_desktop.dockcontainment";
    // 第二次执行时核对已经搬入的实例，再保存顺序并删除空的旧面板。
    // On the second run, verify the migrated instances, then save their order and remove the empty old panel.
    var pending = panels().filter(function (panel) {
        if (panel.type !== panelType) {
            return false;
        }
        panel.currentConfigGroup = ["DockMigration"];
        return panel.readConfig("pending", "") !== "";
    });
    if (pending.length === 1) {
        var target = pending[0];
        var record = JSON.parse(target.readConfig("pending", ""));
        var oldPanel = panelById(record.source);
        var ids = target.widgets().map(function (widget) { return String(widget.id); });
        if (ids.sort().join(";") !== record.order.split(";").sort().join(";")
                || (oldPanel && (oldPanel.type !== "org.kde.panel" || oldPanel.widgets().length !== 0))) {
            print("面板组件与迁移记录不一致，保留现有面板。");
            return;
        }

        var views = new ConfigFile("plasmashellrc", "PlasmaViews");
        var view = new ConfigFile(views, "Panel " + target.id);
        view.writeEntry("alignment", { left: 1, right: 2, center: 132 }[record.alignment]);
        target.alignment = record.alignment;
        target.writeConfig("pending", "");
        target.currentConfigGroup = ["General"];
        target.writeConfig("AppletOrder", record.order);
        if (oldPanel) {
            oldPanel.remove();
        }
        print("已保存 plasma_desktop 面板 " + target.id + " 的组件顺序和对齐。请重新加载 Plasma Shell。");
        return;
    }
    if (pending.length > 1) {
        print("存在多条未完成的 Dock 迁移，保留现有面板。");
        return;
    }

    var sources = panels().filter(function (panel) {
        return panel.type === "org.kde.panel" && panel.widgets(dockId).length === 1;
    });
    if (sources.length !== 1 || sources[0].locked || knownPanelTypes.indexOf(panelType) < 0) {
        print("需要一个未锁定、含 plasma_desktop 的原生面板，以及已安装的 Dock 面板容器。");
        return;
    }

    var source = sources[0];
    var widgets = source.widgets().sort(function (a, b) { return a.index - b.index; });
    var dock = new Panel(panelType);
    if (!dock.id || dock.type !== panelType) {
        print("无法创建 plasma_desktop 面板。");
        return;
    }
    dock.screen = source.screen;
    dock.location = source.location;
    dock.height = source.height;
    dock.alignment = source.alignment;
    dock.offset = source.offset;
    dock.floating = source.floating;
    dock.floatingApplets = source.floatingApplets;
    dock.opacity = source.opacity;
    dock.hiding = source.hiding;
    dock.lengthMode = source.lengthMode;
    if (dock.lengthMode === "custom") {
        dock.minimumLength = source.minimumLength;
        dock.maximumLength = source.maximumLength;
    }

    // 搬的是既有小组件实例，不是重建同名组件，因此原配置会一起移动。
    // Moving the existing widget instances preserves their configuration.
    for (var i = 0; i < widgets.length; ++i) {
        dock.addWidget(widgets[i]);
    }
    if (source.widgets().length !== 0 || dock.widgets().length !== widgets.length) {
        print("组件尚未全部搬入，原面板已保留。");
        return;
    }
    dock.currentConfigGroup = ["DockMigration"];
    dock.writeConfig("pending", JSON.stringify({
        source: source.id,
        alignment: source.alignment,
        order: widgets.map(function (widget) { return widget.id; }).join(";")
    }));
    print("已移入 " + widgets.length + " 个组件。再次执行迁移脚本以保存组件顺序和对齐。");
})();