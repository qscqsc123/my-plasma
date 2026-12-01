import QtQuick
import QtQuick.Controls 2.15
import org.kde.kirigami as Kirigami

GridView {
    id: grid

    property bool movedWithKeyboard: false
    property bool movedWithWheel: false
    property bool canMoveWithKeyboard: false

    readonly property int columns: plasmoid.configuration.numberColumns

    focus: true
    clip: true
    currentIndex: count > 0 ? 0 : -1
    interactive: height < contentHeight
    boundsBehavior: Flickable.StopAtBounds
    // default keyboard navigation doesn't allow focus reasons to be used
    // and eats up/down key events when at the beginning or end of the list.
    // 默认键盘导航无法指定焦点变更原因，而且会在列表首尾吞掉上下方向键事件。
    keyNavigationEnabled: false
    keyNavigationWraps: false

    highlightMoveDuration: 0

    cellWidth: root.cellSizeWidth
    cellHeight: root.cellSizeHeight

    delegate: AppGridViewDelegate {
        id: favitem
        triggerModel: grid.model
    }

    move: normalTransition
    moveDisplaced: normalTransition

    Transition {
        id: normalTransition
        NumberAnimation {
            duration: Kirigami.Units.shortDuration
            properties: "x, y"
            easing.type: Easing.OutCubic
        }
    }

    ScrollBar.vertical: Scrollbar {
        id: verticalScrollBar
        parent: grid
        z: 2
        height: grid.height
        width: 12
        anchors.right: grid.right
        active: grid.movedWithWheel

    }

    Kirigami.WheelHandler {
        id: wheelHandler
        target: grid
        filterMouseEvents: true
        // `20 * Qt.styleHints.wheelScrollLines` is the default speed.
        // 默认滚动速度为 `20 * Qt.styleHints.wheelScrollLines`。
        horizontalStepSize: 20 * Qt.styleHints.wheelScrollLines
        verticalStepSize: 20 * Qt.styleHints.wheelScrollLines

        onWheel: wheel => {
            grid.movedWithWheel = true
            grid.movedWithKeyboard = false
            movedWithWheelTimer.restart()
        }
    }

    Connections {
        target: root
        function onVisibleChanged() {
            if (!root.visible) {
                grid.currentIndex = 0
                grid.positionViewAtBeginning()
            }
        }
    }

    // Used to block hover events temporarily after using keyboard navigation.
    // If you have one hand on the touch pad or mouse and another hand on the keyboard,
    // it's easy to accidentally reset the highlight/focus position to the mouse position.
    // 键盘导航后暂时屏蔽悬停事件。一手操作触控板或鼠标、另一手操作键盘时，很容易误将高亮或焦点重置到指针位置。
    Timer {
        id: movedWithKeyboardTimer
        interval: 200
        onTriggered: grid.movedWithKeyboard = false
    }

    Timer {
        id: movedWithWheelTimer
        interval: 200
        onTriggered: grid.movedWithWheel = false
    }

    function focusCurrentItem(event, focusReason) {
        currentItem.forceActiveFocus(focusReason)
        event.accepted = true
    }

    Keys.onPressed: event => {
        const targetX = currentItem ? currentItem.x : contentX
        let targetY = currentItem ? currentItem.y : contentY
        let targetIndex = currentIndex
        // supports mirroring
        // 支持镜像布局。
        const atLeft = currentIndex % columns === (Qt.application.layoutDirection == Qt.RightToLeft ? columns - 1 : 0)
        // at the beginning of a line
        // 位于行首。
        const isLeading = currentIndex % columns === 0
        // at the top of a given column and in the top row
        // 位于指定列顶部且处于首行。
        const atTop = currentIndex < columns
        // supports mirroring
        // 支持镜像布局。
        const atRight = currentIndex % columns === (Qt.application.layoutDirection == Qt.RightToLeft ? 0 : columns - 1)
        // at the end of a line
        // 位于行尾。
        const isTrailing = currentIndex % columns === columns - 1
        // at bottom of a given column, not necessarily in the last row
        // 位于指定列底部，不一定在最后一行。
        let atBottom = currentIndex >= count - columns
        // Implements the keyboard navigation described in https://www.w3.org/TR/wai-aria-practices-1.2/#grid
        // 按照上述 WAI-ARIA 网格规范实现键盘导航。
        if (count > 1) {
            switch (event.key) {
                case Qt.Key_Left: if (!atLeft && !searchBar.textField.activeFocus) {
                    moveCurrentIndexLeft()
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_H: if (!atLeft && !searchBar.textField.activeFocus && event.modifiers & Qt.ControlModifier) {
                    moveCurrentIndexLeft()
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_Up: if (!atTop) {
                    moveCurrentIndexUp()
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_K: if (!atTop && event.modifiers & Qt.ControlModifier) {
                    moveCurrentIndexUp()
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_Right: if (!atRight && !searchBar.textField.activeFocus) {
                    moveCurrentIndexRight()
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_L: if (!atRight && !searchBar.textField.activeFocus && event.modifiers & Qt.ControlModifier) {
                    moveCurrentIndexRight()
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_Down: if (!atBottom) {
                    moveCurrentIndexDown()
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_J: if (!atBottom && event.modifiers & Qt.ControlModifier) {
                    moveCurrentIndexDown()
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_Home: if (event.modifiers === Qt.ControlModifier && currentIndex !== 0) {
                    currentIndex = 0
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } else if (!isLeading) {
                    targetIndex -= currentIndex % columns
                    currentIndex = Math.max(targetIndex, 0)
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_End: if (event.modifiers === Qt.ControlModifier && currentIndex !== count - 1) {
                    currentIndex = count - 1
                    focusCurrentItem(event, Qt.TabFocusReason)
                } else if (!isTrailing) {
                    targetIndex += columns - 1 - (currentIndex % columns)
                    currentIndex = Math.min(targetIndex, count - 1)
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_PageUp: if (!atTop) {
                    targetY = targetY - height + 1
                    targetIndex = indexAt(targetX, targetY)
                    // TODO: Find a more efficient, but accurate way to do this
                    // 待办：找出更高效且同样准确的做法。
                    while (targetIndex === -1) {
                        targetY += 1
                        targetIndex = indexAt(targetX, targetY)
                    }
                    currentIndex = Math.max(targetIndex, 0)
                    focusCurrentItem(event, Qt.BacktabFocusReason)
                } break
                case Qt.Key_PageDown: if (!atBottom) {
                    targetY = targetY + height - 1
                    targetIndex = indexAt(targetX, targetY)
                    // TODO: Find a more efficient, but accurate way to do this
                    // 待办：找出更高效且同样准确的做法。
                    while (targetIndex === -1) {
                        targetY -= 1
                        targetIndex = indexAt(targetX, targetY)
                    }
                    currentIndex = Math.min(targetIndex, count - 1)
                    focusCurrentItem(event, Qt.TabFocusReason)
                } break
                case Qt.Key_Return:
                    /* Fall through — 继续执行下一个分支 */
                case Qt.Key_Enter:
                    grid.currentItem.trigger();
                    grid.currentItem.forceActiveFocus(Qt.ShortcutFocusReason);
                    event.accepted = true;
                    break;
            }
        }
        movedWithKeyboard = event.accepted
        if (movedWithKeyboard) {
            movedWithKeyboardTimer.restart()
        }
    }
}