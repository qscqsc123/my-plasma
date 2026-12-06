# Dock

屏幕底部的应用栏。新建时默认使用液态玻璃样式、44 像素图标和以下顺序：启动器 → 系统设置 → 文件管理器 → 微信 → QQ → 浏览器 → VS Code Agents → VS Code → Steam → 回收站。

dock栏高度受面板高度限制

## 安装

源码在 `plasmoids/` 下。`dock-panel` 注册专用面板，`dock-applet` 提供面板里的应用栏。

在本目录运行 `bash install.sh`，不用 `sudo`。然后右键桌面，选 **进入编辑模式 → 添加面板 → plasma-dock**。如果没看到菜单项，注销并重新登录。不要从「添加小组件」找 Dock。

安装器会编译 Dock 的原生模块，需要 CMake、C++ 编译器以及 Qt 6、PlasmaQuick 和 KWayland 的开发文件。Arch Linux 对应 `base-devel`、`cmake`、`extra-cmake-modules`、`qt6-base`、`qt6-declarative`、`libplasma`、`kwayland` 和 `vulkan-headers`。

新建 Dock 会优先使用已安装的 my- Launcher，也可以使用 Plasma 自带的应用程序启动器。 [my- Launcher 安装说明](../my-launcher/README.md)

脚本不会删除现有面板，也不会安装微信、QQ 等应用。没装的应用可能不显示。

## 更新

已有 Dock 不用删，也不用重新添加。保持终端打开，依次执行：

```sh
systemctl --user stop plasma-plasmashell.service
bash install.sh
systemctl --user start plasma-plasmashell.service
```

脚本会在升级前备份布局。没停 Plasma Shell 时，脚本会拒绝升级，避免 Dock 消失。如果系统没有这个服务，请用该系统的方式停止并启动 Plasma Shell。

[拖图标、加分隔线和调整外观](USAGE.md)