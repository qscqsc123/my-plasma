#include "buttonconfig.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QStringView>

#include <algorithm>
#include <iterator>

namespace KOS
{

namespace
{

bool hasFormaControls(const QString &windowClass)
{
    // Forma/Mayonnaise draws and hit-tests its own TrafficLightsView. Match
    // verified desktop IDs, never a title, executable name or broad prefix.
    // For X11 use the WM_CLASS class token, not the user-selected instance.
    // Forma/Mayonnaise 自行绘制 TrafficLightsView 并处理命中测试。只匹配经过验证的
    // 桌面应用 ID，排除标题、可执行文件名和宽泛的前缀。X11 使用 WM_CLASS 中的类名，
    // 跳过用户可选的实例名。
    const auto trimmed = QStringView(windowClass).trimmed();
    const auto appId = trimmed.mid(trimmed.lastIndexOf(QLatin1Char(' ')) + 1);
    static constexpr QLatin1StringView ids[] = {
        QLatin1StringView("io.github.egely1337.Mayonnaise.Calculator"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.Finder"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.Music"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.Photos"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.Settings"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.TaskManager"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.Terminal"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.TextEditor"),
        QLatin1StringView("io.github.egely1337.Mayonnaise.VideoPlayer"),
        QLatin1StringView("io.github.skjsbsnq.Forma.AppStore"),
        QLatin1StringView("io.github.skjsbsnq.Forma.Mail"),
        QLatin1StringView("io.github.skjsbsnq.Forma.PolkitAgent"),
        QLatin1StringView("io.github.skjsbsnq.Forma.Screenshot"),
    };
    return std::any_of(std::begin(ids), std::end(ids), [appId](auto id) { return appId == id; });
}

// Reads one JSON object over the config it is given and reports which keys it
// named. Shared by `default`, `apps` and the hand-written `rules`, so the three
// accept exactly the same keys with exactly the same meanings.
// 将一个 JSON 对象中的值叠加到传入的配置，并返回该对象指定了哪些键。
// `default`、`apps` 和手写的 `rules` 共用此逻辑，因此三者接受相同的键，含义也完全一致。
AppFieldMask applyFields(AppConfig &config, const QJsonObject &object)
{
    AppFieldMask fields = AppFieldNone;

    if (object.value("nativeGtkControls").isBool()) {
        config.nativeGtkControls = object["nativeGtkControls"].toBool();
        fields |= AppFieldNativeGtkControls;
    }

    if (object.contains("showButtons")) {
        config.showButtons = object["showButtons"].toBool();
        fields |= AppFieldShowButtons;
    }
    if (object.contains("position")) {
        // "right" is the layout every desktop these applications follow uses, so
        // anything else -- "auto" included, from a configuration written when
        // the side was detected rather than configured -- falls back to it.
        // 这些应用遵循的桌面布局都采用 `"right"`，所以程序将 `"left"` 之外的值都按右侧处理。
        // 这也包括早期由程序检测按钮侧别时写入配置的 `"auto"`。
        config.geometry.position =
            object["position"].toString() == QLatin1String("left")
            ? ButtonPosition::Left
            : ButtonPosition::Right;
        fields |= AppFieldPosition;
    }
    if (object.contains("offset")) {
        const QJsonObject offset = object["offset"].toObject();
        if (offset.contains("x")) {
            config.geometry.offset.x = offset["x"].toDouble();
            fields |= AppFieldOffsetX;
        }
        if (offset.contains("y")) {
            config.geometry.offset.y = offset["y"].toDouble();
            fields |= AppFieldOffsetY;
        }
    }
    if (object.contains("buttonSize")) {
        config.geometry.buttonSize = object["buttonSize"].toDouble();
        fields |= AppFieldButtonSize;
    }
    if (object.contains("buttonSpacing")) {
        config.geometry.buttonSpacing = object["buttonSpacing"].toDouble();
        fields |= AppFieldButtonSpacing;
    }
    if (object.contains("panelPadding")) {
        config.geometry.panelPadding = object["panelPadding"].toDouble();
        fields |= AppFieldPanelPadding;
    }
    if (object.contains("panelPaddingX")) {
        config.geometry.panelPaddingX = object["panelPaddingX"].toDouble();
        fields |= AppFieldPanelPaddingX;
    }
    if (object.contains("interceptMargin")) {
        config.interceptMargin = object["interceptMargin"].toDouble();
        fields |= AppFieldInterceptMargin;
    }
    if (object.contains("background")) {
        const QString background = object["background"].toString();
        if (background == QLatin1String("dark")) {
            config.background = PanelBackground::Dark;
            config.customBackground = QColor();
        } else if (background == QLatin1String("light")) {
            config.background = PanelBackground::Light;
            config.customBackground = QColor();
        } else if (background == QLatin1String("auto")) {
            config.background = PanelBackground::Auto;
            config.customBackground = QColor();
        } else {
            const QColor custom(background);
            if (custom.isValid()) {
                config.background = PanelBackground::Custom;
                config.customBackground = custom;
            } else {
                config.background = PanelBackground::Auto;
                config.customBackground = QColor();
            }
        }
        fields |= AppFieldBackground;
    }
    if (object.contains("fallbackBackground")) {
        const QColor fallback(object["fallbackBackground"].toString());
        config.fallbackBackground = fallback.isValid() && fallback.alpha() == 255 ? fallback : QColor();
        fields |= AppFieldFallbackBackground;
    }
    if (object.value("tintSampleY").isDouble()) {
        config.tintSampleY = std::clamp(object["tintSampleY"].toDouble(), 0.0, 60.0);
        fields |= AppFieldTintSampleY;
    }
    if (object.contains("drawOnDecoratedWindows")) {
        // The key is named for what it does to the panel and reads as a
        // sentence; the three values are what it can say.
        // 键名以一句话描述面板的绘制行为，三个取值分别对应这句话的三种回答。
        const QString value = object["drawOnDecoratedWindows"].toString();
        if (value == QLatin1String("always")) {
            config.decoratedWindows = DecoratedWindows::Always;
        } else if (value == QLatin1String("never")) {
            config.decoratedWindows = DecoratedWindows::Never;
        } else {
            config.decoratedWindows = DecoratedWindows::Auto;
        }
        fields |= AppFieldDecoratedWindows;
    }
    if (object.contains("glyphMode")) {
        const QString mode = object["glyphMode"].toString();
        if (mode == QLatin1String("hover") || mode == QLatin1String("macos")) {
            config.glyphMode = GlyphMode::Hover;
        } else {
            config.glyphMode = GlyphMode::Always;
        }
        fields |= AppFieldGlyphMode;
    }

    // Values from a hand-edited text file, through the same clamp the adjust
    // gesture goes through.
    // 对手工编辑的文本配置使用与调整手势相同的取值范围限制。
    config.geometry = clamped(config.geometry);
    return fields;
}

} // namespace

ButtonConfig::ButtonConfig()
{
    m_configPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/kos/window-buttons.json");
    m_kwinrcPath =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kwinrc");
    load();
    armKwinrcWatch();
}

ButtonConfig::~ButtonConfig() = default;

void ButtonConfig::load()
{
    // Reloaded here rather than only in the constructor: the effect is
    // reconfigured on request, and a hand edit of either file should be picked
    // up by that too.
    // 在这里重新加载，使特效收到重新配置请求时也能读取对任一文件的手工修改。
    m_store.load();

    // Read before the JSON, because resolving `decoratedWindows: "auto"` needs
    // it. Whether the file exists or not, the current value is what KWin has.
    // 在读取 JSON 之前先读取 KWin 的装饰选择，因为解析 `decoratedWindows: "auto"` 需要它。
    // 无论 JSON 文件是否存在，都以 KWin 当前的选择为准。
    m_kosDecorationSelected = readKosDecorationSelected();
    m_userRules = readRules(m_configPath);
}

ButtonConfig::RuleSet ButtonConfig::readRules(const QString &path)
{
    RuleSet result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return result;
    }

    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        qWarning() << "KOS:" << path << "is not a JSON object, using"
                   << "defaults";
        return result;
    }

