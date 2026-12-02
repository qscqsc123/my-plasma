// Tests for the parts of the effect that decide where a panel goes: the
// geometry the adjust gesture works in, the tiling menu that hangs from it, the
// rule list, and the four-step resolution that picks between them.
// 测试特效中决定面板位置的各部分：调整手势操作的几何、挂在面板下方的平铺菜单、
// 规则列表，以及在这些规则之间进行选择的四步解析。
//
// These three are deliberately free of KWin headers -- panelgeometry.h,
// tilemenu.h and windowrules.h use their own value types and a window type as an
// int -- so they can be exercised here without a compositor. Everything that
// needs a compositor (the painting, the tint, the pointer) is manual
// verification.
// 这三个模块刻意避开 KWin 头文件。panelgeometry.h、tilemenu.h 和 windowrules.h
// 使用自己的值类型，并用 int 表示窗口类型，因而可以在没有合成器时测试。
// 绘制、取色和指针等需要合成器的行为由人工验证。
//
// Built with -DKOS_BRIDGE_BUILD_TESTS=ON, and run through ctest.
// 用 -DKOS_BRIDGE_BUILD_TESTS=ON 构建，再通过 ctest 运行。

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>

#include "windowbuttons/adjustbar.h"
#include "windowbuttons/buttonconfig.h"
#include "windowbuttons/panelgeometry.h"
#include "windowbuttons/tilemenu.h"
#include "windowbuttons/windowrules.h"

using namespace KOS;

