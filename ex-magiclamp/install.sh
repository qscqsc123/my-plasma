#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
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
effect=ex-magiclamp
legacy_effects=(my_plasma_magiclamp_ex my_plasma_magiclamp)
plugin=kwin/effects/plugins/$effect.so
config_plugin=kwin/effects/configs/$effect-config.so
stage_dir=$root/.stage/lib/qt6/plugins
plugins=("$config_plugin" "$plugin")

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
    cmake --build "$root/.build" --target "$effect" "$effect-config"
    cmake --install "$root/.build" --prefix "$root/.stage" --component kwin_ex_magiclamp
fi
for file in "${plugins[@]}"; do
    [[ -f $stage_dir/$file ]] || { printf '找不到编译产物 %s，请先运行 bash install.sh --stage-only。\n' "$file" >&2; exit 1; }
done
if [[ ${1:-} == --stage-only ]]; then
    printf '已编译：%s\n' "${plugins[@]/#/$stage_dir/}"
    exit 0
fi

destination=$plugin_dir/$plugin
legacy_plugins=()
for legacy_effect in "${legacy_effects[@]}"; do
    legacy=${destination%/*}/$legacy_effect.so
    if [[ -e $legacy || -L $legacy ]]; then
        legacy_plugins+=("$legacy")
    fi
done
if (( ${#legacy_plugins[@]} > 0 )) || ! cmp -s -- "$stage_dir/$plugin" "$destination" \
    || ! cmp -s -- "$stage_dir/$config_plugin" "$plugin_dir/$config_plugin"; then
    command -v sudo >/dev/null || { printf '系统安装需要 sudo。\n' >&2; exit 1; }
    # 同目录替换可保留 KWin 正在使用的旧文件内容。旧 ID 的插件移出特效列表供回退。
    sudo bash -euc '
        install_plugin() (
            if cmp -s -- "$1" "$2"; then return; fi
            local plugin_directory=${2%/*}
            install -d -- "$plugin_directory"
            pending=$(mktemp "$plugin_directory/.ex-magiclamp.XXXXXX")
            cleanup() { rm -f -- "$pending"; }
            trap cleanup EXIT
            install -m 755 -- "$1" "$pending"
            mv -fT -- "$pending" "$2"
        )
        install_plugin "$1/$3" "$2/$3"
        install_plugin "$1/$4" "$2/$4"
        shift 4
        for legacy in "$@"; do
            if [[ -e $legacy || -L $legacy ]]; then
                name=${legacy##*/}
                previous=$(mktemp "${legacy%/*}/.${name%.so}.previous.XXXXXX")
                mv -fT -- "$legacy" "$previous"
                printf "旧名插件已归档至 %s\n" "$previous"
            fi
        done
    ' bash "$stage_dir" "$plugin_dir" "$config_plugin" "$plugin" "${legacy_plugins[@]}"
fi

# 只在新 ID 还没有配置时继承旧设置，等重新登录后由 KWin 读取。
if command -v kreadconfig6 >/dev/null && command -v kwriteconfig6 >/dev/null; then
    enabled=$(kreadconfig6 --file kwinrc --group Plugins --key "${effect}Enabled")
    if [[ -z $enabled ]]; then
        for legacy_effect in "${legacy_effects[@]}"; do
            previous_enabled=$(kreadconfig6 --file kwinrc --group Plugins --key "${legacy_effect}Enabled")
            if [[ $previous_enabled == true || $previous_enabled == false ]]; then
                kwriteconfig6 --file kwinrc --group Plugins --key "${effect}Enabled" --type bool "$previous_enabled"
                break
            fi
        done
    fi
fi
printf 'ex-magiclamp 已安装。注销并重新登录后，在「系统设置 → 桌面特效」选择「ex-magiclamp（神灯扩展）」。\n'