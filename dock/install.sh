#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 安装本目录的 Dock 组件，升级前保护现有布局。
# Install the Dock components in this directory and protect the existing layout before upgrading.
set -euo pipefail
umask 077
shopt -s nullglob
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}/plasma
config=${XDG_CONFIG_HOME:-$HOME/.config}
state=${XDG_STATE_HOME:-$HOME/.local/state}
blur_dir=contents/ui/blur
blur_plugin=libdockregionplugin.so

case ${1:-} in
    -h|--help) printf '用法：bash install.sh [--check | --missing-only]（不需要 sudo；升级前先停止 Plasma Shell）\n'; exit 0 ;;
    --check|--missing-only) [[ $# -eq 1 ]] || exit 2 ;;
    '') [[ $# -eq 0 ]] || exit 2 ;;
    *) printf '未知参数：%s\n' "$1" >&2; exit 2 ;;
esac
if ((EUID == 0)); then printf '请以桌面用户运行，不要使用 sudo。\n' >&2; exit 1; fi
command -v kpackagetool6 >/dev/null || { printf '找不到 kpackagetool6，请先安装 KDE Plasma 6。\n' >&2; exit 1; }
packages=("$root"/plasmoids/* "$root"/layout-templates/*)
(( ${#packages[@]} > 0 )) || { printf '找不到安装文件，请复制完整的 Dock 目录。\n' >&2; exit 1; }

installed_package_matches() {
    local src=$1 installed=$2
    if [[ -f $src/$blur_dir/CMakeLists.txt ]]; then
        [[ -f $installed/$blur_dir/$blur_plugin ]] \
            && diff -qr --exclude="$blur_plugin" -- "$src" "$installed" >/dev/null 2>&1
    else
        diff -qr -- "$src" "$installed" >/dev/null 2>&1
    fi
}

operations=()
types=()
installed_paths=()
upgrade=false
for src in "${packages[@]}"; do
    relative=${src#"$root/"}
    id=${relative##*/}
    [[ -f $src/metadata.json ]] || { printf '缺少包清单：%s\n' "$src" >&2; exit 1; }
    case $relative in
        # 源码目录使用短名，保留 metadata.json 中的 ID 以兼容已保存的面板。
        plasmoids/dock-applet)
            type=Plasma/Applet
            id=org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd ;;
        plasmoids/dock-panel)
            type=Plasma/Applet
            id=org.plasma_desktop.dockcontainment ;;
        plasmoids/*) type=Plasma/Applet ;;
        layout-templates/*) type=Plasma/LayoutTemplate ;;
    esac
    installed_path=${relative%/*}/$id
    operation=--install
    if [[ ${1:-} == --missing-only ]] && kpackagetool6 --type "$type" --show "$id" >/dev/null 2>&1; then
        operation=skip
    elif [[ -e $data/$installed_path || -L $data/$installed_path ]]; then
        if [[ ${1:-} == --missing-only ]] || installed_package_matches "$src" "$data/$installed_path"; then
            operation=skip
        else
            operation=--upgrade
            upgrade=true
        fi
    fi
    operations+=("$operation")
    types+=("$type")
    installed_paths+=("$installed_path")
done

if [[ ${1:-} == --check ]]; then
    if $upgrade; then printf 'upgrade\n'; else printf 'ready\n'; fi
    exit 0
fi

if $upgrade; then
    if pgrep -u "$EUID" -x plasmashell >/dev/null; then
        printf '%s\n' '检测到需要升级的组件。为避免丢失面板实例，请先停止 Plasma Shell，再运行此安装器。参见 README.md。' >&2
        exit 1
    fi
    mkdir -p -- "$state/my-plasma"
    backup=$(mktemp -d "$state/my-plasma/before-component-upgrade.XXXXXX")
    for file in plasma-org.kde.plasma.desktop-appletsrc plasmashellrc; do
        if [[ -f $config/$file ]]; then cp -- "$config/$file" "$backup/"; fi
    done
    printf '布局备份：%s\n' "$backup"
fi

stage=''
trap 'if [[ -n $stage ]]; then rm -rf -- "$stage"; fi' EXIT
# 先编译所有需要更新的模块，再替换已安装的包。
# Build the modules before replacing any installed packages.
for i in "${!packages[@]}"; do
    src=${packages[i]}
    if [[ ${operations[i]} != skip && -f $src/$blur_dir/CMakeLists.txt ]]; then
        command -v cmake >/dev/null || { printf '%s\n' '编译 Dock 原生模块需要 CMake、C++ 编译器、Qt 6、PlasmaQuick 和 KWayland 开发文件。' >&2; exit 1; }
        if [[ -z $stage ]]; then stage=$(mktemp -d); fi
        staged_package=$stage/${src#"$root/"}
        build=$stage/build/${src##*/}
        mkdir -p -- "$(dirname -- "$staged_package")"
        cp -a -- "$src" "$staged_package"
        cmake -S "$src/$blur_dir" -B "$build" -DCMAKE_BUILD_TYPE=Release
        cmake --build "$build" --parallel
        cmake --install "$build" --prefix "$staged_package/$blur_dir"
    fi
done

for i in "${!packages[@]}"; do
    src=${packages[i]}
    type=${types[i]}
    relative=${src#"$root/"}
    if [[ -n $stage && -d $stage/$relative ]]; then src=$stage/$relative; fi
    installed_path=${installed_paths[i]}
    case ${operations[i]} in
        --install) kpackagetool6 --type "$type" --install "$src" ;;
        --upgrade)
            previous=$backup/packages/$installed_path
            mkdir -p -- "$(dirname -- "$previous")"
            cp -a -- "$data/$installed_path" "$previous"
            if ! kpackagetool6 --type "$type" --upgrade "$src"; then
                # --upgrade 可能已移除旧包。把失败产物移到备份后恢复原包。
                # --upgrade may have removed the old package. Move the failed installation into the backup before restoring the original package.
                if [[ -e $data/$installed_path || -L $data/$installed_path ]]; then
                    failed=$backup/failed/$installed_path
                    mkdir -p -- "$(dirname -- "$failed")"
                    mv -T -- "$data/$installed_path" "$failed"
                fi
                cp -a -- "$previous" "$data/$installed_path"
                printf '升级失败，已恢复 %s。备份：%s\n' "$installed_path" "$backup" >&2
                exit 1
            fi ;;
    esac
done
printf '%s\n' '组件已就绪；安装器不会替换或新建面板。'