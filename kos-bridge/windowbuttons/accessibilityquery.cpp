#include "accessibilityquery.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <atomic>
#include <memory>

namespace KOS
{
namespace
{

// Stable wire values from the AT-SPI specification. | AT-SPI 规范中的固定协议值。
enum Role : uint { Dialog = 16, Filler = 20, Frame = 23, Panel = 39, Button = 43,
    ToggleButton = 62, Window = 69, Redundant = 86, Grouping = 99, TitleBar = 104 };
constexpr uint Showing = 1u << 25, Visible = 1u << 30;
const auto Accessible = QStringLiteral("org.a11y.atspi.Accessible");
const auto Component = QStringLiteral("org.a11y.atspi.Component");
const auto Registry = QStringLiteral("org.a11y.atspi.Registry");
const auto RootPath = QStringLiteral("/org/a11y/atspi/accessible/root");
const auto BusDaemon = QStringLiteral("org.freedesktop.DBus");
const auto BusPath = QStringLiteral("/org/freedesktop/DBus");
const auto BusName = QStringLiteral("kos-bridge-atspi");

struct Node {
    QString service, path;
    int depth = 0;
};

class Query final : public QObject
{
public:
    Query(uint pid, const QString &caption, QObject *parent,
                    std::shared_ptr<std::atomic_bool> cancelled,
          std::function<void(std::optional<AccessibleTitlebar>)> done)
                : QObject(parent), m_pid(pid), m_caption(caption), m_cancelled(std::move(cancelled)), m_done(std::move(done)) {}

    void start()
    {
        QTimer::singleShot(650, this, [this] { finish(); });
        auto bus = QDBusConnection(BusName);
        if (bus.isConnected()) {
            m_bus = bus;
            findApplications();
            return;
        }
        const auto name = QStringLiteral("org.a11y.Bus");
        request(QDBusConnection::sessionBus(), {name, QStringLiteral("/org/a11y/bus")}, name,
            QStringLiteral("GetAddress"), {}, [this](const QVariant &value) {
                const auto address = value.toString();
                // The accessibility bus is local. Do not accept remote transports or chained addresses.
                // 无障碍总线是本地总线，不接受远程传输或串联地址。
                if (!address.startsWith(QLatin1String("unix:")) || address.contains(u';')) return finish();
                QDBusConnection::disconnectFromBus(BusName);
                m_bus = QDBusConnection::connectToBus(address, BusName);
                if (!m_bus.isConnected()) return finish();
                findApplications();
            });
    }

private:
    using Reply = std::function<void(const QVariant &)>;

    void finish(std::optional<AccessibleTitlebar> result = {})
    {
        if (!m_done) return;
        auto done = std::move(m_done);
        deleteLater();
        if (!m_cancelled->load()) done(std::move(result));
    }