namespace
{

int g_checks = 0;
int g_failures = 0;
QTemporaryDir *g_dir = nullptr;

void check(bool condition, const char *expression, int line)
{
    ++g_checks;
    if (condition) {
        return;
    }
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
}

// The values here come out of JSON and out of pointer motion, so they are
// compared with a tolerance rather than exactly.
// 这些值来自 JSON 和指针移动，因此比较时允许一定误差。
bool near(qreal a, qreal b)
{
    return std::abs(a - b) <= 0.01;
}

#define CHECK(condition) check((condition), #condition, __LINE__)

QString dataHome()
{
    return g_dir->path() + QStringLiteral("/data");
}

QString configHome()
{
    return g_dir->path() + QStringLiteral("/config");
}

QString rulesPath()
{
    return dataHome() + QStringLiteral("/kos/window-buttons-rules.json");
}

void writeFile(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::fprintf(stderr, "FAIL cannot write %s\n", qPrintable(path));
        ++g_failures;
        return;
    }
    file.write(bytes);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

void writeUserConfig(const QByteArray &json)
{
    writeFile(configHome() + QStringLiteral("/kos/window-buttons.json"), json);
}

void writeKwinrc(const QByteArray &decoration)
{
    writeFile(configHome() + QStringLiteral("/kwinrc"),
              "[org.kde.kdecoration2]\nlibrary=" + decoration + "\n");
}

void removeRulesFile()
{
    QFile::remove(rulesPath());
}

WindowQuery query(const QString &windowClass, const QString &caption = {},
                  int type = 0, const QString &role = {})
{
    WindowQuery q;
    q.windowClass = windowClass;
    q.caption = caption;
    q.type = type;
    q.role = role;
    return q;
}

WindowMatcher classMatcher(const QString &windowClass)
{
    WindowMatcher matcher;
    matcher.className = windowClass;
    return matcher;
}

QRectF unclipped(const PanelGeometry &geometry, qreal width = 1200, qreal height = 700)
{
    return panelRectUnclipped(geometry, QSizeF(width, height));
}

// ---------------------------------------------------------------------------
// What a rule matches
// 规则的匹配对象
// ---------------------------------------------------------------------------

void testMatchers()
{
    // A rule that names nothing would match every window, which no rule ever
    // means. It is a mistake, and it is dropped rather than widened.
    // 不指定任何条件的规则会匹配所有窗口，这并非规则本意。此类错误规则会被丢弃。
    const WindowMatcher empty;
    CHECK(empty.isEmpty());
    CHECK(!empty.matches(query(QStringLiteral("firefox"))));

    // A class is matched whole, or as any one of its whitespace-separated
    // tokens: WM_CLASS arrives as "instance class" and a key of "code" has
    // always matched "code code".
    // 可匹配完整的类名，也可匹配其中由空白分隔的任一项。WM_CLASS 的格式是
    // "instance class"，所以键 "code" 一直能匹配 "code code"。
    const WindowMatcher code = classMatcher(QStringLiteral("code"));
    CHECK(code.matches(query(QStringLiteral("code"))));
    CHECK(code.matches(query(QStringLiteral("code code"))));
    CHECK(!code.matches(query(QStringLiteral("vscodium"))));
    CHECK(!code.matches(query(QStringLiteral(""))));
    CHECK(code.specificity() == 1);

    WindowMatcher titled = code;
    titled.title = QStringLiteral("Untitled — 1");
    CHECK(titled.matches(query(QStringLiteral("code"), QStringLiteral("Untitled — 1"))));
    CHECK(!titled.matches(query(QStringLiteral("code"), QStringLiteral("other"))));
    CHECK(titled.specificity() == 2);

    // The regex is a key of its own, so a title that contains a bracket cannot
    // silently turn into a broken pattern.
    // 正则表达式使用独立的键，避免含括号的标题被误当作无效的正则表达式。
    WindowMatcher regex;
    regex.titleRegex = QStringLiteral("^Picture-in-Picture");
    CHECK(regex.matches(query(QStringLiteral("firefox"),
                              QStringLiteral("Picture-in-Picture — video"))));
    CHECK(!regex.matches(query(QStringLiteral("firefox"), QStringLiteral("Mozilla"))));

    // The role is empty on every Wayland window, so a rule that sets one simply
    // never matches there.
    // 所有 Wayland 窗口的角色都为空，因此指定角色的规则在 Wayland 下永远不会匹配。
    WindowMatcher roled;
    roled.role = QStringLiteral("mainwindow");
    CHECK(!roled.matches(query(QStringLiteral("code"))));
    CHECK(roled.matches(query(QStringLiteral("code"), {}, 0,
                              QStringLiteral("mainwindow"))));

    // The type is compared only when the rule names one.
    // 仅在规则指定窗口类型时比较它。
    WindowMatcher typed;
    typed.hasType = true;
    typed.type = 5; // dialog / 对话框
    CHECK(typed.matches(query(QStringLiteral("dolphin"), {}, 5)));
    CHECK(!typed.matches(query(QStringLiteral("dolphin"), {}, 0)));

    // Specificity is how many things a rule says about a window, and it is what
    // orders two rules that both match.
    // 具体程度由规则指定的窗口属性数量决定，用于排序两条同时匹配的规则。
    CHECK(!moreSpecific(code, titled));
    CHECK(moreSpecific(titled, code));

    // Parsing.
    // 解析。
    bool ok = false;
    WindowMatcher parsed = WindowMatcher::fromJson(
        QJsonObject{{"class", "firefox"}, {"type", "dialog"}}, &ok);
    CHECK(ok);
    CHECK(parsed.matches(query(QStringLiteral("firefox"), {}, 5)));
    CHECK(!parsed.matches(query(QStringLiteral("firefox"), {}, 0)));

    WindowMatcher::fromJson(QJsonObject{{"type", "not-a-type"}}, &ok);
    CHECK(!ok);
    WindowMatcher::fromJson(QJsonObject{{"titleRegex", "([unclosed"}}, &ok);
    CHECK(!ok);
    WindowMatcher::fromJson(QJsonObject{{"class", "firefox"}}, &ok);
    CHECK(ok);

    // The key is what makes two rules the same rule.
    // 规则键决定两条规则是否为同一条规则。
    CHECK(classMatcher(QStringLiteral("a")).canonicalKey()
          != classMatcher(QStringLiteral("b")).canonicalKey());
    CHECK(classMatcher(QStringLiteral("a")).canonicalKey()
          != titled.canonicalKey());
}

// ---------------------------------------------------------------------------
// Where the panel is
// 面板的位置
// ---------------------------------------------------------------------------

void testGeometry()
{
    PanelGeometry geometry;
    geometry.offset.x = 10;
    geometry.offset.y = 6;

    const QSizeF window(1200, 700);
    const QRectF rect = unclipped(geometry);
    CHECK(near(rect.width(), 3 * 14 + 2 * 14 + 2 * 4.5));
    CHECK(near(rect.height(), 14 + 2 * 4.5));
    // Pinned to the right edge by `offset.x`, measured from that edge.
    // 以右边缘为锚点，`offset.x` 从右边缘量起。
    CHECK(near(rect.right(), window.width() - 10));

    // The gesture derives the geometry from a top-left corner, and the two have
    // to agree: this is what makes a drag and a nudge the same operation.
    // 手势从左上角推导出几何，两种表示必须一致，才能让拖动和微调走同一套逻辑。
    const PanelGeometry round =
        panelGeometryFromTopLeft(geometry, window, panelOrigin(geometry, window));
    CHECK(round.position == ButtonPosition::Right);
    CHECK(near(round.offset.x, geometry.offset.x));
    CHECK(near(round.offset.y, geometry.offset.y));
    CHECK(sameGeometry(round, geometry));

    // Across the middle of the window the side flips, and it flips without a
    // jump: both branches meet at x = (windowWidth - panelWidth) / 2, so the
    // panel moves continuously through the middle even though the field that
    // describes it does not.
    // 越过窗口中点会切换锚定侧。两个分支在 x = (windowWidth - panelWidth) / 2
    // 相接，因此即使描述面板位置的字段改变，面板也会连续移动。
    const qreal middle = (window.width() - rect.width()) / 2.0;
    const PanelGeometry justLeft = panelGeometryFromTopLeft(
        geometry, window, QPointF(middle - 0.5, 6));
    const PanelGeometry justRight = panelGeometryFromTopLeft(
        geometry, window, QPointF(middle + 0.5, 6));
    CHECK(justLeft.position == ButtonPosition::Left);
    CHECK(justRight.position == ButtonPosition::Right);
    CHECK(near(unclipped(justLeft).x(), middle - 0.5));
    CHECK(near(unclipped(justRight).x(), middle + 0.5));
    // The two branches meet at the middle: the offset that describes the panel
    // is the same on both sides of the flip, so nothing jumps.
    // 两个分支在中点处相接，切换前后的面板偏移量相同，因此位置不会跳变。
    CHECK(near(justLeft.offset.x, justRight.offset.x));

    // Off the window, the panel stops at the edge rather than leaving it.
    // 拖到窗口外时，面板停在窗口边缘。
    const PanelGeometry far = panelGeometryFromTopLeft(geometry, window,
                                                       QPointF(5000, 5000));
    CHECK(near(unclipped(far).right(), window.width()));
    CHECK(near(unclipped(far).bottom(), window.height()));
    const PanelGeometry negative = panelGeometryFromTopLeft(geometry, window,
                                                            QPointF(-50, -50));
    CHECK(near(unclipped(negative).x(), 0));
    CHECK(near(unclipped(negative).y(), 0));

    // A nudge is a drag by a delta, through the same path.
    // 微调相当于拖动一个增量，走同一套逻辑。
    const PanelGeometry nudgedGeometry = nudged(geometry, window, QPointF(-20, 4));
    CHECK(near(unclipped(nudgedGeometry).x(), rect.x() - 20));
    CHECK(near(unclipped(nudgedGeometry).y(), rect.y() + 4));

    // Resizing leaves `offset` alone, so the panel grows away from the edge it
    // is pinned to rather than away from its own middle.
    // 调整大小不改变 `offset`，因此面板从锚定边向外扩展。
    const PanelGeometry bigger =
        resized(geometry, GeometryField::DotSize, 4);
    CHECK(near(bigger.buttonSize, 18));
    CHECK(near(bigger.offset.x, geometry.offset.x));
    CHECK(near(bigger.offset.y, geometry.offset.y));
    CHECK(near(unclipped(bigger).right(), window.width() - 10));

    // And it clamps.
    // 调整后的值也会限制在允许范围内。
    CHECK(near(resized(geometry, GeometryField::DotSize, 1000).buttonSize,
               MaxButtonSize));
    CHECK(near(resized(geometry, GeometryField::DotSize, -1000).buttonSize,
               MinButtonSize));
    CHECK(near(resized(geometry, GeometryField::Spacing, -1000).buttonSpacing,
               0.0));
    CHECK(near(resized(geometry, GeometryField::Padding, 1000).panelPadding,
               MaxPanelPadding));

    // The horizontal padding's sentinel means "the same as the vertical one",
    // and follows it.
    // 水平内边距的特殊值表示与垂直内边距相同，并随之变化。
    PanelGeometry paddingGeometry = geometry;
    paddingGeometry.panelPaddingX = -1;
    CHECK(near(effectivePanelPaddingX(paddingGeometry), paddingGeometry.panelPadding));
    paddingGeometry.panelPadding = 8;
    CHECK(near(effectivePanelPaddingX(paddingGeometry), 8));
    // Set explicitly, it is a decision of its own and does not follow.
    // 显式设置后，水平内边距成为独立值，不再随垂直内边距变化。
    paddingGeometry.panelPaddingX = 2;
    paddingGeometry.panelPadding = 12;
    CHECK(near(effectivePanelPaddingX(paddingGeometry), 2));

    // What "the same" means: the sentinel is resolved first, so -1 and an
    // explicit value equal to panelPadding are the same panel.
    // 判定是否相同前先解析特殊值，因此 -1 和显式设置为 panelPadding 的值会得到同样的面板。
    PanelGeometry sentinel = geometry;
    sentinel.panelPaddingX = -1;
    PanelGeometry explicitPadding = sentinel;
    explicitPadding.panelPaddingX = explicitPadding.panelPadding;
    CHECK(sameGeometry(sentinel, explicitPadding));
    CHECK(!sameGeometry(sentinel, resized(sentinel, GeometryField::DotSize, 1)));

    // Values that came from a text file go through the same clamp the gesture
    // does, sentinel and all.
    // 从文本文件读入的值也走手势使用的限幅逻辑，包括特殊值。
    PanelGeometry absurd;
    absurd.buttonSize = 1e6;
    absurd.panelPaddingX = -1;
    absurd.offset.x = -20;
    const PanelGeometry bounded = clamped(absurd);
    CHECK(near(bounded.buttonSize, MaxButtonSize));
    CHECK(near(bounded.offset.x, 0));
    CHECK(near(bounded.panelPaddingX, -1));

    // The three lights sit inside the panel, in the middle of its height.
    // 三个灯位于面板内，并在垂直方向居中。
    const QSizeF panelSize(rect.width(), rect.height());
    const QRectF close = dotRect(panelSize, geometry, 0);
    const QRectF maximize = dotRect(panelSize, geometry, 2);
    CHECK(close.left() >= 0 && maximize.right() <= panelSize.width());
    CHECK(near(close.center().y(), panelSize.height() / 2.0));
    CHECK(close.left() < close.right());
    CHECK(close.right() <= maximize.left());

    const QRectF box(0, 0, 100, 34);
    PanelGeometry shape;
    shape.buttonSize = 20;
    shape.buttonSpacing = 10;
    shape.panelPadding = 7;
    shape.panelPaddingX = 10;
    const PanelWindowContour rounded{QSizeF(500, 300), {18, 18, 18, 18}};
    const PanelWindowContour square{rounded.size, {}};
    for (auto side : {ButtonPosition::Left, ButtonPosition::Right}) {
        shape.position = side;
        shape.offset = AppOffset{40, 40};
        const auto floating = panelBackgroundPath(box, shape, rounded);
        for (const QPointF p : {QPointF(1, 1), QPointF(99, 1),
                                QPointF(1, 33), QPointF(99, 33)})
            CHECK(!floating.contains(p));
        CHECK(floating.contains(box.center()));
        CHECK(panelFlushMask(shape) == 0);

        const int sideMask = side == ButtonPosition::Left ? PanelFlushLeft : PanelFlushRight;
        // Single-edge contact is not a window corner. No artificial cutout.
        // 只接触一条边时未触及窗口角，无需额外裁切。
        shape.offset = AppOffset{0, 40};
        CHECK(panelFlushMask(shape) == sideMask);
        const auto sideOnly = panelBackgroundPath(box, shape, rounded);
        shape.offset = AppOffset{40, 0};
        CHECK(panelFlushMask(shape) == PanelFlushTop);
        const auto topOnly = panelBackgroundPath(box, shape, rounded);
        for (const QPointF p : {QPointF(1, 1), QPointF(99, 1),
                                QPointF(1, 33), QPointF(99, 33)}) {
            CHECK(sideOnly.contains(p));
            CHECK(topOnly.contains(p));
        }
        // A side-only panel near the top follows the translated window arc,
        // not a fresh quarter circle at the panel's own top corner.
        // 仅贴侧边且靠近顶部的面板应沿用平移后的窗口圆弧，无需在自身顶角另画四分之一圆。
        shape.offset = AppOffset{0, 4};
        const QPointF shiftedCorner(side == ButtonPosition::Left ? 9 : 91, 1);
        CHECK(panelBackgroundPath(box, shape, rounded).contains(shiftedCorner));
        shape.offset = AppOffset{0, 0};
        CHECK(panelFlushMask(shape) == (PanelFlushTop | sideMask));
        const QPointF outer(side == ButtonPosition::Left ? 1 : 99, 1);
        CHECK(!panelBackgroundPath(box, shape, rounded).contains(outer));
        // A square/maximized native contour must leave no circular gap.
        // 原生轮廓为直角或窗口已最大化时，不能留下圆形缺口。
        CHECK(panelBackgroundPath(box, shape, square).contains(outer));
        const PanelWindowContour smallRadius{rounded.size, {6, 6, 6, 6}};
        const QPointF nearCorner(side == ButtonPosition::Left ? 5 : 95, 1);
        CHECK(panelBackgroundPath(box, shape, smallRadius).contains(nearCorner));
        CHECK(!panelBackgroundPath(box, shape, rounded).contains(nearCorner));
        CHECK(panelBackgroundKey(shape, rounded) != panelBackgroundKey(shape, square));
        const auto originalKey = panelBackgroundKey(shape, rounded);
        // Even within the same edge mask, offset changes the true intersection.
        // 即使边缘掩码相同，偏移量也会改变实际交点。
        shape.offset.y = 0.5;
        CHECK(panelBackgroundKey(shape, rounded) != originalKey);
        shape.offset = AppOffset{1, 1};
        CHECK(panelFlushMask(shape) == (PanelFlushTop | sideMask));
        shape.offset = AppOffset{1.01, 1.01};
        CHECK(panelFlushMask(shape) == 0);
    }
    // Continuous-corner contour uses both visual radii (tangent extent) and smoothness.
    // 连续圆角轮廓同时取决于视觉半径（切点距离）和平滑度。
    shape.position = ButtonPosition::Right;
    shape.offset = AppOffset{0, 0};
    const qreal extent = WindowAppearance::cornerExtent(20.0, 0.6);
    const PanelWindowContour continuous{rounded.size, {extent, extent, extent, extent}, 0.6};
    const PanelWindowContour arcSameExtent{rounded.size, {extent, extent, extent, extent}, 0.0};
    // At the top-right corner, (98, 2) is outside the continuous corner (diagonal inset ~5.86),
    // while (94, 6) is inside the superellipse (diagonal inset ~5.86) yet outside a circle of
    // radius `extent` (diagonal inset ~8.64).
    // 在右上角，(98, 2) 位于连续圆角外部（对角线内缩约 5.86），而 (94, 6) 位于
    // 超椭圆内部（对角线内缩约 5.86），同时位于半径为 `extent` 的圆外部（内缩约 8.64）。
    CHECK(!panelBackgroundPath(box, shape, continuous).contains(QPointF(98, 2)));
    CHECK(panelBackgroundPath(box, shape, continuous).contains(QPointF(94, 6)));
    CHECK(!panelBackgroundPath(box, shape, arcSameExtent).contains(QPointF(94, 6)));
    CHECK(panelBackgroundKey(shape, continuous) != panelBackgroundKey(shape, arcSameExtent));
    CHECK(panelBackgroundPath(QRectF(), shape, rounded).isEmpty());

}

// ---------------------------------------------------------------------------
// Dragging an edge
// 拖动面板边缘
// ---------------------------------------------------------------------------

// The panel's rect in window coordinates, so a test can state the promise the
// edge grips make directly: the edge that was dragged follows the pointer, the
// opposite edge does not move at all.
// 使用窗口坐标中的面板矩形，直接验证边缘拖柄的约定：被拖动的边跟随指针，对边保持不动。
QRectF windowRect(const PanelGeometry &geometry)
{
    return unclipped(geometry);
}

// The rect the grips are expressed in: the panel's own, with its top-left at the
// origin, which is where the renderer paints them.
// 拖柄使用面板自身的矩形，以面板左上角为原点。渲染器也使用此坐标系绘制拖柄。
QRectF panelBox(const PanelGeometry &geometry)
{
    return QRectF(QPointF(0, 0), windowRect(geometry).size());
}

void testEdgeResize()
{
    const QSizeF window(1200, 700);

    PanelGeometry geometry;  // right-pinned, 100 px in from the right / 锚定右边缘，距右边缘 100 px。
    geometry.offset.x = 100;
    geometry.offset.y = 6;

    const QRectF before = windowRect(geometry);

    // Width is the horizontal padding -- how much of the panel is not lights --
    // and it sits at both ends of the panel, so the edge moves by twice what the
    // padding does.
    // 宽度由按钮灯以外的水平内边距决定。面板两端各有一份内边距，因此边缘移动量是内边距变化量的两倍。
    const PanelGeometry rightEdge =
        resizedByEdge(geometry, PanelEdge::Right, QPointF(40, 0));
    CHECK(near(windowRect(rightEdge).right(), before.right() + 40));
    CHECK(near(windowRect(rightEdge).left(), before.left()));
    CHECK(near(rightEdge.buttonSize, geometry.buttonSize));
    CHECK(near(rightEdge.buttonSpacing, geometry.buttonSpacing));
    CHECK(near(rightEdge.panelPadding, geometry.panelPadding));

    // The other edge of the same panel is the width too, and dragging it leaves
    // the edge the panel is pinned by where it is.
    // 拖动同一面板的另一侧也会调整宽度，并保持锚定边的位置。
    const PanelGeometry leftEdge =
        resizedByEdge(geometry, PanelEdge::Left, QPointF(-40, 0));
    CHECK(near(windowRect(leftEdge).left(), before.left() - 40));
    CHECK(near(windowRect(leftEdge).right(), before.right()));
    CHECK(near(leftEdge.offset.x, geometry.offset.x));

    // A left-pinned panel is the mirror image: the left edge is what the offset
    // holds, the right edge is the width.
    // 左侧锚定是镜像情形：偏移量确定左边缘，宽度决定右边缘。
    PanelGeometry leftPinned = geometry;
    leftPinned.position = ButtonPosition::Left;
    const QRectF leftBefore = windowRect(leftPinned);
    CHECK(near(leftBefore.left(), 100));

    const PanelGeometry pinnedLeft =
        resizedByEdge(leftPinned, PanelEdge::Left, QPointF(-30, 0));
    CHECK(near(windowRect(pinnedLeft).left(), leftBefore.left() - 30));
    CHECK(near(windowRect(pinnedLeft).right(), leftBefore.right()));
    const PanelGeometry pinnedRight =
        resizedByEdge(leftPinned, PanelEdge::Right, QPointF(30, 0));
    CHECK(near(windowRect(pinnedRight).right(), leftBefore.right() + 30));
    CHECK(near(windowRect(pinnedRight).left(), leftBefore.left()));

    // Height is the vertical padding. The bottom edge is the free one...
    // 高度由垂直内边距决定。底边是自由边……
    const PanelGeometry taller =
        resizedByEdge(geometry, PanelEdge::Bottom, QPointF(0, 20));
    CHECK(near(taller.panelPadding, geometry.panelPadding + 10));
    CHECK(near(windowRect(taller).bottom(), before.bottom() + 20));
    CHECK(near(windowRect(taller).top(), before.top()));
    // ...and the top edge is what `offset.y` holds, so dragging it down moves the
    // panel's top down instead of growing it upwards off the window.
    // ……而 `offset.y` 确定顶边，因此向下拖动顶边会让面板顶部下移，避免向上扩展到窗口之外。
    const PanelGeometry shorter =
        resizedByEdge(geometry, PanelEdge::Top, QPointF(0, 6));
    CHECK(near(windowRect(shorter).top(), before.top() + 6));
    CHECK(near(windowRect(shorter).bottom(), before.bottom()));

    // A width that was still following the vertical padding is pinned to what it
    // resolves to before the height moves: dragging an edge of the panel is not a
    // reason for the other dimension to change as well.
    // 若宽度仍跟随垂直内边距，则在调整高度前先固定为当前解析值。拖动一条边时，另一个维度应保持原样。
    PanelGeometry sentinel = geometry;
    sentinel.panelPaddingX = -1;
    const PanelGeometry sentinelTaller =
        resizedByEdge(sentinel, PanelEdge::Bottom, QPointF(0, 20));
    CHECK(near(sentinelTaller.panelPaddingX, sentinel.panelPadding));
    CHECK(near(windowRect(sentinelTaller).width(), windowRect(sentinel).width()));
    // The same on the width grip, where the sentinel is what is left behind.
    // 拖动宽度拖柄时同理，此时解除由特殊值表示的跟随关系。
    const PanelGeometry sentinelWider =
        resizedByEdge(sentinel, PanelEdge::Right, QPointF(20, 0));
    CHECK(!near(sentinelWider.panelPaddingX, -1));
    CHECK(near(windowRect(sentinelWider).height(), windowRect(sentinel).height()));

    // The width has an absolute bound, and the edge that ran into it stops there.
    // 宽度有绝对限制，到达限制时被拖动的边停止移动。
    const PanelGeometry wide =
        resizedByEdge(geometry, PanelEdge::Left, QPointF(-1000, 0));
    CHECK(near(wide.panelPaddingX, MaxPanelPaddingX));
    CHECK(near(windowRect(wide).width(),
               3 * 14 + 2 * 14 + 2 * MaxPanelPaddingX));
    // Narrower than the lights plus the gaps is not a panel: the edge stops there
    // and the offset takes up the slack the width refused, which is what makes
    // the panel shrink away from the window's edge rather than off it.
    // 最小宽度必须容纳按钮灯和间隙。到达最小宽度后，用偏移量吸收剩余位移，
    // 使面板从窗口边缘向内收缩，避免移到窗口外。
    const PanelGeometry narrow =
        resizedByEdge(geometry, PanelEdge::Right, QPointF(-1000, 0));
    CHECK(near(narrow.panelPaddingX, 0.0));
    CHECK(near(windowRect(narrow).width(), 3 * 14 + 2 * 14));
    CHECK(near(windowRect(narrow).right(), before.right() - 9));
    CHECK(near(windowRect(narrow).left(), before.left()));

    // An edge that is pinned stops at the edge of the window, and the panel stops
    // with it: the offset is the whole of the room between the two, and a drag
    // that goes on past the window must not push the panel's *other* edge out
    // instead, which is what letting the width go on growing would do.
    // 锚定边到达窗口边缘时，整个面板也停止。偏移量已用尽两条边之间的空间，
    // 继续向窗口外拖动不能通过增加宽度把面板的另一条边推出去。
    PanelGeometry nearEdge = geometry;
    nearEdge.offset.x = 4;
    nearEdge.offset.y = 4;
    const QRectF nearRect = windowRect(nearEdge);
    const PanelGeometry pushed =
        resizedByEdge(nearEdge, PanelEdge::Right, QPointF(200, 0));
    CHECK(near(pushed.offset.x, 0));
    CHECK(near(windowRect(pushed).right(), window.width()));
    CHECK(near(windowRect(pushed).width(), nearRect.width() + 4));
    CHECK(near(windowRect(pushed).left(), nearRect.left()));

    const PanelGeometry pulledUp =
        resizedByEdge(nearEdge, PanelEdge::Top, QPointF(0, -200));
    CHECK(near(pulledUp.offset.y, 0));
    CHECK(near(windowRect(pulledUp).top(), 0));
    CHECK(near(windowRect(pulledUp).height(), nearRect.height() + 4));
    CHECK(near(windowRect(pulledUp).bottom(), nearRect.bottom()));

    // All of it goes through the same clamp a text file's values do, so a drag
    // cannot produce a geometry the store would refuse to read back.
    // 所有值都走与文件中数值相同的限幅逻辑，因此拖动不会产生存储层无法读回的几何。
    for (const PanelEdge edge : {PanelEdge::Left, PanelEdge::Right,
                                 PanelEdge::Top, PanelEdge::Bottom}) {
        for (const QPointF delta : {QPointF(-900, -900), QPointF(900, 900),
                                    QPointF(0, 0)}) {
            const PanelGeometry dragged = resizedByEdge(geometry, edge, delta);
            CHECK(sameGeometry(clamped(dragged), dragged));
        }
    }

    // The grips: one per edge, inside the panel, and hit-testing finds the edge a
    // point is on.
    // 每条边在面板内各有一个拖柄，命中测试判断触点位于哪条边。
    for (const PanelEdge edge : {PanelEdge::Left, PanelEdge::Right,
                                 PanelEdge::Top, PanelEdge::Bottom}) {
        const QRectF grip = gripRect(geometry, edge);
        CHECK(!grip.isEmpty());
        CHECK(gripHitRect(geometry, edge).contains(grip.center()));
        CHECK(panelBox(geometry).contains(grip));
        CHECK(gripAt(geometry, grip.center()) == edge);
    }
    // The middle of the panel is not an edge: a press there moves the panel.
    // 面板中部不属于边缘，按住中部会移动整个面板。
    CHECK(!gripAt(geometry, panelBox(geometry).center()).has_value());
    // And neither is a point well outside it.
    // 远离面板的触点也不会命中边缘。
    CHECK(!gripAt(geometry, QPointF(-40, -40)).has_value());

    // The grips follow the panel: a wider panel has its side grips further out,
    // and the lights themselves are untouched by any of it.
    // 拖柄随面板移动。较宽的面板会把侧边拖柄移得更远，按钮灯不受影响。
    const PanelGeometry wider = resizedByEdge(geometry, PanelEdge::Right, QPointF(40, 0));
    CHECK(near(gripRect(wider, PanelEdge::Right).right(),
               gripRect(geometry, PanelEdge::Right).right() + 40));
    CHECK(near(dotRect(panelBox(wider).size(), wider, 0).size().width(), 14));
    CHECK(near(dotRect(panelBox(wider).size(), wider, 1).x()
                   - dotRect(panelBox(wider).size(), wider, 0).x(),
               wider.buttonSize + wider.buttonSpacing));
    CHECK(gripAt(wider, gripRect(wider, PanelEdge::Right).center())
          == PanelEdge::Right);
    // Where the old grip was is no longer an edge of the new panel.
    // 旧拖柄的位置已不在新面板的边缘上。
    CHECK(!gripAt(wider, gripRect(geometry, PanelEdge::Right).center()).has_value());
}

// ---------------------------------------------------------------------------
// The tiling menu
// 平铺菜单
// ---------------------------------------------------------------------------

bool isRect(const QRectF &rect, qreal x, qreal y, qreal width, qreal height)
{
    return near(rect.x(), x) && near(rect.y(), y) && near(rect.width(), width)
        && near(rect.height(), height);
}

void testTileMenu()
{
    // The table the whole menu follows: which preset each cell holds, in
    // reading order. Reordering the menu is reordering this table, so this is
    // the assertion that says where every cell is.
    // 整个菜单按此表以阅读顺序为各单元格分配预设。改变菜单顺序就是改变表的顺序，
    // 因此此断言验证每个单元格的位置。
    const TilePreset order[TilePresetCount] = {
        TilePreset::Fill,           TilePreset::LeftHalf,
        TilePreset::RightHalf,      TilePreset::Restore,
        TilePreset::LeftThird,      TilePreset::LeftTwoThirds,
        TilePreset::RightTwoThirds, TilePreset::RightThird,
    };
    CHECK(TilePresetCount == TileMenuColumns * TileMenuRows);
    for (int i = 0; i < TilePresetCount; ++i) {
        CHECK(tilePresetAt(i) == order[i]);
        // Each preset is in the menu exactly once, so no cell is drawn twice and
        // none of the eight is unreachable.
        // 八种预设在菜单中各出现一次，避免重复绘制或出现无法选中的预设。
        int seen = 0;
        for (int j = 0; j < TilePresetCount; ++j) {
            seen += order[j] == order[i] ? 1 : 0;
        }
        CHECK(seen == 1);
    }
    // A cell number that came out of a hit test is answered with a preset rather
    // than run off the end of the table.
    // 用命中测试返回的单元格编号取得对应的预设，避免越过表的末尾。
    CHECK(tilePresetAt(-1) == TilePreset::Fill);
    CHECK(tilePresetAt(TilePresetCount) == TilePreset::Fill);
    CHECK(tilePresetAt(1000) == TilePreset::Fill);

    // The box: the cells, the padding around them, and the gaps between them.
    // 菜单矩形包括单元格、周围的内边距和单元格之间的间隙。
    const QSizeF menuSize = tileMenuSize();
    CHECK(near(menuSize.width(),
               TileMenuPadding * 2 + TileMenuColumns * TileMenuCell
                   + (TileMenuColumns - 1) * TileMenuGap));
    CHECK(near(menuSize.height(),
               TileMenuPadding * 2 + TileMenuRows * TileMenuCell
                   + (TileMenuRows - 1) * TileMenuGap));
    CHECK(menuSize.width() > 0 && menuSize.height() > 0);

    // What each preset does to the window, on a work area a third of which is a
    // whole number of pixels.
    // 在宽度能按整数像素分为三等份的工作区，验证各预设如何摆放窗口。
    const QRectF area(0, 0, 1200, 800);
    CHECK(isRect(tilePresetRect(TilePreset::LeftThird, area), 0, 0, 400, 800));
    CHECK(isRect(tilePresetRect(TilePreset::LeftTwoThirds, area), 0, 0, 800, 800));
    CHECK(isRect(tilePresetRect(TilePreset::RightTwoThirds, area), 400, 0, 800, 800));
    CHECK(isRect(tilePresetRect(TilePreset::RightThird, area), 800, 0, 400, 800));

    // The placements are expressed against the work area's own edges, not the
    // screen's: a window on a work area that does not start at the origin is
    // placed against where that work area actually is.
    // 放置位置以工作区自身的边缘为基准。即使工作区不从屏幕原点开始，
    // 也依其实际位置摆放窗口。
    const QRectF offArea(100, 50, 1200, 800);
    CHECK(isRect(tilePresetRect(TilePreset::LeftThird, offArea), 100, 50, 400, 800));
    CHECK(isRect(tilePresetRect(TilePreset::RightThird, offArea), 900, 50, 400, 800));
    CHECK(isRect(tilePresetRect(TilePreset::RightTwoThirds, offArea), 500, 50, 800, 800));

    // The presets that are not placements come back empty. An empty rectangle is
    // what keeps them from being placed: the caller reaches for a rectangle only
    // where the answer is one.
    // 不执行窗口摆放的预设返回空矩形。调用方只有取得有效矩形时才摆放窗口。
    for (const TilePreset preset : {TilePreset::Fill, TilePreset::LeftHalf,
                                    TilePreset::RightHalf, TilePreset::Restore,
                                    TilePreset::Count}) {
        CHECK(tilePresetRect(preset, area).isEmpty());
        CHECK(tilePresetRect(preset, offArea).isEmpty());
    }

    // The invariant the rounding is for: a third and the complement of a third
    // tile the work area exactly, for widths that divide evenly and for widths
    // that do not.
    // 舍入需满足这个条件：三分之一与其余部分恰好铺满工作区，
    // 无论宽度能否被 3 整除。
    for (const qreal width : {1000.0, 1001.0, 1002.0, 7.0, 1.0}) {
        const QRectF work(0, 0, width, 800);
        const QRectF leftThird = tilePresetRect(TilePreset::LeftThird, work);
        const QRectF leftTwoThirds = tilePresetRect(TilePreset::LeftTwoThirds, work);
        const QRectF rightTwoThirds = tilePresetRect(TilePreset::RightTwoThirds, work);
        const QRectF rightThird = tilePresetRect(TilePreset::RightThird, work);

        // They meet: the first one's right edge is the second one's left edge...
        // 两块区域相接，第一块的右边缘就是第二块的左边缘……
        CHECK(near(leftThird.right(), rightTwoThirds.left()));
        CHECK(near(leftTwoThirds.right(), rightThird.left()));
        // ...and they do not overlap, which with the edge above means no seam
        // and no double-covered pixel either.
        // ……并且两块区域互不重叠，既没有缝隙，也没有被覆盖两次的像素。
        CHECK(!leftThird.intersects(rightTwoThirds));
        CHECK(!leftTwoThirds.intersects(rightThird));
        // Together they are the whole width, and each is inside the work area.
        // 两块区域合起来占据全部宽度，各自都在工作区内。
        CHECK(near(leftThird.width() + rightTwoThirds.width(), width));
        CHECK(near(leftTwoThirds.width() + rightThird.width(), width));
        CHECK(near(leftThird.left(), work.left()));
        CHECK(near(rightTwoThirds.right(), work.right()));
        CHECK(near(leftTwoThirds.left(), work.left()));
        CHECK(near(rightThird.right(), work.right()));
        for (const QRectF &rect : {leftThird, leftTwoThirds, rightTwoThirds, rightThird}) {
            // A width too small to hold three pixels gives a third that rounds
            // to none, and a rect with no width is not "inside" anything as far
            // as Qt is concerned -- it is a line on the work area's edge, which
            // is as placed as it can be. Everything a real window produces is
            // checked properly.
            // 宽度小于 3 px 时，三分之一可能舍入为零。Qt 不把零宽矩形视为包含在任何
            // 区域内，此时它只能是一条位于工作区边缘的线。真实窗口产生的尺寸都会完整检查。
            CHECK(rect.isEmpty() || work.contains(rect));
        }
    }

    // A window with room for the menu under its panel.
    // 窗口在面板下方留有足够空间容纳菜单。
    const QRectF window(100, 40, 1200, 700);
    const QRectF panel(1100, 46, 180, 28);
    const QPointF anchor(1108, 60);  // the centre of the light that opens it / 打开菜单的按钮灯的中心点。
    const std::optional<QRectF> menu = tileMenuRect(panel, window, anchor);
    CHECK(menu.has_value());
    if (!menu) {
        return;
    }

    // It hangs from the panel's bottom edge with nothing in between: the pointer
    // walking down from the light never crosses a gap, which is what lets the
    // menu take over the pointer from the panel without the menu closing first.
    // 菜单紧贴面板底边，没有间隙。指针从按钮灯向下移动时，菜单能从面板接管指针，
    // 避免在接管之前关闭。
    CHECK(near(menu->top(), panel.bottom()));
    CHECK(near(menu->width(), menuSize.width()));
    CHECK(near(menu->height(), menuSize.height()));
    // And it is inside the window, inset from its edges like the panel is.
    // 菜单也位于窗口内，和面板一样与窗口边缘保持距离。
    CHECK(menu->left() >= window.left() + TileMenuInset);
    CHECK(menu->right() <= window.right() - TileMenuInset);
    CHECK(menu->bottom() <= window.bottom() - TileMenuInset);

    // Centred on the light, and inside the window: an anchor near either edge
    // leaves the menu as close to that edge as the inset allows and the anchor
    // still under it.
    // 菜单在窗口内以按钮灯为中心。锚点靠近任一边缘时，菜单在内缩允许的范围内尽量贴边，
    // 锚点仍处于菜单的水平范围内。
    const QRectF leftMenu = tileMenuRect(panel, window, QPointF(120, 60)).value();
    CHECK(near(leftMenu.left(), window.left() + TileMenuInset));
    const QRectF rightMenu = tileMenuRect(panel, window, QPointF(1290, 60)).value();
    CHECK(near(rightMenu.right(), window.right() - TileMenuInset));
    for (const qreal x : {106.0, 120.0, 700.0, 1280.0, 1294.0}) {
        const QRectF placed = tileMenuRect(panel, window, QPointF(x, 60)).value();
        CHECK(placed.left() <= x + 0.01 && placed.right() >= x - 0.01);
    }

    // No room is no menu rather than a clipped one. The window is too short for
    // the menu to fit under the panel...
    // 空间不足时不显示菜单，避免裁切。此窗口太矮，面板下方放不下菜单……
    CHECK(!tileMenuRect(panel, QRectF(100, 40, 1200, 100), anchor).has_value());
    // ...and one pixel short of the room it needs, where the room needed is the
    // panel's bottom edge, the menu, and the inset it keeps from the window's
    // own bottom edge.
    // ……所需高度包括面板底边的位置、菜单高度和距窗口底边的内缩，此处刚好少 1 px。
    const qreal needed = panel.bottom() + menuSize.height() + TileMenuInset;
    const QRectF justShort(100, 0, 1200, needed - 1);
    CHECK(!tileMenuRect(panel, justShort, anchor).has_value());
    const QRectF exact(100, 0, 1200, needed);
    const std::optional<QRectF> sitting = tileMenuRect(panel, exact, anchor);
    CHECK(sitting.has_value());
    if (sitting) {
        CHECK(near(sitting->bottom(), exact.bottom() - TileMenuInset));
    }
    // And a window too narrow to hold the menu has none either, however much
    // room there is under the panel: with the 6 px inset at each side, the menu
    // needs 151 px of window and a 150 px one cannot give them.
    // 窗口太窄也不会显示菜单，即使面板下方高度充足。左右各需内缩 6 px，
    // 因此窗口至少要宽 151 px，150 px 不足。
    CHECK(!tileMenuRect(panel, QRectF(100, 40, 150, 700), anchor).has_value());
    const QRectF narrow(100, 40, 151, 700);
    const std::optional<QRectF> narrowMenu = tileMenuRect(panel, narrow, anchor);
    CHECK(narrowMenu.has_value());
    if (narrowMenu) {
        CHECK(near(narrowMenu->width(), narrow.width() - 2 * TileMenuInset));
        CHECK(near(narrowMenu->left(), narrow.left() + TileMenuInset));
    }

    // The cells: eight of them, square, inside the box, in reading order, and
    // each one belonging to the preset the table says.
    // 八个方形单元格按阅读顺序排在菜单矩形内，各自对应表中的预设。
    const TileMenuCells cells = tileMenuCells(*menu);
    for (int i = 0; i < TilePresetCount; ++i) {
        CHECK(near(cells[i].width(), TileMenuCell));
        CHECK(near(cells[i].height(), TileMenuCell));
        CHECK(menu->contains(cells[i]));
        CHECK(tileMenuPresetAt(*menu, cells[i].center()) == order[i]);
        // Inside its own cell is that cell: the whole cell is the target, not
        // just its middle.
        // 单元格内部任意位置都可命中该单元格。
        CHECK(tileMenuPresetAt(*menu, cells[i].topLeft() + QPointF(0.5, 0.5))
              == order[i]);
        for (int j = i + 1; j < TilePresetCount; ++j) {
            CHECK(!cells[i].intersects(cells[j]));
        }
        // Reading order: cell i is on the row i / columns and the column i %
        // columns, so a later cell is never above or to the left of an earlier
        // one.
        // 按阅读顺序，单元格 i 位于第 i / columns 行和第 i % columns 列，
        // 因此后续单元格不会排到前一单元格的上方或左侧。
        CHECK(near(cells[i].top(),
                   menu->top() + TileMenuPadding
                       + (i / TileMenuColumns) * (TileMenuCell + TileMenuGap)));
        CHECK(near(cells[i].left(),
                   menu->left() + TileMenuPadding
                       + (i % TileMenuColumns) * (TileMenuCell + TileMenuGap)));
    }
    // The box is exactly the cells plus their padding and the gaps.
    // 菜单矩形恰好包括单元格、内边距和间隙。
    CHECK(near(cells[0].left() - menu->left(), TileMenuPadding));
    CHECK(near(cells[0].top() - menu->top(), TileMenuPadding));
    CHECK(near(menu->right() - cells[TilePresetCount - 1].right(), TileMenuPadding));
    CHECK(near(menu->bottom() - cells[TilePresetCount - 1].bottom(), TileMenuPadding));

    // The padding and the gaps are part of the menu but not of any cell, and
    // nothing outside the box is in it at all.
    // 内边距和间隙属于菜单，但不属于任何单元格。矩形外的区域不属于菜单。
    CHECK(!tileMenuPresetAt(*menu, QPointF(menu->left() + 1, menu->top() + 1))
               .has_value());
    CHECK(!tileMenuPresetAt(*menu, QPointF(cells[0].right() + TileMenuGap / 2.0,
                                           cells[0].center().y()))
               .has_value());
    CHECK(!tileMenuPresetAt(*menu, QPointF(cells[0].center().x(),
                                           cells[0].bottom() + TileMenuGap / 2.0))
               .has_value());
    CHECK(!tileMenuPresetAt(*menu, QPointF(menu->left() - 1, menu->top() - 1))
               .has_value());
    CHECK(!tileMenuPresetAt(*menu, QPointF(menu->right() + 1, menu->top() + 1))
               .has_value());
    CHECK(!tileMenuPresetAt(*menu, QPointF(menu->left() + 1, menu->bottom() + 1))
               .has_value());
    // A menu with no box is no menu, and no cell of it is anywhere.
    // 没有菜单矩形就没有菜单，也不会命中任何单元格。
    CHECK(!tileMenuPresetAt(QRectF(), QPointF(0, 0)).has_value());
}

// ---------------------------------------------------------------------------
// Which configuration a window gets
// 窗口采用哪项配置
// ---------------------------------------------------------------------------

void testNativeGtkControls()
{
    removeRulesFile();
    writeKwinrc("kos_decoration");
    writeUserConfig(R"({"rules": [
        {"match": {"class": "org.example.Gtk", "type": "normal"},
         "nativeGtkControls": true},
        {"match": {"class": "org.example.Gtk", "title": "Custom", "type": "normal"},
         "nativeGtkControls": false}
    ]})");
    ButtonConfig config;
    const auto native = config.getAppConfig(query(QStringLiteral("org.example.Gtk")));
    CHECK(native.usesNativeGtkControls(false));
    CHECK(!native.usesNativeGtkControls(true)); // SSD must keep its only controls. / SSD 必须保留它唯一的一套控件。
    CHECK(native.showButtons);
    CHECK(config.getAppConfig(query(QStringLiteral("instance org.example.Gtk")))
              .usesNativeGtkControls(false));
    CHECK(!config.getAppConfig(query(QStringLiteral("org.example.Gtk"), {}, 5))
               .usesNativeGtkControls(false)); // Dialogs are separately qualified. / 对话框的条件单独判断。
    CHECK(!config.getAppConfig(query(QStringLiteral("org.example.Gtk"), QStringLiteral("Custom")))
               .usesNativeGtkControls(false));
    CHECK(!config.getAppConfig(query(QStringLiteral("org.example.Unknown")))
               .usesNativeGtkControls(false));
    CHECK(config.storeGeometry(classMatcher(QStringLiteral("org.example.Gtk")), PanelGeometry{}));
    CHECK(config.getAppConfig(query(QStringLiteral("org.example.Gtk"))).usesNativeGtkControls(false));
    writeUserConfig(R"({"apps":{"org.example.Gtk":{"nativeGtkControls":"true"}}})");
    config.load();
    CHECK(!config.getAppConfig(query(QStringLiteral("org.example.Gtk"))).usesNativeGtkControls(false));
    removeRulesFile();
}

