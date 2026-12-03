#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 复用全量安装器，更新当前源码中的四个组件。
# Reuse the full installer to update the four components in this source tree.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
exec bash "$root/install_all_plugin.sh" "$@"