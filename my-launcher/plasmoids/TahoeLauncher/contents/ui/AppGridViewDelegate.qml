import QtQuick 2.12
import Qt5Compat.GraphicalEffects
import org.kde.plasma.components 3.0 as PlasmaComponents
import org.kde.kirigami as Kirigami
import QtQuick.Controls 2.15

import "../code/tools.js" as Tools

Item {
	id: gridDelegate

	property var triggerModel
	property int visualIndex: index
	property string reorderMimeType
	property bool dropTarget: false
	readonly property string applicationId: model.favoriteId ?? ""

	width: root.cellSizeWidth
	height: root.cellSizeHeight

	signal actionTriggered(string actionId, variant actionArgument)
	signal aboutToShowActionMenu(variant actionMenu)

	property bool highlighted: false

	property bool hasActionList: ((model.favoriteId !== null) || (("hasActionList" in model) && (model.hasActionList !== null)))
		

	function openActionMenu(visualParent, x, y) {
		aboutToShowActionMenu(actionMenu);
		actionMenu.visualParent = visualParent;
		actionMenu.open(x, y);
	}

	function trigger() {
		triggerModel.trigger(index, "", null);
		root.toggle()
	}

	onAboutToShowActionMenu: actionMenu => {
		const actionList = (model.hasActionList !== null) ? model.actionList : [];
		Tools.fillActionMenu(i18n, actionMenu, actionList, globalFavorites, model.favoriteId);
	}
	onActionTriggered: (actionId, actionArgument) => {
		if (Tools.triggerAction(triggerModel, model.index, actionId, actionArgument) === true) {
			kicker.expanded = false;
		}
	}

 	Kirigami.Icon {
		id: appicon
		y: (2 * highlightItemSvg.margins.top) 
		anchors.horizontalCenter: parent.horizontalCenter
		width: root.iconSize
		height: width
		source: model.decoration
	}

	PlasmaComponents.Label {
		id: appname
		text: ("name" in model ? model.name : model.display)
		font.family: main.textFont
		font.pointSize: main.textSize
		font.weight: 650
		color: main.textColor
		anchors {
			top: appicon.bottom
			left: parent.left
			right: parent.right
			topMargin: Kirigami.Units.largeSpacing * 1.2
			leftMargin: Kirigami.Units.smallSpacing
			rightMargin: Kirigami.Units.smallSpacing
		}
		textFormat: Text.PlainText
		elide: Text.ElideMiddle
		horizontalAlignment: Text.AlignHCenter
		maximumLineCount: 2
		wrapMode: Text.Wrap
	}

	
	Rectangle {
		id: appiconHighlight
			
		width: appicon.width + 4 * highlightItemSvg.margins.top
		height: appicon.height + 4 * highlightItemSvg.margins.top
		radius: 14
		color: "transparent"
		border.width: 2
		border.color: main.dimmedTextColor

		anchors.top: parent.top
		anchors.horizontalCenter: parent.horizontalCenter
	}

	DropShadow {
		id: appIconShadow
		visible: true
		anchors.fill: appicon
	 	// cached: true
		horizontalOffset: 0
		verticalOffset: 0
		radius: 15.0
		samples: 16
		color: "#000000"//main.glowColor1
		source: appicon

	}

	Rectangle {
		anchors.fill: appiconHighlight
		color: "transparent"
		radius: appiconHighlight.radius
		border.width: 2
		border.color: Kirigami.Theme.highlightColor
		visible: gridDelegate.dropTarget
	}

	state: "default"
	states: [
		State {
			name: "highlight"; when: (grid.canMoveWithKeyboard ? focus : highlighted)
			PropertyChanges { target: appIconShadow;  color: "#4D000000"}
			PropertyChanges { target: appiconHighlight;  opacity: 0.4}
		},
		State {
			name: "default"; when: (grid.canMoveWithKeyboard ? !focus : !highlighted)
			PropertyChanges { target: appIconShadow; color: "#33000000"}
			PropertyChanges { target: appiconHighlight;  opacity: 0}
		}
	]
	transitions: highlight
	
	MouseArea {
		id: ma
		anchors.fill: parent
		z: parent.z + 1
		acceptedButtons: Qt.LeftButton | Qt.RightButton
		cursorShape: Qt.PointingHandCursor
		hoverEnabled:  !grid.movedWithWheel
		property point pressPosition
		property bool dragStarted: false
		onPressed: mouse => {
			pressPosition = Qt.point(mouse.x, mouse.y);
			dragStarted = false;
		}
		onClicked: mouse => {
			if (dragStarted) {
				return;
			}
			if (mouse.button == Qt.RightButton ) {
				if (gridDelegate.hasActionList) {
					gridDelegate.openActionMenu(gridDelegate, mouse.x, mouse.y);
				}
			} else { trigger(); }
		}
		onEntered: {
			// - When the movedWithKeyboard condition is broken, we do not want to
			//   select the hovered item without moving the mouse.
						// - movedWithKeyboard 条件不再成立时，如果鼠标没动，不选中它指向的项。
			// - Don't highlight separators.
						// - 不高亮分隔线。
			// - Don't switch category items on hover if the setting isn't enabled
						// - 未启用相应设置时，不在悬停时切换分类项。
			if (grid.movedWithKeyboard) {
				return;
			}

			// forceActiveFocus() touches multiple items, so check for
			// activeFocus first to be more efficient.
						// forceActiveFocus() 会涉及多个项，先检查 activeFocus 可以减少开销。
			if (!grid.activeFocus) {
				grid.forceActiveFocus(Qt.MouseFocusReason);
			}
			// No need to check currentIndex first because it's
			// built into QQuickListView::setCurrentIndex() already
						// QQuickListView::setCurrentIndex() 已检查 currentIndex，无需事先再检查。
						grid.currentIndex = gridDelegate.visualIndex;
			highlighted = true;
		}

		onExited: { highlighted = false; }

		onPositionChanged: mouse => {
			if (dragStarted || !(pressedButtons & Qt.LeftButton)
			    || !dragHelper.isDrag(pressPosition.x, pressPosition.y, mouse.x, mouse.y)) {
				return;
			}
			dragStarted = true;
			if ("pluginName" in model) {
				dragHelper.startDrag(kicker, model.url, model.decoration, "text/x-plasmoidservicename", model.pluginName);
			} else {
				if (gridDelegate.reorderMimeType && gridDelegate.applicationId) {
					grid.draggedModel = gridDelegate.triggerModel;
					grid.draggedApplicationId = gridDelegate.applicationId;
					kicker.dragSource = grid;
				}
								dragHelper.startDrag(kicker, model.url, model.icon, gridDelegate.reorderMimeType, gridDelegate.applicationId);
			}
		}
	}
	ActionMenu {
		id: actionMenu

		onActionClicked: {
			actionTriggered(actionId, actionArgument);
		}
	}
	Transition {
		id: highlight
		ColorAnimation {duration: 100 }
		PropertyAnimation {properties: 'opacity'; duration: 100; easing.type: Easing.OutQuart}
	}
}