void testFormaControls()
{
    removeRulesFile();
    writeKwinrc("kos_decoration");
    writeUserConfig(R"({"default":{"showButtons":true,"decoratedWindows":"always",
                                  "nativeGtkControls":false},
                        "independentButtonBackground":true})");
    ButtonConfig config;
    for (const auto id : {"io.github.egely1337.Mayonnaise.Calculator",
                          "io.github.egely1337.Mayonnaise.Finder",
                          "io.github.egely1337.Mayonnaise.Terminal",
                          "io.github.skjsbsnq.Forma.AppStore",
                          "io.github.skjsbsnq.Forma.Mail"}) {
        const QString appId = QString::fromLatin1(id);
        const auto csd = config.getAppConfig(query(appId));
        CHECK(csd.usesClientControls(false));
        CHECK(!csd.usesNativeGtkControls(false)); // Forma uses OpenGL, not GTK. / Forma 使用 OpenGL，不使用 GTK。
        CHECK(!csd.usesClientControls(true)); // Never suppress an SSD's controls. / SSD 的控件必须保留。
        CHECK(config.getAppConfig(query(QStringLiteral("instance ") + appId)).usesClientControls(false));
        CHECK(config.getAppConfig(query(appId, {}, 5)).usesClientControls(false));
        // Old adjustments and forced-paint policy must not bring back a second
        // set of lights or change their input ownership.
        // 旧的调整和强制绘制策略不能重新引入第二套按钮灯，也不能改变输入的归属。
        CHECK(config.storeGeometry(classMatcher(appId), PanelGeometry{}));
        CHECK(config.getAppConfig(query(appId)).usesClientControls(false));
    }
    for (const auto other : {"finder", "forma-terminal", "org.example.Forma",
                             "io.github.egely1337.Mayonnaise.Finder.Other",
                             "io.github.skjsbsnq.Forma.Unknown",
                             "io.github.egely1337.Mayonnaise.Finder unrelated.Class",
                             "google-chrome", "qq QQ"}) {
        CHECK(!config.getAppConfig(query(QString::fromLatin1(other))).usesClientControls(false));
    }
    removeRulesFile();
}