    const QJsonObject root = document.object();
    result.independentButtonBackground = root.value("independentButtonBackground").toBool(false);
    result.accessibilityCorrection = root.value("accessibilityCorrection").toBool(true);

    if (root.contains("default")) {
        result.defaults.fields = applyFields(result.defaults.config, root["default"].toObject());
    }

    if (root.contains("apps")) {
        const QJsonObject apps = root["apps"].toObject();
        for (auto it = apps.begin(); it != apps.end(); ++it) {
            AppEntry entry;
            entry.fields = applyFields(entry.config, it.value().toObject());
            result.apps[it.key()] = entry;
        }
    }

    if (root.contains("rules")) {
        const QJsonArray rules = root["rules"].toArray();
        for (const QJsonValue &value : rules) {
            const QJsonObject object = value.toObject();
            bool ok = false;
            const WindowMatcher matcher =
                WindowMatcher::fromJson(object["match"].toObject(), &ok);
            if (!ok || matcher.isEmpty()) {
                if (ok) {
                    qWarning() << "KOS: ignoring a rule in" << path
                               << "that matches nothing: a rule has to name at"
                               << "least one of class, title, titleRegex, role"
                               << "or type";
                }
                continue;
            }
            AppRule rule;
            rule.matcher = matcher;
            rule.fields = applyFields(rule.config, object);
            result.rules.append(rule);
        }
        // The same rule as the machine file's: the more keys a rule names about
        // a window, the more it knows about it, and the order within one
        // specificity is the order the file was written in.
        // 与自动生成的规则文件一样，指定的窗口匹配键越多，规则就越具体。
        // 具体程度相同的规则保留文件中的原有顺序。
        std::stable_sort(result.rules.begin(), result.rules.end(),
                         [](const AppRule &a, const AppRule &b) {
                             return moreSpecific(a.matcher, b.matcher);
                         });
    }