    void request(const QDBusConnection &bus, const Node &node, const QString &interface,
                 const QString &method, const QVariantList &args, Reply reply)
    {
        if (!m_done) return;
        if (m_cancelled->load() || ++m_calls > 160 || !bus.isConnected()) return finish();
        auto message = QDBusMessage::createMethodCall(node.service, node.path, interface, method);
        message.setArguments(args);
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 120), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, reply = std::move(reply)] {
            const auto message = watcher->reply();
            watcher->deleteLater();
            if (!m_done) return;
            if (message.type() != QDBusMessage::ReplyMessage || message.arguments().size() != 1) return finish();
            reply(message.arguments().front());
        });
    }

    void read(const Node &node, const QString &method, Reply reply)
    {
        request(m_bus, node, Accessible, method, {}, std::move(reply));
    }

    void children(const Node &node, int limit, std::function<void(QList<Node>)> reply)
    {
        read(node, QStringLiteral("GetChildren"), [this, node, limit, reply = std::move(reply)](const QVariant &value) {
            const auto arg = qvariant_cast<QDBusArgument>(value);
            if (arg.currentSignature() != QLatin1String("a(so)")) return finish();
            QList<Node> result;
            arg.beginArray();
            while (!arg.atEnd()) {
                if (result.size() >= limit) return finish();
                QString service;
                QDBusObjectPath path;
                arg.beginStructure();
                arg >> service >> path;
                arg.endStructure();
                if (service.isEmpty() || path.path().isEmpty() || path.path() == QLatin1String("/org/a11y/atspi/null")) return finish();
                // Never follow app-provided references into another process. | 不跟随应用提供的跨进程引用。
                if (node.service != Registry && service != node.service) return finish();
                if (!service.startsWith(u':')) return finish();
                result.append({service, path.path(), node.depth + 1});
            }
            arg.endArray();
            reply(std::move(result));
        });
    }

    void extents(const Node &node, std::function<void(QRectF)> reply)
    {
        // AtspiCoordType::Window=1. Global screen coordinates are unreliable on Wayland.
        // AtspiCoordType::Window=1。Wayland 上的全局屏幕坐标不可靠。
        request(m_bus, node, Component, QStringLiteral("GetExtents"), {1u},
            [this, reply = std::move(reply)](const QVariant &value) {
                // The const overloads decode rather than encode the structure.
                // const 重载用于读取结构体，而不是写入结构体。
                const auto arg = qvariant_cast<QDBusArgument>(value);
                if (arg.currentSignature() != QLatin1String("(iiii)")) return finish();
                int x, y, w, h;
                arg.beginStructure(); arg >> x >> y >> w >> h; arg.endStructure();
                if (w <= 0 || h <= 0 || w > 65536 || h > 65536 || x < -65536 || y < -65536
                    || x > 65536 || y > 65536) return finish();
                reply(QRectF(x, y, w, h));
            });
    }

    void nameOf(const Node &node, Reply reply)
    {
        request(m_bus, node, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"),
            {Accessible, QStringLiteral("Name")}, [reply = std::move(reply)](const QVariant &value) {
                reply(qvariant_cast<QDBusVariant>(value).variant());
            });
    }

    void findApplications()
    {
        children({Registry, RootPath}, 64, [this](QList<Node> nodes) {
            m_apps = std::move(nodes);
            nextApplication();
        });
    }

    void nextApplication()
    {
        if (m_apps.isEmpty()) {
            if (m_candidates.size() != 1) return finish();
            const auto frame = m_candidates.front();
            extents(frame, [this, frame](QRectF rect) {
                m_layout.frame = rect;
                auto root = frame;
                root.depth = 0;
                children(root, 24, [this](QList<Node> nodes) { m_nodes = std::move(nodes); nextTitlebar(); });
            });
            return;
        }
        const auto app = m_apps.takeFirst();
        request(m_bus, {BusDaemon, BusPath}, BusDaemon, QStringLiteral("GetConnectionUnixProcessID"), {app.service},
            [this, app](const QVariant &pid) {
                if (pid.toUInt() != m_pid) return nextApplication();
                children(app, 24, [this](QList<Node> nodes) { m_nodes = std::move(nodes); nextFrame(); });
            });
    }

    void nextFrame()
    {
        if (m_nodes.isEmpty()) return nextApplication();
        const auto node = m_nodes.takeFirst();
        read(node, QStringLiteral("GetRole"), [this, node](const QVariant &role) {
            if (role.toUInt() != Frame && role.toUInt() != Window && role.toUInt() != Dialog) return nextFrame();
            nameOf(node, [this, node](const QVariant &name) {
                if (name.toString() == m_caption) m_candidates.append(node);
                if (m_candidates.size() > 1) return finish();
                nextFrame();
            });
        });
    }

    static bool wrapper(uint role)
    {
        return role == Panel || role == Filler || role == Grouping || role == Redundant;
    }

    void nextTitlebar()
    {
        if (m_nodes.isEmpty()) {
            if (m_titlebar.path.isEmpty()) return finish();
            extents(m_titlebar, [this](QRectF rect) {
                m_layout.titlebar = rect;
                m_titlebar.depth = 0;
                m_seen.clear();
                children(m_titlebar, 20, [this](QList<Node> nodes) { m_nodes = std::move(nodes); nextItem(); });
            });
            return;
        }
        const auto node = m_nodes.takeFirst();
        if (m_seen.contains(node.path) || m_seen.size() >= 24) return finish();
        m_seen.insert(node.path);
        read(node, QStringLiteral("GetRole"), [this, node](const QVariant &value) {
            const auto role = value.toUInt();
            if (role == TitleBar) {
                if (!m_titlebar.path.isEmpty()) return finish();
                m_titlebar = node;
            }
            if (wrapper(role) && node.depth < 3) {
                return children(node, 24, [this](QList<Node> nodes) { m_nodes.append(nodes); nextTitlebar(); });
            }
            nextTitlebar();
        });
    }

    void nextItem()
    {
        if (m_nodes.isEmpty()) {
            for (const auto &rect : m_layout.buttons) if (rect.isEmpty()) return finish();
            return finish(std::move(m_layout));
        }
        const auto node = m_nodes.takeFirst();
        if (m_seen.contains(node.path) || m_seen.size() >= 24) return finish();
        m_seen.insert(node.path);
        read(node, QStringLiteral("GetRole"), [this, node](const QVariant &value) {
            const auto role = value.toUInt();
            if (wrapper(role)) {
                if (node.depth >= 3) return finish();
                return children(node, 20, [this](QList<Node> nodes) { m_nodes.append(nodes); nextItem(); });
            }
            read(node, QStringLiteral("GetState"), [this, node, role](const QVariant &value) {
                const auto arg = qvariant_cast<QDBusArgument>(value);
                if (arg.currentSignature() != QLatin1String("au")) return finish();
                uint states = 0;
                arg.beginArray();
                if (!arg.atEnd()) arg >> states;
                arg.endArray();
                if ((states & (Showing | Visible)) != (Showing | Visible)) return nextItem();
                if (role != Button && role != ToggleButton) return itemBounds(node, {});
                nameOf(node, [this, node](const QVariant &name) { itemBounds(node, accessibleControlNamed(name.toString())); });
            });
        });
    }

    void itemBounds(const Node &node, std::optional<AccessibleControl> action)
    {
        extents(node, [this, action](const QRectF &rect) {
            if (action) {
                auto &slot = m_layout.buttons[static_cast<int>(*action)];
                if (!slot.isEmpty()) return finish();
                slot = rect;
            } else {
                m_layout.otherItems.append(rect);
            }
            nextItem();
        });
    }

    uint m_pid;
    QString m_caption;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    std::function<void(std::optional<AccessibleTitlebar>)> m_done;
    QDBusConnection m_bus{BusName};
    int m_calls = 0;
    QList<Node> m_apps, m_nodes, m_candidates;
    QSet<QString> m_seen;
    Node m_titlebar;
    AccessibleTitlebar m_layout;
};

} // namespace

