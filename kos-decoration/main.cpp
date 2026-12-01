#include "kosdecoration.h"

#include <KPluginFactory>

// KWin's decoration bridge matches kwinrc's [org.kde.kdecoration2] library=
// key against this plugin's id, which is the installed file name. The group
// keeps its KDE 4/5 name even though KDecoration3 plugins install into an
// `org.kde.kdecoration3` directory -- the directory and the config group are
// not the same string (see tools/kosctl's kwin_decoration_group).
// kos_decoration. There is no separate theme= key for a compiled plugin.
// KWin 的装饰桥接层会用 kwinrc 中 [org.kde.kdecoration2] 组的 library= 键
// 匹配此插件的 ID，也就是安装后的文件名。虽然 KDecoration3 插件安装在
// `org.kde.kdecoration3` 目录下，但配置组仍沿用 KDE 4/5 时的名称，
// 两者的字符串不同（见 tools/kosctl 中的 kwin_decoration_group）。
// 此插件的 ID 为 kos_decoration。编译型插件没有单独的 theme= 键。
K_PLUGIN_FACTORY_WITH_JSON(KosDecorationFactory,
                           "metadata.json",
                           registerPlugin<KOS::KosDecoration>();)

#include "main.moc"
