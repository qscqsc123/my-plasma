# KOS Bridge

给 **Chrome、微信、QQ 这类自己画标题栏的应用**覆盖三色窗口按钮，也能处理窗口圆角。这是 KWin 的「桌面特效」。配合 KOS 窗口装饰使用时，KDE 自己画的标题栏仍由窗口装饰负责。

## 安装

Arch Linux 上，先补齐编译依赖（其他发行版请安装对应的开发包）：

```sh
sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules vulkan-headers kwin kdecoration qt6-base kconfig wayland libepoxy libxcb
```

在本目录运行：

```sh
bash install.sh
```

脚本用本机源码编译，只有把插件装进系统时才会请求 `sudo`。装完**注销并重新登录**，再到 **系统设置 → 桌面特效** 启用 **KOS Bridge**。换机或升级 KWin 后，优先在目标机重新编译，不要直接复制旧 `.so`。

已装旧版时，拿到新版源码后运行同一条命令。注销并重新登录后才会切换到新插件。

脚本会放入微信、QQ、网易云音乐（Open Orpheus）和 VS Code 智能体窗口的覆盖设置。如果已经有 `~/.config/kos/window-buttons.json`，会保留原文件；需要更新时，把本目录 [`window-buttons.json`](window-buttons.json) 里对应的 `apps` 或 `rules` 条目合进去。智能体的规则按窗口标题匹配。只想编译时，运行 `bash install.sh --stage-only`。

## 只使用 Bridge

Bridge 可以单独安装。默认的按钮覆盖跟随 KOS 窗口装饰；如果你继续用 Breeze 等其他装饰，只对需要的应用打开覆盖。例如，保留微信的覆盖宽度，在 `~/.config/kos/window-buttons.json` 的 `apps.wechat` 中合并下面两个设置：

```json
{ "panelPaddingX": 24, "drawOnDecoratedWindows": "always" }
```

不要把 `always` 加到 `default`，否则也可能覆盖其他窗口原本的按钮。改完重新登录，或在「桌面特效」关掉再启用 Bridge。

## 调整按钮位置

已出现三色按钮、但没有盖全时，右键点覆盖区域进入调整：拖动可以改位置，拉边缘可以改大小，按 **Enter** 保存、**Esc** 取消。手动调整结果保存在 `~/.local/share/kos/window-buttons-rules.json`，不会改写安装脚本放入的配置。

微信和 Open Orpheus 有 `fallbackBackground`（备用底色），取不到标题栏颜色时仍能盖住原生按钮。`tintSampleY` 是取色位置离窗口顶边的距离，单位是逻辑像素，用来避开透明边缘。如果应用换了主题，而且取不到新颜色，可把备用底色改成新标题栏的颜色。

## 源码来源

「上游」就是这份源码原来的项目：[NextKDE @ `7d96cde`](https://github.com/NextKde/NextKde/tree/7d96cde202dccd864859f893d4916331dbafbbb4)。以前的 `UPSTREAM.md` 是原项目的英文技术说明，不参与编译或安装；详细原文可到 [NextKDE 查看（英文）](https://raw.githubusercontent.com/NextKde/NextKde/7d96cde202dccd864859f893d4916331dbafbbb4/kwin/kos-bridge/README.md)。本项目使用目录内的源码编译，不会自动从上游下载；[上游许可证](LICENSE.NextKDE)保留。