AccessibilityReader::AccessibilityReader(QObject *parent)
    : QObject(parent), m_worker(new QObject)
{
    // Even the initial D-Bus connection handshake must stay off the compositor thread.
    // 初次连接 D-Bus 的握手也不能占用合成器线程。
    m_thread.setObjectName(QStringLiteral("KOS AT-SPI"));
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(&m_thread, &QThread::finished, m_worker, [] { QDBusConnection::disconnectFromBus(BusName); });
    m_thread.start();
}

AccessibilityReader::~AccessibilityReader()
{
    m_thread.quit();
    m_thread.wait();
}

QObject *AccessibilityReader::query(uint pid, const QString &caption,
    std::function<void(std::optional<AccessibleTitlebar>)> done)
{
    auto *handle = new QObject(this);
    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    connect(handle, &QObject::destroyed, this, [cancelled] { cancelled->store(true); });
    auto deliver = [this, guard = QPointer<QObject>(handle), done = std::move(done)](std::optional<AccessibleTitlebar> layout) {
        QMetaObject::invokeMethod(this, [guard, done, layout = std::move(layout)]() mutable {
            if (!guard) return;
            guard->deleteLater();
            done(std::move(layout));
        }, Qt::QueuedConnection);
    };
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, pid, caption, cancelled, deliver = std::move(deliver)]() mutable {
        if (!cancelled->load()) (new Query(pid, caption, worker, cancelled, std::move(deliver)))->start();
    }, Qt::QueuedConnection);
    return handle;
}

} // namespace KOS