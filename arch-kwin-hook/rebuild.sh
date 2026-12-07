#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
umask 077

case ${1:-} in
    --stage-only) [[ $# -eq 1 ]] || exit 2 ;;
    '') [[ $# -eq 0 ]] || exit 2
        (( EUID == 0 )) || { printf '系统安装需要 root。\n' >&2; exit 1; } ;;
    *) exit 2 ;;
esac

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
work=$(mktemp -d)
pending=''
cleanup() {
    local status=$?
    if [[ -n $pending ]]; then rm -f -- "$pending"; fi
    rm -rf -- "$work"
    if (( status != 0 )); then printf 'KWin 特效更新失败，请查看上方错误。\n' >&2; fi
}
trap cleanup EXIT
unset QT_PLUGIN_PATH
version=$(sed -n 's/^#define KWIN_PLUGIN_VERSION_STRING "\([^"]*\)"$/\1/p' /usr/include/kwin/config-kwin.h)
[[ -n $version ]] || { printf '无法读取 Arch KWin SDK 接口版本。\n' >&2; exit 1; }
command -v qtplugininfo6 >/dev/null || { printf '缺少 qtplugininfo6（qt6-base）。\n' >&2; exit 1; }
stage=$work/stage

build() {
    local component=$1 install_component=$2
    shift 2
    cmake -S "$root/$component" -B "$work/$component" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF \
        -DKDE_INSTALL_PLUGINDIR=lib/qt6/plugins
    cmake --build "$work/$component" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}" --target "$@"
    cmake --install "$work/$component" --prefix "$stage" --component "$install_component"
}

# 两个特效及配置模块全部构建成功后，才开始替换系统文件。
build kos-bridge kwin_plugins kos_bridge kos_bridge_config
build ex-magiclamp kwin_ex_magiclamp ex-magiclamp ex-magiclamp-config
stage=$stage/lib/qt6/plugins
effects=(kwin/effects/plugins/kos_bridge.so kwin/effects/plugins/ex-magiclamp.so)
configs=(kwin/effects/configs/kos_bridge_config.so kwin/effects/configs/ex-magiclamp-config.so)
for plugin in "${effects[@]}"; do
    metadata=$(qtplugininfo6 -p iid "$stage/$plugin")
    read -r _ iid <<< "$metadata"
    if [[ $iid != "\"org.kde.kwin.EffectPluginFactory$version\"" ]]; then
        printf '%s 的插件接口与 KWin %s 不匹配：%s\n' "$plugin" "$version" "$metadata" >&2
        exit 1
    fi
done
for plugin in "${configs[@]}"; do
    [[ -s $stage/$plugin ]] || { printf '缺少配置模块：%s\n' "$plugin" >&2; exit 1; }
done
printf '已验证两个特效匹配 KWin %s。\n' "$version"
if [[ ${1:-} == --stage-only ]]; then exit 0; fi

plugin_dir=$(/usr/lib/qt6/bin/qtpaths --query QT_INSTALL_PLUGINS)
[[ $plugin_dir == /usr/* && -d $plugin_dir ]] || { printf '找不到系统 Qt 6 插件目录。\n' >&2; exit 1; }
for plugin in "${configs[@]}" "${effects[@]}"; do
    destination=$plugin_dir/$plugin
    if cmp -s -- "$stage/$plugin" "$destination"; then continue; fi
    install -d -m 755 -- "${destination%/*}"
    # 同目录替换，保留当前 KWin 进程映射的旧文件。
    pending=$(mktemp "${destination%/*}/.my-plasma-kwin.XXXXXX")
    install -m 755 -- "$stage/$plugin" "$pending"
    mv -fT -- "$pending" "$destination"
    pending=''
done
printf '新版特效已安装，下次登录时加载。\n'