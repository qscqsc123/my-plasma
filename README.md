# My Plasma

六个可以单独安装的 KDE Plasma 6 组件。不用换全局主题，也不用全部安装。

## 一键安装或更新全部组件

在项目根目录用普通用户运行 `bash install_all_plugin.sh`。它会安装缺少的组件、更新有变化的组件，沿用当前面板布局。

已有安装时，可运行 `bash updata_all_plugin.sh`，用当前源码升级这六个组件。

- **编译依赖**在 Arch Linux 上会先检查，缺少时会通过 `sudo pacman` 补装。其他发行版请先装对应的开发包。如果提供了自定义 CMake SDK 路径，脚本会使用该环境编译。
- **Dock、my- Launcher 和面板样式**有更新时，脚本会先停 Plasma Shell，备份布局再更新，最后自动恢复 Shell。顶栏和 Dock 会暂时消失。若 Shell 由其他方式启动，按提示先手动停止，再重跑脚本。
- **三个 KWin 插件**先编译，再通过 `sudo` 安装。装完注销并重新登录，可在系统设置启用 KOS Bridge、KOS 窗口装饰和神灯。
- **只更新 KOS Bridge**：运行 `bash kos-bridge/install.sh`，然后注销并重新登录。项目的应用覆盖规则已编入插件，已有手动调整和自定义规则仍有效。

