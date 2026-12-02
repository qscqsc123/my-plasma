#include "windowbuttons/windowrules.h"

#include <KCModule>
#include <KPluginFactory>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

namespace KOS
{

class BridgeConfig final : public KCModule
{
    Q_OBJECT

public:
    BridgeConfig(QObject *parent, const KPluginMetaData &data)
        : KCModule(parent, data)
    {
        setButtons(NoAdditionalButton);
        auto *layout = new QVBoxLayout(widget());
        auto *heading = new QLabel(text("Hidden window buttons", "已隐藏的窗口按钮"), widget());
        m_list = new QListWidget(widget());
        heading->setBuddy(m_list);
        m_list->setAccessibleName(heading->text());
        m_restore = new QPushButton(text("Restore selected buttons", "恢复选中的按钮"), widget());
        m_restore->setAutoDefault(false);
        m_status = new QLabel(widget());
        m_status->setWordWrap(true);
        layout->addWidget(heading);
        layout->addWidget(m_list);
        layout->addWidget(m_status);
        layout->addWidget(m_restore, 0, Qt::AlignRight);

        connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
            m_restore->setEnabled(row >= 0);
        });
        connect(m_restore, &QPushButton::clicked, this, &BridgeConfig::restoreSelected);
        load();
    }

    void load() override
    {
        m_store.load();
        m_hidden = m_store.hiddenRules();
        m_list->clear();
        for (const auto &match : std::as_const(m_hidden)) {
            QStringList fields;
            if (!match.className.isEmpty()) fields.append(match.className);
            if (!match.title.isEmpty()) fields.append(match.title);
            if (!match.titleRegex.isEmpty()) fields.append(match.titleRegex);
            if (!match.role.isEmpty()) fields.append(match.role);
            if (match.hasType) fields.append(match.toJson().value(QStringLiteral("type")).toString());
            m_list->addItem(fields.join(QStringLiteral(" · ")));
        }
        m_list->setCurrentRow(m_hidden.isEmpty() ? -1 : 0);
        m_restore->setEnabled(!m_hidden.isEmpty());
        m_status->setText(m_hidden.isEmpty() ? text("No hidden buttons.", "没有已隐藏的按钮。") : QString());
    }

private:
    static QString text(const char *english, const char *chinese)
    {
        return QString::fromUtf8(QLocale().language() == QLocale::Chinese ? chinese : english);
    }

    void restoreSelected()
    {
        const int row = m_list->currentRow();
        if (row < 0 || row >= m_hidden.size()) return;
        const auto matcher = m_hidden.at(row);
        if (!m_store.restoreHiddenRule(matcher)) {
            load();
            m_status->setText(text("Could not restore the rule. The list has been refreshed.",
                "未能恢复这条规则，列表已刷新。"));
            return;
        }

        load();
        m_status->setText(text("Buttons restored.", "已恢复按钮。"));
        auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
        message << QStringLiteral("kos_bridge");
        auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
        connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
            if (call->isError()) {
                m_status->setText(text("Change saved. It will take effect the next time KOS Bridge loads.",
                    "已保存，下次加载 KOS Bridge 时生效。"));
            }
            call->deleteLater();
        });
    }

    WindowRuleStore m_store;
    QList<WindowMatcher> m_hidden;
    QListWidget *m_list;
    QPushButton *m_restore;
    QLabel *m_status;
};

} // namespace KOS

K_PLUGIN_FACTORY(BridgeConfigFactory, registerPlugin<KOS::BridgeConfig>();)

#include "bridgeconfig.moc"