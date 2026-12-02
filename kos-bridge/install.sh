#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 从当前目录的源码编译 Bridge，不重启 KWin，也不改现有按钮规则。
# Build Bridge from the source in this directory without restarting KWin or changing existing button rules.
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
plugins=(kwin/effects/plugins/kos_bridge.so kwin/effects/configs/kos_bridge_config.so)
stage_dir=$root/.stage/lib/qt6/plugins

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
        -DKDE_INSTALL_PLUGINDIR=lib/qt6/plugins -DBUILD_TESTING=OFF -DKOS_BRIDGE_BUILD_TESTS=OFF
    cmake --build "$root/.build" --target kos_bridge kos_bridge_config
    cmake --install "$root/.build" --prefix "$root/.stage" --component kwin_plugins
fi
for plugin in "${plugins[@]}"; do
    [[ -f $stage_dir/$plugin ]] || { printf '缺少编译产物 %s，请先运行 bash install.sh --stage-only。\n' "$plugin" >&2; exit 1; }
done
if [[ ${1:-} == --stage-only ]]; then
    printf '已编译：%s\n' "${plugins[@]/#/$stage_dir/}"
    exit 0
fi

for plugin in "${plugins[@]}"; do
    staged=$stage_dir/$plugin
    destination=$plugin_dir/$plugin
    if cmp -s -- "$staged" "$destination"; then
        continue
    fi
    command -v sudo >/dev/null || { printf '系统安装需要 sudo。\n' >&2; exit 1; }
    # 把新文件放到同一目录再替换，已加载旧插件的 KWin 继续使用原文件。
    # Stage the new file in the same directory before replacing the old one so KWin can keep using the file it already loaded.
    sudo bash -euc '
        directory=$(dirname -- "$2")
        install -d -- "$directory"
        pending=$(mktemp "$directory/.kos_bridge.XXXXXX")
        cleanup() { rm -f -- "$pending"; }
        trap cleanup EXIT
        install -m 755 -- "$1" "$pending"
        mv -fT -- "$pending" "$2"
    ' bash "$staged" "$destination"
done
printf 'KOS Bridge 已安装。注销并重新登录后，在「系统设置 → 桌面特效」启用 KOS Bridge。\n'