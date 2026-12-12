/*****************************************************************************
 *   Copyright (C) 2013-2014 by Eike Hein <hein@kde.org>                     *
 *   Copyright (C) 2021 by Prateek SU <pankajsunal123@gmail.com>             *
 *   Copyright (C) 2022 by Friedrich Schriewer <friedrich.schriewer@gmx.net> *
 *                                                                           *
 *   This program is free software; you can redistribute it and/or modify    *
 *   it under the terms of the GNU General Public License as published by    *
 *   the Free Software Foundation; either version 2 of the License, or       *
 *   (at your option) any later version.                                     *
 *                                                                           *
 *   This program is distributed in the hope that it will be useful,         *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of          *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the           *
 *   GNU General Public License for more details.                            *
 *                                                                           *
 *   You should have received a copy of the GNU General Public License       *
 *   along with this program; if not, write to the                           *
 *   Free Software Foundation, Inc.,                                         *
 *   51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA .          *
 ****************************************************************************/

import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Dialogs

import org.kde.plasma.components 3.0 as PlasmaComponents
import org.kde.plasma.core as PlasmaCore
import org.kde.draganddrop 2.0 as DragDrop
import org.kde.kirigami 2.3 as Kirigami

import org.kde.ksvg 1.0 as KSvg
import org.kde.plasma.plasmoid 2.0
import org.kde.kcmutils as KCM

import org.kde.iconthemes as KIconThemes