void testBuiltInDefaults()
{
    const auto userPath = configHome() + QStringLiteral("/kos/window-buttons.json");
    QFile::remove(userPath);
    removeRulesFile();
    const auto wechat = query(QStringLiteral("wechat wechat"));
    const auto agents = query(QStringLiteral("code com.microsoft.VSCode"), QStringLiteral("智能体"));
    const auto plain = query(QStringLiteral("unruled-app"));
    const auto clash = query(QStringLiteral("FlClash com.follow.clash"));
    const auto magpie = query(QStringLiteral("magpie magpie"));
    ButtonConfig config;
    CHECK(config.getAppConfig(plain).allowAccessibilityCorrection);
    CHECK(!config.getAppConfig(wechat).allowAccessibilityCorrection);
    CHECK(!config.getAppConfig(agents).allowAccessibilityCorrection);
    CHECK(near(config.getAppConfig(wechat).geometry.panelPaddingX, 24));
    CHECK(config.getAppConfig(wechat).fallbackBackground == QColor("#dfdfdf"));
    CHECK(near(config.getAppConfig(query(QStringLiteral("qq QQ"))).geometry.panelPaddingX, 18));
    CHECK(near(config.getAppConfig(query(QStringLiteral("electron open-orpheus"))).geometry.offset.y, 24));
    // Moving class-only defaults to rules must not add a window type filter.
    // 仅按类名匹配的内置配置移到 rules 后，不应新增窗口类型限制。
    CHECK(near(config.getAppConfig(query(wechat.windowClass, {}, 5)).geometry.panelPaddingX, 24));
    CHECK(near(config.getAppConfig(query(QStringLiteral("qq QQ"), {}, 5)).geometry.panelPaddingX, 18));
    CHECK(near(config.getAppConfig(query(QStringLiteral("electron open-orpheus"), {}, 5)).geometry.offset.y, 24));
    CHECK(near(config.getAppConfig(agents).geometry.offset.y, 15));
    CHECK(near(config.getAppConfig(query(agents.windowClass, QStringLiteral("Untitled - Visual Studio Code")))
                   .geometry.offset.y, 6));
    const auto clashRule = config.getAppConfig(clash);
    const auto magpieRule = config.getAppConfig(magpie);
    CHECK(!clashRule.allowAccessibilityCorrection && !magpieRule.allowAccessibilityCorrection);
    CHECK(panelRect(clashRule.geometry, QSizeF(1000, 600)) == QRectF(871, 4, 119, 24));
    CHECK(panelRect(magpieRule.geometry, QSizeF(1000, 600)) == QRectF(896, 12, 94, 26));
    CHECK(clashRule.interceptMargin == 0 && magpieRule.interceptMargin == 0);
    CHECK(clashRule.fallbackBackground == QColor("#e4e2e4"));
    CHECK(magpieRule.fallbackBackground == QColor("#f4f4f6"));
    CHECK(config.getAppConfig(query(clash.windowClass, {}, 5)).allowAccessibilityCorrection);
    CHECK(config.getAppConfig(query(magpie.windowClass, {}, 5)).allowAccessibilityCorrection);
    CHECK(!QFile::exists(userPath));

    writeUserConfig(R"({
        "default": { "position": "left" },
        "apps": { "wechat": { "panelPaddingX": 30 }, "com.follow.clash": { "offset": { "y": 8 } } },
        "rules": [ { "match": { "class": "com.microsoft.VSCode", "title": "智能体" }, "offset": { "y": 19 } } ]
    })");
    config.load();
    CHECK(!config.getAppConfig(plain).allowAccessibilityCorrection);
    CHECK(config.getAppConfig(wechat).geometry.position == ButtonPosition::Left);
    CHECK(near(config.getAppConfig(wechat).geometry.panelPaddingX, 30));
    CHECK(near(config.getAppConfig(wechat).tintSampleY, 13));
    CHECK(near(config.getAppConfig(agents).geometry.offset.x, 5));
    CHECK(near(config.getAppConfig(agents).geometry.offset.y, 19));
    CHECK(near(config.getAppConfig(clash).geometry.offset.y, 8));

    PanelGeometry dragged = config.getAppConfig(wechat).geometry;
    dragged.panelPaddingX = 32;
    CHECK(config.storeGeometry(classMatcher(QStringLiteral("wechat")), dragged));
    CHECK(near(config.getAppConfig(wechat).geometry.panelPaddingX, 32));
    CHECK(config.getAppConfig(wechat).fallbackBackground == QColor("#dfdfdf"));

    writeUserConfig(R"({"accessibilityCorrection": false})");
    config.load();
    CHECK(!config.getAppConfig(plain).allowAccessibilityCorrection);
    CHECK(config.getAppConfig(plain).showButtons);
    writeUserConfig("{}");
    CHECK(config.storeGeometry(classMatcher(plain.windowClass), dragged));
    config.load();
    CHECK(!config.getAppConfig(plain).allowAccessibilityCorrection);

    writeUserConfig("invalid JSON");
    removeRulesFile();
    config.load();
    CHECK(near(config.getAppConfig(wechat).geometry.panelPaddingX, 24));
    QFile::remove(userPath);
}

