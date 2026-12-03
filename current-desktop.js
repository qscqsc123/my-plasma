// SPDX-License-Identifier: GPL-2.0-or-later
// 主屏预设，由 init-desktop.sh 交给 Plasma 执行，不依赖旧机的实例编号。
// Primary-screen preset passed to Plasma by init-desktop.sh, independent of instance IDs on the old machine.
(function () {
    var dockPanel = "org.plasma_desktop.dockcontainment";
    var dockApplet = "org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd";
    // my- Launcher 沿用原组件 ID，保留已有实例和设置。
    // my- Launcher keeps its original plugin ID to preserve existing instances and settings.
    var launcherApplet = "TahoeLauncher";
    var styleApplet = "org.plasma_desktop.panelstyle";
    var trayApplet = "org.kde.plasma.systemtray";
    var topWidgets = ["org.kde.plasma.kickoff", "org.kde.plasma.pager",
        "org.kde.plasma.icontasks", "org.kde.plasma.marginsseparator", trayApplet,
        "org.kde.plasma.digitalclock", "org.kde.plasma.showdesktop", styleApplet];
    var dockWidgets = [launcherApplet, dockApplet, "org.kde.plasma.trash"];

    // 固定项按显示顺序；preferred:// 由新机的默认应用设置解析。
    // Pinned entries are in display order. The new machine resolves preferred:// using its default application settings.
    var launchers = ["applications:systemsettings.desktop", "preferred://filemanager",
        "applications:wechat.desktop", "applications:qq.desktop", "preferred://browser",
        "applications:vscode-agents.desktop", "applications:com.microsoft.VSCode.desktop",
        "applications:steam.desktop"];

    // 收纳顺序与强制收起是两件事：其余项目仍由 KDE 决定何时显示。
    // Collection order is independent of forced hiding. KDE still decides when to show the other items.
    var hiddenTrayItems = ["org.kde.kdeconnect", "org.kde.plasma.bluetooth",
        "org.kde.plasma.clipboard", "jietuba-linux", "org.kde.plasma.brightness"];
    var collectionOrder = ["org.kde.plasma.notifications", "org.kde.plasma.manage-inputmethod",
        "org.kde.plasma.devicenotifier", "org.kde.plasma.battery", "org.kde.kscreen",
        "org.kde.kdeconnect", "org.kde.plasma.bluetooth", "org.kde.plasma.clipboard",
        "jietuba-linux", "org.kde.plasma.brightness"];

    function write(widget, group, values) {
        widget.currentConfigGroup = group;
        Object.keys(values).forEach(function (key) { widget.writeConfig(key, values[key]); });
    }

    function role(panel) {
        panel.currentConfigGroup = ["MyPlasma"];
        return panel.readConfig("role", "");
    }

    function addWidgets(panel, types) {
        var result = {};
        var ids = types.map(function (type) {
            var widget = panel.addWidget(type);
            if (!widget || !widget.id || widget.type !== type) {
                throw new Error("无法添加小组件：" + type);
            }
            result[type] = widget;
            return widget.id;
        });
        panel.currentConfigGroup = ["General"];
        panel.writeConfig("AppletOrder", ids.join(";"));
        return result;
    }

    function report(status, message) {
        // evaluateScript 将多次 print 直接拼接，不会自动添加换行。
        // evaluateScript concatenates successive print calls without inserting newlines.
        print(status + "\n" + (message ? message + "\n" : ""));
    }

    if (screenCount < 1) {
        report("MY_PLASMA_ERROR", "没有可用屏幕。");
        return;
    }
    var old = panels().filter(function (panel) { return panel.screen === 0; });
    var marked = panels().filter(function (panel) { return !!role(panel); });
    var initialized = marked.length === 2 && marked.some(function (p) { return role(p) === "top"; })
            && marked.some(function (p) { return role(p) === "dock"; });
    if (myPlasmaMode === "check") {
        report("MY_PLASMA_CHECK", "主屏现有面板：" + old.length + "；预设标记面板：" + marked.length);
        if (!initialized && old.length && !myPlasmaReplacePanels) { print("MY_PLASMA_NEEDS_REPLACE\n"); }
        return;
    }
    // 只有完整的一对已标记面板才视为初始化过；不覆盖后续手动调整。
    // Only a complete pair of marked panels counts as initialized. Preserve later manual adjustments.
    if (initialized) {
        report("MY_PLASMA_UNCHANGED", "已有这套预设，保留当前面板和手动调整。");
        return;
    }
    if (marked.length || (!myPlasmaReplacePanels && old.length) || old.some(function (p) { return p.locked; })) {
        report("MY_PLASMA_ERROR", "主屏有现有面板、布局已锁定或预设不完整。请检查布局；仅在确认后使用 --replace-panels。");
        return;
    }
    var missing = topWidgets.concat(dockWidgets).filter(function (id) { return knownWidgetTypes.indexOf(id) < 0; });
    if (knownPanelTypes.indexOf(dockPanel) < 0) { missing.push(dockPanel); }
    if (missing.length) {
        report("MY_PLASMA_WAITING", "Plasma 尚未识别面板或组件：" + missing.join(" "));
        return;
    }

    var created = [];
    function makePanel(type) {
        var panel = new Panel(type);
        if (panel && panel.id) { created.push(panel); }
        if (!panel || !panel.id || panel.type !== type) { throw new Error("无法创建面板：" + type); }
        // Plasma 用 0 表示本次会话的主屏；不保存具体输出名称或 UUID。
        // Plasma uses 0 for the session's primary screen. No output name or UUID is stored.
        panel.screen = 0;
        return panel;
    }
    try {
        // 顶栏：原生组件，铺满顶部，样式由最后一个小组件接管。
        // The top panel spans the top edge with native widgets. The last widget applies the style.
        var top = makePanel("org.kde.panel");
        top.location = "top";
        top.alignment = "left";
        top.lengthMode = "fill";
        top.floating = false;
        top.floatingApplets = true;
        top.opacity = "translucent";
        top.hiding = "none";
        top.height = 28;
        var topApplets = addWidgets(top, topWidgets);
        var tray = topApplets[trayApplet];
        write(topApplets["org.kde.plasma.icontasks"], ["General"], {launchers: []});
        write(topApplets["org.kde.plasma.digitalclock"], ["Appearance"], {fontWeight: 400});
        write(tray, ["General"], {hiddenItems: hiddenTrayItems});
        var order = {};
        order[String(tray.id)] = {collection: collectionOrder, panel: []};
        write(topApplets[styleApplet], ["General"], {
            backgroundOpacity: 38, cornerRadius: 5,
            topLeftRadius: 5, topRightRadius: 5, bottomLeftRadius: 5, bottomRightRadius: 5,
            taskIconRounding: 100, trayBackgroundRounding: 80, trayIconSize: 15,
            trayCollectionEnabled: true, trayCollectionOrder: JSON.stringify(order)
        });

        // Dock：由原生面板停靠，应用区负责玻璃背景和图标布局。
        // The native panel docks to the screen edge. The Dock applet draws the glass background and lays out the icons.
        var dock = makePanel(dockPanel);
        dock.location = "bottom";
        dock.alignment = "center";
        // 新面板的视图可能已处于居中状态，设置相同值不会写入磁盘。
        // A new panel view may already be centered. Setting the same value does not save it to disk.
        var views = new ConfigFile("plasmashellrc", "PlasmaViews");
        var dockView = new ConfigFile(views, "Panel " + dock.id);
        dockView.writeEntry("alignment", 132); // Qt::AlignCenter | Center alignment / 居中对齐。
        dock.lengthMode = "fit";
        dock.floating = true;
        dock.hiding = "dodgewindows";
        dock.height = 100;
        var bottomApplets = addWidgets(dock, dockWidgets);
        write(bottomApplets[dockApplet], ["General"], {
            iconSize: 44, iconSpacing: 2, verticalPadding: 2, showUnpinnedApps: false,
            containerBackgroundType: "LiquidGlass", containerBackgroundColor: "255,255,255",
            containerBorderColor: "255,255,255", launchers: launchers
        });
        write(top, ["MyPlasma"], {role: "top"});
        write(dock, ["MyPlasma"], {role: "dock"});
    } catch (error) {
        // 两条新面板都建立后才删旧面板；配置失败时只清理本次创建的面板。
        // Remove the old panels after both new ones are ready. If configuration fails, remove only the panels created in this run.
        created.forEach(function (panel) { panel.remove(); });
        report("MY_PLASMA_ERROR", String(error));
        return;
    }
    old.forEach(function (panel) { panel.remove(); });
    report("MY_PLASMA_APPLIED", "已创建顶栏 " + top.id + " 和 Dock " + dock.id + "。");
    launchers.forEach(function (url) {
        if (url.indexOf("applications:") === 0 && !applicationExists(url.slice(13))) {
            print("新机尚未安装：" + url.slice(13) + "\n");
        }
    });
})();