import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    implicitHeight: cardCol.implicitHeight + 16
    radius: Theme.radiusSm
    color: Theme.bgSurface
    border.color: status === "awaiting_approval" ? Theme.warning
                  : (status === "error" ? Theme.danger : Theme.borderSubtle)
    border.width: 1

    property string toolId: ""
    property string toolName: ""
    property string argumentsJson: "{}"
    property string status: "running" // running | awaiting_approval | done | error | denied
    property string summary: ""
    property string output: ""
    property bool expanded: status === "awaiting_approval"

    ColumnLayout {
        id: cardCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 8

        MouseArea {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expanded = !root.expanded

            RowLayout {
                anchors.fill: parent
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 7
                    Layout.preferredHeight: 7
                    radius: 3.5
                    Layout.alignment: Qt.AlignVCenter
                    color: {
                        if (root.status === "running") return Theme.accent;
                        if (root.status === "awaiting_approval") return Theme.warning;
                        if (root.status === "done") return Theme.success;
                        return Theme.danger;
                    }
                }

                Label {
                    text: root.toolName
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.family: Theme.fontMono
                    font.bold: true
                }

                Label {
                    text: root.summary
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Label {
                    text: {
                        if (root.status === "done") return "Concluído";
                        if (root.status === "error") return "Erro";
                        if (root.status === "denied") return "Recusado";
                        if (root.status === "awaiting_approval") return "Confirmar";
                        return "Executando...";
                    }
                    color: root.status === "done" ? Theme.success
                           : (root.status === "awaiting_approval" ? Theme.warning
                              : (root.status === "running" ? Theme.accent : Theme.danger))
                    font.pixelSize: 11
                    font.bold: true
                }

                AppIcon {
                    name: root.expanded ? "chevron-down" : "chevron-right"
                    size: Theme.iconXs
                    color: Theme.textMuted
                }
            }
        }

        // Inline Approval Controls
        RowLayout {
            visible: root.status === "awaiting_approval"
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: "Permitir esta ação local?"
                color: Theme.warning
                font.pixelSize: 12
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            UiButton {
                text: "Aprovar"
                iconName: "check"
                variant: "primary"
                compact: true
                onClicked: agentRunner.approvePending(root.toolId)
            }

            UiButton {
                text: "Recusar"
                iconName: "close"
                variant: "danger"
                compact: true
                onClicked: agentRunner.denyPending(root.toolId)
            }
        }

        // Expandable Details (Arguments + Output)
        ColumnLayout {
            visible: root.expanded
            Layout.fillWidth: true
            spacing: 6

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.min(120, argsEdit.implicitHeight + 12)
                radius: Theme.radiusXs
                color: Theme.bgCode
                clip: true

                TextEdit {
                    id: argsEdit
                    anchors.fill: parent
                    anchors.margins: 6
                    text: "Args: " + root.argumentsJson
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontMono
                    wrapMode: TextEdit.WrapAnywhere
                    readOnly: true
                    selectByMouse: true
                }
            }

            Rectangle {
                visible: root.output.length > 0
                Layout.fillWidth: true
                implicitHeight: Math.min(220, Math.max(40, outEdit.implicitHeight + 12))
                radius: Theme.radiusXs
                color: Theme.bgCode
                clip: true

                ScrollView {
                    id: outScroll
                    anchors.fill: parent
                    anchors.margins: 6
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.vertical: StyledScrollBar {}
                    SmoothWheelHandler { flickable: outScroll.contentItem; stepPx: 110 }

                    TextEdit {
                        id: outEdit
                        width: outScroll.availableWidth
                        text: root.output
                        color: Theme.textSecondary
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                        wrapMode: TextEdit.WrapAnywhere
                        readOnly: true
                        selectByMouse: true
                    }
                }
            }
        }
    }
}
