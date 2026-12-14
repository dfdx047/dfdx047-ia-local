import DFDX047
import QtQuick
import QtQuick.Controls

ComboBox {
    id: control
    implicitHeight: 32
    property string prefixText: ""

    background: Rectangle {
        radius: Theme.radiusSm
        color: control.hovered ? Theme.bgHover : Theme.bgElevated
        border.color: control.activeFocus ? Theme.borderFocus : Theme.borderSubtle
    }

    indicator: Text {
        x: control.width - width - 8
        y: (control.height - height) / 2
        text: "▾"
        color: Theme.textSecondary
        font.pixelSize: 11
    }

    contentItem: Label {
        leftPadding: 10
        rightPadding: 24
        text: control.prefixText + control.displayText
        color: Theme.textPrimary
        font.pixelSize: 12
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    delegate: ItemDelegate {
        width: control.width
        height: 30
        highlighted: control.highlightedIndex === index
        contentItem: Label {
            text: control.textRole ? (modelData[control.textRole] !== undefined ? modelData[control.textRole] : modelData) : modelData
            color: highlighted ? Theme.textPrimary : Theme.textSecondary
            font.pixelSize: 12
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: highlighted ? Theme.accentMuted : (hovered ? Theme.bgHover : Theme.bgElevated)
        }
    }

    popup: Popup {
        y: control.height + 2
        width: control.width
        implicitHeight: contentItem.implicitHeight + 4
        padding: 2
        background: Rectangle {
            radius: Theme.radiusSm
            color: Theme.bgElevated
            border.color: Theme.borderFocus
        }
        contentItem: ListView {
            clip: true
            implicitHeight: Math.min(260, contentHeight)
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
