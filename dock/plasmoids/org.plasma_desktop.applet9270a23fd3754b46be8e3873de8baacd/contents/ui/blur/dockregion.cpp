// SPDX-License-Identifier: GPL-2.0-or-later
#include <QFile>
#include <QPainterPath>
#include <QPointer>
#include <QQmlContext>
#include <QRegion>
#include <QQmlExtensionPlugin>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QVariantList>
#include <qqml.h>
#include <optional>

class DockRegion : public QObject
{
    Q_OBJECT

public:
    ~DockRegion() override
    {
        resetFloatingPadding();
    }

    // 按 Panel.qml 的 ID 查找底板，避免依赖随背景提示变化的 SVG 路径。
    // Find the backdrops by their Panel.qml IDs, independently of the changing SVG paths.
    Q_INVOKABLE QVariantList panelBackgroundLayers(QObject *panel) const
    {
        auto *context = qmlContext(panel);
        QVariantList layers;
        if (!context) {
            return layers;
        }
        for (const auto &name : {QStringLiteral("translucentItem"), QStringLiteral("opaqueItem"),
                                 QStringLiteral("floatingTranslucentItem"), QStringLiteral("floatingOpaqueItem")}) {
            auto *layer = context->objectForName(name);
            if (!layer) {
                return {};
            }
            layers.append(QVariant::fromValue(layer));
        }
        return layers;
    }

    // 返回 Plasma 原生面板可直接使用的圆角区域。
    // Return a rounded region that the native Plasma panel can use directly.
    Q_INVOKABLE QRegion roundedRect(const QRectF &bounds, qreal radius) const
    {
        QPainterPath path;
        path.addRoundedRect(bounds, radius, radius);
        return QRegion(path.toFillPolygon().toPolygon());
    }

    // Panel.qml 的浮动边距是只读的，取自隐藏的主题 SVG。替换此实例的尺寸提示即可保留原生窗口几何、动画和避让。
    // Panel.qml reads its floating padding from a hidden theme SVG. Supply sizing hints for this instance so Plasma keeps managing its window, animation, and dodge behavior.
    Q_INVOKABLE void setFloatingPadding(QObject *panel, QObject *window, int left, int top, int right, int bottom)
    {
        const auto *context = qmlContext(panel);
        auto *frame = context ? context->objectForName(QStringLiteral("floatingPanelSvg")) : nullptr;
        if (frame != m_floatingFrame || window != m_panelWindow) {
            resetFloatingPadding();
        }
        if (!frame || !window || window->metaObject()->indexOfSlot("updateFloating()") < 0) {
            return;
        }

        const QString path = paddingSvg(left, top, right, bottom);
        const QString current = frame->property("imagePath").toString();
        if (path.isEmpty() || current == path || !frame->setProperty("imagePath", path)) {
            return;
        }
        if (!m_floatingFrame) {
            m_floatingFrame = frame;
            m_panelWindow = window;
            m_themeFramePath = current;
        }
        QMetaObject::invokeMethod(window, "updateFloating", Qt::QueuedConnection);
    }

    Q_INVOKABLE void resetFloatingPadding()
    {
        if (m_floatingFrame) {
            m_floatingFrame->setProperty("imagePath", m_themeFramePath);
            if (m_panelWindow) {
                QMetaObject::invokeMethod(m_panelWindow, "updateFloating", Qt::QueuedConnection);
            }
        }
        m_floatingFrame.clear();
        m_panelWindow.clear();
    }

private:
    QString paddingSvg(int left, int top, int right, int bottom)
    {
        if (!m_paddingDir) {
            m_paddingDir.emplace();
        }
        if (!m_paddingDir->isValid()) {
            return {};
        }

        const QString path = m_paddingDir->filePath(QStringLiteral("%1-%2-%3-%4.svg").arg(left).arg(top).arg(right).arg(bottom));
        if (QFile::exists(path)) {
            return path;
        }

        // 边片尺寸就是浮动边距。尺寸为零时，KSvg 也会读出零边距。
        // Edge element sizes define the floating padding. A zero-sized element gives KSvg a zero margin.
        const QString svg = QStringLiteral(
            "<svg xmlns='http://www.w3.org/2000/svg' width='%1' height='%2'>"
            "<rect id='floating-center' width='1' height='1'/>"
            "<rect id='floating-left' width='%3' height='1'/>"
            "<rect id='floating-top' width='1' height='%4'/>"
            "<rect id='floating-right' width='%5' height='1'/>"
            "<rect id='floating-bottom' width='1' height='%6'/>"
            "</svg>");
        const QByteArray data = svg.arg(qMax(1, qMax(left, right))).arg(qMax(1, qMax(top, bottom)))
                                    .arg(left).arg(top).arg(right).arg(bottom).toUtf8();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            return {};
        }
        return path;
    }

    QPointer<QObject> m_floatingFrame;
    QPointer<QObject> m_panelWindow;
    QString m_themeFramePath;
    std::optional<QTemporaryDir> m_paddingDir;
};

class DockRegionPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    void registerTypes(const char *uri) override
    {
        qmlRegisterType<DockRegion>(uri, 1, 0, "DockRegion");
    }
};

#include "dockregion.moc"