void testResolution()
{
    removeRulesFile();
    writeKwinrc("kos_decoration");
    writeUserConfig(R"({
        "default": {
            "offset": { "x": 10, "y": 6 },
            "buttonSize": 14,
            "interceptMargin": 7,
            "background": "auto",
            "glyphMode": "always"
        },
        "apps": {
            "firefox": { "background": "dark", "glyphMode": "hover" },
            "code": { "panelPadding": 6, "glyphMode": "macos" },
            "chrome": { "background": "#202124" },
            "wechat": { "fallbackBackground": "#dfdfdf", "tintSampleY": 13 },
            "open-orpheus": { "fallbackBackground": "#f7f9fc", "tintSampleY": 32 }
        },
        "rules": [
            { "match": { "titleRegex": "^Picture-in-Picture" },
              "position": "left", "offset": { "x": 4, "y": 4 } },
                        { "match": { "class": "wechat", "title": "Other theme" },
                            "fallbackBackground": null },
            { "match": { "class": "org.kde.dolphin", "type": "dialog" },
              "showButtons": false, "glyphMode": "hover" }
        ]
    })");

    ButtonConfig config;

    // 1. The default.
    // 1. 默认配置。
    const AppConfig plain = config.getAppConfig(query(QStringLiteral("konsole")));
    CHECK(near(plain.geometry.offset.x, 10));
    CHECK(near(plain.geometry.buttonSize, 14));
    CHECK(near(plain.interceptMargin, 7));
    CHECK(plain.background == PanelBackground::Auto);
    CHECK(!plain.fallbackBackground.isValid());
    CHECK(near(plain.tintSampleY, 2));
    CHECK(plain.showButtons);
    CHECK(plain.glyphMode == GlyphMode::Always);

    // 2. The app entry, merged key by key over the default. The class arrives
    // as "instance class" and the key may name either of them.
    // 2. 应用条目逐键覆盖默认配置。类名以 "instance class" 传入，键可以指定其中任一项。
    const AppConfig firefox =
        config.getAppConfig(query(QStringLiteral("Navigator firefox")));
    CHECK(firefox.background == PanelBackground::Dark);
    CHECK(firefox.glyphMode == GlyphMode::Hover);
    CHECK(near(firefox.geometry.offset.x, 10));
    const AppConfig code = config.getAppConfig(query(QStringLiteral("code code")));
    CHECK(near(code.geometry.panelPadding, 6));
    CHECK(near(code.geometry.buttonSize, 14));
    CHECK(code.background == PanelBackground::Auto);
    CHECK(code.glyphMode == GlyphMode::Hover);
    const AppConfig chrome = config.getAppConfig(query(QStringLiteral("google-chrome chrome")));
    CHECK(chrome.background == PanelBackground::Custom);
    CHECK(chrome.customBackground == QColor("#202124"));
    CHECK(chrome.glyphMode == GlyphMode::Always);
    CHECK(chrome.geometry.position == ButtonPosition::Right);
    CHECK(chrome.showButtons);
    CHECK(!chrome.usesNativeGtkControls(false)); // Keep the right-side overlay. / 保留右侧覆盖层。
    const auto wechat = config.getAppConfig(query(QStringLiteral("wechat wechat")));
    CHECK(wechat.background == PanelBackground::Auto);
    CHECK(wechat.fallbackBackground == QColor("#dfdfdf"));
    CHECK(near(wechat.tintSampleY, 13));
    const auto otherTheme = config.getAppConfig(query(QStringLiteral("wechat"), QStringLiteral("Other theme")));
    CHECK(!otherTheme.fallbackBackground.isValid());
    const auto orpheus = config.getAppConfig(query(QStringLiteral("electron open-orpheus")));
    CHECK(orpheus.fallbackBackground == QColor("#f7f9fc"));
    CHECK(near(orpheus.tintSampleY, 32));
    CHECK(!config.getAppConfig(query(QStringLiteral("electron other-app"))).fallbackBackground.isValid());

    // 3. The hand-written rules, by the first that matches.
    // 3. 手写规则取第一条匹配项。
    const AppConfig dialog =
        config.getAppConfig(query(QStringLiteral("org.kde.dolphin"), {}, 5));
    CHECK(!dialog.showButtons);
    CHECK(dialog.glyphMode == GlyphMode::Hover);
    const AppConfig normalDolphin =
        config.getAppConfig(query(QStringLiteral("org.kde.dolphin")));
    CHECK(normalDolphin.showButtons);
    const AppConfig pip = config.getAppConfig(
        query(QStringLiteral("firefox"), QStringLiteral("Picture-in-Picture")));
    CHECK(pip.geometry.position == ButtonPosition::Left);
    CHECK(pip.background == PanelBackground::Dark);
    const AppConfig plainFirefox = config.getAppConfig(
        query(QStringLiteral("firefox"), QStringLiteral("Mozilla Firefox")));
    CHECK(plainFirefox.geometry.position == ButtonPosition::Right);

    // A machine rule replaces the geometry whole and touches nothing else: what
    // was dragged is what is drawn, and whether the panel is drawn at all is
    // still the user's answer.
    // 机器写入的规则只整组替换几何。实际绘制采用拖动后的几何，是否绘制面板仍由用户的设置决定。
    WindowMatcher firefoxMatcher = classMatcher(QStringLiteral("firefox"));
    PanelGeometry dragged;
    dragged.position = ButtonPosition::Left;
    dragged.offset = AppOffset{12, 8};
    dragged.buttonSize = 17;
    CHECK(config.storeGeometry(firefoxMatcher, dragged));

    const AppConfig adjusted = config.getAppConfig(query(QStringLiteral("firefox")));
    CHECK(sameGeometry(adjusted.geometry, dragged));
    // `interceptMargin` and `background` survive the geometry being replaced.
    // 替换几何时保留 `interceptMargin` 和 `background`。
    CHECK(near(adjusted.interceptMargin, 7));
    CHECK(adjusted.background == PanelBackground::Dark);
    CHECK(adjusted.showButtons);
    // The user's own offset lost, and lost for good: it is the panel that is
    // drawn that the drag positioned.
    // 用户原先的偏移量被替换，实际绘制的面板采用拖动确定的位置。
    CHECK(!near(adjusted.geometry.offset.x, 10));

    // A hand-written `showButtons: false` still wins over the drag, because it
    // is not a geometry key: the machine rule replaces the geometry and nothing
    // else.
    // 手写的 `showButtons: false` 仍优先于拖动结果，因为它不是几何键，机器规则只替换几何。
    WindowMatcher dolphinMatcher = classMatcher(QStringLiteral("org.kde.dolphin"));
    CHECK(config.storeGeometry(dolphinMatcher, dragged));
    const AppConfig adjustedDialog = config.getAppConfig(
        query(QStringLiteral("org.kde.dolphin"), {}, 5));
    CHECK(!adjustedDialog.showButtons);
    CHECK(sameGeometry(adjustedDialog.geometry, dragged));

    // `drawOnDecoratedWindows: "auto"` follows the decoration in use. With our
    // own decoration selected there are no other window controls to leave
    // alone, so the panel is drawn.
    // `drawOnDecoratedWindows: "auto"` 随当前装饰而定。选择本项目的装饰时没有其他窗口
    // 控件需要保留，因此会绘制面板。
    CHECK(config.kosDecorationSelected());
    CHECK(plain.drawOnDecoratedWindows);

    // And it is overridable either way.
    // 也可以显式覆盖为开启或关闭。
    writeUserConfig(R"({
        "default": { "drawOnDecoratedWindows": "never" },
        "apps": { "firefox": { "drawOnDecoratedWindows": "always" } }
    })");
    ButtonConfig overridden;
    CHECK(!overridden.getAppConfig(query(QStringLiteral("konsole")))
               .drawOnDecoratedWindows);
    CHECK(overridden.getAppConfig(query(QStringLiteral("firefox")))
              .drawOnDecoratedWindows);
    // The hand-written JSON is the only place this can come from, so a
    // machine-written rule never changes it.
    // 此设置只能来自手写 JSON，机器写入的规则不会更改它。
    CHECK(overridden.getAppConfig(query(QStringLiteral("firefox")))
              .drawOnDecoratedWindows);

    writeKwinrc("breeze");
    ButtonConfig breeze;
    CHECK(!breeze.kosDecorationSelected());
    writeUserConfig(R"({ "default": {} })");
    ButtonConfig autoConfig;
    CHECK(!autoConfig.getAppConfig(query(QStringLiteral("konsole")))
               .drawOnDecoratedWindows);
}

// ---------------------------------------------------------------------------
// The machine-written file
// 机器写入的规则文件
// ---------------------------------------------------------------------------

void testStore()
{
    removeRulesFile();

    WindowRuleStore store;
    CHECK(store.count() == 0);
    CHECK(store.path() == rulesPath());

    PanelGeometry geometry;
    geometry.offset = AppOffset{12, 8};
    PanelGeometry other = geometry;
    other.buttonSize = 18;

    CHECK(store.store(classMatcher(QStringLiteral("code")), geometry));
    CHECK(store.count() == 1);
    CHECK(QFile::exists(rulesPath()));

    PanelGeometry found;
    CHECK(store.found(query(QStringLiteral("code")), &found));
    CHECK(sameGeometry(found, geometry));
    CHECK(!store.found(query(QStringLiteral("konsole")), &found));

    const QByteArray first = readFile(rulesPath());
    CHECK(!first.isEmpty());

    // The same window adjusted again replaces its rule rather than adding a
    // second one, and the entry moves to the front.
    // 再次调整同一窗口时替换原规则，并把该条目移到首位。
    CHECK(store.store(classMatcher(QStringLiteral("konsole")), other));
    CHECK(store.count() == 2);
    CHECK(store.store(classMatcher(QStringLiteral("code")), other));
    CHECK(store.count() == 2);
    CHECK(store.found(query(QStringLiteral("code")), &found));
    CHECK(sameGeometry(found, other));
    CHECK(readFile(rulesPath()) != first);

    // The geometry the whole drag positioned is what is stored, and a store
    // that changes nothing does not rewrite the file.
    // 保存整次拖动确定的几何。数据没有变化时不重写文件。
    const QByteArray stable = readFile(rulesPath());
    const QDateTime stableTime = QFileInfo(rulesPath()).lastModified();
    CHECK(store.store(classMatcher(QStringLiteral("code")), other));
    CHECK(store.count() == 2);
    CHECK(readFile(rulesPath()) == stable);
    CHECK(QFileInfo(rulesPath()).lastModified() == stableTime);

    // A store that does change something does rewrite it.
    // 数据有变化时重写文件。
    PanelGeometry third = other;
    third.buttonSize = 21;
    CHECK(store.store(classMatcher(QStringLiteral("code")), third));
    CHECK(readFile(rulesPath()) != stable);

    // A file that was written by hand -- or by a version that had a bug -- is
    // read through the same clamp the gesture goes through.
    // 读取手写文件或有缺陷的旧版本写出的文件时，也使用与手势相同的限幅逻辑。
    writeFile(rulesPath(), R"({
        "version": 1,
        "rules": [
            { "match": { "class": "absurd" },
              "geometry": { "buttonSize": 100000, "buttonSpacing": -50,
                            "panelPadding": 900, "offset": { "x": -3, "y": 2 } } },
            { "match": {}, "geometry": { "buttonSize": 20 } },
            { "match": { "type": "not-a-type" }, "geometry": { "buttonSize": 20 } }
        ]
    })");
    WindowRuleStore loaded;
    CHECK(loaded.count() == 1);
    PanelGeometry bounded;
    CHECK(loaded.found(query(QStringLiteral("absurd")), &bounded));
    CHECK(near(bounded.buttonSize, MaxButtonSize));
    CHECK(near(bounded.buttonSpacing, 0));
    CHECK(near(bounded.panelPadding, MaxPanelPadding));
    CHECK(near(bounded.offset.x, 0));
    CHECK(near(bounded.offset.y, 2));
    // The rule that matched nothing is not a rule that matches everything.
    // 没有匹配条件的规则不会被当成匹配所有窗口的规则。
    CHECK(!loaded.found(query(QStringLiteral("anything")), &bounded));

    // Writing a rule through the store leaves the bytes the reader can read
    // back: a round trip through the file is lossless.
    // 通过存储层写出的规则可由读取端完整读回，文件往返无损。
    WindowRuleStore writing;
    PanelGeometry written;
    written.position = ButtonPosition::Left;
    written.offset = AppOffset{3, 4};
    written.buttonSize = 16;
    written.buttonSpacing = 9;
    written.panelPadding = 5;
    written.panelPaddingX = 7;
    CHECK(writing.store(classMatcher(QStringLiteral("roundtrip")), written));
    WindowRuleStore reading;
    PanelGeometry readBack;
    CHECK(reading.found(query(QStringLiteral("roundtrip")), &readBack));
    CHECK(readBack.position == ButtonPosition::Left);
    CHECK(near(readBack.offset.x, 3));
    CHECK(near(readBack.offset.y, 4));
    CHECK(near(readBack.buttonSize, 16));
    CHECK(near(readBack.buttonSpacing, 9));
    CHECK(near(readBack.panelPadding, 5));
    CHECK(near(readBack.panelPaddingX, 7));

    // A matcher that says nothing about a window is refused rather than stored:
    // it would apply to every window there is.
    // 拒绝保存未指定任何窗口条件的匹配器，否则它会适用于所有窗口。
    CHECK(!writing.store(WindowMatcher{}, written));

    // Interactive Wayland adjustments (empty role): single-window adjustments
    // persist across dynamic captions, while adjustments made alongside an open
    // sibling window scope to the secondary caption without altering the main one.
    // 交互式 Wayland 调整（角色为空）：单窗口调整在标题变化后依然有效。存在同应用的
    // 其他打开窗口时，调整按次要窗口的标题限定范围，主窗口的规则保持原样。
    removeRulesFile();
    WindowRuleStore waylandStore;
    PanelGeometry mainCover;
    mainCover.offset = AppOffset{12, 6};
    mainCover.coverage = QMarginsF(16, 4, 12, 4);
    PanelGeometry refinedCover = mainCover;
    refinedCover.coverage.setLeft(22);
    PanelGeometry viewerCover = mainCover;
    viewerCover.coverage.setBottom(18);

    const WindowQuery chat1 = query(QStringLiteral("antigravity antigravity"),
                                    QStringLiteral("Chat 1 - Antigravity"), 0);
    const WindowQuery chat2 = query(QStringLiteral("antigravity antigravity"),
                                    QStringLiteral("Chat 2 - Antigravity"), 0);
    const WindowQuery chat3 = query(QStringLiteral("antigravity antigravity"),
                                    QStringLiteral("Chat 3 - Antigravity"), 0);
    // Simulate a legacy caption-locked rule first; re-saving as a single window
    // promotes it to class+type so switching chats never drops the cover. The
    // session expresses the promotion through replace(previous, target), with
    // appMatcher() standing in for the sibling-free single-window case.
    // 先模拟旧版中绑定标题的规则。在只有一个窗口时重新保存，会将规则提升为类加类型，
    // 使覆盖层在切换聊天后仍然存在。会话通过 replace(previous, target) 表达这种提升，
    // 此处以 appMatcher() 模拟没有同应用其他窗口的情形。
    CHECK(waylandStore.store(adjustmentMatcher(chat1), mainCover));
    CHECK(!waylandStore.found(chat2, &readBack));
    CHECK(waylandStore.replace(adjustmentMatcher(chat1), appMatcher(chat1),
                               mainCover));
    CHECK(waylandStore.count() == 1);
    CHECK(waylandStore.found(chat2, &readBack) && sameGeometry(readBack, mainCover));
    // A later adjustment on a sibling chat re-saves the same class+type rule,
    // so every chat keeps the latest cover and no caption rule accumulates.
    // 之后调整另一个聊天窗口时，重新保存同一条类加类型规则，使所有聊天都采用最新覆盖层，
    // 也不会留下多余的标题规则。
    CHECK(waylandStore.replace(appMatcher(chat2), appMatcher(chat2),
                               refinedCover));
    CHECK(waylandStore.count() == 1);
    CHECK(waylandStore.found(chat1, &readBack) && sameGeometry(readBack, refinedCover));
    CHECK(waylandStore.found(chat3, &readBack) && sameGeometry(readBack, refinedCover));

    // Secondary window adjusted while the main window is also open. The main
    // window was saved as class+type while alone; narrowing to the viewer's
    // caption refines the class rule instead of replacing it, so the main
    // window keeps its cover and the caption rule wins for the viewer alone.
    // 主窗口打开时调整次要窗口。主窗口单独打开时已按类加类型保存规则，改按查看器
    // 的标题缩小范围会细化类规则。主窗口保留覆盖层，标题规则仅在查看器上优先。
    const WindowQuery wechatMain = query(QStringLiteral("wechat com.tencent.wechat"),
                                         QStringLiteral("微信"), 0);
    const WindowQuery wechatViewer = query(QStringLiteral("wechat com.tencent.wechat"),
                                           QStringLiteral("图片和视频"), 0);
    CHECK(waylandStore.replace(WindowMatcher{}, appMatcher(wechatMain), mainCover));
    CHECK(waylandStore.replace(appMatcher(wechatMain), adjustmentMatcher(wechatViewer),
                               viewerCover));
    // Three rules: the antigravity class rule, the wechat class rule, and the
    // viewer caption that refined it. The refine kept the class rule -- that
    // is the sibling-cover semantics under test.
    // 应有三条规则：Antigravity 类规则、微信类规则，以及用于细化微信规则的查看器标题规则。
    // 细化后保留类规则，这就是此处验证的同应用窗口覆盖层行为。
    CHECK(waylandStore.count() == 3);
    CHECK(waylandStore.found(wechatMain, &readBack) && sameGeometry(readBack, mainCover));
    CHECK(waylandStore.found(wechatViewer, &readBack) && sameGeometry(readBack, viewerCover));
}

