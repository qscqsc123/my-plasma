#pragma once

#include <KDecoration3/Decoration>

// The QVariantList default argument below is instantiated by moc, which needs
// QVariant complete rather than merely forward-declared.
// moc 会实例化下方 QVariantList 类型的默认实参，因此需要 QVariant 的完整定义。
#include <QVariant>
#include <QFileSystemWatcher>
#include <KDecoration3/DecorationButtonGroup>

namespace KOS
{

// Native server-side frame and controls; Bridge supplies only appearance policy.
// 提供原生的服务端窗口框架和控件，Bridge 只提供外观策略。
class KosDecoration final : public KDecoration3::Decoration
{
    Q_OBJECT

public:
    explicit KosDecoration(QObject *parent = nullptr, const QVariantList &args = {});
    ~KosDecoration() override;

    bool init() override;
    void paint(QPainter *painter, const QRectF &repaintArea) override;

public:
    bool showButtonGlyphs() const;

private:
    void refreshButtonPreferences();
    bool event(QEvent *event) override;
    // Borders are double-buffered through DecorationState: borderTop() still
    // reports the previous value right after setBorders(). So the buffered
    // properties are written here...
    // 边框通过 DecorationState 双缓冲。刚调用 setBorders() 时，
    // borderTop() 仍返回旧值，所以在这里写入缓冲属性……
    void updateLayout();
    // ...and everything derived from the applied geometry is written from
    // here, which also runs on bordersChanged() once the compositor has taken
    // the new state.
    // ……并在这里更新一切依赖已生效几何数据的值。合成器采用新状态后，
    // bordersChanged() 也会触发此方法。
    void updateDerivedGeometry();

    QColor barColor() const;
    QColor captionColor() const;

    void paintTitleBar(QPainter *painter);
    void paintCaption(QPainter *painter);
    KDecoration3::DecorationButtonGroup *m_leftButtons = nullptr;
    KDecoration3::DecorationButtonGroup *m_rightButtons = nullptr;
    QFileSystemWatcher m_buttonWatcher;
    bool m_hoverGlyphs = false;
    bool m_updatingGeometry = false;
    bool m_bridgeShadowActive = false;
    std::shared_ptr<KDecoration3::DecorationShadow> m_shadowBeforeBridge;
};

} // namespace KOS
