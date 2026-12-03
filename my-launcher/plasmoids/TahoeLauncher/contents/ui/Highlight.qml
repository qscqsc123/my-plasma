import QtQuick
import Qt5Compat.GraphicalEffects

Rectangle {
    id: highlight

    width: {
        const view = ListView.view;
        return view ? view.width - view.leftMargin - view.rightMargin : undefined;
    }

    radius: 10
    z: -20
    color: main.contrastBgColor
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

}