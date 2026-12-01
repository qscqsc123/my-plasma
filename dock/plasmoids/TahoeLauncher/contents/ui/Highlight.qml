import QtQuick
import org.kde.ksvg as KSvg
import org.kde.kirigami as Kirigami
import Qt5Compat.GraphicalEffects

Rectangle {
    id: highlight
    /*!
    This property holds whether the control is hovered.
    此属性表示鼠标是否悬停在控件上。

    This is set automatically when used in a ListView and GridView.
    在 ListView 或 GridView 中使用时会自动设置此属性。
    */
    property bool hovered: ListView.view !== null || GridView.view !== null

    /*!
      This property holds whether the highlight has a pressed appearance.
    此属性决定高亮是否呈现按下的外观。
     */
    property bool pressed: false

    /*!
      \qmlproperty int Highlight::marginHints

      This property holds the margin hints used by the background.
    此属性提供背景使用的边距提示。
    */
    property alias marginHints: background.margins

    /*!
      This property holds whether the item is active. True by default. Set it to
      false to visually mark an item that's in the "current item" or "selected"
      state but is not currently being hovered.
    此属性表示该项是否处于活动状态，默认为 true。将其设为 false，可在视觉上标识当前项或已选中但未被悬停的项。
     */
    property bool active: true

    /*!
      This property holds whether the item should not show a background. False by default. Set it to
      true to visually hide the background, mainly used when glow is enabled in plasmoid config
    此属性决定是否隐藏背景，默认为 false。将其设为 true 可隐藏背景，主要用于小组件配置启用发光时。
     */
    property bool hideBg: true

    width: {
        const view = ListView.view;
        return view ? view.width - view.leftMargin - view.rightMargin : undefined;
    } 

    radius: 10
    z: -20
    color: main.contrastBgColor//"transparent"
    clip: true

    // apply rounded corners mask
    // 应用圆角遮罩。
    layer.enabled: true
    layer.effect: OpacityMask {
        maskSource: Rectangle {
            x: highlight.x; y: highlight.y
            width: highlight.width
            height: highlight.height
            radius: highlight.radius
        }
    }

    KSvg.FrameSvgItem {
        id: background

        anchors.fill: parent

        opacity: highlight.hideBg ? 0 : 1

        imagePath: "widgets/viewitem"
        prefix: {
            if (highlight.pressed) {
                return highlight.hovered ? 'selected+hover' : 'selected';
            }

            return highlight.hovered ? 'hover' : 'normal';
        }

        Behavior on opacity {
            enabled: Kirigami.Units.veryShortDuration > 0
            NumberAnimation {
                duration: Kirigami.Units.veryShortDuration
                easing.type: Easing.OutQuad
            }
        }
    }
}