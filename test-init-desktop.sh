#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# 在独立 D-Bus、虚拟显示器和临时 XDG 目录下验证；不接触实际桌面。
# Test on a separate D-Bus session with a virtual display and temporary XDG directories to leave the live desktop untouched.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)

if [[ ${1:-} != --sandbox ]]; then
    sandbox=$(mktemp -d)
    printf '隔离测试目录（含日志）：%s\n' "$sandbox"
    mkdir -m 700 "$sandbox"/{home,config,data,state,cache,runtime}
    exec env -u DBUS_SESSION_BUS_ADDRESS -u DISPLAY -u WAYLAND_SOCKET \
        HOME="$sandbox/home" XDG_CONFIG_HOME="$sandbox/config" XDG_DATA_HOME="$sandbox/data" \
        XDG_STATE_HOME="$sandbox/state" XDG_CACHE_HOME="$sandbox/cache" XDG_RUNTIME_DIR="$sandbox/runtime" \
        XDG_CONFIG_DIRS=/etc/xdg XDG_DATA_DIRS=/usr/local/share:/usr/share XDG_SESSION_TYPE=wayland \
        QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY=my-plasma-test LIBGL_ALWAYS_SOFTWARE=1 \
        dbus-run-session -- bash "$root/test-init-desktop.sh" --sandbox "$sandbox" "$@"
fi

sandbox=$2
shift 2
[[ $XDG_RUNTIME_DIR == "$sandbox/runtime" && $XDG_CONFIG_HOME == "$sandbox/config" ]]

# 可选：用可分发目录测试各自安装；分别检查安装器没有写入另一组件。
# Optionally test each install from its distributable directory and verify that neither installer writes the other component.
if [[ ${1:-} == --components ]]; then
    shift
    bash "$root/dock/install.sh"
    [[ ! -e $XDG_DATA_HOME/plasma/plasmoids/org.plasma_desktop.panelstyle ]]
    panel_only=$sandbox/panel-style-only
    XDG_DATA_HOME="$panel_only" bash "$root/panel-style/install.sh"
    [[ -f $panel_only/plasma/plasmoids/org.plasma_desktop.panelstyle/metadata.json ]]
    [[ ! -e $panel_only/plasma/layout-templates && ! -e $panel_only/plasma/plasmoids/TahoeLauncher ]]
    bash "$root/panel-style/install.sh"
fi

kwin_wayland --virtual --socket "$WAYLAND_DISPLAY" --width 1280 --height 800 >"$sandbox/kwin.log" 2>&1 &
kwin=$!
shell=''
stop_session() {
    if [[ -n $shell ]]; then kill "$shell" 2>/dev/null || true; fi
    kill "$kwin" 2>/dev/null || true
}
trap stop_session EXIT
gdbus wait --session --timeout 25 org.kde.KWin
plasmashell >"$sandbox/plasmashell.log" 2>&1 &
shell=$!
gdbus wait --session --timeout 25 org.kde.plasmashell

evaluate() { qdbus6 org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript "$1"; }
# 即使发行版不给新帐号创建面板，也用一条普通面板测试替换保护。
# Use a regular panel to test replacement protection even if the distribution creates no panels for a new account.
before=$(evaluate 'if (!panels().length) { var p = new Panel; p.location = "bottom"; } print(panels().length);')
[[ $before =~ ^[1-9][0-9]*$ ]]
bash "$root/init-desktop.sh" --check "$@"
if bash "$root/init-desktop.sh" "$@"; then
    printf '没有 --replace-panels，却替换了原面板。\n' >&2; exit 1
fi
[[ $(evaluate 'print(panels().length);') == "$before" ]]
bash "$root/init-desktop.sh" --replace-panels "$@"

inspect='print(JSON.stringify(panels().map(function (p) {
    return [p.id, p.screen, p.location, p.height, p.alignment, p.lengthMode, p.floating, p.hiding,
        p.widgets().sort(function (a,b) { return a.index-b.index; }).map(function (w) { return w.type; })];
})));'
layout=$(evaluate "$inspect")
bash "$root/init-desktop.sh" "$@"
[[ $(evaluate "$inspect") == "$layout" ]]

# 重启 Shell，确认保存的顺序和面板属性不只在当前进程内有效。
# Restart Plasma Shell to verify that the saved order and panel properties persist across processes.
kill "$shell"
wait "$shell" || true
plasmashell >>"$sandbox/plasmashell.log" 2>&1 &
shell=$!
gdbus wait --session --timeout 25 org.kde.plasmashell
restarted=$(evaluate "$inspect")
if [[ $restarted != "$layout" ]]; then
    printf '重启前：%s\n重启后：%s\n' "$layout" "$restarted" >&2
    exit 1
fi
printf '%s\n' "$layout"
python3 - "$layout" "$XDG_CONFIG_HOME/plasma-org.kde.plasma.desktop-appletsrc" "$XDG_DATA_HOME" <<'PY'
from configparser import ConfigParser
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