    return result;
}

bool ButtonConfig::applyRules(AppConfig &config, const RuleSet &rules, const WindowQuery &query)
{
    mergeInto(config, rules.defaults.config, rules.defaults.fields);
    auto app = rules.apps.constFind(query.windowClass);
    if (app == rules.apps.cend() && !rules.apps.isEmpty()) {
        for (const auto &token : query.windowClass.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            app = rules.apps.constFind(token);
            if (app != rules.apps.cend()) {
                break;
            }
        }
    }
    if (app != rules.apps.cend()) {
        mergeInto(config, app->config, app->fields);
    }

    for (const AppRule &rule : rules.rules) {
        if (rule.matcher.matches(query)) {
            mergeInto(config, rule.config, rule.fields);
            return true;
        }
    }
    return app != rules.apps.cend();
}

AppConfig ButtonConfig::getAppConfig(const WindowQuery &query,
                                     const std::optional<GeometryRule> &pinnedRule) const
{
    static const RuleSet builtInRules = readRules(QStringLiteral(":/kos/window-buttons.json"));
    AppConfig config;
    const bool builtInMatch = applyRules(config, builtInRules, query);
    const bool userMatch = applyRules(config, m_userRules, query);
    constexpr AppFieldMask geometryFields = AppFieldPosition | AppFieldOffsetX | AppFieldOffsetY
        | AppFieldButtonSize | AppFieldButtonSpacing | AppFieldPanelPadding | AppFieldPanelPaddingX
        | AppFieldInterceptMargin | AppFieldTintSampleY;

    // 4. The first matching machine rule. The geometry is replaced whole rather
    // than merged: a machine rule is only ever written by a drag, and a drag
    // positions the whole panel. Merging would let a hand-written `buttonSize`
    // survive into a panel whose size was dragged, which is the one thing the
    // gesture is for. Nothing else is touched, so `background` and
    // `interceptMargin` stay the user's; an explicit per-window `overlayMode`
    // (`transparent` or `hidden`) applies on top.
    // 4. 应用第一条匹配的自动生成规则，整体替换面板几何。此类规则只由拖动写入，
    // 记录整块面板的位置和尺寸。逐字段合并会让手写的 `buttonSize` 在拖动调整尺寸后仍然生效，
    // 从而破坏调整结果。`background`、`interceptMargin` 等设置继续采用用户配置，
    // 窗口显式指定的 `overlayMode`（`transparent` 或 `hidden`）在此基础上生效。
    GeometryRule rule;
    const bool stored = m_store.foundRule(query, &rule);
    if (stored) {
        if (pinnedRule && matcherScope(rule.matcher) == MatchScope::App) {
            rule = *pinnedRule;
        }
        config.geometry = rule.geometry;
        config.overlayMode = rule.overlayMode;
        if (rule.overlayMode == OverlayMode::Hidden) {
            config.showButtons = false;
        }
    } else if (pinnedRule) {
        config.geometry = pinnedRule->geometry;
        config.overlayMode = pinnedRule->overlayMode;
        if (pinnedRule->overlayMode == OverlayMode::Hidden) {
            config.showButtons = false;
        }
    }

    // Global policy is applied after every app and machine rule. Rules cannot
    // re-enable button resizing or override the standard size in this mode.
    // 全局策略在所有应用配置和自动生成的规则之后应用。此模式下，任何规则都无法
    // 重新启用按钮尺寸调整或覆盖标准尺寸。
    config.nativeAppControls = hasFormaControls(query.windowClass);
    config.geometry.independentBackground = m_userRules.independentButtonBackground;
    config.allowAccessibilityCorrection = m_userRules.accessibilityCorrection && !builtInMatch && !userMatch
        && !stored && !pinnedRule && !(m_userRules.defaults.fields & geometryFields)
        && !config.geometry.independentBackground;
    config.kosDecorationSelected = m_kosDecorationSelected;
    config.drawOnDecoratedWindows =
        config.decoratedWindows == DecoratedWindows::Always ? true
        : config.decoratedWindows == DecoratedWindows::Never ? false
                                                            : m_kosDecorationSelected;
    return config;
}

