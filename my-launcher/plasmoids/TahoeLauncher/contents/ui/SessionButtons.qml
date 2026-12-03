import QtQuick
import org.kde.plasma.components 3.0 as PC3
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.private.kicker as Kicker

Item {

    width: button.width
    height: button.height
    
    Kicker.SystemModel {
        id: systemModel
        favoritesModel: kicker.systemFavorites
    }

    PC3.RoundButton {
        id: button
        Accessible.role: Accessible.ButtonMenu

        flat: true
        // Make it look pressed while the menu is open
        // 菜单打开时让按钮呈现按下的外观。
        down: contextMenu.status === PlasmaExtras.Menu.Open || pressed
        
        icon.name: "system-shutdown"

        background: Rectangle {
            color: button.down ? main.contrastBgColor : "transparent"
            radius: height / 2
        }
        onPressed: contextMenu.openRelative()
    }

    Instantiator {
        model: systemModel
        delegate: PlasmaExtras.MenuItem {
            required property int index
            required property var model

            text: model.display
            icon: model.decoration
            onClicked: {
                root.toggle();
                systemModel.trigger(index, "", null);
            }
        }
        onObjectAdded: (index, object) => contextMenu.addMenuItem(object)
        onObjectRemoved: (index, object) => contextMenu.removeMenuItem(object)
    }

    PlasmaExtras.Menu {
        id: contextMenu
        visualParent: button
        placement: PlasmaExtras.Menu.BottomPosedLeftAlignedPopup
        onStatusChanged: {
            if ( contextMenu.status === PlasmaExtras.Menu.Closed && Qt.application.layoutDirection == Qt.LeftToRight) {
                nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
            }
        }   
    }
}