KCM.SimpleKCM {
    id: configGeneral

    property string cfg_icon: Plasmoid.configuration.icon
    property bool cfg_useCustomButtonImage: Plasmoid.configuration.useCustomButtonImage
    property string cfg_customButtonImage: Plasmoid.configuration.customButtonImage

    property alias cfg_floating: floating.checked
    property alias cfg_launcherPosition: launcherPosition.currentIndex
    property alias cfg_offsetX: screenOffset.value
    property alias cfg_offsetY: panelOffset.value

    property alias cfg_appsIconSize: appsIconSize.currentIndex
    property alias cfg_numberColumns: numberColumns.value
    property alias cfg_numberOfRows: numberOfRows.value

    property alias cfg_compactListItems: compactListItems.checked
    property alias cfg_showListItemDescription: showListItemDescription.checked

    property alias cfg_showSessionActionsButton: showSessionActionsButton.checked


  Kirigami.FormLayout {

    anchors.left: parent.left
    anchors.right: parent.right

    Button {
      id: iconButton

      Kirigami.FormData.label: i18n("启动器图标：")

      implicitWidth: previewFrame.width + Kirigami.Units.smallSpacing * 2
      implicitHeight: previewFrame.height + Kirigami.Units.smallSpacing * 2

      // Just to provide some visual feedback when dragging;
      // cannot have checked without checkable enabled
      // 仅为拖动提供一些视觉反馈。未启用 checkable 时不能使用 checked。
      checkable: true
      checked: dropArea.containsAcceptableDrag

      onPressed: iconMenu.opened ? iconMenu.close() : iconMenu.open()

      DragDrop.DropArea {
          id: dropArea

          property bool containsAcceptableDrag: false

          anchors.fill: parent

          onDragEnter: {
              // Cannot use string operations (e.g. indexOf()) on "url" basic type.
              // 不能对基本类型 url 使用 indexOf() 等字符串操作。
              var urlString = event.mimeData.url.toString();

              // This list is also hardcoded in KIconDialog.
              // KIconDialog 也硬编码了这份列表。
              var extensions = [".png", ".xpm", ".svg", ".svgz"];
              containsAcceptableDrag = urlString.indexOf("file:///") === 0 && extensions.some(function (extension) {
                  return urlString.indexOf(extension) === urlString.length - extension.length; // "endsWith" — 判断是否以指定扩展名结尾
              });

              if (!containsAcceptableDrag) {
                  event.ignore();
              }
          }
          onDragLeave: containsAcceptableDrag = false

          onDrop: {
              if (containsAcceptableDrag) {
                  // Strip file:// prefix, we already verified in onDragEnter that we have only local URLs.
                  // 移除 file:// 前缀，onDragEnter 已确认 URL 都是本地地址。
                  iconDialog.setCustomButtonImage(event.mimeData.url.toString().substr("file://".length));
              }
              containsAcceptableDrag = false;
          }
      }

      KIconThemes.IconDialog {
          id: iconDialog

          function setCustomButtonImage(image) {
              configGeneral.cfg_customButtonImage = image || configGeneral.cfg_icon || "start-here-kde-symbolic"
              configGeneral.cfg_useCustomButtonImage = true;
          }

          onIconNameChanged: setCustomButtonImage(iconName);
      }

      KSvg.FrameSvgItem {
          id: previewFrame
          anchors.centerIn: parent
          imagePath: Plasmoid.location === PlasmaCore.Types.Vertical || Plasmoid.location === PlasmaCore.Types.Horizontal
                  ? "widgets/panel-background" : "widgets/background"
          width: Kirigami.Units.iconSizes.large + fixedMargins.left + fixedMargins.right
          height: Kirigami.Units.iconSizes.large + fixedMargins.top + fixedMargins.bottom

            LauncherButtonIcon {
              anchors.centerIn: parent
              width: Kirigami.Units.iconSizes.large
              height: width
              iconName: configGeneral.cfg_icon
              customImage: configGeneral.cfg_useCustomButtonImage ? configGeneral.cfg_customButtonImage.toString() : ""
          }
      }

      Menu {
          id: iconMenu

          // Appear below the button
          // 显示在按钮下方。
          y: +parent.height

          onClosed: iconButton.checked = false;

          MenuItem {
              text: i18nc("@item:inmenu Open icon chooser dialog", "选择图标…")
              icon.name: "document-open-folder"
              onClicked: iconDialog.open()
          }
          MenuItem {
              text: i18nc("@item:inmenu Reset icon to default", "恢复默认图标")
              icon.name: "edit-clear"
              onClicked: {
                  configGeneral.cfg_icon = "start-here-kde-symbolic"
                  configGeneral.cfg_useCustomButtonImage = false
              }
          }
      }
    }

    ComboBox {
        id: launcherPosition
        Kirigami.FormData.label: i18n("启动器弹出位置：")
        model: [
        i18n("默认位置"),
        i18n("水平居中"),
        i18n("屏幕中央"),
        ]
        onCurrentIndexChanged: {
          if (currentIndex == 2) {
            floating.enabled = false
            floating.checked = true
          } else {
            floating.enabled = true
          }
        }
    }
    CheckBox {
      id: floating
      text: i18n("浮动显示")
      onCheckedChanged: {
        screenOffset.visible = checked
        panelOffset.visible = checked
      }
    }
    Slider {
      id: screenOffset
      visible: Plasmoid.configuration.floating
      Kirigami.FormData.label: i18n("屏幕边缘偏移（0 为默认）：")
      from: 0
      value: 0
      to: 100
      stepSize: 1
      PlasmaComponents.ToolTip {
          text: screenOffset.value
      }
    }
    Slider {
      id: panelOffset
      visible: Plasmoid.configuration.floating
      Kirigami.FormData.label: i18n("面板偏移（0 为默认）：")
      from: 0
      value: 0
      to: 100
      stepSize: 1
      PlasmaComponents.ToolTip {
          text: panelOffset.value
      }
    }

    Kirigami.Separator {
      Kirigami.FormData.isSection: true
      Kirigami.FormData.label: i18n("会话操作")
    }

    CheckBox {
      id: showSessionActionsButton
      text: i18n("显示关机、重启和注销按钮")
    }
    
    Kirigami.Separator {
      Kirigami.FormData.isSection: true
      Kirigami.FormData.label: i18n("网格与列表")
    }

    ComboBox {
        id: appsIconSize
        Kirigami.FormData.label: i18n("网格图标大小：")
        model: [i18n("小"), i18n("中"), i18n("大"), i18n("特大")]
    }

    SpinBox{
      id: numberColumns

      from: 4
      to: 8
      Kirigami.FormData.label: i18n("网格列数：")
    }
    SpinBox{
      id: numberOfRows

      from: 4
      to: 8
      Kirigami.FormData.label: i18n("网格行数：")
    }
    CheckBox {
      id: compactListItems
      Kirigami.FormData.label: i18n("列表：")
      text: i18n("使用紧凑列表")
    }
    CheckBox {
      id: showListItemDescription
      text: i18n("显示应用说明")
    }
  }
}
