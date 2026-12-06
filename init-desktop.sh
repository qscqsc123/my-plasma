#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 套用默认主屏布局：补装缺少的 Plasma 小组件，备份后创建顶栏和 Dock。
# 安装或更新全部组件请用 install_all_plugin.sh；此脚本不编译 KWin 插件。
# Apply the default primary-screen layout: install missing Plasma widgets and create the top panel and Dock after backing up the layout.
# Use install_all_plugin.sh to install or update every component. This script does not build KWin plugins.
set -euo pipefail
umask 077

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
config=${XDG_CONFIG_HOME:-$HOME/.config}
state=${XDG_STATE_HOME:-$HOME/.local/state}
mode=apply
replace=false
with_kwin=false
backup=''

die() { printf '初始化停止：%s\n' "$*" >&2; exit 1; }
cleanup() {
    local status=$?
    if ((status != 0)) && [[ -n $backup ]]; then
        printf '备份保留于：%s（见 README.md 的「恢复初始化前的布局」）\n' "$backup" >&2
    fi
}
trap cleanup EXIT

for arg in "$@"; do
    case $arg in
        --check) mode=check ;;
        --replace-panels) replace=true ;;
        --with-kwin) with_kwin=true ;;
        -h|--help)
            printf '%s\n' '用法：bash init-desktop.sh [--check] [--replace-panels] [--with-kwin]' \
                '套用默认主屏布局，自动创建顶栏和 Dock。只安装或更新组件请用 bash install_all_plugin.sh。' \
                '  --check           只检查，不下载或修改布局配置' \
                '  --replace-panels  允许替换主屏已有面板（先备份）' \
                '  --with-kwin       启用已安装的 KOS Bridge、KOS 窗口装饰和神灯扩展'
            exit 0 ;;
        *) die "未知选项：$arg" ;;
    esac
done

[[ $EUID != 0 ]] || die '请在目标 Plasma 用户下运行，不要使用 sudo。'
[[ ${XDG_SESSION_TYPE:-} == wayland ]] || die '请从 Plasma Wayland 会话的终端运行。'
for tool in qdbus6 kpackagetool6; do command -v "$tool" >/dev/null || die "缺少 $tool"; done

evaluate() {
    local script_mode=$1
    qdbus6 org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript \
        "var myPlasmaMode = '$script_mode', myPlasmaReplacePanels = $replace;
$(<"$root/current-desktop.js")"
}

if $with_kwin; then
    command -v kwriteconfig6 >/dev/null || die '缺少 kwriteconfig6。'
    effects=$(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.listOfEffects) || die '无法查询 KWin 特效。'
    grep -Fxq kos_bridge <<<"$effects" || die 'KWin 没有识别 kos_bridge，请按 kos-bridge/README.md 安装并重新登录。'
    grep -Fxq ex-magiclamp <<<"$effects" || die 'KWin 没有识别 ex-magiclamp，请按 ex-magiclamp/README.md 安装并重新登录。'
    plugin_dir=''
    for tool in qtpaths6 /usr/lib/qt6/bin/qtpaths6 /usr/lib64/qt6/bin/qtpaths6; do
        if command -v "$tool" >/dev/null; then plugin_dir=$("$tool" --query QT_INSTALL_PLUGINS); break; fi
    done
    decoration=false
    IFS=: read -r -a plugin_dirs <<<"${QT_PLUGIN_PATH:-}:$plugin_dir"
    for dir in "${plugin_dirs[@]}"; do
        if [[ -n $dir && -f $dir/org.kde.kdecoration3/kos_decoration.so ]]; then decoration=true; break; fi
    done
    $decoration || die '未找到 kos_decoration.so，请按 kos-decoration/README.md 安装。'
fi

preview=$(evaluate check) || die '无法连接目标 Plasma Shell。'
grep -Fxq MY_PLASMA_CHECK <<<"$preview" || die "$preview"
printf '%s\n' "$preview" | sed '/^MY_PLASMA_[A-Z_]*$/d'
if [[ $mode == check ]]; then
    kpackagetool6 --type Plasma/Applet --show TahoeLauncher >/dev/null 2>&1 \
        || printf '%s\n' 'my- Launcher 缺失，正式初始化时会从 my-launcher 目录安装。'
    if grep -Fxq MY_PLASMA_NEEDS_REPLACE <<<"$preview"; then
        printf '%s\n' '本次只检查；要替换主屏面板，正式初始化请加 --replace-panels。'
    fi
    $with_kwin && printf '%s\n' 'KOS Bridge、KOS 窗口装饰和神灯扩展可用。'
    exit 0
