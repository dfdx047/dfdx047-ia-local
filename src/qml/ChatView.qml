import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Bar: Title + Memory Selector + Context & Sampling Popover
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
                spacing: 10

                Label {
                    text: (app.currentProjectId > 0 ? (app.currentProjectName + " / ") : "") + app.currentChatTitle
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Memory scope selector (per-chat override)
                DarkComboBox {
                    id: memModeCombo
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: 172
                    readonly property var modeKeys: ["project_only", "global_and_project", "global_only", "off"]
                    model: ["Memória: Projeto", "Memória: Global+Proj", "Memória: Global", "Memória: Off"]
                    currentIndex: Math.max(0, modeKeys.indexOf(app.currentMemoryMode))
                    onActivated: function(idx) {
                        app.currentMemoryMode = modeKeys[idx];
                    }
                }

                // Context & Sampling Control moved up next to Memory
                Button {
                    id: ctxBtn
                    Layout.preferredHeight: 28
                    onClicked: ctxPopup.open()
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: parent.hovered ? Theme.bgHover : Theme.bgSurface
                        border.color: Theme.borderSubtle
                    }
                    contentItem: RowLayout {
                        spacing: 7
                        OutlineIcon { name: "sliders"; size: 13; opacity: 0.8 }
                        Label {
                            text: Math.round(app.estimatedContextTokens / 1000) + "k / " + Math.round(app.currentContextLimit / 1024) + "k"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                        }
                        Rectangle {
                            width: 48; height: 5; radius: 2.5
                            color: Theme.bgElevated
                            Rectangle {
                                width: Math.min(parent.width, parent.width * (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)))
                                height: parent.height
                                radius: 2.5
                                color: (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)) > 0.85 ? Theme.warning : Theme.accent
                            }
                        }
                    }

                    Popup {
                        id: ctxPopup
                        x: ctxBtn.width - width
                        y: ctxBtn.height + 6
                        width: 296
                        padding: 14
                        background: Rectangle {
                            radius: Theme.radiusMd
                            color: Theme.bgElevated
                            border.color: Theme.borderFocus
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 9
                            Label { text: "Contexto & Amostragem"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 13 }
                            Label {
                                text: "Janela efetiva: " + Math.round(app.currentContextLimit / 1024) + "k (máx " + Math.round(serverManager.serverMaxContext / 1024) + "k)"
                                color: Theme.textSecondary; font.pixelSize: 11
                            }
                            Slider {
                                Layout.fillWidth: true; from: 8192; to: Math.max(8192, serverManager.serverMaxContext); stepSize: 8192
                                value: app.currentContextLimit
                                onMoved: app.currentContextLimit = Math.round(value)
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "Temp:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 64 }
                                Slider { Layout.fillWidth: true; from: 0.0; to: 1.5; stepSize: 0.05; value: settings.temperature; onMoved: settings.temperature = Number(value.toFixed(2)) }
                                Label { text: settings.temperature.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "Top-P:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 64 }
                                Slider { Layout.fillWidth: true; from: 0.1; to: 1.0; stepSize: 0.05; value: settings.topP; onMoved: settings.topP = Number(value.toFixed(2)) }
                                Label { text: settings.topP.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "Top-K:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 64 }
                                DarkSpinBox { from: 0; to: 200; editable: true; value: settings.topK; onValueModified: settings.topK = value }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "Max Tok:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 64 }
                                DarkSpinBox { from: 256; to: 65536; stepSize: 512; editable: true; value: settings.maxTokens; onValueModified: settings.maxTokens = value }
                            }
                            Button {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                onClicked: serverManager.trimVram()
                                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.bgHover : Theme.bgSurface; border.color: Theme.borderSubtle }
                                contentItem: Label { text: "Liberar KV / Trim VRAM"; color: Theme.textSecondary; font.pixelSize: 12; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            }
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
                spacing: 8
                OutlineIcon { name: "sparkles"; size: 13 }
                Label {
                    text: memoryManager.lastSavedNotice
                    color: Theme.accentHover
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 22; Layout.preferredHeight: 22
                    onClicked: memoryManager.clearNotice()
                    contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 12 } }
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
                spacing: 8
                OutlineIcon { name: "alert"; size: 14 }
                Label {
                    text: app.lastError
                    color: Theme.danger
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 22; Layout.preferredHeight: 22
                    onClicked: app.clearError()
                    contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 12 } }
                    background: Item {}
                }
            }
        }

        // Messages ListView with FastScroll
        ListView {
            id: msgList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            topMargin: 16
            bottomMargin: 16
            spacing: 4
            maximumFlickVelocity: 5000
            flickDeceleration: 2500
            model: messageModel

            FastScroll { flickable: parent; stepPx: 155 }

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
                    font.pixelSize: 13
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