想自动创建默认顶栏和 Dock，再按[默认布局](#用项目的默认布局)使用 `init-desktop.sh`。

## 选一个装

下面的命令在项目根目录运行；只复制了一个组件时，进入那个目录运行 `bash install.sh`。

| 组件 | 做什么 | 安装命令 |
| --- | --- | --- |
| [`dock/`](dock/README.md) | 底部玻璃应用栏，保留默认图标顺序 | `bash dock/install.sh` |
| [`my-launcher/`](my-launcher/README.md) | 带独立液态玻璃设置的应用启动器 | `bash my-launcher/install.sh` |
| [`panel-style/`](panel-style/README.md) | 美化现有面板，增加托盘收纳 | `bash panel-style/install.sh` |
| [`kos-bridge/`](kos-bridge/README.md) | 给 Chrome、微信、QQ 等自己画标题栏的应用盖上三色按钮，也可处理窗口圆角 | `bash kos-bridge/install.sh` |
| [`kos-decoration/`](kos-decoration/README.md) | 给 KDE 自己画标题栏的窗口换装饰，如 Konsole | `bash kos-decoration/install.sh` |
| [`ex-magiclamp/`](ex-magiclamp/README.md) | 神灯扩展，优先收向任务管理器，从点击的图标恢复窗口 | `bash ex-magiclamp/install.sh` |

Dock、my- Launcher 和面板样式不需要 `sudo`。三个 KWin 插件各有安装脚本，安装后可在系统设置启用。只装 Bridge、继续用 Breeze 等装饰时，可给指定应用打开按钮覆盖。 [Bridge 设置说明](kos-bridge/README.md#只使用-bridge)

如果 Bridge 的三色按钮盖偏了，可以右键点覆盖区域，拖动微调后按 **Enter** 保存。对于能通过 Linux 无障碍接口提供按钮位置的应用，Bridge 也能在后台自动纠偏。 [按钮位置调整说明](kos-bridge/README.md#调整按钮位置)

## 根目录里的文件

| 文件 | 用途 |
| --- | --- |
| [`README.md`](README.md) | 本页：选组件、安装、换机、恢复备份。 |
| [`.gitignore`](.gitignore) | 告诉 Git 不提交 `.build/`、`.stage/` 等编译产物，不影响安装。 |
| [`LICENSE`](LICENSE) | 项目的 GPL v2 许可证原文；第三方组件随附的许可证也要保留。 |
| [`install_all_plugin.sh`](install_all_plugin.sh) | 一次安装或更新六个组件，沿用现有桌面布局。 |
| [`updata_all_plugin.sh`](updata_all_plugin.sh) | 升级入口，调用全量安装器更新六个组件。 |
| [`init-desktop.sh`](init-desktop.sh) | 补装 Plasma 小组件，创建默认顶栏和 Dock，也可启用已安装的 KWin 插件。 |
| [`current-desktop.js`](current-desktop.js) | 默认布局的定义：主屏顶栏、底部 Dock、固定图标顺序和托盘收纳。由初始化脚本交给 Plasma 执行，不用手动运行。 |

## 换机：选一种方式

建议使用相近版本的 Plasma 6。当前测试环境是 Plasma 6.8.3 / Qt 6.12 Wayland。

### 用 Konsave 搬现有布局

Konsave 能搬面板、Dock 图标顺序、托盘设置和用户目录下的小组件。应用和系统级 KWin 插件需另行安装。

1. **旧机**：运行 `konsave -s my-plasma`、`konsave -e my-plasma`，把生成的 `.knsv` 复制过去。微信、QQ、网易云音乐、FlClash、Magpie 和 VS Code 智能体的规则内置在 Bridge 插件中，不用另行备份。
2. **新机**：先装需要的应用，在新机重新编译安装要用的 KWin 插件。未随归档导出的小组件也要另装，不用手动添加面板。导入前用 `konsave -s before-import` 和 `konsave -e before-import` 备份新机配置和用户组件。
3. 运行 `konsave -i /路径/my-plasma.knsv` 导入，再用 `konsave -l` 查看名称。导入会覆盖同名用户资源，请只导入可信归档。
4. 保持终端打开，运行 `systemctl --user stop plasma-plasmashell.service` 停止 Shell，再运行 `konsave -a my-plasma` 应用布局，最后注销并重新登录。没有这个服务时，按发行版的方法停止 Shell。

项目里的 [`kos-bridge/window-buttons.json`](kos-bridge/window-buttons.json) 会编进 `kos_bridge.so`，安装时不会另外复制一份 JSON 到个人目录。要迁移自己改过的按钮规则、窗口外观或拖动保存的位置，可以手动复制 `~/.config/kos/` 和 `~/.local/share/kos/window-buttons-rules.json`（如果存在），也可以在旧机 `~/.config/konsave/conf.yaml` 的现有 `save:` 段内加入以下两个小节：

```yaml
    kos_config: {location: "$CONFIG_DIR", entries: [kos]}
    kos_button_positions: {location: "$SHARE_DIR/kos", entries: [window-buttons-rules.json]}
```

改清单后要**重新保存并导出**，旧快照不会自动补上。新机导入后，如果还没有 `~/.local/share/`，先运行 `mkdir -p ~/.local/share`。接着按上面的步骤应用配置，恢复个人文件。Bridge 插件仍需另装。

显示器不同时，建议保存前从 Konsave 的配置清单去掉 `kwinoutputconfig.json`，在新机重新设定屏幕。用 Konsave 恢复后，不用再运行初始化脚本。

### 用项目的默认布局

这会创建 **28 像素顶栏**和**底部居中的悬浮 Dock**，并套用预设的图标顺序与托盘收纳，不会搬你后来做的调整。请在目标机的 Plasma Wayland 会话中，从项目根目录运行：

1. `bash init-desktop.sh --check`：只检查，不安装、不改布局。
2. `bash init-desktop.sh --replace-panels` 会先备份，再替换**主屏面板**。不动其他屏幕的面板，重复运行不会再建一套。加 `--with-kwin` 可一并启用已安装的 KOS Bridge、KOS 窗口装饰和神灯扩展。

初始化会补装缺少的 my- Launcher、Dock、面板样式和 Dock 面板模板。使用 `--with-kwin` 前，先用 `bash install_all_plugin.sh` 或各自的安装脚本装好三个 KWin 插件。

### 恢复初始化前的布局

初始化会打印备份路径，通常在 `~/.local/state/my-plasma/before-init.*`。保持终端打开，用 `systemctl --user stop plasma-plasmashell.service` 停止 Shell，把备份里的 `plasma-org.kde.plasma.desktop-appletsrc` 和 `plasmashellrc` **一起**复制回 `${XDG_CONFIG_HOME:-$HOME/.config}`。备份中原本没有的文件，应移除初始化生成的对应文件。最后用 `systemctl --user start plasma-plasmashell.service` 启动 Shell；没有这个服务时，按发行版的方法停止和启动 Shell。

如果用过 `--with-kwin`（备份中 `window-appearance-managed` 为 `true`），还可以按相同方式恢复 `kwinrc`，再重新登录。恢复只改配置，不卸载组件。