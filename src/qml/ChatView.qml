import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            color: Theme.bgBase

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 12

                Label {
                    text: (app.currentProjectId > 0 ? (app.currentProjectName + " / ") : "") + app.currentChatTitle
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Memory scope selector (per-chat override)
                ComboBox {
                    id: memModeCombo
                    Layout.preferredHeight: 26
                    Layout.preferredWidth: 168
                    readonly property var modeKeys: ["project_only", "global_and_project", "global_only", "off"]
                    model: ["Memória: Projeto", "Memória: Global+Proj", "Memória: Global", "Memória: Desligada"]
                    currentIndex: Math.max(0, modeKeys.indexOf(app.currentMemoryMode))
                    onActivated: function(idx) {
                        app.currentMemoryMode = modeKeys[idx];
                    }
                    background: Rectangle {
                        radius: 12
                        color: Theme.bgSurface
                        border.color: Theme.borderSubtle
                    }
                    contentItem: Label {
                        text: memModeCombo.displayText
                        color: Theme.textSecondary
                        font.pixelSize: 11
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 10
                        rightPadding: 18
                        elide: Text.ElideRight
                    }
                }

                // Context Occupancy Bar
                RowLayout {
                    spacing: 6
                    Label {
                        text: Math.round(app.estimatedContextTokens / 1000) + "k / " + Math.round(app.currentContextLimit / 1024) + "k"
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                    }
                    Rectangle {
                        width: 64; height: 6; radius: 3
                        color: Theme.bgElevated
                        Rectangle {
                            width: Math.min(parent.width, parent.width * (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)))
                            height: parent.height
                            radius: 3
                            color: (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)) > 0.85 ? Theme.warning : Theme.accent
                        }
                    }
                }
            }
        }

        // Memory Saved Banner
        Rectangle {
            visible: memoryManager.lastSavedNotice.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            color: Theme.accentMuted
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                Label {
                    text: "🧠 " + memoryManager.lastSavedNotice
                    color: Theme.accentHover
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    onClicked: memoryManager.clearNotice()
                    contentItem: Label { text: "✕"; color: Theme.accentHover }
                    background: Item {}
                }
            }
        }

        // Error Banner (if any)
        Rectangle {
            visible: app.lastError.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: "#3F1D1D"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                Label {
                    text: app.lastError
                    color: Theme.danger
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    onClicked: app.clearError()
                    contentItem: Label { text: "✕"; color: Theme.danger }
                    background: Item {}
                }
            }
        }

        // Messages ListView
        ListView {
            id: msgList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            topMargin: 16
            bottomMargin: 16
            spacing: 4
            model: messageModel

            delegate: MessageBubble {
                msgId: model.msgId
                role: model.role
                content: model.content
                reasoningContent: model.reasoningContent
                attachmentsJson: model.attachmentsJson
                toolCallsJson: model.toolCallsJson
                sourcesJson: model.sourcesJson
                promptTokens: model.promptTokens
                completionTokens: model.completionTokens
                tokPerSec: model.tokPerSec
                elapsedMs: model.elapsedMs
                isStreaming: model.isStreaming
            }

            // Empty state
            ColumnLayout {
                anchors.centerIn: parent
                visible: msgList.count === 0
                spacing: 10
                Image {
                    source: "qrc:/dfdx047/icons/dfdx047.svg"
                    sourceSize.width: 48
                    sourceSize.height: 48
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: "DFDX047 · IA Local"
                    color: Theme.textPrimary
                    font.pixelSize: 18
                    font.bold: true
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: serverManager.serverLoaded
                          ? ("Pronto em " + settings.serverBaseUrl + " (" + (serverManager.activeModelName || "local") + ")")
                          : "Servidor Basalt-Ada offline ou carregando. Use a aba Servidor ou inicie via ia-qwen4."
                    color: Theme.textMuted
                    font.pixelSize: 12
                    Layout.alignment: Qt.AlignHCenter
                }
            }

            Connections {
                target: app
                function onScrollToBottomRequested() {
                    if (msgList.count > 0) {
                        msgList.positionViewAtEnd();
                    }
                }
            }
        }

        // Composer Container
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: composer.implicitHeight + 24

            ComposerBar {
                id: composer
                width: Math.min(parent.width - 32, 880)
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                onSendRequested: function(text, attachments) {
                    app.sendUserMessage(text, attachments);
                }
            }
        }
    }
}
