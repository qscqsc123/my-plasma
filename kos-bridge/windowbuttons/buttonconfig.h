#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>
#include <array>
#include <optional>

#include "panelgeometry.h"
#include "windowrules.h"

namespace KOS
{

// Controls the colour of the rounded panel drawn behind the traffic lights.
// 控制红黄绿按钮后方圆角面板的颜色。
enum class PanelBackground {
    Auto,  // follow the window's own title bar pixels | 根据窗口自身标题栏的像素取色
    Dark,
    Light,
    Custom, // explicit hex / RGB color configured by user | 使用用户明确配置的十六进制或 RGB 颜色
};

// Whether the panel is drawn over windows KWin decorates itself.
// 决定是否在由 KWin 提供装饰的窗口上绘制面板。
//
// `Auto`, the default, means "only under our own decoration". With Breeze
// selected KWin paints its own window controls, and stamping the panel over them
// would leave Breeze's title bar carrying both.
// 默认的 `Auto` 表示仅在选用 KOS 装饰时绘制。选用 Breeze 时，KWin 会绘制自己的窗口控件，
// 再叠加面板就会让 Breeze 标题栏上同时出现两套控件。
enum class DecoratedWindows {
    Auto,
    Always,
    Never,
};

// Controls whether traffic light glyphs (x, -, +) are always visible or only on hover.
// 控制红黄绿按钮上的符号（x、-、+）是始终可见，还是仅在悬停时可见。
enum class GlyphMode {
    Always, // always visible (default) | 始终可见（默认）
    Hover,  // macOS style: hide glyphs unless hovering over button cluster | 仿 macOS，仅在指针悬停于按钮组时显示符号
};

// Which of AppConfig's keys a JSON object named. A config is built by merging
// one JSON object at a time over a base, so the keys an object set have to be
// recorded next to the values; a key that was not named must leave the base's
// value alone rather than reset it to a default.
// 记录 JSON 对象指定了哪些 `AppConfig` 键。配置通过在基础配置上逐个合并 JSON 对象生成，
// 因此除了值本身，还要记录哪些键确实出现过。未指定的键沿用基础配置中的值。
using AppFieldMask = quint32;

enum AppField : AppFieldMask {
    AppFieldNone = 0,
    AppFieldShowButtons = 1u << 0,
    AppFieldPosition = 1u << 1,
    AppFieldOffsetX = 1u << 2,
    AppFieldOffsetY = 1u << 3,
    AppFieldButtonSize = 1u << 4,
    AppFieldButtonSpacing = 1u << 5,
    AppFieldPanelPadding = 1u << 6,
    AppFieldPanelPaddingX = 1u << 7,
    AppFieldInterceptMargin = 1u << 8,
    AppFieldBackground = 1u << 9,
    AppFieldDecoratedWindows = 1u << 10,
    AppFieldGlyphMode = 1u << 11,
    AppFieldNativeGtkControls = 1u << 12,
    AppFieldFallbackBackground = 1u << 13,
    AppFieldTintSampleY = 1u << 14,
};

struct AppConfig {
    bool showButtons = true;
    // Only the unmodified default layout is eligible. | 只有未被规则修改的默认布局才可纠偏。
    bool allowAccessibilityCorrection = false;
    bool accessibilityCorrected = false;
    // Explicitly qualified GTK CSD windows only. SSD still needs our panel.
    // 仅适用于明确符合条件、使用客户端装饰的 GTK 窗口。服务端装饰仍需绘制本面板。
    bool nativeGtkControls = false;
    // Runtime policy for qualified self-drawn apps, independent of GTK or
    // saved overlay geometry. Cooperative surface negotiation supersedes it.
    // 适用于符合条件且自行绘制控件的应用的运行时策略，与 GTK 和已保存的叠加层几何无关。
    // 表面协作协商的结果优先于此策略。
    bool nativeAppControls = false;
    // Runtime-only, negotiated per wl_surface. Never read from app-ID rules.
    // 仅在运行时按 `wl_surface` 分别协商，应用 ID 规则无法设置。
    bool cooperativeControls = false;
    QRectF cooperativeRect;
    std::array<QRectF, 3> cooperativeButtons; // maximize, minimize, close; empty means absent | 依次为最大化、最小化、关闭，空矩形表示按钮缺失
    bool usesNativeGtkControls(bool hasDecoration) const
    {
        return nativeGtkControls && !hasDecoration;
    }
    bool usesClientControls(bool hasDecoration) const
    {
        return (nativeGtkControls || nativeAppControls) && !hasDecoration;
    }
    GlyphMode glyphMode = GlyphMode::Always;
    OverlayMode overlayMode = OverlayMode::Cover;
    // Where the panel is and how big it is: the part of this struct an adjust
    // session changes and a machine-written rule stores (WindowRuleStore).
    // 面板的位置和尺寸。调整会话会修改这部分配置，自动生成的规则会保存它（见 `WindowRuleStore`）。
    PanelGeometry geometry;
    // Extra logical pixels around the panel in which pointer events are taken
    // by the panel as well.
    // 面板周围额外拦截指针事件的范围，以逻辑像素计。
    //
    // An application draws its own window controls a little larger than the
    // panel that covers them, and highlights a padded area around them; a
    // pointer that reaches that area makes the control light up around the
    // panel's edge. This is the margin that has to be taken with the panel to
    // stop that, and it is per application because the controls are.
    // 应用自己的窗口控件略大于覆盖它们的面板，悬停高亮还会延伸到控件四周。
    // 若指针事件传到该区域，高亮就会从面板边缘露出来。面板需要同时拦截这圈边距内的事件，
    // 各应用的控件不同，因此边距按应用配置。
    qreal interceptMargin = 5.0;
    PanelBackground background = PanelBackground::Auto;
    QColor customBackground;
    QColor fallbackBackground; // Opaque backing for Auto until a sample is usable. | `Auto` 模式获得可用样本前使用的不透明底色。
    qreal tintSampleY = 2.0; // Logical pixels from the top of the window. | 距窗口顶部的逻辑像素数。
    // What was configured. Merged key by key like every other field.
    // 配置中的原始取值，与其他字段一样按键合并。
    DecoratedWindows decoratedWindows = DecoratedWindows::Auto;
    // The above resolved against the decoration KWin is configured to use. Set
    // by getAppConfig() and meaningless before it -- the stored entries carry
    // `decoratedWindows`, and only the value handed out by getAppConfig() has
    // this filled in. The renderer reads this one and nothing else, so that
    // whether the panel is drawn over a decorated window is decided in one
    // place instead of at every use.
    // 根据 KWin 配置的装饰解析上述取值。只有 `getAppConfig()` 返回的配置才填入这个字段，
    // 存储的条目只保留 `decoratedWindows`。渲染器只读解析结果，让装饰窗口是否绘制面板的判断集中在一处。
    bool drawOnDecoratedWindows = false;
    // Whether the decoration KWin is configured to use is ours. The panel is
    // that decoration's window controls -- the decoration itself draws buttons
    // for nobody -- so it is drawn only while it is selected. Selecting another
    // one gives every window its own controls back, server-side and
    // client-side alike, and the panel has no business covering either. Set by
    // getAppConfig() as well.
    // KWin 是否选择了 KOS 装饰。KOS 装饰本身不绘制窗口按钮，由此面板提供窗口控件，
    // 因此只在选用 KOS 装饰时绘制。切换到其他装饰后，服务端和客户端装饰的窗口都恢复使用
    // 各自的控件，面板也不再覆盖它们。此字段同样由 `getAppConfig()` 设置。
    bool kosDecorationSelected = false;
};

// The window button configuration: the user's hand-written file, the
// machine-written rules file, and which decoration is in use.
// 管理窗口按钮配置，包括用户手写的文件、自动生成的规则文件以及当前使用的窗口装饰。
class ButtonConfig
{
public:
    ButtonConfig();
    ~ButtonConfig();

