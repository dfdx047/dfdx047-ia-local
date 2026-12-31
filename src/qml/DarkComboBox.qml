// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

ComboBox {
    id: control
    implicitHeight: 32
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true
    property string prefixText: ""
    property string iconName: ""
    property color iconColor: Theme.textSecondary
    property bool pillStyle: false

    background: Rectangle {
        radius: control.pillStyle ? Math.round(height / 2) : Theme.radiusSm
        color: !control.enabled ? Theme.bgSurface
               : (control.down || control.popup.visible ? Theme.bgActive
                  : (control.hovered ? Theme.bgHover : Theme.bgElevated))
        border.color: (control.activeFocus || control.popup.visible) ? Theme.borderFocus : Theme.borderSubtle
        border.width: 1
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

        Rectangle {
            visible: Theme.isGlass && control.enabled
            anchors.top: parent.top
            anchors.topMargin: 1
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            height: 1
            color: Theme.glassTopHighlight
        }
    }

    indicator: AppIcon {
        x: control.width - width - 8
        y: (control.height - height) / 2
        name: "chevron-down"
        size: Theme.iconXs
        color: control.enabled ? Theme.textSecondary : Theme.textMuted
    }

    contentItem: Item {
        implicitWidth: comboRow.implicitWidth + 32
        implicitHeight: control.implicitHeight

        Row {
            id: comboRow
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 24
            spacing: control.iconName.length > 0 ? 6 : 0

            AppIcon {
                visible: control.iconName.length > 0
                anchors.verticalCenter: parent.verticalCenter
                name: control.iconName
                size: Theme.iconXs
                color: control.enabled ? control.iconColor : Theme.textMuted
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, comboRow.width - (control.iconName.length > 0 ? (Theme.iconXs + 6) : 0))
                text: control.prefixText + control.displayText
                color: control.enabled ? Theme.textPrimary : Theme.textMuted
                font.pixelSize: 12
                font.family: Theme.fontSans
                font.weight: control.pillStyle ? Font.Medium : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }

    delegate: ItemDelegate {
        width: control.popup.width - 8
        height: 30
        highlighted: control.highlightedIndex === index
        hoverEnabled: true
        contentItem: Label {
            leftPadding: 8
            rightPadding: 8
            text: control.textRole
                  ? ((modelData && modelData[control.textRole] !== undefined) ? modelData[control.textRole] : String(modelData))
                  : String(modelData)
            color: highlighted ? Theme.textPrimary : Theme.textSecondary
            font.pixelSize: 12
            font.family: Theme.fontSans
            font.weight: highlighted ? Font.Medium : Font.Normal
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Theme.radiusXs
            color: highlighted ? Theme.accentMuted : (hovered ? Theme.bgHover : "transparent")
        }
    }

    popup: Popup {
        y: control.height + 4
        width: Math.max(control.width, 168)
        implicitHeight: Math.min(260, contentItem.implicitHeight + 8)
        padding: 4
        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusSm
            focused: true
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollBar.vertical: StyledScrollBar {}
        }
    }
}
