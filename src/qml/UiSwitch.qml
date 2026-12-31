// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

Switch {
    id: control
    hoverEnabled: true
    spacing: 8
    padding: 2

    indicator: Rectangle {
        implicitWidth: 36
        implicitHeight: 20
        x: control.leftPadding
        y: parent.height / 2 - height / 2
        radius: 10
        color: control.checked
               ? Theme.accent
               : (control.hovered ? Theme.bgHover : Theme.bgElevated)
        border.color: control.checked
                      ? Theme.accent
                      : (control.hovered ? Theme.borderFocus : Theme.borderStrong)
        border.width: 1

        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

        Rectangle {
            x: control.checked ? parent.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            width: 14
            height: 14
            radius: 7
            color: control.checked ? Theme.textOnAccent : Theme.textSecondary

            Behavior on x { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
        }
    }

    contentItem: Label {
        text: control.text
        color: control.enabled ? Theme.textPrimary : Theme.textMuted
        font.pixelSize: 12
        font.family: Theme.fontSans
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.indicator.width + control.spacing
        wrapMode: Text.Wrap
    }
}
