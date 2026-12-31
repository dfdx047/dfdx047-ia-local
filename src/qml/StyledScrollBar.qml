// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

ScrollBar {
    id: sb
    policy: ScrollBar.AsNeeded
    hoverEnabled: true
    minimumSize: 0.08
    padding: 2

    contentItem: Rectangle {
        implicitWidth: (sb.hovered || sb.pressed) ? 7 : 5
        implicitHeight: 36
        radius: width / 2
        color: sb.pressed ? Theme.accent
               : (sb.hovered ? Theme.borderFocus : Theme.borderStrong)
        opacity: (sb.size < 0.999) ? ((sb.active || sb.hovered || sb.pressed) ? 0.92 : 0.42) : 0.0

        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on implicitWidth { NumberAnimation { duration: 100 } }
    }

    background: Item {
        implicitWidth: 9
    }
}
