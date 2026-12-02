// SPDX-License-Identifier: GPL-2.0-or-later
#include <QPainterPath>
#include <QRegion>
#include <QQmlExtensionPlugin>
#include <qqml.h>

class DockRegion : public QObject
{
    Q_OBJECT

public:
    // 返回 Plasma 原生面板可直接使用的圆角区域。
    // Return a rounded region that the native Plasma panel can use directly.
    Q_INVOKABLE QRegion roundedRect(const QRectF &bounds, qreal radius) const
    {
        QPainterPath path;
        path.addRoundedRect(bounds, radius, radius);
        return QRegion(path.toFillPolygon().toPolygon());
    }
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