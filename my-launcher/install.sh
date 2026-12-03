#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 独立安装启动器和弹窗模糊模块，升级前保护已有实例。
# Install the launcher and its popup blur module, preserving existing instances on upgrade.
set -euo pipefail
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}/plasma/plasmoids
config=${XDG_CONFIG_HOME:-$HOME/.config}
state=${XDG_STATE_HOME:-$HOME/.local/state}
id=TahoeLauncher
source_package=$root/plasmoids/$id
installed=$data/$id
blur_dir=contents/ui/blur
plugin=liblauncherblurplugin.so
type=Plasma/Applet
mode=${1:-}

case $mode in
    -h|--help) printf '用法：bash install.sh [--check | --missing-only]（不需要 sudo；升级前先停止 Plasma Shell）\n'; exit 0 ;;
    ''|--check|--missing-only) [[ $# -le 1 ]] || exit 2 ;;
    *) printf '未知参数：%s\n' "$mode" >&2; exit 2 ;;
esac
if ((EUID == 0)); then printf '请以桌面用户运行，不要使用 sudo。\n' >&2; exit 1; fi
command -v kpackagetool6 >/dev/null || { printf '找不到 kpackagetool6，请先安装 KDE Plasma 6。\n' >&2; exit 1; }
[[ -f $source_package/metadata.json ]] || { printf '找不到启动器包，请复制完整的 my-launcher 目录。\n' >&2; exit 1; }

operation=--install
if [[ -e $installed || -L $installed ]]; then
    if [[ $mode == --missing-only ]] || {
        [[ -f $installed/$blur_dir/$plugin ]] \
            && cmp -s -- "$source_package/metadata.json" "$installed/metadata.json" \
            && diff -qr --exclude="$plugin" -- "$source_package/contents" "$installed/contents" >/dev/null 2>&1
    }; then
        operation=skip
    else
        operation=--upgrade
    fi
elif [[ $mode == --missing-only ]] && kpackagetool6 --type "$type" --show "$id" >/dev/null 2>&1; then
    operation=skip
fi

if [[ $mode == --check ]]; then
    if [[ $operation == --upgrade ]]; then printf 'upgrade\n'; else printf 'ready\n'; fi
    exit 0
fi
if [[ $operation == skip ]]; then
    printf '%s\n' 'my- Launcher 已就绪。'
    exit 0
fi

require_stopped_shell() {
    if pgrep -u "$EUID" -x plasmashell >/dev/null; then
        printf '请先停止 Plasma Shell，以免升级时丢失启动器实例。参见 README.md。\n' >&2
        exit 1
    fi
}
if [[ $operation == --upgrade ]]; then require_stopped_shell; fi

command -v cmake >/dev/null || { printf '编译启动器模糊模块需要 CMake、C++ 编译器、Qt 6、Plasma 和 KWindowSystem 开发文件。\n' >&2; exit 1; }
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
package=$stage/$id
cp -a -- "$source_package" "$package"
cmake -S "$source_package/$blur_dir" -B "$stage/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$stage/build" --parallel
cmake --install "$stage/build" --prefix "$package/$blur_dir"

if [[ $operation == --install ]]; then
    kpackagetool6 --type "$type" --install "$package"
else
    require_stopped_shell
    mkdir -p -- "$state/my-plasma"
    backup=$(mktemp -d "$state/my-plasma/before-launcher-upgrade.XXXXXX")
    for file in plasma-org.kde.plasma.desktop-appletsrc plasmashellrc; do
        if [[ -f $config/$file ]]; then cp -- "$config/$file" "$backup/"; fi
    done
    mkdir -p -- "$backup/packages"
    cp -a -- "$installed" "$backup/packages/$id"
    printf '布局备份：%s\n' "$backup"
    if ! kpackagetool6 --type "$type" --upgrade "$package"; then
        if [[ -e $installed || -L $installed ]]; then mv -T -- "$installed" "$backup/failed-$id"; fi
        cp -a -- "$backup/packages/$id" "$installed"
        printf '启动器升级失败，已恢复原包。备份：%s\n' "$backup" >&2
        exit 1
    fi
fi
printf '%s\n' 'my- Launcher 已就绪。'