# kos-decoration 窗口装饰

给 **标题栏由 KDE 绘制的窗口**（例如默认使用系统标题栏的 Konsole）换上三色按钮、居中标题和圆角。不需要装 `kos-bridge`，但它不会替换 Chrome 等应用自己画的按钮。

## 安装

Arch Linux 上，先补齐编译依赖（其他发行版请安装对应的开发包）：

```sh
sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules qt6-base kcoreaddons kdecoration
```

在本目录运行：

```sh
bash install.sh
```

脚本用本机源码编译，只有把插件装进系统时才会请求 `sudo`。装完**注销并重新登录**，再到 **系统设置 → 窗口装饰** 选择 **kos-decoration**。如果已选中过旧名 **KOS**，安装时会迁移这项选择。只想编译、不安装时，运行 `bash install.sh --stage-only`。

源码：[NextKDE @ 7d96cde](https://github.com/NextKde/NextKde/tree/7d96cde202dccd864859f893d4916331dbafbbb4) · [许可证](LICENSE.NextKDE)。