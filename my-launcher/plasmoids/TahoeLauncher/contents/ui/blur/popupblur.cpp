// SPDX-License-Identifier: GPL-2.0-or-later
#include <KWindowEffects>
#include <Plasma/Theme>
#include <QEvent>
#include <QPainterPath>
#include <QPointer>
#include <QQmlExtensionPlugin>
#include <QRegion>
#include <QWindow>
#include <qqml.h>

class PopupBlur : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY enabledChanged)
    Q_PROPERTY(qreal radius MEMBER m_radius NOTIFY radiusChanged)

public:
    PopupBlur()
    {
        connect(this, &PopupBlur::enabledChanged, this, &PopupBlur::scheduleUpdate);
        connect(this, &PopupBlur::radiusChanged, this, &PopupBlur::scheduleUpdate);
        connect(&m_theme, &Plasma::Theme::themeChanged, this, &PopupBlur::scheduleUpdate);
    }

    QWindow *window() const { return m_window; }

    void setWindow(QWindow *window)
    {
        if (window == m_window) {
            return;
        }
        if (m_window) {
            m_window->removeEventFilter(this);
        }
        m_window = window;
        if (m_window) {
            m_window->installEventFilter(this);
        }
        Q_EMIT windowChanged();
        scheduleUpdate();
    }

Q_SIGNALS:
    void windowChanged();
    void enabledChanged();
    void radiusChanged();

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Show:
        case QEvent::Expose:
        case QEvent::Move:
        case QEvent::Resize:
            scheduleUpdate();
            break;
        default:
            break;
        }
        return false;
    }

private:
    void scheduleUpdate()
    {
        if (m_updatePending) {
            return;
        }
        m_updatePending = true;
        // Dialog 在处理窗口事件时刷新主题效果，随后再应用玻璃遮罩。
        // Dialog refreshes theme effects during window events. Apply the glass region afterwards.
        QMetaObject::invokeMethod(this, [this] {
            m_updatePending = false;
            if (!m_window || !m_window->isExposed()) {
                return;
            }
            const QRect bounds(QPoint(0, 0), m_window->size());
            QPainterPath path;
            path.addRoundedRect(bounds, m_radius, m_radius);
            KWindowEffects::enableBlurBehind(m_window, m_enabled && !bounds.isEmpty(), QRegion(path.toFillPolygon().toPolygon()));
        }, Qt::QueuedConnection);
    }

    QPointer<QWindow> m_window;
    Plasma::Theme m_theme;
    qreal m_radius = 0;
    bool m_enabled = false;
    bool m_updatePending = false;
};

class LauncherBlurPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    void registerTypes(const char *uri) override
    {
        qmlRegisterType<PopupBlur>(uri, 1, 0, "PopupBlur");
    }
};

#include "popupblur.moc"