void testIndependentBackground()
{
    PanelGeometry base;
    base.buttonSize = 32;
    base.buttonSpacing = 30;
    base.offset = {100, 80};
    base.independentBackground = true;
    const QSizeF window(1200, 700);
    CHECK(near(effectiveButtonSize(base), 14));
    CHECK(near(effectiveButtonSpacing(base), 14));
    CHECK(sameGeometry(resized(base, GeometryField::DotSize, 20), base));
    CHECK(sameGeometry(resized(base, GeometryField::Spacing, -20), base));
    auto dotOnWindow = [&](const PanelGeometry &g, int i) {
        const auto box = panelRectUnclipped(g, window);
        return dotRect(box.size(), g, i).translated(box.topLeft());
    };
    for (auto side : {ButtonPosition::Left, ButtonPosition::Right}) {
        base.position = side;
        for (auto edge : {PanelEdge::Left, PanelEdge::Right, PanelEdge::Top, PanelEdge::Bottom}) {
            const QPointF delta = edge == PanelEdge::Left ? QPointF(-35, 0)
                : edge == PanelEdge::Right ? QPointF(35, 0)
                : edge == PanelEdge::Top ? QPointF(0, -25) : QPointF(0, 25);
            const auto grown = resizedByEdge(base, edge, delta);
            CHECK(!sameGeometry(grown, base));
            for (int i = 0; i < 3; ++i) CHECK(dotOnWindow(base, i) == dotOnWindow(grown, i));
            const auto box = panelRectUnclipped(grown, window);
            CHECK(gripAt(grown, gripRect(grown, edge).center()) == edge);
            CHECK(sameGeometry(panelGeometryFromTopLeft(grown, window, box.topLeft()), grown));
            const auto moved = nudged(grown, window, QPointF(10, 10));
            CHECK(dotOnWindow(moved, 0) == dotOnWindow(grown, 0).translated(10, 10));
        }
    }
    const auto all = resized(base, GeometryField::Padding, 20);
    CHECK(all.coverage == QMarginsF(20, 20, 20, 20));
    CHECK(dotOnWindow(all, 0) == dotOnWindow(base, 0));
    const auto bounded = clamped(resizedByEdge(all, PanelEdge::Bottom, QPointF(0, 10000)));
    CHECK(near(bounded.coverage.bottom(), MaxCoverage));
    // A cover that reaches outside a window is clipped without moving lights.
    // 裁掉覆盖层伸出窗口的部分，不移动按钮灯。
    auto outside = base;
    outside.offset = {2, 2};
    outside.coverage = QMarginsF(80, 80, 80, 80);
    CHECK(QRectF(QPointF(), window).contains(panelRect(outside, window)));
    CHECK(near(dotOnWindow(outside, 0).width(), 14));

    removeRulesFile();
    writeUserConfig(R"({"independentButtonBackground":true,
        "apps":{"covered":{"buttonSize":40,"buttonSpacing":40,"independentButtonBackground":false}}})");
    ButtonConfig config;
    auto saved = base;
    saved.coverage = QMarginsF(35, 25, 30, 20);
    CHECK(config.storeGeometry(classMatcher(QStringLiteral("covered")), saved));
    config.load();
    auto resolved = config.getAppConfig(query(QStringLiteral("covered"))).geometry;
    CHECK(resolved.independentBackground);
    CHECK(near(effectiveButtonSize(resolved), 14));
    CHECK(near(effectiveButtonSpacing(resolved), 14));
    CHECK(resolved.coverage == saved.coverage);
    CHECK(near(resolved.buttonSize, 32)); // Original custom size was not overwritten. / 原先的自定义尺寸未被覆盖。
    CHECK(near(effectiveButtonSize(config.getAppConfig(query(QStringLiteral("other"))).geometry), 14));
    writeUserConfig(R"({"independentButtonBackground":false})");
    config.load();
    resolved = config.getAppConfig(query(QStringLiteral("covered"))).geometry;
    CHECK(!resolved.independentBackground);
    CHECK(near(effectiveButtonSize(resolved), 32));
    CHECK(near(effectiveButtonSpacing(resolved), 30));
    CHECK(resolved.coverage == saved.coverage); // Reactivating restores the cover. / 重新激活时恢复覆盖层。
}

void testRestoreHiddenRule()
{
    removeRulesFile();
    WindowRuleStore running;
    const auto magpie = classMatcher(QStringLiteral("magpie"));
    const auto other = classMatcher(QStringLiteral("other"));
    PanelGeometry geometry;
    geometry.offset = {10, 12};
    geometry.buttonSpacing = 20;
    CHECK(running.store(magpie, geometry, OverlayMode::Hidden));
    CHECK(running.store(other, PanelGeometry{}, OverlayMode::Hidden));

    WindowRuleStore settings;
    CHECK(settings.hiddenRules().size() == 2);
    CHECK(settings.restoreHiddenRule(magpie));
    CHECK(settings.hiddenRules().size() == 1);
    CHECK(settings.hiddenRules().front().canonicalKey() == other.canonicalKey());
    CHECK(!settings.restoreHiddenRule(magpie));

    CHECK(!running.store(other, geometry, OverlayMode::Transparent));
    GeometryRule restored;
    CHECK(running.foundRule(query(magpie.className), &restored));
    CHECK(restored.overlayMode == OverlayMode::Cover);
    CHECK(sameGeometry(restored.geometry, geometry));
    CHECK(running.foundRule(query(other.className), &restored));
    CHECK(restored.overlayMode == OverlayMode::Hidden);
    removeRulesFile();
}

void testOverlayModesAndScopes()
{
    removeRulesFile();
    writeUserConfig(R"({"apps":{"hiddenapp":{"showButtons":false}}})");

    const WindowQuery chat = query(QStringLiteral("wechat"), QStringLiteral("Chat"), 0);
    const WindowQuery moments = query(QStringLiteral("wechat"), QStringLiteral("Moments"), 0);

    const WindowMatcher appScope = appMatcher(chat);
    CHECK(appScope.className == QStringLiteral("wechat"));
    CHECK(appScope.titleRegex.isEmpty());
    CHECK(appScope.role.isEmpty());
    CHECK(appScope.matches(chat));
    CHECK(appScope.matches(moments));

    const WindowMatcher winScope = adjustmentMatcher(moments);
    CHECK(winScope.matches(moments));
    CHECK(!winScope.matches(chat));

    ButtonConfig config;
    config.load();

    // Cover overlay mode keeps hand-written showButtons: false inactive override.
    // Cover 覆盖模式保留手写的非活动状态覆盖项 showButtons: false。
    CHECK(config.storeGeometry(classMatcher(QStringLiteral("hiddenapp")), PanelGeometry{}, OverlayMode::Cover));
    AppConfig hiddenAppCfg = config.getAppConfig(query(QStringLiteral("hiddenapp")));
    CHECK(!hiddenAppCfg.showButtons);
    CHECK(hiddenAppCfg.overlayMode == OverlayMode::Cover);

    // Explicit per-window Cover, Transparent and Hidden rules round-trip and apply.
    // 显式设置的逐窗口 Cover、Transparent 和 Hidden 规则能保存、读回并生效。
    PanelGeometry g;
    g.offset = AppOffset{22, 18};
    CHECK(config.replaceRule(winScope, winScope, g, OverlayMode::Cover));
    config.load();
    GeometryRule found;
    CHECK(config.findStoredRule(moments, &found));
    CHECK(found.overlayMode == OverlayMode::Cover);
    CHECK(config.getAppConfig(moments).overlayMode == OverlayMode::Cover);
    CHECK(config.getAppConfig(moments).showButtons);

    CHECK(config.replaceRule(winScope, winScope, g, OverlayMode::Transparent));
    config.load();
    CHECK(config.findStoredRule(moments, &found));
    CHECK(found.overlayMode == OverlayMode::Transparent);
    AppConfig momentsCfg = config.getAppConfig(moments);
    CHECK(momentsCfg.showButtons);
    CHECK(momentsCfg.overlayMode == OverlayMode::Transparent);
    CHECK(near(momentsCfg.geometry.offset.x, 22));

    // Replacing window-scoped rule with app-scoped Hidden rule removes old matcher.
    // 用应用范围的 Hidden 规则替换窗口范围的规则时，旧匹配器会被移除。
    CHECK(config.replaceRule(winScope, appScope, g, OverlayMode::Hidden));
    config.load();
    CHECK(config.findStoredRule(chat, &found));
    CHECK(found.matcher.canonicalKey() == appScope.canonicalKey());
    CHECK(found.overlayMode == OverlayMode::Hidden);
    CHECK(!config.getAppConfig(chat).showButtons);
    CHECK(config.getAppConfig(chat).overlayMode == OverlayMode::Hidden);
    CHECK(!config.getAppConfig(moments).showButtons);

    // Removing the rule restores default visibility and Cover mode.
    // 删除规则后，恢复默认可见性和 Cover 模式。
    CHECK(config.removeRule(appScope));
    config.load();
    CHECK(!config.findStoredRule(chat, &found));
    CHECK(config.getAppConfig(chat).showButtons);
    CHECK(config.getAppConfig(chat).overlayMode == OverlayMode::Cover);
}

