// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

TextField {
    id: field
    implicitHeight: 34
    leftPadding: 10
    rightPadding: 10
    color: Theme.textPrimary
    placeholderTextColor: Theme.textMuted
    selectedTextColor: Theme.textPrimary
    selectionColor: Theme.accentMuted
    font.pixelSize: 12
    font.family: Theme.fontSans
    selectByMouse: true

    background: Rectangle {
        radius: Theme.radiusSm
        color: field.activeFocus ? Theme.bgSurface : Theme.bgElevated
        border.color: field.activeFocus ? Theme.accent : (field.hovered ? Theme.borderFocus : Theme.borderSubtle)
        border.width: 1
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
    }
}
