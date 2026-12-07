# my- Launcher

适用于 KDE Plasma 6 的独立应用启动器，可以放在任意 Plasma 面板或桌面上。

从项目根目录运行 `bash my-launcher/install.sh`。只复制了本目录时，在目录中运行 `bash install.sh`。新装后，在「添加小组件」中搜索 **my- Launcher**。模块需要 CMake、C++ 编译器以及 Qt 6、Plasma 和 KWindowSystem 的开发文件。Arch Linux 上对应 `base-devel`、`cmake`、`extra-cmake-modules`、`qt6-base`、`qt6-declarative`、`libplasma`、`kwindowsystem` 和 `vulkan-headers`。

单独升级前先停止 Plasma Shell，运行同一安装命令，再启动 Shell。项目根目录的 `bash install_all_plugin.sh` 会自动处理由 systemd 管理的 Shell。组件保留 `TahoeLauncher` 插件 ID，原有实例的位置和设置可以沿用。

点击启动器图标即可打开液态玻璃弹窗。右键图标，在 **设置 → 外观** 中可独立调节系统模糊、颜色、不透明度、高光、描边和圆角，也可关闭液态玻璃以恢复 Plasma 主题底板。

在「全部应用」网格里按住图标并拖到另一个图标上即可排序。将图标拖到网格上下边缘可以滚动。顺序会自动保存，列表视图也会使用这个顺序。可通过弹窗菜单中的「恢复应用默认顺序」恢复名称排序。收藏网格也支持拖动排序。

基于 EliverLara 的 Tahoe Launcher，原作者、版权和许可证随源码保留。 [上游源码](https://github.com/EliverLara/TahoeLauncher/tree/cd16bce908083318066b4463a15cf6a17ee316cb)