void testAdjustBar()
{
    const QRectF window(0, 0, 900, 600);
    const QRectF panel(12, 10, 68, 28);
    const AdjustBarLayout single = adjustBarLayout(panel, window, true, false);
    CHECK(!single.isEmpty());
    CHECK(!single.twoRows);
    CHECK(window.contains(single.rect));
    CHECK(!single.rect.intersects(panel));
    for (const auto &btn : single.buttons) {
        if (btn.enabled) {
            CHECK(adjustBarActionAt(single, btn.rect.center()) == btn.action);
        }
    }
    CHECK(single.buttons.size() == 7);
    CHECK(single.buttons[0].action == AdjustAction::ModeCover);
    CHECK(adjustBarActionAt(single, single.buttons[0].rect.center()) == AdjustAction::ModeCover);
    CHECK(adjustBarActionAt(single, QPointF(0, 0)) == std::nullopt);

    // Narrow window wraps to two rows and remains inside the window frame.
    // 窗口较窄时换成两行，且仍保持在窗口边框内。
    const QRectF narrowWindow(0, 0, 260, 200);
    const QRectF narrowPanel(8, 8, 68, 28);
    const AdjustBarLayout wrapped = adjustBarLayout(narrowPanel, narrowWindow, true, true);
    CHECK(!wrapped.isEmpty());
    CHECK(wrapped.twoRows);
    CHECK(narrowWindow.contains(wrapped.rect));
    CHECK(adjustBarActionAt(wrapped, QPointF(wrapped.rect.left() + 2, wrapped.rect.top() + 2))
          != AdjustAction::Reset);
}