bool ButtonConfig::findStoredRule(const WindowQuery &query, GeometryRule *out) const
{
    return m_store.foundRule(query, out);
}

bool ButtonConfig::storeGeometry(const WindowMatcher &matcher,
                                 const PanelGeometry &geometry,
                                 OverlayMode overlayMode)
{
    return m_store.store(matcher, geometry, overlayMode);
}

bool ButtonConfig::replaceRule(const WindowMatcher &previous,
                               const WindowMatcher &matcher,
                               const PanelGeometry &geometry,
                               OverlayMode overlayMode)
{
    return m_store.replace(previous, matcher, geometry, overlayMode);
}

bool ButtonConfig::removeRule(const WindowMatcher &matcher)
{
    return m_store.remove(matcher);
}

void ButtonConfig::setOnDecorationChanged(std::function<void()> callback)
{
    m_onDecorationChanged = std::move(callback);
}

void ButtonConfig::mergeInto(AppConfig &base, const AppConfig &overlay,
                             AppFieldMask fields)
{
    if (fields & AppFieldNativeGtkControls) {
        base.nativeGtkControls = overlay.nativeGtkControls;
    }
    if (fields & AppFieldShowButtons) {
        base.showButtons = overlay.showButtons;
    }
    if (fields & AppFieldPosition) {
        base.geometry.position = overlay.geometry.position;
    }
    if (fields & AppFieldOffsetX) {
        base.geometry.offset.x = overlay.geometry.offset.x;
    }
    if (fields & AppFieldOffsetY) {
        base.geometry.offset.y = overlay.geometry.offset.y;
    }
    if (fields & AppFieldButtonSize) {
        base.geometry.buttonSize = overlay.geometry.buttonSize;
    }
    if (fields & AppFieldButtonSpacing) {
        base.geometry.buttonSpacing = overlay.geometry.buttonSpacing;
    }
    if (fields & AppFieldPanelPadding) {
        base.geometry.panelPadding = overlay.geometry.panelPadding;
    }
    if (fields & AppFieldPanelPaddingX) {
        base.geometry.panelPaddingX = overlay.geometry.panelPaddingX;
    }
    if (fields & AppFieldInterceptMargin) {
        base.interceptMargin = overlay.interceptMargin;
    }
    if (fields & AppFieldBackground) {
        base.background = overlay.background;
        base.customBackground = overlay.customBackground;
    }
    if (fields & AppFieldFallbackBackground) {
        base.fallbackBackground = overlay.fallbackBackground;
    }
    if (fields & AppFieldTintSampleY) {
        base.tintSampleY = overlay.tintSampleY;
    }
    if (fields & AppFieldDecoratedWindows) {
        base.decoratedWindows = overlay.decoratedWindows;
    }
    if (fields & AppFieldGlyphMode) {
        base.glyphMode = overlay.glyphMode;
    }
}

