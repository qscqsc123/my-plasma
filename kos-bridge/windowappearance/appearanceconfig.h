#pragma once

#include <QColor>
#include <QByteArray>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "contour.h"

namespace KOS::WindowAppearance
{

// ---- the configuration model ----------------------------------------------
//
// One file, `~/.config/kos/window-appearance.json`, describes the unified
// window appearance: the defaults, and sparse per-application overrides on
// top. The semantics follow the plan document: missing fields mean inherit,
// `0`/`false`/`"none"` are values like any other, and the merge order is
// product defaults -> global user settings -> application override. The state
// constraints (fullscreen, maximized) are applied later, per window, on top
// of the merged result.
// `~/.config/kos/window-appearance.json` 描述统一窗口外观，包括默认值和按应用指定的部分覆盖项。依照设计文档，缺失字段表示继承，`0`、`false` 和 `"none"` 都是有效值。合并顺序是产品默认值、全局用户设置、应用覆盖项。全屏、最大化等状态约束在合并后按窗口应用。

enum class FrameMode { None, Small, Thick };
enum class ContentMode { Protect, Compact, Preserve };
enum class CornerProfile { Arc, Continuous };
// `Theme` and `ThemePair` select the light/dark colour using the window's
// declared palette (or app tone override); `Fixed` always uses one colour.
// `Theme` 和 `ThemePair` 按窗口声明的调色板或应用的色调覆盖项选择浅色或深色值。`Fixed` 始终使用一种颜色。
enum class ColorMode { Theme, ThemePair, Fixed };
enum class WindowTone { Auto, Light, Dark };

struct CornerSettings
{
    qreal radius = 20.0;
    CornerProfile profile = CornerProfile::Continuous;
    // The continuous amount in [0, 1]; meaningless for the arc profile.
    // 连续圆角程度，取值范围为 [0, 1]，对圆弧轮廓无意义。
    qreal smoothness = 0.6;
};

struct FrameSettings
{
    FrameMode mode = FrameMode::None;
    qreal smallWidth = 4.0;
    qreal thickWidth = 10.0;

    qreal width() const;
};

struct ContentSettings
{
    ContentMode mode = ContentMode::Compact;
};

struct FillSettings
{
    ColorMode mode = ColorMode::Theme;
    QColor fixedColor = QColor(0x33, 0x36, 0x3b);
    QColor light = QColor(0xf0, 0xf2, 0xf5);
    QColor dark = QColor(0x24, 0x26, 0x2a);

    // The colour for the resolved window tone; no framebuffer sampling.
    // 根据解析出的窗口色调选取颜色，无需采样帧缓冲区。
    QColor colorFor(bool sessionDark) const;
};

struct OutlineSettings
{
    // Existing files keep logical units; the new default is one device pixel.
    // 现有文件继续使用逻辑单位，新默认值为一个设备像素。
    enum class WidthUnit { Physical, Logical };
    qreal width = 1.0;
    WidthUnit widthUnit = WidthUnit::Physical;
    WindowTone appearance = WindowTone::Auto;
    ColorMode mode = ColorMode::Fixed;
    QColor fixedColor = QColor(0xe0, 0xe0, 0xe0);
    QColor light = QColor(Qt::black);
    QColor dark = QColor(Qt::white);
    qreal activeOpacity = 0.16;
    qreal inactiveOpacity = 0.08;

    QColor colorFor(bool sessionDark) const;
};

struct ShadowSettings
{
    bool enabled = true;
    bool dynamic = true;
    qreal strength = 0.50;
    qreal minimumStrength = 0.08;
    qreal depthDecay = 0.64;
    int transitionMs = 180;

    // Narrow contact layer and a broad ambient layer. Blur is the gaussian
    // sigma in logical pixels; no spread that would create a hard black rim.
    // 阴影由窄的接触层和宽的环境层组成。模糊值为以逻辑像素计的高斯 sigma，不做扩张，以免产生生硬的黑边。
    qreal contactBlur = 1.5;
    qreal activeBlur = 22.0;
    qreal inactiveBlur = 16.0;
    qreal contactOpacity = 0.10;
    qreal ambientOpacity = 0.24;
    // Cast the shadow downward so the light reads as coming from above: the
    // halo above and beside the window thins out, the one below grows. Positive
    // values move the shadow down. Logical pixels.
    // 将阴影向下投射，呈现从上方照明的效果。窗口上方和两侧的光晕变窄，下方变宽。正值使阴影下移，单位为逻辑像素。
    qreal offsetY = 8.0;