void testAdjustScopeResolution()
{
    const WindowQuery docWindow = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("05_Part05.zh - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery docWindow2 = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("06_Part06.zh - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery settingsWindow = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("设置 - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery settingsOtherVault = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("设置 - test build - Obsidian 1.15.1"), 0);
    const WindowQuery settingsNewVer = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("设置 - ob-vault - Obsidian 1.15.2"), 0);
    const WindowQuery settingsGuide = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("设置指南 - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery roledWindow = query(
        QStringLiteral("qq"), QStringLiteral("QQ"), 0, QStringLiteral("main"));
    const WindowQuery blankCaption = query(
        QStringLiteral(" md.obsidian.Obsidian"), QString(), 0);

    // 1. Standalone roleless window defaults to App, and explicit Window scope
    //    generalizes delimited titles when app token or sibling tail identifies
    //    the window kind.
    // 1. 无角色的独立窗口默认使用 App 范围。显式选用 Window 范围时，若可用应用标记
    //    或同应用窗口标题的末段识别窗口种类，则对有分隔符的标题做泛化。
    WindowScopeContext emptyCtx;
    WindowScopeContext blankCtx;
    blankCtx.hasOlderSibling = true;
    blankCtx.hasUnscopedSibling = true;
    CHECK(initialAdjustScope(docWindow, std::nullopt, emptyCtx) == MatchScope::App);
    CHECK(initialAdjustScope(blankCaption, std::nullopt, blankCtx) == MatchScope::App);

    const WindowMatcher defaultApp =
        resolvedAdjustMatcher(docWindow, MatchScope::App, std::nullopt);
    CHECK(matcherScope(defaultApp) == MatchScope::App);
    CHECK(defaultApp.canonicalKey() == appMatcher(docWindow).canonicalKey());

    const WindowMatcher explicitTitle =
        resolvedAdjustMatcher(docWindow, MatchScope::Window, std::nullopt,
                              {settingsWindow.caption});
    CHECK(matcherScope(explicitTitle) == MatchScope::Window);
    CHECK(!explicitTitle.titleRegex.isEmpty());
    CHECK(explicitTitle.matches(docWindow));
    CHECK(!explicitTitle.matches(settingsWindow));

    // 2. Obsidian main (older, dynamic) vs Settings (newer, static) initial scope:
    //    Main stays App even with Settings open; Settings defaults to Window even
    //    when an App rule already exists!
    // 2. Obsidian 主窗口（较早、标题动态）与设置窗口（较新、标题静态）的初始范围：
    //    打开设置时主窗口仍是 App；即使已有 App 规则，设置窗口仍默认为 Window。
    WindowScopeContext mainCtx;
    mainCtx.siblingCaptions = {settingsWindow.caption};
    mainCtx.hasOlderSibling = false;
    mainCtx.hasUnscopedSibling = true;

    WindowScopeContext settingsCtx;
    settingsCtx.siblingCaptions = {docWindow.caption};
    settingsCtx.hasOlderSibling = true;
    settingsCtx.hasUnscopedSibling = true;

    CHECK(initialAdjustScope(docWindow, std::nullopt, mainCtx) == MatchScope::App);
    CHECK(initialAdjustScope(settingsWindow, std::nullopt, settingsCtx) == MatchScope::Window);

    const WindowMatcher existingApp = appMatcher(docWindow);
    CHECK(initialAdjustScope(settingsWindow, existingApp, settingsCtx) == MatchScope::Window);
    CHECK(initialAdjustScope(docWindow, existingApp, mainCtx) == MatchScope::App);

    // Even if stacking/creation order had Settings first, a dynamic main sibling
    // marks Settings as the secondary static window.
    // 即使堆叠或创建顺序中设置窗口排在最前，标题动态的主窗口仍能表明设置是标题静态的次要窗口。
    WindowScopeContext settingsDynamicSibCtx;
    settingsDynamicSibCtx.siblingCaptions = {docWindow2.caption};
    settingsDynamicSibCtx.hasOlderSibling = false;
    settingsDynamicSibCtx.hasDynamicSibling = true;
    settingsDynamicSibCtx.hasUnscopedSibling = true;
    CHECK(initialAdjustScope(settingsWindow, existingApp, settingsDynamicSibCtx)
          == MatchScope::Window);

    WindowScopeContext mainDynamicCtx;
    mainDynamicCtx.siblingCaptions = {settingsWindow.caption};
    mainDynamicCtx.dynamicCaption = true;
    mainDynamicCtx.hasOlderSibling = true;
    mainDynamicCtx.hasUnscopedSibling = true;
    CHECK(initialAdjustScope(docWindow2, existingApp, mainDynamicCtx) == MatchScope::App);

    // Once the sibling already has its own Window-scoped rule, there is no
    // unscoped sibling left to protect.
    // 同应用的另一窗口已有自己的 Window 规则时，就没有尚未单独限定范围的同应用窗口需要保护。
    WindowScopeContext scopedSibCtx = settingsCtx;
    scopedSibCtx.hasUnscopedSibling = false;
    CHECK(initialAdjustScope(settingsWindow, existingApp, scopedSibCtx) == MatchScope::App);

    // 3. Structured title prefix generalization (`windowScopedMatcher`).
    // 3. 对结构化标题的前缀做泛化（`windowScopedMatcher`）。
    const WindowMatcher settingsGen =
        windowScopedMatcher(settingsWindow, {docWindow.caption});
    CHECK(!settingsGen.titleRegex.isEmpty());
    CHECK(settingsGen.title.isEmpty());
    CHECK(settingsGen.matches(settingsWindow));
    CHECK(settingsGen.matches(settingsOtherVault));
    CHECK(settingsGen.matches(settingsNewVer));
    CHECK(!settingsGen.matches(docWindow));
    CHECK(!settingsGen.matches(settingsGuide));

    // Multi-dash document title keeps full non-shared head ("01 - Intro").
    // 带多个短横线的文档标题保留完整的非共有前段（"01 - Intro"）。
    const WindowQuery multiDashDoc = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("01 - Intro - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery multiDashOther = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("01 - Other - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery multiDashOtherVault = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("01 - Intro - test build - Obsidian 1.15.1"), 0);
    const WindowMatcher multiDashGen =
        windowScopedMatcher(multiDashDoc, {settingsWindow.caption});
    CHECK(!multiDashGen.titleRegex.isEmpty());
    CHECK(multiDashGen.matches(multiDashDoc));
    CHECK(multiDashGen.matches(multiDashOtherVault));
    CHECK(!multiDashGen.matches(multiDashOther));
    CHECK(!multiDashGen.matches(settingsWindow));

    // Alone with app token in trailing segment generalizes cleanly as well.
    // 单独打开窗口且标题末段包含应用标记时，也能正常泛化。
    const WindowMatcher settingsAloneGen = windowScopedMatcher(settingsWindow);
    CHECK(!settingsAloneGen.titleRegex.isEmpty());
    CHECK(settingsAloneGen.matches(settingsWindow));
    CHECK(settingsAloneGen.matches(settingsOtherVault));
    CHECK(!settingsAloneGen.matches(docWindow));

    // Pure numeric prefix alone is NOT generalized.
    // 仅含数字的前缀不能用于泛化。
    const WindowQuery numericDoc = query(
        QStringLiteral(" md.obsidian.Obsidian"),
        QStringLiteral("01 - Intro - Obsidian 1.15.1"), 0);
    const WindowMatcher numericMatcher = windowScopedMatcher(numericDoc);
    CHECK(numericMatcher.titleRegex.isEmpty());
    CHECK(numericMatcher.title == numericDoc.caption);

    // Collision protection: sibling sharing prefix never generalizes to collide.
    // 冲突保护：同应用的另一窗口共用前缀时，不做会导致误匹配的泛化。
    const WindowQuery chatAliceApp = query(
        QStringLiteral("app"), QStringLiteral("Chat - Alice - App"), 0);
    const WindowQuery chatBobApp = query(
        QStringLiteral("app"), QStringLiteral("Chat - Bob - App"), 0);
    const WindowQuery chatBobPlain = query(
        QStringLiteral("app"), QStringLiteral("Chat - Bob"), 0);
    const WindowMatcher safeMulti =
        windowScopedMatcher(chatAliceApp, {chatBobApp.caption});
    CHECK(safeMulti.matches(chatAliceApp));
    CHECK(!safeMulti.matches(chatBobApp));
    const WindowMatcher collisionFallback =
        windowScopedMatcher(chatAliceApp, {chatBobPlain.caption});
    CHECK(collisionFallback.titleRegex.isEmpty());
    CHECK(collisionFallback.title == chatAliceApp.caption);

    // Single-segment titles fall back to exact title.
    // 单段标题回退为精确标题匹配。
    const WindowQuery wechatViewer = query(
        QStringLiteral("wechat wechat"), QStringLiteral("图片和视频"), 0);
    const WindowMatcher singleSeg =
        windowScopedMatcher(wechatViewer, {QStringLiteral("微信")});
    CHECK(singleSeg.titleRegex.isEmpty());
    CHECK(singleSeg.title == QStringLiteral("图片和视频"));

    // 4. Window with a role (X11) defaults to Window even without siblings,
    //    and preserves role when resolving Window scope.
    // 4. 有角色的窗口（X11）即使没有同应用的其他窗口也默认使用 Window 范围；
    //    解析 Window 范围时保留角色。
    CHECK(initialAdjustScope(roledWindow, std::nullopt, emptyCtx) == MatchScope::Window);
    const WindowMatcher roledMatcher =
        resolvedAdjustMatcher(roledWindow, MatchScope::Window, std::nullopt);
    CHECK(matcherScope(roledMatcher) == MatchScope::Window);
    CHECK(roledMatcher.role == QStringLiteral("main"));
    CHECK(roledMatcher.title.isEmpty());

    // 5. Existing App rule (including legacy class-only) stays App when alone,
    //    and narrowing to Window refines without deleting the app rule.
    // 5. 只有一个窗口时，现有 App 规则（包括仅匹配类的旧规则）仍保持 App 范围。
    //    缩小到 Window 范围时只细化规则，不删除应用规则。
    WindowMatcher legacyClassOnly;
    legacyClassOnly.className = docWindow.windowClass;

    CHECK(initialAdjustScope(settingsWindow, existingApp, emptyCtx) == MatchScope::App);
    CHECK(initialAdjustScope(settingsWindow, legacyClassOnly, emptyCtx) == MatchScope::App);
    CHECK(resolvedAdjustMatcher(settingsWindow, MatchScope::App, legacyClassOnly).canonicalKey()
          == legacyClassOnly.canonicalKey());

    const WindowMatcher narrowedTitle =
        resolvedAdjustMatcher(settingsWindow, MatchScope::Window, existingApp,
                              {docWindow.caption});
    CHECK(matcherScope(narrowedTitle) == MatchScope::Window);
    CHECK(narrowedTitle.matches(settingsWindow));
    CHECK(narrowedTitle.matches(settingsOtherVault));

    removeRulesFile();
    WindowRuleStore refineStore;
    PanelGeometry mainGeom;
    mainGeom.offset = AppOffset{10, 6};
    PanelGeometry settingsGeom = mainGeom;
    settingsGeom.offset = AppOffset{24, 12};

    CHECK(refineStore.replace(WindowMatcher{}, existingApp, mainGeom));
    CHECK(refineStore.replace(existingApp, narrowedTitle, settingsGeom));
    CHECK(refineStore.count() == 2);
    PanelGeometry resolved;
    CHECK(refineStore.found(docWindow, &resolved) && sameGeometry(resolved, mainGeom));
    CHECK(refineStore.found(settingsWindow, &resolved) && sameGeometry(resolved, settingsGeom));
    CHECK(refineStore.found(settingsOtherVault, &resolved) && sameGeometry(resolved, settingsGeom));

    // 6. Existing Window rules (title, titleRegex, role) stay Window even when
    //    no sibling is open; keeping Window preserves titleRegex/role, while
    //    switching to App promotes to appMatcher and removes the old rule.
    // 6. 即使没有同应用的其他窗口打开，现有 Window 规则（title、titleRegex、role）
    //    也保持 Window 范围。保持该范围会保留 titleRegex 或 role；切到 App 则提升为
    //    appMatcher 并移除旧规则。
    WindowMatcher regexRule;
    regexRule.className = docWindow.windowClass;
    regexRule.hasType = true;
    regexRule.type = docWindow.type;
    regexRule.titleRegex = QStringLiteral("^设置");

    CHECK(initialAdjustScope(settingsWindow, narrowedTitle, emptyCtx) == MatchScope::Window);
    CHECK(initialAdjustScope(settingsWindow, regexRule, emptyCtx) == MatchScope::Window);
    CHECK(initialAdjustScope(roledWindow, roledMatcher, emptyCtx) == MatchScope::Window);

    CHECK(resolvedAdjustMatcher(settingsWindow, MatchScope::Window, narrowedTitle).canonicalKey()
          == narrowedTitle.canonicalKey());
    CHECK(resolvedAdjustMatcher(settingsWindow, MatchScope::Window, regexRule).canonicalKey()
          == regexRule.canonicalKey());
    CHECK(resolvedAdjustMatcher(roledWindow, MatchScope::Window, roledMatcher).canonicalKey()
          == roledMatcher.canonicalKey());

    const WindowMatcher promotedApp =
        resolvedAdjustMatcher(settingsWindow, MatchScope::App, narrowedTitle);
    CHECK(promotedApp.canonicalKey() == appMatcher(settingsWindow).canonicalKey());

    removeRulesFile();
    WindowRuleStore promoteStore;
    CHECK(promoteStore.replace(WindowMatcher{}, narrowedTitle, settingsGeom));
    CHECK(promoteStore.replace(narrowedTitle, promotedApp, settingsGeom));
    CHECK(promoteStore.count() == 1);
    CHECK(promoteStore.found(docWindow, &resolved) && sameGeometry(resolved, settingsGeom));
    CHECK(promoteStore.found(settingsWindow, &resolved) && sameGeometry(resolved, settingsGeom));
}

void testCaptionTransitionsAndAdaptation()
{
    const QString obsClass = QStringLiteral(" md.obsidian.Obsidian");
    QString prefix;
    QString delim;

    // Startup placeholders
    // 启动占位标题
    CHECK(classifyCaptionTransition(obsClass, QString(),
                                    QStringLiteral("设置 - ob-vault - Obsidian 1.15.1"))
          == CaptionTransition::StartupPlaceholder);
    CHECK(classifyCaptionTransition(obsClass, QStringLiteral("Obsidian"),
                                    QStringLiteral("设置 - ob-vault - Obsidian 1.15.1"))
          == CaptionTransition::StartupPlaceholder);
    CHECK(classifyCaptionTransition(QStringLiteral("Navigator firefox"),
                                    QStringLiteral("Mozilla Firefox"),
                                    QStringLiteral("GitHub — Mozilla Firefox"))
          == CaptionTransition::StartupPlaceholder);

    // SamePrefix (Settings switching vaults)
    // SamePrefix（设置窗口切换库）
    CHECK(classifyCaptionTransition(obsClass,
                                    QStringLiteral("设置 - ob-vault - Obsidian 1.15.1"),
                                    QStringLiteral("设置 - test build - Obsidian 1.15.1"),
                                    &prefix, &delim)
          == CaptionTransition::SamePrefix);
    CHECK(prefix == QStringLiteral("设置"));
    CHECK(delim == QStringLiteral(" - "));

    // SameSuffix (Note switching inside vault)
    // SameSuffix（在同一库内切换笔记）
    CHECK(classifyCaptionTransition(obsClass,
                                    QStringLiteral("05_Part05.zh - ob-vault - Obsidian 1.15.1"),
                                    QStringLiteral("06_Part06.zh - ob-vault - Obsidian 1.15.1"))
          == CaptionTransition::SameSuffix);

    // Unrelated replacement
    // 替换为无关标题
    CHECK(classifyCaptionTransition(QStringLiteral("firefox"),
                                    QStringLiteral("GitHub"),
                                    QStringLiteral("YouTube"))
          == CaptionTransition::Replaced);

    // Adaptation scenarios
    // 规则适应标题变化的情形
    const WindowQuery doc1 = query(obsClass, QStringLiteral("05_Part05.zh - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery doc2 = query(obsClass, QStringLiteral("06_Part06.zh - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery settings1 = query(obsClass, QStringLiteral("设置 - ob-vault - Obsidian 1.15.1"), 0);
    const WindowQuery settings2 = query(obsClass, QStringLiteral("设置 - test build - Obsidian 1.15.1"), 0);

    PanelGeometry mainGeom;
    mainGeom.panelPadding = 11.5;
    mainGeom.panelPaddingX = 31.3;
    PanelGeometry settingsGeom;
    settingsGeom.panelPadding = 5.7;
    settingsGeom.panelPaddingX = 31.3;

    const GeometryRule doc1Rule{adjustmentMatcher(doc1), mainGeom, OverlayMode::Cover};
    const GeometryRule appRule{appMatcher(doc1), settingsGeom, OverlayMode::Cover};
    const GeometryRule settingsRule{adjustmentMatcher(settings1), settingsGeom, OverlayMode::Cover};

    // Case A: Exact-title rule on Main switching notes when Settings already has
    // its own window-scoped rule (or is closed): promotes to App without touching Settings.
    // 情形 A：主窗口按精确标题匹配规则，切换笔记时，设置窗口已有自己的窗口范围规则
    // 或已关闭。此时提升为 App 范围，不影响设置窗口的规则。
    WindowScopeContext mainNoUnscopedCtx;
    mainNoUnscopedCtx.siblingCaptions = {settings1.caption};
    mainNoUnscopedCtx.hasOlderSibling = false;
    mainNoUnscopedCtx.hasUnscopedSibling = false;

    const CaptionAdaptation promoteMain = adaptRuleForCaptionChange(
        doc1, doc2, doc1Rule, appRule, mainNoUnscopedCtx);
    CHECK(promoteMain.kind == CaptionAdaptation::Kind::PromoteToApp);
    CHECK(promoteMain.targetMatcher.canonicalKey() == appMatcher(doc2).canonicalKey());

    // Verify store update preserves Settings' separate rule.
    // 验证更新存储时保留设置窗口独立的规则。
    removeRulesFile();
    writeKwinrc("kos_decoration");
    writeUserConfig(R"({"default":{}})");
    ButtonConfig cfg;
    CHECK(cfg.storeGeometry(settingsRule.matcher, settingsGeom));
    CHECK(cfg.storeGeometry(doc1Rule.matcher, mainGeom));
    CHECK(cfg.storeGeometry(appRule.matcher, settingsGeom));
    CHECK(cfg.replaceRule(doc1Rule.matcher, promoteMain.targetMatcher,
                          doc1Rule.geometry, doc1Rule.overlayMode));
    CHECK(near(cfg.getAppConfig(doc2).geometry.panelPadding, 11.5));
    CHECK(near(cfg.getAppConfig(settings1).geometry.panelPadding, 5.7));

    // Case B: Exact-title rule on Main switching notes when an unscoped sibling
    // is open: pins in-session without altering the sibling's fallback/App rule.
    // 情形 B：主窗口按精确标题匹配规则，切换笔记时，同应用中有未单独限定范围的窗口打开。
    // 此时只在会话内固定主窗口规则，不改变另一窗口的备用规则或 App 规则。
    WindowScopeContext mainWithUnscopedCtx;
    mainWithUnscopedCtx.siblingCaptions = {settings1.caption};
    mainWithUnscopedCtx.hasOlderSibling = false;
    mainWithUnscopedCtx.hasUnscopedSibling = true;

    const CaptionAdaptation pinMain = adaptRuleForCaptionChange(
        doc1, doc2, doc1Rule, appRule, mainWithUnscopedCtx);
    CHECK(pinMain.kind == CaptionAdaptation::Kind::PinInSession);
    CHECK(near(cfg.getAppConfig(doc2, doc1Rule).geometry.panelPadding, 11.5));
    CHECK(near(cfg.getAppConfig(settings1, doc1Rule).geometry.panelPadding, 5.7));

    // Explicit Window-scoped rule still beats pinnedRule, and hand-written
    // showButtons: false is still honored with pinnedRule.
    // 显式的 Window 规则优先于 pinnedRule，且使用 pinnedRule 时仍遵守手写的 showButtons: false。
    writeUserConfig(R"({"apps":{"hiddenpinned":{"showButtons":false}}})");
    cfg.load();
    CHECK(!cfg.getAppConfig(query(QStringLiteral("hiddenpinned"), QStringLiteral("X")), doc1Rule)
               .showButtons);

    // Case C: Secondary popout switching captions while older main App rule is
    // open: pins in-session and NEVER overwrites main's App rule.
    // 情形 C：主窗口仍开着且已有较早的 App 规则，次要弹出窗口切换标题时只在会话内固定规则，
    // 不覆盖主窗口的 App 规则。
    const WindowQuery wechatMain = query(QStringLiteral("wechat"), QStringLiteral("微信"), 0);
    const WindowQuery wechatAlice = query(QStringLiteral("wechat"), QStringLiteral("Alice"), 0);
    const WindowQuery wechatBob = query(QStringLiteral("wechat"), QStringLiteral("Bob"), 0);
    const GeometryRule wechatPopRule{adjustmentMatcher(wechatAlice), settingsGeom, OverlayMode::Cover};
    const GeometryRule wechatAppRule{appMatcher(wechatMain), mainGeom, OverlayMode::Cover};
    WindowScopeContext secondaryCtx;
    secondaryCtx.siblingCaptions = {wechatMain.caption};
    secondaryCtx.hasOlderSibling = true;
    secondaryCtx.hasUnscopedSibling = true;

    const CaptionAdaptation pinSecondary = adaptRuleForCaptionChange(
        wechatAlice, wechatBob, wechatPopRule, wechatAppRule, secondaryCtx);
    CHECK(pinSecondary.kind == CaptionAdaptation::Kind::PinInSession);

    // Case D: Legacy exact-title rule on Settings switching vault upgrades to prefix regex.
    // 情形 D：设置窗口切换库时，旧的精确标题规则升级为前缀正则表达式。
    WindowScopeContext settingsSwitchCtx;
    settingsSwitchCtx.siblingCaptions = {doc1.caption};
    settingsSwitchCtx.hasOlderSibling = true;
    settingsSwitchCtx.hasUnscopedSibling = false;
    const CaptionAdaptation upgradeSettings = adaptRuleForCaptionChange(
        settings1, settings2, settingsRule, appRule, settingsSwitchCtx);
    CHECK(upgradeSettings.kind == CaptionAdaptation::Kind::UpgradeToPrefixRegex);
    CHECK(upgradeSettings.targetMatcher.matches(settings1));
    CHECK(upgradeSettings.targetMatcher.matches(settings2));
    CHECK(!upgradeSettings.targetMatcher.matches(doc1));

    // Case E: Pinned rule originally for doc1 ("05_Part05.zh...") later seeing
    // unrelated "A - 1" -> "A - 2" does NOT falsely upgrade to ^A(?: - |$).
    // 情形 E：原本针对 doc1（"05_Part05.zh..."）的固定规则后来遇到无关标题
    // 从 "A - 1" 变为 "A - 2"，不能错误升级为 ^A(?: - |$)。
    const WindowQuery unrelatedA1 = query(obsClass, QStringLiteral("A - 1"), 0);
    const WindowQuery unrelatedA2 = query(obsClass, QStringLiteral("A - 2"), 0);
    const CaptionAdaptation noFalseUpgrade = adaptRuleForCaptionChange(
        unrelatedA1, unrelatedA2, doc1Rule, appRule, mainWithUnscopedCtx);
    CHECK(noFalseUpgrade.kind == CaptionAdaptation::Kind::PinInSession);

    // Case F: Transitioning into a caption that already has a Window-scoped rule -> None.
    // 情形 F：切换到已有 Window 范围规则的标题，返回 None。
    const CaptionAdaptation intoExplicitWindowRule = adaptRuleForCaptionChange(
        doc1, settings1, doc1Rule, settingsRule, mainNoUnscopedCtx);
    CHECK(intoExplicitWindowRule.kind == CaptionAdaptation::Kind::None);

    removeRulesFile();
}

} // namespace

int main(int argc, char **argv)
{
    {
        const auto main = query(QStringLiteral("qq"), QStringLiteral("QQ"), 0);
        const auto image = query(QStringLiteral("qq"), QStringLiteral("Image viewer"), 0);
        const auto matcher = adjustmentMatcher(main);
        CHECK(matcher.matches(main));
        CHECK(!matcher.matches(image));
        const auto roled = adjustmentMatcher(query(QStringLiteral("qq"), {}, 0, QStringLiteral("main")));
        CHECK(roled.matches(query(QStringLiteral("qq"), QStringLiteral("New caption"), 0, QStringLiteral("main"))));
        CHECK(!roled.matches(query(QStringLiteral("qq"), {}, 0, QStringLiteral("viewer"))));
        CHECK(!roled.matches(query(QStringLiteral("qq"), {}, 5, QStringLiteral("main"))));
    }

    QTemporaryDir dir;
    if (!dir.isValid()) {
        std::fprintf(stderr, "FAIL could not create a temporary directory\n");
        return 1;
    }
    g_dir = &dir;

    // Everything the plugin reads from the user's environment is redirected
    // into the temporary directory before anything looks at it: the hand-written
    // configuration, kwinrc, and the machine-written rules file.
    // 在读取前，将插件从用户环境读取的所有文件重定向到临时目录，包括手写配置、
    // kwinrc 和机器写入的规则文件。
    qputenv("XDG_DATA_HOME", dataHome().toUtf8());
    qputenv("XDG_CONFIG_HOME", configHome().toUtf8());
    qputenv("XDG_CONFIG_DIRS", (configHome() + "/system").toUtf8());
    qputenv("XDG_DATA_DIRS", (dataHome() + "/system").toUtf8());

    QCoreApplication app(argc, argv);
    QDir().mkpath(dataHome());
    QDir().mkpath(configHome());

    testMatchers();
    testGeometry();
    testEdgeResize();
    testTileMenu();
    testBuiltInDefaults();
    testResolution();
    testNativeGtkControls();
    testFormaControls();
    testStore();
    testIndependentBackground();
    testOverlayModesAndScopes();
    testRestoreHiddenRule();
    testAdjustBar();
    testAdjustScopeResolution();
    testCaptionTransitionsAndAdaptation();

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
