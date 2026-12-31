// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: btn

    // "primary" | "secondary" | "ghost" | "danger" | "accentOutline"
    property string variant: "secondary"
    property string iconName: ""
    property int iconSize: Theme.iconXs
    property bool compact: false

    hoverEnabled: true
    implicitHeight: compact ? 28 : 34
    leftPadding: compact ? 8 : 12
    rightPadding: compact ? 8 : 12
    topPadding: 0
    bottomPadding: 0

    readonly property color fgColor: {
        if (!enabled) return Theme.textMuted;
        if (variant === "primary") return Theme.textOnAccent;
        if (variant === "danger") return Theme.danger;
        if (variant === "accentOutline") return Theme.accentText;
        if (variant === "ghost") return hovered ? Theme.textPrimary : Theme.textSecondary;
        return Theme.textPrimary;
    }

    background: Rectangle {
        radius: Theme.radiusSm
        border.width: (btn.variant === "secondary" || btn.variant === "danger" || btn.variant === "accentOutline" || (btn.variant === "primary" && Theme.isGlass)) ? 1 : 0
        border.color: {
            if (!btn.enabled) return Theme.borderSubtle;
            if (btn.variant === "primary") return Theme.withAlpha(Theme.accentHover, 0.55);
            if (btn.variant === "accentOutline") return Theme.accentBorder;
            if (btn.variant === "danger") return btn.hovered ? Theme.danger : Theme.borderSubtle;
            return btn.hovered ? Theme.borderFocus : Theme.borderSubtle;
        }
        color: {
            if (!btn.enabled) return btn.variant === "ghost" ? "transparent" : Theme.bgSurface;
            if (btn.variant === "primary") return btn.down ? Theme.accent : (btn.hovered ? Theme.accentHover : Theme.accent);
            if (btn.variant === "danger") return btn.hovered ? Theme.dangerMuted : Theme.bgElevated;
            if (btn.variant === "accentOutline") return btn.hovered ? Theme.accentMuted : (Theme.isGlass ? Theme.withAlpha(Theme.accentMuted, 0.72) : Theme.bgElevated);
            if (btn.variant === "ghost") return btn.hovered ? Theme.bgHover : "transparent";
            return btn.hovered ? Theme.bgHover : Theme.bgElevated;
        }
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

        // Specular top edge highlight in Liquid Glass mode
        Rectangle {
            visible: Theme.isGlass && btn.variant !== "ghost" && btn.enabled
            anchors.top: parent.top
            anchors.topMargin: 1
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            height: 1
            color: btn.variant === "primary" ? Qt.rgba(1, 1, 1, 0.28) : Theme.glassTopHighlight
        }
    }

    contentItem: Item {
        implicitWidth: innerRow.implicitWidth
        implicitHeight: innerRow.implicitHeight

        RowLayout {
            id: innerRow
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            spacing: (btn.iconName.length > 0 && btn.text.length > 0) ? 6 : 0

            AppIcon {
                visible: btn.iconName.length > 0
                name: btn.iconName
                size: btn.iconSize
                color: btn.fgColor
                Layout.alignment: Qt.AlignVCenter
            }
            Label {
                visible: btn.text.length > 0
                text: btn.text
                color: btn.fgColor
                font.pixelSize: btn.compact ? 11 : 12
                font.family: Theme.fontSans
                font.weight: (btn.variant === "primary" || btn.variant === "accentOutline") ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }
        }
    }
}
