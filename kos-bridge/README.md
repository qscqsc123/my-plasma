# KOS Bridge

给 **Chrome、微信、QQ 这类自己画标题栏的应用**覆盖三色窗口按钮，也能处理窗口圆角。这是 KWin 的「桌面特效」。配合 KOS 窗口装饰使用时，KDE 自己画的标题栏仍由窗口装饰负责。

## 安装

Arch Linux 上，先补齐编译依赖（其他发行版请安装对应的开发包）：

```sh
sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules vulkan-headers kwin kdecoration qt6-base kconfig kcoreaddons kcmutils wayland libepoxy libxcb
```

在本目录运行：

```sh
bash install.sh
```

脚本用本机源码编译，只有把插件装进系统时才会请求 `sudo`。装完**注销并重新登录**，再到 **系统设置 → 桌面特效** 启用 **KOS Bridge**。换机或升级 KWin 后，优先在目标机重新编译，不要直接复制旧 `.so`。

已装旧版时，拿到新版源码后运行同一条命令。注销并重新登录后才会切换到新插件。

插件内置微信、QQ、网易云音乐（Open Orpheus）、FlClash、Magpie 和 VS Code 智能体窗口的[覆盖规则](window-buttons.json)。FlClash 和 Magpie 的规则只匹配普通窗口；已有的 `~/.config/kos/window-buttons.json` 仍可覆盖内置规则。只想编译时，运行 `bash install.sh --stage-only`。

## 只使用 Bridge

Bridge 可以单独安装。默认的按钮覆盖跟随 KOS 窗口装饰。如果你继续用 Breeze 等其他装饰，可以在 `~/.config/kos/window-buttons.json` 给指定应用打开覆盖。下例会沿用微信内置的覆盖宽度：

```json
{ "apps": { "wechat": { "drawOnDecoratedWindows": "always" } } }
```

不要把 `always` 加到 `default`，否则也可能覆盖其他窗口原本的按钮。改完重新登录，或在「桌面特效」关掉再启用 Bridge。

## 调整按钮位置

### 手动微调

如果自绘标题栏上的三色按钮盖偏了，可以直接调整覆盖层的位置和范围。

1. 在三色按钮的覆盖区域里点**右键**，进入调整模式。
2. 拖动覆盖层移动它，或拖动边缘改变覆盖范围。也可以用**方向键**微调位置，按住 **Shift** 加大每次移动的距离。
3. 按 **Enter** 保存，或按 **Esc** 放弃本次调整。

保存的位置和尺寸会写入 `~/.local/share/kos/window-buttons-rules.json`，下次打开匹配的窗口时继续使用。也可以在 `~/.config/kos/window-buttons.json` 手写个人规则。换机时，这两处个人文件都能随 Konsave 迁移。 [Konsave 迁移步骤](../README.md#用-konsave-搬现有布局)

### 恢复隐藏的按钮

打开「系统设置 → 桌面特效」，点击 **KOS Bridge** 旁的配置按钮。在「已隐藏的窗口按钮」中选中对应应用或窗口，再点 **恢复选中的按钮**。恢复会立即保存，沿用之前的位置和尺寸。

### 自动纠偏

自绘标题栏窗口符合覆盖条件，且没有专用规则和手动保存的位置时，Bridge 会先按默认位置显示三色按钮。窗口激活后，Bridge 在后台通过 Linux 无障碍接口（AT-SPI）读取按钮位置。只有确认三个按钮属于同一个窗口、位置能用现有覆盖层准确表示，并且覆盖层不会碰到应用报告的相邻控件时，才会移动覆盖层。

应用需要主动提供标题栏和按钮的位置。缺少数据、排布不支持或查询超时时，会沿用默认覆盖。FlClash 和 Magpie 使用各自的内置规则。采用 KOS Wayland 协议的应用可以直接提供按钮位置，已保存的手动位置和显式应用规则也优先于 AT-SPI。

AT-SPI 查询仅在本机读取坐标和用于核对窗口的信息，无需模型或截图，也不会写入个人规则。可以在 `~/.config/kos/window-buttons.json` 顶层加入 `"accessibilityCorrection": false` 并重新登录，关闭自动纠偏。

### 覆盖层取色

微信、Open Orpheus、FlClash 和 Magpie 都有 `fallbackBackground`（备用底色），取不到标题栏颜色时仍能盖住原生按钮。`tintSampleY` 是取色位置离窗口顶边的距离，单位是逻辑像素，用来避开透明边缘。如果应用换了主题，而且取不到新颜色，可把备用底色改成新标题栏的颜色。

## 源码来源

「上游」就是这份源码原来的项目：[NextKDE @ `7d96cde`](https://github.com/NextKde/NextKde/tree/7d96cde202dccd864859f893d4916331dbafbbb4)。以前的 `UPSTREAM.md` 是原项目的英文技术说明，不参与编译或安装；详细原文可到 [NextKDE 查看（英文）](https://raw.githubusercontent.com/NextKde/NextKde/7d96cde202dccd864859f893d4916331dbafbbb4/kwin/kos-bridge/README.md)。本项目使用目录内的源码编译，不会自动从上游下载；[上游许可证](LICENSE.NextKDE)保留。