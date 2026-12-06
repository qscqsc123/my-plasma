// SPDX-License-Identifier: GPL-2.0-or-later
#include "magiclampsettings.h"

#include <KCModule>
#include <KPluginFactory>
#include <KSharedConfig>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFormLayout>
#include <QLocale>
#include <QSpinBox>

class MagicLampConfig final : public KCModule
{
    Q_OBJECT

public:
    MagicLampConfig(QObject *parent, const KPluginMetaData &data)
        : KCModule(parent, data)
        , m_duration(new QSpinBox(widget()))
    {
        setButtons(Default | Apply);
        const bool chinese = QLocale().language() == QLocale::Chinese;
        auto *layout = new QFormLayout(widget());
        m_duration->setRange(MagicLampSettings::MinimumDuration, MagicLampSettings::MaximumDuration);
        m_duration->setSingleStep(10);
        m_duration->setSuffix(chinese ? QStringLiteral(" 毫秒") : QStringLiteral(" ms"));
        layout->addRow(chinese ? QStringLiteral("动画时长") : QStringLiteral("Animation duration"), m_duration);
        connect(m_duration, &QSpinBox::valueChanged, this, &MagicLampConfig::updateButtonState);
    }

    void load() override
    {
        auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
        config->reparseConfiguration();
        m_savedDuration = MagicLampSettings::readDuration(KConfigGroup(config, QString::fromLatin1(MagicLampSettings::Group)));
        m_duration->setValue(m_savedDuration);
        updateButtonState();
    }

    void save() override
    {
        KConfigGroup settings(KSharedConfig::openConfig(QStringLiteral("kwinrc")), QString::fromLatin1(MagicLampSettings::Group));
        settings.writeEntry(MagicLampSettings::DurationKey, m_duration->value());
        if (!settings.sync()) {
            return;
        }
        m_savedDuration = m_duration->value();
        updateButtonState();

        // 文件写入成功后通知合成器，之后开始的动画立即使用新时长。
        auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"),
            QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
        message << QStringLiteral("ex-magiclamp");
        QDBusConnection::sessionBus().send(message);
    }

    void defaults() override
    {
        m_duration->setValue(MagicLampSettings::DefaultDuration);
    }

private:
    void updateButtonState()
    {
        setNeedsSave(m_duration->value() != m_savedDuration);
        setRepresentsDefaults(m_duration->value() == MagicLampSettings::DefaultDuration);
    }

    QSpinBox *m_duration;
    int m_savedDuration = MagicLampSettings::DefaultDuration;
};

K_PLUGIN_FACTORY(MagicLampConfigFactory, registerPlugin<MagicLampConfig>();)

#include "magiclampconfig.moc"