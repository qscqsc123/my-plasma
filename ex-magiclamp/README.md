# ex-magiclamp（神灯扩展）

`ex-magiclamp` 是 Plasma Wayland 上的神灯扩展。窗口有对应的任务管理器图标时，最小化优先收向那里。只在本项目的 Dock 里有图标时，就收向 Dock。鼠标左键点击哪个入口恢复，窗口就从哪个图标展开。通过快捷键恢复时，沿用最小化的优先顺序。

## 安装

Arch Linux 的编译依赖可用 `sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules vulkan-headers kwin qt6-base qt6-declarative kconfig kcoreaddons kcmutils kwindowsystem wayland libepoxy libdrm` 安装。其他发行版请安装对应的开发包。

在本目录以普通用户运行 `bash install.sh`。脚本编译时使用普通用户权限，系统安装时请求 `sudo`。只编译可用 `bash install.sh --stage-only`，安装暂存产物可用 `bash install.sh --install-staged`。

项目根目录的 `install_all_plugin.sh` 和 `updata_all_plugin.sh` 都会调用本安装器。`init-desktop.sh --with-kwin` 用于启用已安装的特效。

从旧名升级时，安装器会归档已安装的 `my_plasma_magiclamp.so` 或 `my_plasma_magiclamp_ex.so`，并在 `ex-magiclamp` 尚未配置时继承旧的启用状态。

注销并重新登录后，在 **系统设置 → 桌面特效** 选择 **ex-magiclamp（神灯扩展）**。它和系统自带的最小化动画共用同一个选择组。使用本项目的 Dock 时，请将 Dock 一起更新，供特效识别两个入口。只使用 Plasma 自带的任务管理器时，可以单独安装这个特效。 [Dock 安装说明](../dock/README.md)

点击特效旁边的配置按钮可调整 **动画时长**，范围为 1–5000 毫秒，默认 250 毫秒。保存后，下一次最小化和恢复会使用新时长。实际播放速度仍受 Plasma 全局动画速度影响。