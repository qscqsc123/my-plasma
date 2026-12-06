// SPDX-License-Identifier: GPL-2.0-or-later
#include <KWayland/Client/surface.h>
#include <Plasma/Applet>
#include <Plasma/Containment>
#include <PlasmaQuick/ContainmentView>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QGuiApplication>
#include <QPainterPath>
#include <QPointer>
#include <QQmlContext>
#include <QRegion>
#include <QQmlExtensionPlugin>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantList>
#include <QWindow>
#include <qqml.h>
#include <optional>

class TaskPanels : public QObject
{
public:
    explicit TaskPanels(QGuiApplication *app)
        : QObject(app)
        , m_lampWatcher(QStringLiteral("org.plasma_desktop.MagicLamp"), QDBusConnection::sessionBus(),
                        QDBusServiceWatcher::WatchForRegistration, this)
    {
        qDBusRegisterMetaType<QList<uint>>();
        m_update.setSingleShot(true);
        connect(&m_update, &QTimer::timeout, this, &TaskPanels::publish);
        connect(&m_lampWatcher, &QDBusServiceWatcher::serviceRegistered, this, &TaskPanels::publish);
        app->installEventFilter(this);
        scheduleUpdate();
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if ((event->type() == QEvent::PlatformSurface || event->type() == QEvent::Show)
            && qobject_cast<PlasmaQuick::ContainmentView *>(object)) {
            scheduleUpdate();
        }
        return false;
    }

private:
    void scheduleUpdate()
    {
        m_update.start();
    }

    void publish()
    {
        QList<uint> taskManagers;
        QList<uint> docks;
        for (auto *window : QGuiApplication::allWindows()) {
            auto *view = qobject_cast<PlasmaQuick::ContainmentView *>(window);
            if (!view) {
                continue;
            }
            connect(view, &PlasmaQuick::ContainmentView::containmentChanged, this, &TaskPanels::scheduleUpdate, Qt::UniqueConnection);
            auto *containment = view->containment();
            auto *surface = containment ? KWayland::Client::Surface::fromWindow(view) : nullptr;
            if (!surface) {
                continue;
            }
            connect(containment, &Plasma::Containment::appletAdded, this, &TaskPanels::scheduleUpdate, Qt::UniqueConnection);
            connect(containment, &Plasma::Containment::appletRemoved, this, &TaskPanels::scheduleUpdate, Qt::UniqueConnection);
            for (const auto *applet : containment->applets()) {
                const QString id = applet->pluginMetaData().pluginId();
                if (id == QStringLiteral("org.kde.plasma.icontasks") || id == QStringLiteral("org.kde.plasma.taskmanager")) {
                    connect(applet, &Plasma::Applet::destroyedChanged, this, &TaskPanels::scheduleUpdate, Qt::UniqueConnection);
                    if (!applet->destroyed()) {
                        taskManagers.append(surface->id());
                    }
                } else if (id == QStringLiteral("org.plasma_desktop.applet9270a23fd3754b46be8e3873de8baacd")) {
                    connect(applet, &Plasma::Applet::destroyedChanged, this, &TaskPanels::scheduleUpdate, Qt::UniqueConnection);
                    if (!applet->destroyed()) {
                        docks.append(surface->id());
                    }
                }
            }
        }
        auto call = QDBusMessage::createMethodCall(QStringLiteral("org.plasma_desktop.MagicLamp"),
            QStringLiteral("/TaskPanels"), QStringLiteral("org.plasma_desktop.MagicLamp.TaskPanels"), QStringLiteral("setPanels"));
        call.setAutoStartService(false);
        call << QVariant::fromValue(taskManagers) << QVariant::fromValue(docks);
        QDBusConnection::sessionBus().send(call);
    }

    QDBusServiceWatcher m_lampWatcher;
    QTimer m_update;
};

class DockRegion : public QObject
{
    Q_OBJECT

public:
    DockRegion()
    {
        // Track the other panels even if the Dock applet is removed.
        if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
            static const auto panels = new TaskPanels(qGuiApp);
        }
    }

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