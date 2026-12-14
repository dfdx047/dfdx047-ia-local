import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    implicitHeight: cardCol.implicitHeight + 12
    radius: Theme.radiusSm
    color: Theme.bgSurface
    border.color: status === "awaiting_approval" ? Theme.warning
                  : (status === "error" ? Theme.danger : Theme.borderSubtle)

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
        anchors.margins: 6
        spacing: 6

        MouseArea {
            Layout.fillWidth: true
            height: 24
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expanded = !root.expanded

            RowLayout {
                anchors.fill: parent
                spacing: 8

                Rectangle {
                    width: 8; height: 8; radius: 4
                    color: {
                        if (root.status === "running") return Theme.accent;
                        if (root.status === "awaiting_approval") return Theme.warning;
                        if (root.status === "done") return Theme.success;
                        return Theme.danger;
                    }
                    SequentialAnimation on opacity {
                        running: root.status === "running"
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.25; duration: 450 }
                        NumberAnimation { to: 1.0; duration: 450 }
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

                Label {
                    text: root.expanded ? "▾" : "▸"
                    color: Theme.textMuted
                    font.pixelSize: 11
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
            }

            Button {
                Layout.preferredHeight: 26
                onClicked: agentRunner.approvePending(root.toolId)
                background: Rectangle { radius: 5; color: Theme.success }
                contentItem: Label { text: "Aprovar"; color: "#0B140E"; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }

            Button {
                Layout.preferredHeight: 26
                onClicked: agentRunner.denyPending(root.toolId)
                background: Rectangle { radius: 5; color: Theme.bgElevated; border.color: Theme.danger }
                contentItem: Label { text: "Recusar"; color: Theme.danger; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }
        }

        // Expandable Details (Arguments + Output)
        ColumnLayout {
            visible: root.expanded
            Layout.fillWidth: true
            spacing: 4

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.min(120, argsEdit.implicitHeight + 10)
                radius: 4
                color: Theme.bgCode
                TextEdit {
                    id: argsEdit
                    anchors.fill: parent
                    anchors.margins: 5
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
                implicitHeight: Math.min(220, outScroll.contentHeight + 10)
                radius: 4
                color: Theme.bgCode

                ScrollView {
                    id: outScroll
                    anchors.fill: parent
                    anchors.margins: 5
                    clip: true
                    TextEdit {
                        width: outScroll.width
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
