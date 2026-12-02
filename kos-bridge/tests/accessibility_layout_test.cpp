#include "../windowbuttons/accessibilitylayout.h"

#include <QDebug>
#include <algorithm>

using namespace KOS;

#define CHECK(condition) do { if (!(condition)) { qCritical() << __LINE__ << #condition; return 1; } } while (false)

int main()
{
    const PanelGeometry base;
    const QSizeF size(540, 320);
    const QRectF client(QPointF(), size);
    const AccessibleTitlebar layout{client, QRectF(0, 10, 540, 32),
        {QRectF(425, 12, 30, 28), QRectF(455, 12, 30, 28), QRectF(485, 12, 30, 28)},
        {QRectF(395, 12, 30, 28)}};
    const auto fit = [&](const auto &candidate) { return fitAccessibleTitlebar(candidate, base, client, size, 1.5); };
    const auto result = fit(layout);
    CHECK(result);
    CHECK(panelRect(*result, size) == QRectF(425, 12, 90, 28));
    for (int i = 0; i < 3; ++i) {
        const auto panel = panelRect(*result, size);
        CHECK(dotRect(panel.size(), *result, i).translated(panel.topLeft()).center() == layout.buttons[i].center());
    }

    // Both logical and device-pixel extents must lead to the same overlay. | 逻辑像素和设备像素应得到同一覆盖区域。
    auto physical = layout;
    const auto scale = [](const QRectF &r) { return QRectF(r.topLeft() * 1.5, r.size() * 1.5); };
    physical.frame = scale(physical.frame);
    physical.titlebar = scale(physical.titlebar);
    for (auto &button : physical.buttons) button = scale(button);
    physical.otherItems[0] = scale(physical.otherItems[0]);
    CHECK(fit(physical));
    CHECK(panelRect(*fit(physical), size) == panelRect(*result, size));

    auto invalid = layout;
    invalid.buttons[1] = {};
    CHECK(!fit(invalid));
    invalid = layout;
    std::swap(invalid.buttons[0], invalid.buttons[2]);
    CHECK(!fit(invalid));
    invalid = layout;
    invalid.otherItems[0].translate(4, 0);
    CHECK(!fit(invalid));
    invalid = layout;
    invalid.frame.setHeight(440);
    CHECK(!fit(invalid));
    invalid = layout;
    invalid.buttons[0].translate(0, 80);
    CHECK(!fit(invalid));
    CHECK(!accessibleControlNamed(u"Close tab"));
    CHECK(!accessibleControlNamed(u"关闭标签页"));
    CHECK(accessibleControlNamed(u"还原") == AccessibleControl::Maximize);
    return 0;
}