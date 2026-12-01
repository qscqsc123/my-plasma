#include "kosdecoration.h"
#include "nativebutton.h"
#include "shared/appearanceprotocol.h"
#include "shared/contour.h"

#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/ScaleHelpers>

#include <QFontMetricsF>
#include <QPainter>
#include <QDynamicPropertyChangeEvent>
#include <QPainterPath>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QScopedValueRollback>

namespace KOS
{

namespace
{
// Logical pixels; native decoration painting follows the output scale.
// 以逻辑像素为单位，原生窗口装饰按输出设备的缩放比例绘制。
constexpr qreal TitleBarHeight = 34.0;
// The window has no visible side or bottom frame, so resizing relies entirely
// on this invisible grab margin.
// 窗口的两侧和底部没有可见边框，因此完全依靠这片不可见的拖拽边缘调整大小。
constexpr qreal ResizeGrab = 4.0;
// Minimum caption clearance; button groups reserve additional space.
// 窗口标题的最小留白，按钮组会额外预留空间。
constexpr qreal CaptionSideMargin = 8.0;
}

KosDecoration::KosDecoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
{
}

KosDecoration::~KosDecoration() = default;

bool KosDecoration::event(QEvent *event)
{
    if (event->type() == QEvent::DynamicPropertyChange) {
        const auto *change = static_cast<QDynamicPropertyChangeEvent *>(event);
        if (change->propertyName() == WindowAppearance::DecorationRadiiProperty) {
            update();
        } else if (change->propertyName() == WindowAppearance::DecorationShadowProperty) {
            const QVariant value = property(WindowAppearance::DecorationShadowProperty);
            if (value.canConvert<std::shared_ptr<KDecoration3::DecorationShadow>>()) {
                if (!m_bridgeShadowActive) {
                    m_shadowBeforeBridge = shadow();
                    m_bridgeShadowActive = true;
                }
                setShadow(value.value<std::shared_ptr<KDecoration3::DecorationShadow>>());
            } else if (m_bridgeShadowActive) {
                setShadow(m_shadowBeforeBridge);
                m_shadowBeforeBridge.reset();
                m_bridgeShadowActive = false;
            }
        }
    }
    return KDecoration3::Decoration::event(event);
}

bool KosDecoration::init()
{
    auto *client = window();
    if (!client) {
        return false;
    }

    setOpaque(false);
    setProperty(WindowAppearance::DecorationAppearanceSupportedProperty, true);

    const auto factory = [](KDecoration3::DecorationButtonType type, KDecoration3::Decoration *decoration, QObject *parent) {
        return new NativeButton(type, decoration, parent);
    };
    m_leftButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Left, this, factory);
    m_rightButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Right, this, factory);
    for (auto *group : {m_leftButtons, m_rightButtons}) {
        group->setSpacing(0);
        connect(group, &KDecoration3::DecorationButtonGroup::geometryChanged, this, &KosDecoration::updateDerivedGeometry);
    }
    setProperty(WindowAppearance::DecorationControlsProperty, true);
    connect(&m_buttonWatcher, &QFileSystemWatcher::fileChanged, this, &KosDecoration::refreshButtonPreferences);
    connect(&m_buttonWatcher, &QFileSystemWatcher::directoryChanged, this, &KosDecoration::refreshButtonPreferences);
    refreshButtonPreferences();
    updateLayout();

    // Geometry-affecting changes.
    // 影响几何布局的变更。
    connect(client, &KDecoration3::DecoratedWindow::maximizedChanged,
            this, &KosDecoration::updateLayout);
    connect(client, &KDecoration3::DecoratedWindow::shadedChanged,
            this, &KosDecoration::updateLayout);
    connect(client, &KDecoration3::DecoratedWindow::widthChanged,
            this, &KosDecoration::updateLayout);
    connect(client, &KDecoration3::DecoratedWindow::heightChanged,
            this, &KosDecoration::updateLayout);
    connect(client, &KDecoration3::DecoratedWindow::scaleChanged,
            this, &KosDecoration::updateLayout);
    // The borders are snapped against nextScale(), so a pending scale change
    // has to re-run the layout even before it becomes current.
    // 边框按 nextScale() 对齐到像素网格，因此待应用的缩放比例一旦变化，
    // 即使尚未成为当前比例，也要重新计算布局。
    connect(client, &KDecoration3::DecoratedWindow::nextScaleChanged,
            this, &KosDecoration::updateLayout);

    // setBorders() only reaches borders() once the compositor applies the next
    // state, so the title bar rect is refreshed from the applied value rather
    // than from the requested one.
    // 合成器应用下一状态后，borders() 才会返回 setBorders() 设置的值，
    // 因此标题栏矩形根据已应用的边框值更新。
    connect(this, &KDecoration3::Decoration::bordersChanged,
            this, &KosDecoration::updateDerivedGeometry);

    // Repaint-only changes. Activation greys the caption and the outline, so
    // the whole decoration is invalidated rather than just the caption.
    // 仅需重绘的变更。窗口激活状态会影响标题和轮廓是否变灰，
    // 因此将整个装饰标记为需要重绘。
    connect(client, &KDecoration3::DecoratedWindow::activeChanged,
            this, qOverload<>(&KosDecoration::update));
    connect(client, &KDecoration3::DecoratedWindow::paletteChanged,
            this, qOverload<>(&KosDecoration::update));
    connect(client, &KDecoration3::DecoratedWindow::captionChanged,
            this, qOverload<>(&KosDecoration::update));

    if (auto config = settings()) {
        connect(config.get(), &KDecoration3::DecorationSettings::fontChanged,
                this, &KosDecoration::updateLayout);
    }

    return true;
}

