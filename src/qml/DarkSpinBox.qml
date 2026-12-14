import DFDX047
import QtQuick
import QtQuick.Controls

SpinBox {
    id: control
    implicitHeight: 32
    implicitWidth: 132
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.bgElevated
        border.color: control.activeFocus ? Theme.borderFocus : Theme.borderSubtle
        border.width: 1
    }

    contentItem: TextInput {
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
        inputMethodHints: Qt.ImhFormattedNumbersOnly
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