    // The alpha of each stacking tier: active window first, then the layers
    // of background windows fading by `depthDecay` down to `minimumStrength`.
    // 各堆叠层级的 alpha 值。活动窗口排在最前，后台窗口每深入一层按 `depthDecay` 衰减，最低为 `minimumStrength`。
    qreal tierAlpha(int tier) const;
};

struct StateSettings
{
    // `Off` restores the window's own contour/shadow and drops KOS chrome.
    // `Square` keeps the frame
    // and the shadow but squares the corners; `Inherit` applies the normal
    // contour. Tiled flattening needs real adjacency knowledge and is not
    // decided here (see the plan, section 10) -- the value is carried but the
    // effect currently behaves as `Inherit` for tiles.
    // `Off` 恢复窗口自身的轮廓和阴影，移除 KOS 外饰。`Square` 保留边框和阴影，但改用直角。`Inherit` 应用常规轮廓。平铺窗口相接边缘的拉平需知道实际邻接关系（见设计文档第 10 节），因此这里只保留该值，特效目前按 `Inherit` 处理。
    enum class Policy { Off, Square, Inherit };
    // Retained for configuration compatibility; fullscreen always drops KOS chrome.
    // 为兼容现有配置而保留。全屏始终移除 KOS 外饰。
    Policy fullscreen = Policy::Off;
    Policy maximized = Policy::Inherit;
    Policy tiled = Policy::Inherit;
};

// The fully merged appearance one window gets. This is the value everything
// downstream sees; nothing below this point re-consults the file.
// 单个窗口最终获得的完整合并外观。下游只使用这个值，无需再次读取配置文件。
struct EffectiveAppearance
{
    CornerSettings corners;
    FrameSettings frame;
    ContentSettings content;
    FillSettings fill;
    OutlineSettings outline;
    ShadowSettings shadow;
    StateSettings states;

    // Corner radii for a window of this size, clamped. The state constraints
    // are applied by the caller, which knows the window; this is only the
    // geometry clamp.
    // 按窗口尺寸约束圆角半径。此处只应用几何限制，由掌握窗口状态的调用方施加状态约束。
    WindowAppearance::CornerRadii cornerRadii(const QSizeF &size) const;
};

// ---- reading the file ------------------------------------------------------

// Reads, validates and watches the window appearance configuration. On any
// validation error the previous valid configuration stays in place and the
// field path is reported through lastError(); nothing half-valid is ever
// handed out. The file is replaced atomically by writers, which drops the
// watch, so both the file and its directory are watched and re-added.
// 读取、验证并监视窗口外观配置。验证失败时继续使用上一份有效配置，`lastError()` 返回出错字段的路径，绝不会提供部分有效的配置。写入方会原子替换文件并使文件监视失效，因此同时监视文件和目录，并在需要时重新添加监视。
class AppearanceConfig : public QObject
{
    Q_OBJECT

public:
    explicit AppearanceConfig(QObject *parent = nullptr);

    // (Re)read the file. Called by the watcher and by reconfigure().
    // 读取或重新读取文件，由监视器和 reconfigure() 调用。
    void load();

    bool enabled() const { return m_enabled; }
    int revision() const { return m_revision; }
    // The field path that made the last attempted read invalid, if it was.
    // 如果上次读取未通过验证，返回导致失败的字段路径。
    QString lastError() const { return m_lastError; }

    // The merged appearance for one application key. Results are cached per
    // key until the file (or the session theme) changes; resolution is a
    // per-frame call and must not re-walk JSON every time.
    // 获取某个应用键的合并外观。结果按键缓存，直到文件或会话主题变化。解析每帧调用，不能反复遍历 JSON。
    EffectiveAppearance effectiveFor(const QString &appKey,
                                    const QStringList &aliases = {}) const;

    // Whether the session theme is the dark one, decided from kdeglobals --
    // the session's own theme store -- and not guessed from anything else.
    // 根据会话自身的主题配置 kdeglobals 判断当前是否使用深色主题。
    static bool sessionIsDark();

Q_SIGNALS:
    void changed();

private:
    void ensureWatched();
    void applyDocument(const QJsonObject &root);
    // Field patchers. Each validates its value and reports the field path on
    // failure through `error`; unknown fields are ignored.
    // 字段更新函数各自验证输入，失败时通过 `error` 返回字段路径。未知字段会被忽略。
    static void applyCorners(const QJsonObject &object, CornerSettings &into,
                             QString *error);
    static void applyFrame(const QJsonObject &object, FrameSettings &into,
                           QString *error);
    static void applyContent(const QJsonObject &object, ContentSettings &into,
                             QString *error);
    static void applyFill(const QJsonObject &object, FillSettings &into,
                          QString *error);
    static void applyOutline(const QJsonObject &object, OutlineSettings &into,
                             QString *error, bool legacyWidth);
    static void applyShadow(const QJsonObject &object, ShadowSettings &into,
                            QString *error);
    static void applyStates(const QJsonObject &object, StateSettings &into,
                            QString *error);

    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
    QByteArray m_lastAcceptedContents;
    bool m_usesBuiltinDefaults = true;

    bool m_enabled = true;
    int m_revision = 0;
    int m_schemaVersion = 2;
    QString m_lastError;

    EffectiveAppearance m_defaults;
    QHash<QString, QJsonObject> m_apps;
    // appKey -> merged result, dropped whenever anything it depends on does.
    // 应用键到合并结果的缓存，任一依赖项失效时清空。
    mutable QHash<QString, EffectiveAppearance> m_resolved;
};

} // namespace KOS::WindowAppearance
