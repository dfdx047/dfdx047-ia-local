import DFDX047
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

    function pasteFromClipboard() {
        var clipMeta = app.captureClipboardImage();
        if (clipMeta && clipMeta.path) {
            var next = root.pendingAttachments.slice();
            next.push(clipMeta);
            root.pendingAttachments = next;
            return true;
        }
        return false;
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
                    width: 176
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
                        Item {
                            visible: modelData.kind === "video"
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            OutlineIcon { anchors.centerIn: parent; name: "video"; size: 18 }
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
                                font.pixelSize: 10
                            }
                        }

                        ToolButton {
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20
                            onClicked: root.removeAttachmentAt(index)
                            contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 11; opacity: 0.7 } }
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

                OutlineIcon {
                    name: whisperWorker.state === "recording" ? "mic" : "refresh"
                    size: 14
                }

                Label {
                    text: whisperWorker.state === "recording"
                          ? "Ouvindo (clique parar para transcrever)..."
                          : (whisperWorker.state === "transcribing" ? "Transcrevendo em CPU (0 VRAM)..." : whisperWorker.statusMessage)
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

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
                    contentItem: Label { text: "Cancelar"; color: Theme.textSecondary; font.pixelSize: 11; leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter }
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
                        if (root.pasteFromClipboard()) {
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

        // Clean Bottom Controls Bar: [+ Menu] [Mode Pill] [Pensar] [Web badge] <--- spacer ---> [Mic] [Send/Stop]
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            // Unified '+' Menu Button (Attachments, Modes, Web Search, Trim VRAM)
            Button {
                id: plusBtn
                Layout.preferredHeight: 30
                Layout.preferredWidth: 32
                ToolTip.visible: hovered
                ToolTip.text: "Anexos, modos e ferramentas"
                onClicked: plusPopup.open()
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: plusPopup.opened ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.color: plusPopup.opened ? Theme.accent : Theme.borderSubtle
                }
                contentItem: Item {
                    OutlineIcon { anchors.centerIn: parent; name: "plus"; size: 15 }
                }

                Popup {
                    id: plusPopup
                    y: -height - 8
                    width: 288
                    padding: 10
                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: Theme.bgElevated
                        border.color: Theme.borderFocus
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6

                        // Category 1: Attachments
                        Label { text: "ANEXAR"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; leftPadding: 4 }
                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 30
                            onClicked: { plusPopup.close(); attachDialog.open(); }
                            background: Rectangle { radius: 6; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                OutlineIcon { name: "paperclip"; size: 14 }
                                Label { text: "Imagem ou Vídeo do PC..."; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }
                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 30
                            onClicked: { root.pasteFromClipboard(); plusPopup.close(); }
                            background: Rectangle { radius: 6; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                OutlineIcon { name: "image"; size: 14 }
                                Label { text: "Colar imagem do Clipboard"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                        // Category 2: Execution Mode (saved globally across new chats)
                        Label { text: "MODO DE EXECUÇÃO (PADRÃO GLOBAL)"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; leftPadding: 4 }
                        Repeater {
                            model: [
                                { key: "chat",  icon: "chat",     title: "Chat Puro",   desc: "Apenas conversa, sem ferramentas" },
                                { key: "plan",  icon: "plan",     title: "Modo Plano",  desc: "Analisa e pede confirmação antes de editar" },
                                { key: "agent", icon: "terminal", title: "Modo Agente", desc: "Executa automaticamente sem aprovar toda hora" }
                            ]
                            delegate: Button {
                                Layout.fillWidth: true; Layout.preferredHeight: 38
                                onClicked: app.currentExecutionMode = modelData.key
                                background: Rectangle {
                                    radius: 6
                                    color: app.currentExecutionMode === modelData.key
                                           ? Theme.accentMuted
                                           : (parent.hovered ? Theme.bgHover : "transparent")
                                    border.color: app.currentExecutionMode === modelData.key ? Theme.accent : "transparent"
                                }
                                contentItem: RowLayout {
                                    spacing: 8
                                    OutlineIcon { name: modelData.icon; size: 14 }
                                    ColumnLayout {
                                        spacing: 0; Layout.fillWidth: true
                                        Label { text: modelData.title; color: Theme.textPrimary; font.pixelSize: 12; font.weight: Font.Medium }
                                        Label { text: modelData.desc; color: Theme.textMuted; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                                    }
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                        // Category 3: Tools (saved globally)
                        Label { text: "FERRAMENTAS (PADRÃO GLOBAL)"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; leftPadding: 4 }
                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 32
                            onClicked: app.currentWebSearch = !app.currentWebSearch
                            background: Rectangle {
                                radius: 6
                                color: app.currentWebSearch ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                OutlineIcon { name: "globe"; size: 14 }
                                Label { text: "Pesquisa Web Nativa"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                                Label {
                                    text: app.currentWebSearch ? "LIGADA" : "OFF"
                                    color: app.currentWebSearch ? Theme.accentHover : Theme.textMuted
                                    font.pixelSize: 11; font.bold: true
                                }
                            }
                        }

                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 30
                            onClicked: { serverManager.trimVram(); plusPopup.close(); }
                            background: Rectangle { radius: 6; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                OutlineIcon { name: "sparkles"; size: 14 }
                                Label { text: "Trim VRAM (/v1/trim)"; color: Theme.textSecondary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }

            // Quick Mode Selector Pill (Chat / Plano / Agente)
            DarkComboBox {
                id: modeBox
                Layout.preferredHeight: 30
                Layout.preferredWidth: 118
                readonly property var modeKeys: ["chat", "plan", "agent"]
                model: ["Modo: Chat", "Modo: Plano", "Modo: Agente"]
                currentIndex: Math.max(0, modeKeys.indexOf(app.currentExecutionMode))
                onActivated: function(idx) { app.currentExecutionMode = modeKeys[idx] }
            }

            // Reasoning Effort Selector
            DarkComboBox {
                id: effortBox
                Layout.preferredHeight: 30
                Layout.preferredWidth: 120
                prefixText: "Pensar: "
                model: ["off", "low", "high", "xhigh"]
                currentIndex: Math.max(0, model.indexOf(app.currentEffort))
                onActivated: function(idx) { app.currentEffort = model[idx] }
            }

            // Subtle active Web Search badge (only shown when ON; click to toggle off)
            Button {
                visible: app.currentWebSearch
                Layout.preferredHeight: 30
                onClicked: app.currentWebSearch = false
                ToolTip.visible: hovered
                ToolTip.text: "Pesquisa Web ativa em todos os chats (clique para desligar)"
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.accentMuted
                    border.color: Theme.accent
                }
                contentItem: RowLayout {
                    spacing: 5
                    OutlineIcon { name: "globe"; size: 13 }
                    Label { text: "Web"; color: Theme.textPrimary; font.pixelSize: 12; font.weight: Font.Medium }
                }
            }

            Item { Layout.fillWidth: true }

            // Microphone Button positioned in right corner right next to Send
            Rectangle {
                Layout.preferredHeight: 30
                Layout.preferredWidth: 32
                radius: Theme.radiusSm
                color: whisperWorker.state === "recording" ? Theme.accent
                       : (micMouse.containsMouse ? Theme.bgHover : Theme.bgElevated)
                border.color: whisperWorker.state === "recording" ? Theme.accentHover : Theme.borderSubtle

                OutlineIcon {
                    anchors.centerIn: parent
                    name: whisperWorker.state === "recording" ? "stop" : "mic"
                    size: 15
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

            // Send / Stop Button (rightmost corner)
            Button {
                Layout.preferredHeight: 30
                Layout.preferredWidth: 78
                onClicked: {
                    if (app.isGenerating) app.stopGeneration();
                    else root.triggerSend();
                }
                contentItem: RowLayout {
                    spacing: 5
                    Item { Layout.fillWidth: true }
                    OutlineIcon { name: app.isGenerating ? "stop" : "send"; size: 13 }
                    Label {
                        text: app.isGenerating ? "Parar" : "Enviar"
                        color: Theme.textPrimary; font.pixelSize: 12; font.bold: true
                    }
                    Item { Layout.fillWidth: true }
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: app.isGenerating ? Theme.danger : (parent.hovered ? Theme.accentHover : Theme.accent)
                }
            }
        }
    }
}
