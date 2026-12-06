#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 从当前目录的源码编译 KOS 窗口装饰，不重启 KWin，也不切换当前装饰。
# Build the KOS window decoration from the source in this directory without restarting KWin or switching the active decoration.
set -euo pipefail

case ${1:-} in
    -h|--help) printf '用法：bash install.sh [--stage-only | --install-staged]\n  --stage-only      只编译到 .stage。\n  --install-staged  安装已经编译到 .stage 的插件。\n'; exit 0 ;;
    ''|--stage-only|--install-staged) [[ $# -le 1 ]] || exit 2 ;;
    *) printf '未知参数：%s\n' "$1" >&2; exit 2 ;;
esac
if (( EUID == 0 )); then
    printf '请以普通用户运行 bash install.sh，不要在整条命令前加 sudo。\n' >&2
    exit 1
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
plugin=org.kde.kdecoration3/kos_decoration.so
staged=$root/.stage/lib/qt6/plugins/$plugin

if [[ ${1:-} != --stage-only ]]; then
    plugin_dir=''
    for tool in qtpaths6 /usr/lib/qt6/bin/qtpaths6 /usr/lib64/qt6/bin/qtpaths6 /usr/lib/qt6/bin/qtpaths; do
        if command -v "$tool" >/dev/null && plugin_dir=$("$tool" --query QT_INSTALL_PLUGINS) \
                && [[ $plugin_dir == /* && -d $plugin_dir ]]; then break; fi
        plugin_dir=''
    done
    [[ -n $plugin_dir ]] || { printf '找不到 Qt 6 插件目录，请检查 Qt 6 是否安装。\n' >&2; exit 1; }
fi

if [[ ${1:-} != --install-staged ]]; then
    for tool in cmake ninja; do
        command -v "$tool" >/dev/null || { printf '缺少 %s，请先安装 README 里的依赖。\n' "$tool" >&2; exit 1; }
    done
    cmake -S "$root" -B "$root/.build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DKDE_INSTALL_PLUGINDIR=lib/qt6/plugins
    cmake --build "$root/.build" --target kos_decoration
    cmake --install "$root/.build" --prefix "$root/.stage" --component kwin_decoration
fi
[[ -f $staged ]] || { printf '找不到编译产物，请先运行 bash install.sh --stage-only。\n' >&2; exit 1; }
if [[ ${1:-} == --stage-only ]]; then
    printf '已编译：%s\n' "$staged"
    exit 0
fi

destination=$plugin_dir/$plugin
if ! cmp -s -- "$staged" "$destination"; then
    command -v sudo >/dev/null || { printf '系统安装需要 sudo。\n' >&2; exit 1; }
    # 用同目录的临时文件替换，避免覆盖正在映射到 KWin 的旧文件内容。
    # Replace the file with a temporary file from the same directory to avoid overwriting the old contents still mapped into KWin.
    sudo bash -euc '
        directory=$(dirname -- "$2")
        install -d -- "$directory"
        pending=$(mktemp "$directory/.kos_decoration.XXXXXX")
        cleanup() { rm -f -- "$pending"; }
        trap cleanup EXIT
        install -m 755 -- "$1" "$pending"
        mv -fT -- "$pending" "$2"
    ' bash "$staged" "$destination"
else
    printf 'KOS 窗口装饰已是当前版本。\n'
fi

# 系统设置按插件 ID 和主题名定位当前选项，升级时同步旧主题名。
if command -v kreadconfig6 >/dev/null && command -v kwriteconfig6 >/dev/null \
    && [[ $(kreadconfig6 --file kwinrc --group org.kde.kdecoration2 --key library) == kos_decoration ]] \
    && [[ $(kreadconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme) == KOS ]]; then
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme kos-decoration
fi
printf 'kos-decoration 已安装。注销并重新登录后，在「系统设置 → 窗口装饰」选择 kos-decoration。\n'