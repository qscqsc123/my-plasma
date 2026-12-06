# Dock 应用区

小组件负责面板内的应用区。面板的位置、长度和躲避窗口由 Plasma 管理。

源码目录叫 `dock-applet`。Plasma 按 `metadata.json` 中的 `KPlugin.Id` 安装和加载小组件，已有布局使用原 ID `org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd`。

| 模块 | 用途 |
| --- | --- |
| `main.qml`、`TaskList.qml`、`Task.qml` | 入口、应用列表和单个应用图标 |
| `DockPanelWidgets.qml` | 把 my- Launcher、回收站等小组件插入应用图标之间；按小组件实例 ID 保存前后分隔线 |
| `MouseHandler.qml`、`ContextMenu.qml` | 拖放排序、固定应用、右键和分隔线菜单 |
| `LiquidGlassBackground.qml`、`BlurAreaBridge.qml` | 整条 Dock 的玻璃背景和模糊区域，不是 KWin 的窗口圆角 |
| `ToolTip*.qml`、`GroupDialog.qml`、`*Thumbnail.qml` | 悬停预览、窗口分组和 Wayland/X11 的窗口缩略图 |
| `PlayerController.qml`、`PulseAudio.qml`、`AudioStream.qml` | 预览里的媒体控制、应用音量和静音 |
| `Badge.qml`、`Task*Overlay.qml` | 任务角标和进度 |
| `code/` | 尺寸计算与任务操作的共用 JS |
| `contents/config/`、`ConfigAppearance.qml`、`ConfigBehavior.qml` | 应用区默认值与设置界面 |

日常操作和旧版迁移见 [Dock 使用说明](../../USAGE.md)。