void KosDecoration::updateLayout()
{
    auto *client = window();
    if (!client) {
        return;
    }

    const bool maximized = client->isMaximized();

    // Borders must land on whole device pixels. Under fractional scaling they
    // otherwise do not: 34 logical px at scale 1.25 is 42.5 device px, and the
    // boundary row shared between the title bar and the client surface is then
    // covered by neither of them in full, which reads as a seam. These are the
    // buffered properties, so they are snapped against the scale they will be
    // applied with, not the current one.
    // 边框必须对齐到整设备像素。分数缩放下，例如缩放比例为 1.25 时，
    // 34 个逻辑像素对应 42.5 个设备像素。标题栏和客户端表面都无法完整覆盖
    // 交界处的那一行像素，于是出现可见的接缝。这些属性会缓冲，
    // 因此按应用它们时的缩放比例对齐。
    const qreal scale = client->nextScale();
    const auto snap = [scale](qreal value) {
        return KDecoration3::snapToPixelGrid(value, scale);
    };

    // No visible side or bottom frame in either state.
    // 最大化和非最大化状态下，两侧和底部都没有可见边框。
    setBorders(QMarginsF(0, snap(TitleBarHeight), 0, 0));
    setResizeOnlyBorders(maximized
        ? QMarginsF(0, 0, 0, 0)
        : QMarginsF(snap(ResizeGrab), 0, snap(ResizeGrab), snap(ResizeGrab)));

    // Geometry policy belongs to kos-bridge. The resolved corner property
    // shapes the titlebar, and the shadow property relays DecorationShadow.
    // Do not write another native radius or outline here.
    // 几何策略由 kos-bridge 负责。已解析的圆角属性决定标题栏的形状，
    // 阴影属性传递 DecorationShadow。这里无需再设置原生圆角半径或轮廓。

    // Runs again on bordersChanged() when the new borders are actually
    // applied; calling it here as well covers the changes that move nothing
    // buffered, such as the window being resized.
    // 新边框实际生效时，bordersChanged() 会再次触发此方法。
    // 此处也调用它，以处理窗口尺寸变化等不会改变缓冲属性的情况。
    updateDerivedGeometry();
}

void KosDecoration::updateDerivedGeometry()
{
    if (!window() || m_updatingGeometry) return;
    const QScopedValueRollback guard(m_updatingGeometry, true);
    if (m_leftButtons) m_leftButtons->setPos(QPointF(7.5, (borderTop()-28)/2));
    if (m_rightButtons) m_rightButtons->setPos(QPointF(size().width()-7.5-m_rightButtons->geometry().width(), (borderTop()-28)/2));

    setTitleBar(QRectF(0, 0, size().width(), borderTop()));
    update();
}

void KosDecoration::refreshButtonPreferences()
{
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/kos";
    const QString path = directory+"/window-buttons.json";
    for (const auto &dir : {QFileInfo(directory).path(), directory})
        if (QFileInfo::exists(dir) && !m_buttonWatcher.directories().contains(dir)) m_buttonWatcher.addPath(dir);
    if (QFileInfo::exists(path) && !m_buttonWatcher.files().contains(path)) m_buttonWatcher.addPath(path);
    QFile file(path);
    if (file.exists() && !file.open(QIODevice::ReadOnly)) return;
    const auto doc = file.isOpen() ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument(QJsonObject{});
    if (!doc.isObject()) return;
    const bool hover = doc.object().value("default").toObject().value("glyphMode").toString() == "hover";
    if (hover != m_hoverGlyphs) { m_hoverGlyphs = hover; update(); }
}
bool KosDecoration::showButtonGlyphs() const
{
    if (!m_hoverGlyphs) return true;
    for (auto *group : {m_leftButtons,m_rightButtons})
        if (group) for (auto *button : group->buttons()) if (button->isHovered()) return true;
    return false;
}

QColor KosDecoration::barColor() const
{
    auto *client = window();
    if (!client) {
        return QColor(0x2b, 0x2f, 0x36);
    }

    // The native controls share this titlebar; no background sampling.
    // 原生控件和标题栏共用同一背景，无需采样。
    return client->palette().color(QPalette::Window);
}

QColor KosDecoration::captionColor() const
{
    auto *client = window();
    if (!client) {
        return Qt::white;
    }
    QColor text = client->palette().color(QPalette::WindowText);
    if (!client->isActive()) {
        text.setAlphaF(0.55);
    }
    return text;
}

