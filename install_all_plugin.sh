#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 安装或更新当前源码中的所有组件，保留现有桌面布局。
# Install or update every component in this source tree while preserving the existing desktop layout.
set -euo pipefail
umask 077

case ${1:-} in
    -h|--help)
        printf '%s\n' '用法：bash install_all_plugin.sh' \
            '安装或更新 Dock、my- Launcher、原生面板样式、KOS Bridge、KOS 窗口装饰和神灯扩展。' \
            '需要升级 Plasma 小组件时，自动短暂停止并恢复受 systemd 管理的 Plasma Shell。' \
            'Arch Linux 缺少编译依赖时会先通过 sudo 补装。安装 KWin 插件也需要 sudo。' \
            'Arch Linux 会一并安装或更新 KWin 的 pacman 升级钩子。' \
            'KWin 插件更新在重新登录后生效。'
        exit 0 ;;
    '') [[ $# -eq 0 ]] || exit 2 ;;
    *) printf '未知参数：%s\n' "$1" >&2; exit 2 ;;
esac

die() { printf '安装停止：%s\n' "$*" >&2; exit 1; }
(( EUID != 0 )) || die '请使用当前桌面用户运行，整条命令不要加 sudo。'

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
state=${XDG_STATE_HOME:-$HOME/.local/state}/my-plasma
shell_service=plasma-plasmashell.service
plasma_components=(my-launcher dock panel-style)
kwin_components=(kos-bridge kos-decoration ex-magiclamp)
arch_linux=false
if [[ -f /etc/arch-release ]] && command -v pacman >/dev/null; then
    arch_linux=true
    for file in install.sh rebuild.sh 90-my-plasma-kwin.hook; do
        [[ -f $root/arch-kwin-hook/$file ]] || die "缺少 arch-kwin-hook/$file，请复制完整项目。"
    done
    command -v sudo >/dev/null || die '安装或更新 KWin 升级钩子需要 sudo。'
fi
for component in "${plasma_components[@]}" "${kwin_components[@]}"; do
    [[ -f $root/$component/install.sh ]] || die "缺少 $component/install.sh，请复制完整项目。"
done
for tool in pgrep flock; do
    command -v "$tool" >/dev/null || die "缺少 $tool。"
done

# 防止误开两个一键安装器，同时停启 Shell 或写同一套构建目录。
# Prevent concurrent installer runs from restarting Plasma Shell or writing to the same build directories.
mkdir -p -- "$state"
exec 9>"$state/install_all_plugin.lock"
flock -n 9 || die '已有一键安装在运行。'

restore_shell=false
cleanup() {
    local status=$?
    if $restore_shell; then
        printf '正在恢复 Plasma Shell…\n'
        if ! systemctl --user start "$shell_service"; then
            printf '无法启动 Plasma Shell，请检查 systemctl --user status %s。\n' "$shell_service" >&2
            status=1
        fi
    fi
    exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

plan_plasma() {
    needs_shell_stop=false
    local component plan shell_pids main_pid
    for component in "${plasma_components[@]}"; do
        plan=$(bash "$root/$component/install.sh" --check) || die "无法检查 $component。"
        case $plan in
            upgrade) needs_shell_stop=true ;;
            ready) ;;
            *) die "$component 返回了无法识别的安装状态。" ;;
        esac
    done
    # 新装和相同版本可在 Shell 运行时处理。只有需要卸载旧包才暂停。
    # Handle fresh installs and identical versions while Plasma Shell is running. Stop it only when removing an old package.
    if $needs_shell_stop && shell_pids=$(pgrep -u "$EUID" -x plasmashell); then
        main_pid=$(systemctl --user show --property=MainPID --value "$shell_service" 2>/dev/null) \
            || die '无法自动停止 Plasma Shell。请先手动停止它，然后重跑安装。'
        [[ $main_pid == "$shell_pids" ]] \
            || die '检测到其他方式启动的 Plasma Shell。请先手动停止它，然后重跑安装。'
    else
        needs_shell_stop=false
    fi
}

plan_plasma

# Arch 的运行包与编译依赖分开。先让 pacman 检查已满足的包，也接受提供相同依赖的替代包。
# 显式提供开发环境时交给 CMake 查找，方便从独立 SDK 编译。
# Arch separates runtime packages from build dependencies. Ask pacman which dependencies are already satisfied, including by alternative providers.
# When a development environment is specified explicitly, let CMake find the dependencies so an independent SDK can be used.
if $arch_linux && [[ -z ${CMAKE_PREFIX_PATH:-}${ECM_DIR:-}${VULKAN_SDK:-} ]]; then
    arch_deps=(base-devel cmake ninja extra-cmake-modules vulkan-headers kwin kdecoration
               qt6-base qt6-declarative libplasma kwayland kwindowsystem kconfig kcoreaddons kcmutils wayland libepoxy libdrm libxcb)
    missing=$(pacman -T "${arch_deps[@]}") || [[ $? -eq 127 ]] || die '无法检查 Arch Linux 编译依赖。'
    if [[ -n $missing ]]; then
        command -v sudo >/dev/null || die '补装 Arch Linux 编译依赖需要 sudo。'
        mapfile -t missing_packages <<<"$missing"
        printf '\n缺少编译依赖：%s\n' "${missing_packages[*]}"
        sudo pacman -S --needed -- "${missing_packages[@]}" \
            || die '编译依赖未装好，组件尚未更新。请根据上方 pacman 提示处理后重试。'
        pacman -T "${arch_deps[@]}" \
            || die '仍有缺失的编译依赖，组件尚未更新。'
    fi
fi

# 所有 KWin 插件都编译成功后才开始更新，避免缺开发包时只更新一部分。
# Stage all KWin plugins before installing any of them so missing build dependencies cannot cause a partial update.
for component in "${kwin_components[@]}"; do
    printf '\n正在编译 %s…\n' "$component"
    bash "$root/$component/install.sh" --stage-only \
        || die "$component 编译失败，组件尚未更新。请检查上方错误和 $component/README.md 的编译依赖。"
done
for component in "${kwin_components[@]}"; do
    printf '\n正在安装 %s…\n' "$component"
    bash "$root/$component/install.sh" --install-staged
done

# 编译和 sudo 期间会话可能变化，停 Shell 前重新检查。安装器还会自行复查并备份。
# The session may change during the build or sudo. Check it again before stopping Plasma Shell. The installers also recheck and back up the layout.
plan_plasma
if $needs_shell_stop; then
    printf '\n正在短暂停止 Plasma Shell，升级后会自动恢复…\n'
    restore_shell=true
    systemctl --user stop "$shell_service"
    if pgrep -u "$EUID" -x plasmashell >/dev/null; then
        die 'Plasma Shell 仍在运行，已取消小组件升级。'
    fi
fi
for component in "${plasma_components[@]}"; do
    printf '\n正在安装 %s…\n' "$component"
    bash "$root/$component/install.sh"
done
if $restore_shell; then
    systemctl --user start "$shell_service"
    restore_shell=false
fi

if $arch_linux; then
    printf '\n正在安装或更新 KWin 升级钩子…\n'
    sudo /usr/bin/bash "$root/arch-kwin-hook/install.sh" \
        || die '组件已安装，但 KWin 升级钩子更新失败。请查看上方错误。'
fi

printf '\n%d 个组件已就绪。KWin 插件更新请注销并重新登录后使用。\n' \
    "$(( ${#plasma_components[@]} + ${#kwin_components[@]} ))"