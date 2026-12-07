#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 把源码快照装进 root 管理的目录，供 pacman 使用。
set -euo pipefail
umask 022
export PATH=/usr/bin

[[ $# -eq 0 ]] || { printf '用法：sudo bash arch-kwin-hook/install.sh\n' >&2; exit 2; }
(( EUID == 0 )) || { printf '请运行 sudo bash arch-kwin-hook/install.sh。\n' >&2; exit 1; }
[[ -f /etc/arch-release ]] || { printf '此钩子面向 Arch Linux。\n' >&2; exit 1; }
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
base=/usr/local/lib/my-plasma-kwin-hook
hooks=/etc/pacman.d/hooks
hook=90-my-plasma-kwin.hook

install -d -m 755 -- "$base" "$hooks"
exec 9>"$base/lock"
flock 9
snapshot=$(mktemp -d "$base/source.XXXXXX")
trap 'rm -rf -- "$snapshot"' EXIT
tar -C "$root" --exclude=.build --exclude=.stage -cf - kos-bridge ex-magiclamp \
    | tar -C "$snapshot" --no-same-owner --no-same-permissions -xf -
if [[ -n $(find "$snapshot" ! -type f ! -type d -print -quit) ]]; then
    printf '源码快照只允许普通文件和目录。\n' >&2
    exit 1
fi
chmod -R go-w -- "$snapshot"
install -D -m 644 -- "$root/arch-kwin-hook/rebuild.sh" "$snapshot/arch-kwin-hook/rebuild.sh"
install -m 644 -- "$root/arch-kwin-hook/$hook" "$snapshot/$hook"

# 原子切换快照，运行中的钩子与快照更新共用一把锁。
previous=$(readlink -- "$base/current" || true)
ln -s -- "${snapshot##*/}" "$snapshot/current"
mv -fT -- "$snapshot/current" "$base/current"
trap - EXIT
install -m 644 -- "$snapshot/$hook" "$hooks/$hook"
if [[ $previous == source.* && $previous != */* && $previous != "${snapshot##*/}" ]]; then
    rm -rf -- "$base/$previous"
fi
printf 'KWin 升级钩子已启用。仅在下次 pacman 升级 KWin 时重编并安装两个特效。\n'