void KosDecoration::paintTitleBar(QPainter *painter)
{
    const QRectF bar(0, 0, size().width(), borderTop());
    if (bar.isEmpty()) {
        return;
    }

    // The bridge resolves one contour for content, decoration and shadow.
    // Without the bridge property this decoration retains its square bar.
    // Bridge 为窗口内容、装饰和阴影解析出同一份轮廓。
    // 缺少 Bridge 提供的属性时，此装饰的标题栏保持直角。
    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(barColor());
    const QVariant resolved = property(WindowAppearance::DecorationRadiiProperty);
    if (resolved.canConvert<QVector4D>()) {
        const QVector4D radius = resolved.value<QVector4D>();
        const WindowAppearance::CornerRadii corners{
            radius.x(), radius.y(), radius.z(), radius.w()};
        QPainterPath strip;
        strip.addRect(bar);
        // Fill the intersection instead of applying an aliased painter
        // clip: the atlas must retain antialiased, transparent top corners.
        // 直接填充交集，避免使用带锯齿的绘制裁剪，
        // 让纹理图集保留带抗锯齿过渡的透明上角。
        painter->drawPath(WindowAppearance::contourPath(
            QRectF(QPointF(), size()), corners, 0.0).intersected(strip));
    } else {
        painter->drawRect(bar);
    }
    painter->restore();

    // Neither edge of the title bar gets a hairline of its own: the bottom is
    // left bare because macOS runs the title bar into the content as one
    // continuous surface, and a hairline there reads as a crack between the
    // decoration and the client. The top edge is similarly bare -- KWin is not
    // asked for a frame around the window either (see updateLayout), so there
    // is nothing for one to line up with.
    // 标题栏的上下边缘都不绘制细线。macOS 将标题栏和内容区连成一个连续的表面，
    // 在下边缘画细线会让装饰与客户端之间看起来像是裂开了。上边缘同样留空，
    // 因为这里也未要求 KWin 给窗口绘制外框（见 updateLayout），没有可供对齐的边框。
}

void KosDecoration::paintCaption(QPainter *painter)
{
    auto *client = window();
    auto config = settings();
    if (!client || !config) {
        return;
    }

    const QString caption = client->caption();
    if (caption.isEmpty()) {
        return;
    }

    // Keep the caption centered and elide before either native button group.
    // 保持窗口标题居中，空间不足时用省略号截断，以免碰到任一侧原生按钮组。
    const qreal margin = std::max({CaptionSideMargin,
        m_leftButtons ? m_leftButtons->geometry().width()+16 : 0.,
        m_rightButtons ? m_rightButtons->geometry().width()+16 : 0.});
    const qreal available = size().width() - 2.0 * margin;
    if (available <= 0.0) {
        return;
    }

    const QRectF bar(margin, 0, available, borderTop());
    const QFontMetricsF metrics(config->font());
    const QString elided = metrics.elidedText(caption, Qt::ElideMiddle, available);

    painter->save();
    painter->setFont(config->font());
    painter->setPen(captionColor());
    const QVariant resolved = property(WindowAppearance::DecorationRadiiProperty);
    if (resolved.canConvert<QVector4D>()) {
        const QVector4D r = resolved.value<QVector4D>();
        painter->setClipPath(WindowAppearance::contourPath(QRectF(QPointF(), size()),
            WindowAppearance::CornerRadii{r.x(), r.y(), r.z(), r.w()}, 0.0),
            Qt::IntersectClip);
    }
    painter->drawText(bar, Qt::AlignCenter | Qt::TextSingleLine, elided);
    painter->restore();
}

void KosDecoration::paint(QPainter *painter, const QRectF &repaintArea)
{
    if (!window() || size().isEmpty()) {
        return;
    }

    // repaintArea is deliberately not used as a clip. KWin hands it over in
    // whole logical pixels, so under fractional scaling its bottom edge lands
    // mid-pixel: 34 logical at scale 1.25 is 42.5 device px, and clipping an
    // antialiasing painter there leaves the title bar's last device row only
    // partly covered, which reads as a seam against the client below it. The
    // compositor already limits what it takes from this painter, so the clip
    // only did harm.
    // 这里有意不使用 repaintArea 裁剪。KWin 传入的是整数逻辑像素，分数缩放时，
    // 其下边缘可能落在设备像素中间。例如缩放比例为 1.25 时，34 个逻辑像素对应
    // 42.5 个设备像素。在那里裁剪启用了抗锯齿的画笔，会使标题栏最后一行设备像素
    // 仅被部分覆盖，与下方客户端之间出现可见的接缝。合成器已经限制了取用的绘制区域，
    // 额外裁剪只会造成上述问题。
    Q_UNUSED(repaintArea)

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    paintTitleBar(painter);
    paintCaption(painter);
    if (m_leftButtons) m_leftButtons->paint(painter, repaintArea);
    if (m_rightButtons) m_rightButtons->paint(painter, repaintArea);

    painter->restore();
}

} // namespace KOS