fi
if grep -Fxq MY_PLASMA_NEEDS_REPLACE <<<"$preview"; then
    die '主屏已有面板，需要显式加 --replace-panels。'
fi

# 记录初始化前存在的文件；对于新账户，备份中没有的文件回滚时应移除。
# Record which files existed before initialization. For a new account, rollback removes files absent from the backup.
mkdir -p -- "$state/my-plasma"
backup=$(mktemp -d "$state/my-plasma/before-init.XXXXXX")
for file in plasma-org.kde.plasma.desktop-appletsrc plasmashellrc kwinrc; do
    if [[ -f $config/$file ]]; then
        mkdir -p -- "$backup/$(dirname -- "$file")"
        cp -- "$config/$file" "$backup/$file"
    fi
done
printf '%s\n' "$with_kwin" > "$backup/window-appearance-managed"
printf '备份：%s\n' "$backup"

install_package() {
    local type=$1 id=$2 source=$3
    if ! kpackagetool6 --type "$type" --show "$id" >/dev/null 2>&1; then
        kpackagetool6 --type "$type" --install "$source"
    fi
}
bash "$root/my-launcher/install.sh" --missing-only
bash "$root/dock/install.sh" --missing-only
for source in "$root"/panel-style/plasmoids/*; do
    install_package Plasma/Applet "${source##*/}" "$source"
done

result=$(evaluate apply) || die '应用布局时 Plasma Shell 调用失败。'
# Shell 启动后的前 20 秒可能仍使用旧包列表。这个状态是在创建任何面板前返回的。
# Plasma Shell may use its old package list for the first 20 seconds after startup. It returns this status before creating any panels.
if grep -Fxq MY_PLASMA_WAITING <<<"$result"; then
    printf '%s\n' '等待 Plasma 刷新刚安装的小组件列表（最多 24 秒）……'
    deadline=$((SECONDS + 24))
    while ((SECONDS < deadline)) && grep -Fxq MY_PLASMA_WAITING <<<"$result"; do
        sleep 2
        result=$(evaluate apply) || die '应用布局时 Plasma Shell 调用失败。'
    done
fi
printf '%s\n' "$result" | sed '/^MY_PLASMA_[A-Z_]*$/d'
if grep -Fxq MY_PLASMA_WAITING <<<"$result"; then
    die '原有面板未删除。请检查缺失组件，或重新登录后再运行。'
fi
grep -Eq '^MY_PLASMA_(APPLIED|UNCHANGED)$' <<<"$result" || die '布局未应用。'

if $with_kwin; then
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key library kos_decoration
    kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme kos-decoration
    kwriteconfig6 --file kwinrc --group Plugins --key kos_bridgeEnabled --type bool true
    # 桌面特效界面会处理最小化动画的互斥，直接改配置时要同步关闭其他选项。
    for effect in magiclamp scale squash my_plasma_magiclamp my_plasma_magiclamp_ex; do
        if grep -Fxq "$effect" <<<"$effects"; then
            kwriteconfig6 --notify --file kwinrc --group Plugins --key "${effect}Enabled" --type bool false
        fi
    done
    kwriteconfig6 --notify --file kwinrc --group Plugins --key ex-magiclampEnabled --type bool true
    qdbus6 org.kde.KWin /KWin org.kde.KWin.reconfigure
    if [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded kos_bridge) == true ]]; then
        qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.reconfigureEffect kos_bridge
        printf '%s\n' 'KOS Bridge 已加载，窗口装饰已设为 kos-decoration。'
    else
        printf '%s\n' 'KOS 设置已保存；请重新登录后检查 KOS Bridge 是否加载。' >&2
    fi
    if [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded ex-magiclamp) == true ]]; then
        printf '%s\n' 'ex-magiclamp（神灯扩展）已加载。'
    else
        printf '%s\n' '神灯扩展设置已保存。若尚未生效，请重新登录。'
    fi
fi