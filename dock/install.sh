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

case ${1:-} in
    -h|--help) printf '用法：bash install.sh [--check]（不需要 sudo；升级前先停止 Plasma Shell）\n'; exit 0 ;;
    --check) [[ $# -eq 1 ]] || exit 2 ;;
    '') [[ $# -eq 0 ]] || exit 2 ;;
    *) printf '未知参数：%s\n' "$1" >&2; exit 2 ;;
esac
if ((EUID == 0)); then printf '请以桌面用户运行，不要使用 sudo。\n' >&2; exit 1; fi
command -v kpackagetool6 >/dev/null || { printf '找不到 kpackagetool6，请先安装 KDE Plasma 6。\n' >&2; exit 1; }
packages=("$root"/plasmoids/* "$root"/layout-templates/*)
(( ${#packages[@]} > 0 )) || { printf '找不到安装文件，请复制完整的 Dock 目录。\n' >&2; exit 1; }
operations=()
types=()
upgrade=false
for src in "${packages[@]}"; do
    relative=${src#"$root/"}
    id=${relative##*/}
    [[ -f $src/metadata.json ]] || { printf '缺少包清单：%s\n' "$src" >&2; exit 1; }
    case $relative in
        plasmoids/*) type=Plasma/Applet ;;
        layout-templates/*) type=Plasma/LayoutTemplate ;;
    esac
    operation=--install
    if [[ -e $data/$relative || -L $data/$relative ]]; then
        # 应用商店装的 Tahoe 只有运行文件，仓库还有文档和打包资料。
        # Tahoe installed from the app store contains only runtime files. The repository also includes documentation and packaging materials.
        if diff -qr -- "$src" "$data/$relative" >/dev/null 2>&1 \
            || { [[ $id == TahoeLauncher ]] \
                && cmp -s -- "$src/metadata.json" "$data/$relative/metadata.json" \
                && diff -qr -- "$src/contents" "$data/$relative/contents" >/dev/null 2>&1; }; then
            operation=skip
        else
            operation=--upgrade
            upgrade=true
        fi
    fi
    operations+=("$operation")
    types+=("$type")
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

for i in "${!packages[@]}"; do
    src=${packages[i]}
    type=${types[i]}
    case ${operations[i]} in
        --install) kpackagetool6 --type "$type" --install "$src" ;;
        --upgrade)
            relative=${src#"$root/"}
            previous=$backup/packages/$relative
            mkdir -p -- "$(dirname -- "$previous")"
            cp -a -- "$data/$relative" "$previous"
            if ! kpackagetool6 --type "$type" --upgrade "$src"; then
                # --upgrade 可能已移除旧包。把失败产物移到备份后恢复原包。
                # --upgrade may have removed the old package. Move the failed installation into the backup before restoring the original package.
                if [[ -e $data/$relative || -L $data/$relative ]]; then
                    failed=$backup/failed/$relative
                    mkdir -p -- "$(dirname -- "$failed")"
                    mv -T -- "$data/$relative" "$failed"
                fi
                cp -a -- "$previous" "$data/$relative"
                printf '升级失败，已恢复 %s。备份：%s\n' "$relative" "$backup" >&2
                exit 1
            fi ;;
    esac
done
printf '%s\n' '组件已就绪；安装器不会替换或新建面板。'