bool ButtonConfig::readKosDecorationSelected() const
{
    const KConfig config(QStringLiteral("kwinrc"));
    const KConfigGroup group(&config, QStringLiteral("org.kde.kdecoration2"));
    return group.readEntry("library", QString()) == QLatin1String("kos_decoration");
}

void ButtonConfig::armKwinrcWatch()
{
    // The file, and the directory it lives in: an editor (and kwriteconfig)
    // replaces the file rather than writing through it, which drops the watch on
    // the file itself. Re-arming on the directory catches that. A kwinrc that
    // does not exist yet is caught the same way.
    // 同时监视文件及其目录。编辑器和 kwriteconfig 可能通过替换文件来保存，
    // 使对原文件的监视失效。目录事件可用于重新监视文件，也能发现后来创建的 kwinrc。
    if (!m_watcher.files().contains(m_kwinrcPath)) {
        m_watcher.addPath(m_kwinrcPath);
    }
    const QString directory = QFileInfo(m_kwinrcPath).absolutePath();
    if (!m_watcher.directories().contains(directory)) {
        m_watcher.addPath(directory);
    }

    if (!m_watchingKwinrc) {
        m_watchingKwinrc = true;
        // KWin does not tell effects that the decoration changed: it only
        // re-reads `[Plugins] *Enabled` and the animation speed, and
        // `reconfigureEffect` has to be asked for by hand. Writing the choice in
        // System Settings changes kwinrc without any of that, so the file is
        // watched to notice.
        // KWin 不会向特效报告装饰变化，只重新读取 `[Plugins] *Enabled` 和动画速度，
        // `reconfigureEffect` 则需要显式调用。在系统设置中选择装饰只会改写 kwinrc，
        // 因此通过监视该文件来察觉变化。
        QObject::connect(&m_watcher, &QFileSystemWatcher::fileChanged,
                         &m_context, [this](const QString &) {
                             recheckDecoration();
                         });
        QObject::connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                         &m_context, [this](const QString &) {
                             recheckDecoration();
                         });
    }
}

void ButtonConfig::recheckDecoration()
{
    // Re-armed first: the watch is on the file's inode, and whatever changed it
    // has most likely just replaced it.
    // 先重新建立监视。监视绑定的是文件的 inode，而刚才的修改很可能替换了文件。
    armKwinrcWatch();

    const bool selected = readKosDecorationSelected();
    if (selected == m_kosDecorationSelected) {
        return;
    }
    m_kosDecorationSelected = selected;
    qInfo() << "KOS: the window decoration changed, the KOS decoration is"
            << (selected ? "now selected" : "no longer selected");
    // Nothing else has to be reloaded: the flag is resolved per window for
    // `decoratedWindows: "auto"`, and read directly for the panel's own gate.
    // Only what is already on screen has to be repainted.
    // 无需重新加载其他配置。解析 `decoratedWindows: "auto"` 时会逐窗口使用此标志，
    // 面板也会直接读取它以判断是否绘制。因此只需重绘已显示的内容。
    if (m_onDecorationChanged) {
        m_onDecorationChanged();
    }
}

} // namespace KOS
