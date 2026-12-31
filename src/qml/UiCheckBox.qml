// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

CheckBox {
    id: box
    hoverEnabled: true
    spacing: 8
    padding: 2

    indicator: Rectangle {
        implicitWidth: 18
        implicitHeight: 18
        x: box.leftPadding
        y: parent.height / 2 - height / 2
        radius: Theme.radiusXs
        color: box.checked ? Theme.accent : (box.hovered ? Theme.bgHover : Theme.bgElevated)
        border.color: box.checked ? Theme.accent : (box.hovered ? Theme.borderFocus : Theme.borderStrong)
        border.width: 1

        AppIcon {
            visible: box.checked
            anchors.centerIn: parent
            name: "check"
            size: 12
            color: Theme.textOnAccent
        }
    }

    contentItem: Label {
        text: box.text
        color: box.enabled ? Theme.textSecondary : Theme.textMuted
        font.pixelSize: 12
        font.family: Theme.fontSans
        verticalAlignment: Text.AlignVCenter
        leftPadding: box.indicator.width + box.spacing
        wrapMode: Text.Wrap
    }
}
