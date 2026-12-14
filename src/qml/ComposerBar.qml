import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Rectangle {
    id: root
    color: Theme.bgSurface
    radius: Theme.radiusLg
    border.color: dropArea.containsDrag ? Theme.accent
                  : (inputArea.activeFocus ? Theme.borderFocus : Theme.borderSubtle)
    implicitHeight: mainCol.implicitHeight + 16

    property var pendingAttachments: []

    signal sendRequested(string text, var attachments)

    function appendTranscript(text) {
        if (inputArea.text.length > 0 && !inputArea.text.endsWith(" ")) {
            inputArea.text += " ";
        }
        inputArea.text += text;
        if (settings.sttAutoSend) {
            triggerSend();
        }
    }

    function addAttachmentPath(pathOrUrl) {
        var meta = app.prepareAttachmentFromPath(pathOrUrl);
        if (meta && meta.path) {
            var next = root.pendingAttachments.slice();
            next.push(meta);
            root.pendingAttachments = next;
        }
    }

    function removeAttachmentAt(idx) {
        var next = root.pendingAttachments.slice();
        next.splice(idx, 1);
        root.pendingAttachments = next;
    }

    function triggerSend() {
        var t = inputArea.text.trim();
        if (t.length === 0 && root.pendingAttachments.length === 0) return;
        root.sendRequested(t, root.pendingAttachments);
        inputArea.clear();
        root.pendingAttachments = [];
    }

    Connections {
        target: whisperWorker
        function onTranscriptReady(text) {
            root.appendTranscript(text);
        }
    }

    Shortcut {
        sequence: settings.sttShortcut || "Ctrl+Shift+M"
        onActivated: whisperWorker.toggleRecording()
    }

    FileDialog {
        id: attachDialog
        title: "Anexar Imagem ou Vídeo"
        nameFilters: ["Mídia (PNG/JPG/WEBP/MP4/MKV/WEBM) (*.png *.jpg *.jpeg *.webp *.mp4 *.mkv *.webm)", "Todos (*)"]
        onAccepted: {
            for (var i = 0; i < selectedFiles.length; ++i) {
                root.addAttachmentPath(selectedFiles[i].toString());
            }
        }
    }

    DropArea {
        id: dropArea
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls) {
                for (var i = 0; i < drop.urls.length; ++i) {
                    root.addAttachmentPath(drop.urls[i].toString());
                }
            }
        }
    }

    ColumnLayout {
        id: mainCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 8

        // Pending Attachments Preview Row
        Flow {
            visible: root.pendingAttachments.length > 0
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: root.pendingAttachments
                delegate: Rectangle {
                    width: 170
                    height: 46
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 4
                        spacing: 6

                        Image {
                            visible: modelData.kind === "image"
                            source: "file://" + modelData.path
                            sourceSize.width: 64
                            sourceSize.height: 64
                            fillMode: Image.PreserveAspectCrop
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 36
                        }
                        Label {
                            visible: modelData.kind === "video"
                            text: "🎬"
                            font.pixelSize: 20
                            Layout.preferredWidth: 32
                            horizontalAlignment: Text.AlignHCenter
                        }

                        ColumnLayout {
                            spacing: 0
                            Layout.fillWidth: true
                            Label {
                                text: modelData.name
                                color: Theme.textPrimary
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            Label {
                                text: modelData.sizeText
                                color: Theme.textMuted
                                font.pixelSize: 9.5
                            }
                        }

                        ToolButton {
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20
                            onClicked: root.removeAttachmentAt(index)
                            contentItem: Label { text: "✕"; color: Theme.textMuted; font.pixelSize: 10; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            background: Item {}
                        }
                    }
                }
            }
        }

        // Live Voice Level Wave Bar when recording / transcribing
        Rectangle {
            visible: whisperWorker.state !== "idle"
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: Theme.radiusSm
            color: Theme.bgElevated
            border.color: whisperWorker.state === "recording" ? Theme.accent : Theme.borderSubtle

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Label {
                    text: whisperWorker.state === "recording"
                          ? "🎙 Ouvindo (clique parar para transcrever)..."
                          : (whisperWorker.state === "transcribing" ? "⏳ Transcrevendo em CPU (0 VRAM)..." : whisperWorker.statusMessage)
                    color: Theme.textPrimary
                    font.pixelSize: 11.5
                    Layout.fillWidth: true
                }

                // Lightweight 8-bar equalizer
                Row {
                    visible: whisperWorker.state === "recording"
                    spacing: 3
                    Repeater {
                        model: 8
                        delegate: Rectangle {
                            width: 3
                            radius: 1.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.accent
                            height: Math.max(4, Math.min(20, 4 + whisperWorker.audioLevel * 18 * ((index % 3 === 0) ? 1.0 : (index % 2 === 0 ? 0.75 : 0.55))))
                        }
                    }
                }

                Button {
                    Layout.preferredHeight: 22
                    onClicked: whisperWorker.cancel()
                    background: Rectangle { radius: 4; color: Theme.bgSurface }
                    contentItem: Label { text: "Cancelar"; color: Theme.textSecondary; font.pixelSize: 10.5; leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter }
                }
            }
        }

        // Text Input
        ScrollView {
            Layout.fillWidth: true
            Layout.maximumHeight: 160
            Layout.minimumHeight: 44
            clip: true

            TextArea {
                id: inputArea
                placeholderText: "Mensagem para DFDX047 (arraste imagem/vídeo, Ctrl+V print, Enter envia)..."
                placeholderTextColor: Theme.textMuted
                color: Theme.textPrimary
                font.pixelSize: 14
                font.family: Theme.fontSans
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                background: Item {}

                Keys.onPressed: function(event) {
                    if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_V) {
                        var clipMeta = app.captureClipboardImage();
                        if (clipMeta && clipMeta.path) {
                            var next = root.pendingAttachments.slice();
                            next.push(clipMeta);
                            root.pendingAttachments = next;
                            event.accepted = true;
                        }
                    }
                }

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

            // Attach Media Button
            Button {
                Layout.preferredHeight: 28
                ToolTip.visible: hovered
                ToolTip.text: "Anexar imagem ou vídeo (PNG/JPG/WEBP/MP4/MKV/WEBM)"
                onClicked: attachDialog.open()
                contentItem: Label { text: "📎"; font.pixelSize: 13; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; leftPadding: 4; rightPadding: 4 }
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.bgHover : Theme.bgElevated; border.color: Theme.borderSubtle }
            }

            // Voice Dictation Mic Button (Click-to-toggle or Hold-to-talk)
            Rectangle {
                Layout.preferredHeight: 28
                Layout.preferredWidth: 34
                radius: Theme.radiusSm
                color: whisperWorker.state === "recording" ? Theme.accent
                       : (micMouse.containsMouse ? Theme.bgHover : Theme.bgElevated)
                border.color: whisperWorker.state === "recording" ? Theme.accentHover : Theme.borderSubtle

                Label {
                    anchors.centerIn: parent
                    text: whisperWorker.state === "recording" ? "⏹" : "🎙"
                    font.pixelSize: 13
                    color: Theme.textPrimary
                }

                MouseArea {
                    id: micMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onPressed: {
                        if (settings.sttPushToTalk && whisperWorker.state === "idle") {
                            whisperWorker.startRecording();
                        }
                    }
                    onReleased: {
                        if (settings.sttPushToTalk && whisperWorker.state === "recording") {
                            whisperWorker.stopAndTranscribe();
                        }
                    }
                    onClicked: {
                        if (!settings.sttPushToTalk) {
                            whisperWorker.toggleRecording();
                        }
                    }
                }
            }

            // Reasoning Effort Selector
            ComboBox {
                id: effortBox
                Layout.preferredHeight: 28
                Layout.preferredWidth: 112
                model: ["off", "low", "high", "xhigh"]
                currentIndex: Math.max(0, model.indexOf(app.currentEffort))
                onActivated: app.currentEffort = currentText
                background: Rectangle { radius: Theme.radiusSm; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                contentItem: Label {
                    text: "Pensar: " + effortBox.displayText
                    color: Theme.textSecondary; font.pixelSize: 11.5
                    verticalAlignment: Text.AlignVCenter; leftPadding: 8; rightPadding: 18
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
                    font.pixelSize: 11.5; verticalAlignment: Text.AlignVCenter; leftPadding: 6; rightPadding: 6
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
                    font.pixelSize: 11.5; verticalAlignment: Text.AlignVCenter; leftPadding: 6; rightPadding: 6
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: parent.checked ? Theme.accentMuted : Theme.bgElevated
                    border.color: parent.checked ? Theme.accent : Theme.borderSubtle
                }
            }

            // Context & Sampling Popover
            Button {
                Layout.preferredHeight: 28
                onClicked: paramsPopup.open()
                contentItem: Label {
                    text: "Ctx " + Math.round(app.currentContextLimit / 1024) + "k ▾"
                    color: Theme.textSecondary; font.pixelSize: 11.5; font.family: Theme.fontMono
                    leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { radius: Theme.radiusSm; color: Theme.bgElevated; border.color: Theme.borderSubtle }

                Popup {
                    id: paramsPopup
                    y: -height - 6
                    width: 280
                    padding: 12
                    background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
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
                            SpinBox { from: 0; to: 200; value: settings.topK; onValueModified: settings.topK = value }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "Max Tok:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 64 }
                            SpinBox { from: 256; to: 65536; stepSize: 512; value: settings.maxTokens; onValueModified: settings.maxTokens = value }
                        }
                    }
                }
            }

            // Trim VRAM Button
            Button {
                Layout.preferredHeight: 28
                onClicked: serverManager.trimVram()
                contentItem: Label { text: "Trim VRAM"; color: Theme.textSecondary; font.pixelSize: 11.5; leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter }
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.bgHover : Theme.bgElevated; border.color: Theme.borderSubtle }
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
                    color: Theme.textPrimary; font.pixelSize: 12.5; font.bold: true
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: app.isGenerating ? Theme.danger : (parent.hovered ? Theme.accentHover : Theme.accent)
                }
            }
        }
    }
}