    void load();

    // Apply built-in defaults, user settings, then any saved drag adjustment.
    // A drag replaces the geometry and overlay mode only.
    // 依次应用内置默认配置、用户设置和已保存的拖动调整。拖动调整只替换几何和叠加模式。
    AppConfig getAppConfig(const WindowQuery &,
                           const std::optional<GeometryRule> &pinnedRule = std::nullopt) const;

    // Writes an adjusted geometry and overlay mode as a machine rule. The
    // user's own file is never opened for writing.
    // 将调整后的几何和叠加模式写入自动生成的规则，不写入用户的手写配置文件。
    bool findStoredRule(const WindowQuery &, GeometryRule *out) const;
    bool storeGeometry(const WindowMatcher &, const PanelGeometry &,
                       OverlayMode = OverlayMode::Cover);
    bool replaceRule(const WindowMatcher &previous, const WindowMatcher &,
                     const PanelGeometry &, OverlayMode = OverlayMode::Cover);
    bool removeRule(const WindowMatcher &);

    QString rulesPath() const { return m_store.path(); }
    // Whether the decoration KWin is configured to use is ours, which is what
    // `decoratedWindows: "auto"` resolves against.
    // KWin 配置的装饰是否为 KOS。解析 `decoratedWindows: "auto"` 时以此为准。
    bool kosDecorationSelected() const { return m_kosDecorationSelected; }

    // Called when the decoration in use changed, which KWin does not report to
    // effects. The effect repaints from this.
    // 设置当前装饰变化时调用的回调。KWin 不向特效报告这项变化，特效靠此回调触发重绘。
    void setOnDecorationChanged(std::function<void()> callback);

private:
    struct AppEntry {
        AppConfig config;
        AppFieldMask fields = AppFieldNone;
    };
    struct AppRule {
        WindowMatcher matcher;
        AppConfig config;
        AppFieldMask fields = AppFieldNone;
    };
    struct RuleSet {
        AppEntry defaults;
        QHash<QString, AppEntry> apps;
        QVector<AppRule> rules;
        bool independentButtonBackground = false;
        bool accessibilityCorrection = true;
    };

    static RuleSet readRules(const QString &path);
    static bool applyRules(AppConfig &config, const RuleSet &rules, const WindowQuery &query);
    static void mergeInto(AppConfig &base, const AppConfig &overlay,
                          AppFieldMask fields);
    bool readKosDecorationSelected() const;
    void armKwinrcWatch();
    void recheckDecoration();

    RuleSet m_userRules;
    WindowRuleStore m_store;
    QString m_configPath;
    QString m_kwinrcPath;
    bool m_kosDecorationSelected = false;
    bool m_watchingKwinrc = false;

    // The watchers below are connected with this as the context object, so the
    // connections die with this class without it having to be a QObject.
    // Declared first so that it outlives them.
    // 下方的监视器以此对象为连接上下文，因此无需让本类继承 `QObject`，连接也会随本类实例销毁。
    // 先声明上下文，保证它比监视器更晚销毁。
    QObject m_context;
    QFileSystemWatcher m_watcher;
    std::function<void()> m_onDecorationChanged;
};

} // namespace KOS
