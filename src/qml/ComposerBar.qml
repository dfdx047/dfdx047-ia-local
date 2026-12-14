import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: Theme.bgSurface
    radius: Theme.radiusLg
    border.color: inputArea.activeFocus ? Theme.borderFocus : Theme.borderSubtle
    implicitHeight: mainCol.implicitHeight + 16

    signal sendRequested(string text)

    function appendTranscript(text) {
        if (inputArea.text.length > 0 && !inputArea.text.endsWith(" ")) {
            inputArea.text += " ";
        }
        inputArea.text += text;
        if (settings.sttAutoSend) {
            triggerSend();
        }
    }

    function triggerSend() {
        var t = inputArea.text.trim();
        if (t.length === 0) return;
        root.sendRequested(t);
        inputArea.clear();
    }

    ColumnLayout {
        id: mainCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 8

        // Text Input
        ScrollView {
            Layout.fillWidth: true
            Layout.maximumHeight: 160
            Layout.minimumHeight: 44
            clip: true

            TextArea {
                id: inputArea
                placeholderText: "Mensagem para DFDX047 (Enter envia, Shift+Enter quebra linha)..."
                placeholderTextColor: Theme.textMuted
                color: Theme.textPrimary
                font.pixelSize: 14
                font.family: Theme.fontSans
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                background: Item {}

                Keys.onReturnPressed: function(event) {
                    if (event.modifiers & Qt.ShiftModifier) {
                        event.accepted = false;
                    } else {
                        event.accepted = true;
                        if (!app.isGenerating) root.triggerSend();
                    }
                }
            }
        }

        // Bottom Controls Bar
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            // Reasoning Effort Selector
            ComboBox {
                id: effortBox
                Layout.preferredHeight: 28
                Layout.preferredWidth: 112
                model: ["off", "low", "high", "xhigh"]
                currentIndex: Math.max(0, model.indexOf(app.currentEffort))
                onActivated: app.currentEffort = currentText
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle
                }
                contentItem: Label {
                    text: "Pensar: " + effortBox.displayText
                    color: Theme.textSecondary
                    font.pixelSize: 11.5
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 8
                    rightPadding: 18
                }
            }

            // Web Search Toggle
            Button {
                Layout.preferredHeight: 28
                checkable: true
                checked: app.currentWebSearch
                onToggled: app.currentWebSearch = checked
                contentItem: Label {
                    text: "🌐 Web"
                    color: parent.checked ? Theme.textPrimary : Theme.textMuted
                    font.pixelSize: 11.5
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 6; rightPadding: 6
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: parent.checked ? Theme.accentMuted : Theme.bgElevated
                    border.color: parent.checked ? Theme.accent : Theme.borderSubtle
                }
            }

            // Agent Mode Toggle
            Button {
                Layout.preferredHeight: 28
                checkable: true
                checked: app.currentAgentMode
                onToggled: app.currentAgentMode = checked
                contentItem: Label {
                    text: "🛠 Agente PC"
                    color: parent.checked ? Theme.textPrimary : Theme.textMuted
                    font.pixelSize: 11.5
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 6; rightPadding: 6
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: parent.checked ? Theme.accentMuted : Theme.bgElevated
                    border.color: parent.checked ? Theme.accent : Theme.borderSubtle
                }
            }

            // Sampling & Context Popover Button
            Button {
                id: paramsBtn
                Layout.preferredHeight: 28
                onClicked: paramsPopup.open()
                contentItem: Label {
                    text: "Ctx " + Math.round(app.currentContextLimit / 1024) + "k ▾"
                    color: Theme.textSecondary
                    font.pixelSize: 11.5
                    font.family: Theme.fontMono
                    leftPadding: 6; rightPadding: 6
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle
                }

                Popup {
                    id: paramsPopup
                    y: -height - 6
                    width: 280
                    padding: 12
                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: Theme.bgElevated
                        border.color: Theme.borderFocus
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
                        Label {
                            text: "Contexto & Amostragem"
                            color: Theme.textPrimary
                            font.bold: true
                            font.pixelSize: 13
                        }
                        Label {
                            text: "Janela efetiva: " + Math.round(app.currentContextLimit / 1024) + "k (máx servidor " + Math.round(serverManager.serverMaxContext / 1024) + "k)"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                        }
                        Slider {
                            Layout.fillWidth: true
                            from: 8192
                            to: Math.max(8192, serverManager.serverMaxContext)
                            stepSize: 8192
                            value: app.currentContextLimit
                            onMoved: app.currentContextLimit = Math.round(value)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "Temp:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 70 }
                            Slider {
                                Layout.fillWidth: true
                                from: 0.0; to: 1.5; stepSize: 0.05
                                value: settings.temperature
                                onMoved: settings.temperature = Number(value.toFixed(2))
                            }
                            Label { text: settings.temperature.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "Top-P:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 70 }
                            Slider {
                                Layout.fillWidth: true
                                from: 0.1; to: 1.0; stepSize: 0.05
                                value: settings.topP
                                onMoved: settings.topP = Number(value.toFixed(2))
                            }
                            Label { text: settings.topP.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11 }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "Top-K:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 70 }
                            SpinBox {
                                from: 0; to: 200; value: settings.topK
                                onValueModified: settings.topK = value
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "Max Tok:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 70 }
                            SpinBox {
                                from: 256; to: 65536; stepSize: 512; value: settings.maxTokens
                                onValueModified: settings.maxTokens = value
                            }
                        }
                    }
                }
            }

            // Trim VRAM Button
            Button {
                Layout.preferredHeight: 28
                onClicked: serverManager.trimVram()
                contentItem: Label {
                    text: "Trim VRAM"
                    color: Theme.textSecondary
                    font.pixelSize: 11.5
                    leftPadding: 6; rightPadding: 6
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: parent.hovered ? Theme.bgHover : Theme.bgElevated
                    border.color: Theme.borderSubtle
                }
            }

            Item { Layout.fillWidth: true }

            // Send / Stop Button
            Button {
                Layout.preferredHeight: 30
                Layout.preferredWidth: 78
                onClicked: {
                    if (app.isGenerating) app.stopGeneration();
                    else root.triggerSend();
                }
                contentItem: Label {
                    text: app.isGenerating ? "Parar" : "Enviar"
                    color: Theme.textPrimary
                    font.pixelSize: 12.5
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: app.isGenerating ? Theme.danger : (parent.hovered ? Theme.accentHover : Theme.accent)
                }
            }
        }
    }
}
