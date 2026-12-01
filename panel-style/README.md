# 原生面板样式

给现有的 Plasma 面板加圆角、透明背景和托盘收纳。不替换面板，也不需要安装 Dock 或 KOS。

## 安装

在本目录运行 `bash install.sh`，不用 `sudo`。进入桌面编辑模式，从 **添加小组件** 找到「Plasma 原生面板样式」，拖到要美化的面板上。每块面板加一次即可。托盘收纳需要 Qt 6.10 或更新版本。

## 怎么用

- 进入桌面编辑模式，打开样式小组件的 **配置 → 外观**，可以改圆角、透明度、任务图标和托盘图标。平时这个组件不会显示图标。
- 点托盘双箭头打开收纳盒。按住 **Alt** 拖动托盘图标，可以排序、收进去或拖出来。如果变成拖动窗口，先在系统设置里改掉占用 Alt 的窗口拖动快捷键。

## 更新

已有组件不用移除。保持终端打开，依次执行：

```sh
systemctl --user stop plasma-plasmashell.service
bash install.sh
systemctl --user start plasma-plasmashell.service
```

脚本会在升级前备份布局；检测到 Plasma Shell 还在运行时会拒绝升级。如果系统没有这个服务，请用该系统的方式停止并启动 Plasma Shell。