panels = {panel[2]: panel for panel in json.loads(sys.argv[1])}
assert set(panels) == {"top", "bottom"}, panels
top, dock = panels["top"], panels["bottom"]
assert top[1:8] == [0, "top", 28, "left", "fill", False, "none"], top
assert dock[1:8] == [0, "bottom", 100, "center", "fit", True, "dodgewindows"], dock
assert top[8] == [
    "org.kde.plasma.kickoff", "org.kde.plasma.pager", "org.kde.plasma.icontasks",
    "org.kde.plasma.marginsseparator", "org.kde.plasma.systemtray", "org.kde.plasma.digitalclock",
    "org.kde.plasma.showdesktop", "org.plasma_desktop.panelstyle",
], top
assert dock[8] == ["TahoeLauncher", "org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd", "org.kde.plasma.trash"], dock

config = ConfigParser(interpolation=None)
assert config.read(sys.argv[2])

def applet_group(panel_id, plugin_id):
    order = config[f"Containments][{panel_id}][General"]["AppletOrder"].split(";")
    return next(group for applet_id in order
                if config[group := f"Containments][{panel_id}][Applets][{applet_id}"]["plugin"] == plugin_id)

tray = applet_group(top[0], "org.kde.plasma.systemtray")
style = applet_group(top[0], "org.plasma_desktop.panelstyle")
dock_applet = applet_group(dock[0], dock[8][1])
tray_id = tray.rsplit("[", 1)[-1]
hidden = config[f"{tray}][General"]["hiddenItems"].split(",")
assert "org.kde.plasma.bluetooth" in hidden, hidden
appearance = config[f"{style}][Configuration][General"]
assert appearance.getint("backgroundOpacity") == 38
assert json.loads(appearance["trayCollectionOrder"])[tray_id]["collection"][0] == "org.kde.plasma.notifications"
dock_config = config[f"{dock_applet}][Configuration][General"]
launchers = (
    "applications:systemsettings.desktop,preferred://filemanager,applications:wechat.desktop,"
    "applications:qq.desktop,preferred://browser,applications:vscode-agents.desktop,"
    "applications:com.microsoft.VSCode.desktop,applications:steam.desktop"
)
assert dock_config["launchers"] == launchers, dock_config["launchers"]
assert dock_config["containerBackgroundType"] == "LiquidGlass"

plasmoids = Path(sys.argv[3]) / "plasma/plasmoids"
dock_contents = plasmoids / dock[8][1] / "contents"
assert (dock_contents / "ui/blur/libdockregionplugin.so").is_file()
schema = dock_contents / "config/main.xml"
entries = {entry.attrib["name"]: entry for entry in ET.parse(schema).findall(".//{*}entry")}
defaults = {name: entry.findtext("{*}default") for name, entry in entries.items()}
assert defaults["launchers"] == launchers
for key, value in {"iconSize": "44", "iconSpacing": "2", "verticalPadding": "2",
                   "containerBackgroundColor": "#ffffff", "containerBorderColor": "#ffffff",
                   "showUnpinnedApps": "false"}.items():
    assert defaults[key] == value, (key, defaults[key])
background = entries["containerBackgroundType"]
assert background.findall("{*}choices/{*}choice")[int(defaults["containerBackgroundType"])].attrib["name"] == "LiquidGlass"
panel_schema = plasmoids / "org.plasma_desktop.panelstyle/contents/config/main.xml"
panel_defaults = {entry.attrib["name"]: entry.findtext("{*}default")
                  for entry in ET.parse(panel_schema).findall(".//{*}entry")}
for key in ("liquidGlassBlur", "liquidGlassHighlight", "liquidGlassEdge"):
    assert defaults[key] == panel_defaults[key], (key, defaults[key], panel_defaults[key])
PY

if [[ ${1:-} == --with-kwin ]]; then
    # Bridge 从插件本体读取默认规则，初始化无需创建个人配置。
    # Bridge reads its default rules from the plugin itself, so initialization needs no per-user configuration file.
    [[ ! -e $XDG_CONFIG_HOME/kos/window-buttons.json ]]
    [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded kos_bridge) == true ]]
fi

# 「添加面板」入口独立于初始化脚本，也必须能加载隐藏的 Dock 应用区。
# The Add Panel entry works independently of initialization and must also load the hidden Dock applet.
template=$(evaluate '
    var existing = panels().map(function (p) { return p.id; });
    loadTemplate("org.plasma_desktop.dockpanel");
    var added = panels().filter(function (p) { return existing.indexOf(p.id) === -1; });
    print(JSON.stringify(added.map(function (p) {
        return [p.type, p.location, p.alignment, p.lengthMode, p.height, p.floating, p.hiding,
            p.widgets().sort(function (a, b) { return a.index - b.index; }).map(function (w) { return w.type; })];
    })));')
expected='[["org.plasma_desktop.dockcontainment","bottom","center","fit",100,true,"dodgewindows",["TahoeLauncher","org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd","org.kde.plasma.trash"]]]'
if [[ $template != "$expected" ]]; then
    printf '添加面板模板结果异常：%s\n' "$template" >&2
    exit 1
fi
printf '通过：替换保护、重复运行、重启持久化、托盘设置、固定项与 Dock 面板模板。\n'