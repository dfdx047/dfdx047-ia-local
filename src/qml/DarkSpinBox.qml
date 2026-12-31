// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls

SpinBox {
    id: control
    implicitHeight: 32
    implicitWidth: 132
    leftPadding: 30
    rightPadding: 30
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.bgElevated
        border.color: control.activeFocus ? Theme.borderFocus : Theme.borderSubtle
        border.width: 1
    }

    contentItem: TextInput {
        z: 2
        text: control.textFromValue(control.value, control.locale)
        font.pixelSize: 12
        font.family: Theme.fontMono
        color: Theme.textPrimary
        selectionColor: Theme.accentMuted
        selectedTextColor: Theme.textPrimary
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
        inputMethodHints: control.inputMethodHints
        selectByMouse: true
        onEditingFinished: {
            if (!control.editable) return;
            var parsed = control.valueFromText(text, control.locale);
            if (!isNaN(parsed)) {
                var clamped = Math.max(control.from, Math.min(control.to, Math.round(parsed)));
                if (clamped !== control.value) {
                    control.value = clamped;
                    control.valueModified();
                } else {
                    text = control.textFromValue(control.value, control.locale);
                }
            } else {
                text = control.textFromValue(control.value, control.locale);
            }
        }
    }

    up.indicator: Rectangle {
        x: control.width - width
        height: control.height
        width: 28
        radius: Theme.radiusSm
        color: control.up.pressed ? Theme.accentMuted : (control.up.hovered ? Theme.bgHover : "transparent")
        AppIcon {
            anchors.centerIn: parent
            name: "plus"
            size: Theme.iconXs
            color: control.enabled ? Theme.textSecondary : Theme.textMuted
        }
    }

    down.indicator: Rectangle {
        x: 0
        height: control.height
        width: 28
        radius: Theme.radiusSm
        color: control.down.pressed ? Theme.accentMuted : (control.down.hovered ? Theme.bgHover : "transparent")
        AppIcon {
            anchors.centerIn: parent
            name: "minus"
            size: Theme.iconXs
            color: control.enabled ? Theme.textSecondary : Theme.textMuted
        }
    }
}
