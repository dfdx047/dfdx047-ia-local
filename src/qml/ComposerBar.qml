import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GlassSurface {
    id: root
    variant: "composer"
    radius: Theme.radiusLg
    focused: inputArea.activeFocus
    accentBordered: dropArea.containsDrag
    implicitHeight: mainCol.implicitHeight + 20

    property var pendingAttachments: []
    readonly property bool canSend: inputArea.text.trim().length > 0 || root.pendingAttachments.length > 0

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

    Loader {
        id: attachDialogLoader
        active: false
        source: "qrc:/qt/qml/DFDX047/src/qml/AttachFileDialog.qml"
        onLoaded: {
            if (item) {
                item.accepted.connect(function() {
                    for (var i = 0; i < item.selectedFiles.length; ++i) {
                        root.addAttachmentPath(item.selectedFiles[i].toString());
                    }
                });
                item.open();
            }
        }
    }

    function openAttachDialog() {
        if (!attachDialogLoader.active) {
            attachDialogLoader.active = true;
        } else if (attachDialogLoader.item) {
            attachDialogLoader.item.open();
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
                    width: 184
                    height: 46
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 5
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
                        Rectangle {
                            visible: modelData.kind === "video"
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 34
                            radius: Theme.radiusXs
                            color: Theme.bgSurface
                            AppIcon { anchors.centerIn: parent; name: "video"; size: Theme.iconSm; color: Theme.textSecondary }
                        }

                        ColumnLayout {
                            spacing: 1
                            Layout.fillWidth: true
                            clip: true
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
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            onClicked: root.removeAttachmentAt(index)
                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textMuted } }
                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                        }
                    }
                }
            }
        }

        // Live Voice Level Wave Bar when recording / transcribing
        Rectangle {
            visible: whisperWorker.state !== "idle"
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: Theme.radiusSm
            color: Theme.bgElevated
            border.color: whisperWorker.state === "recording" ? Theme.accent : Theme.borderSubtle

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 8
                spacing: 8

                AppIcon {
                    name: whisperWorker.state === "recording" ? "mic" : "refresh"
                    size: Theme.iconXs
                    color: whisperWorker.state === "recording" ? Theme.accent : Theme.textSecondary
                }

                Label {
                    text: whisperWorker.state === "recording"
                          ? "Ouvindo (clique parar para transcrever)..."
                          : (whisperWorker.state === "transcribing" ? "Transcrevendo em CPU (0 VRAM)..." : whisperWorker.statusMessage)
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideRight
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

                UiButton {
                    text: "Cancelar"
                    variant: "secondary"
                    compact: true
                    onClicked: whisperWorker.cancel()
                }
            }
        }

        // Text Input
        Item {
            Layout.fillWidth: true
            Layout.maximumHeight: 156
            Layout.minimumHeight: 44
            implicitHeight: Math.min(156, Math.max(44, inputArea.implicitHeight + 4))
            clip: true

            Flickable {
                id: inputScroll
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: inputArea.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: StyledScrollBar {}
                SmoothWheelHandler { flickable: inputScroll; stepPx: 90 }

                TextArea {
                    id: inputArea
                    width: Math.max(0, inputScroll.width - 8)
                    placeholderText: "Mensagem para DFDX047 (arraste imagem/vídeo, Ctrl+V print, Enter envia)..."
                    placeholderTextColor: Theme.textMuted
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.family: Theme.fontSans
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    leftPadding: 6
                    rightPadding: 6
                    topPadding: 4
                    bottomPadding: 4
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
        }

        // Clean Bottom Controls Bar
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            // Unified '+' Menu Button
            Button {
                id: plusBtn
                Layout.preferredHeight: 32
                Layout.preferredWidth: 32
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.text: "Anexos, modos e ferramentas"
                onClicked: plusPopup.open()

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: plusPopup.opened ? Theme.accentMuted : (plusBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.color: plusPopup.opened ? Theme.accent : Theme.borderSubtle
                    border.width: 1
                }
                contentItem: Item {
                    AppIcon {
                        anchors.centerIn: parent
                        name: "plus"
                        size: Theme.iconSm
                        color: plusPopup.opened ? Theme.accentHover : Theme.textPrimary
                    }
                }

                Popup {
                    id: plusPopup
                    x: 0
                    y: -height - 8
                    width: 296
                    padding: 10
                    background: GlassSurface {
                        variant: "popup"
                        radius: Theme.radiusMd
                        focused: true
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 5

                        Label { text: "ANEXAR"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; font.letterSpacing: 0.7; leftPadding: 6 }

                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 32; hoverEnabled: true
                            onClicked: { plusPopup.close(); root.openAttachDialog(); }
                            background: Rectangle { radius: Theme.radiusXs; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "paperclip"; size: Theme.iconXs; color: Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Imagem ou Vídeo do PC..."; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }

                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 32; hoverEnabled: true
                            onClicked: { root.pasteFromClipboard(); plusPopup.close(); }
                            background: Rectangle { radius: Theme.radiusXs; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "image"; size: Theme.iconXs; color: Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Colar imagem do Clipboard"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                        Label { text: "MODO DE EXECUÇÃO"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; font.letterSpacing: 0.7; leftPadding: 6 }

                        Repeater {
                            model: [
                                { key: "chat",  icon: "chat",     title: "Chat Puro",   desc: "Apenas conversa, sem ferramentas" },
                                { key: "plan",  icon: "plan",     title: "Modo Plano",  desc: "Analisa e pede confirmação antes de editar" },
                                { key: "agent", icon: "terminal", title: "Modo Agente", desc: "Executa automaticamente no projeto" }
                            ]
                            delegate: Button {
                                Layout.fillWidth: true; Layout.preferredHeight: 40; hoverEnabled: true
                                onClicked: { app.currentExecutionMode = modelData.key; plusPopup.close(); }
                                background: Rectangle {
                                    radius: Theme.radiusXs
                                    color: app.currentExecutionMode === modelData.key
                                           ? Theme.accentMuted
                                           : (parent.hovered ? Theme.bgHover : "transparent")
                                    border.color: app.currentExecutionMode === modelData.key ? Theme.accentBorder : "transparent"
                                }
                                contentItem: RowLayout {
                                    spacing: 9
                                    AppIcon {
                                        name: modelData.icon
                                        size: Theme.iconSm
                                        color: app.currentExecutionMode === modelData.key ? Theme.accentHover : Theme.textSecondary
                                        Layout.leftMargin: 4
                                    }
                                    ColumnLayout {
                                        spacing: 1; Layout.fillWidth: true
                                        Label { text: modelData.title; color: Theme.textPrimary; font.pixelSize: 12; font.weight: Font.Medium }
                                        Label { text: modelData.desc; color: Theme.textMuted; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                                    }
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                        Label { text: "FERRAMENTAS"; color: Theme.textMuted; font.pixelSize: 10; font.bold: true; font.letterSpacing: 0.7; leftPadding: 6 }

                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 34; hoverEnabled: true
                            onClicked: app.currentWebSearch = !app.currentWebSearch
                            background: Rectangle {
                                radius: Theme.radiusXs
                                color: app.currentWebSearch ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "globe"; size: Theme.iconXs; color: app.currentWebSearch ? Theme.accentHover : Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Pesquisa Web Nativa"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                                Label {
                                    text: app.currentWebSearch ? "LIGADA" : "OFF"
                                    color: app.currentWebSearch ? Theme.accentHover : Theme.textMuted
                                    font.pixelSize: 11
                                    font.bold: true
                                    rightPadding: 4
                                }
                            }
                        }

                        Button {
                            Layout.fillWidth: true; Layout.preferredHeight: 32; hoverEnabled: true
                            onClicked: { serverManager.trimVram(); plusPopup.close(); }
                            background: Rectangle { radius: Theme.radiusXs; color: parent.hovered ? Theme.bgHover : "transparent" }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "zap"; size: Theme.iconXs; color: Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Trim VRAM (/v1/trim)"; color: Theme.textSecondary; font.pixelSize: 12; Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }

            // Quick Mode Selector Pill (concise icon + label — never truncates with '...')
            DarkComboBox {
                id: modeBox
                objectName: "composerModeBox"
                pillStyle: true
                Layout.preferredHeight: 32
                Layout.minimumWidth: 106
                Layout.preferredWidth: Math.max(106, Math.ceil(modeMetrics.advanceWidth) + 58)
                readonly property var modeKeys: ["chat", "plan", "agent"]
                readonly property var modeIcons: ["chat", "plan", "terminal"]
                model: ["Chat", "Plano", "Agente"]
                currentIndex: Math.max(0, modeKeys.indexOf(app.currentExecutionMode))
                iconName: modeIcons[currentIndex] || "chat"
                iconColor: app.currentExecutionMode === "chat" ? Theme.textSecondary : Theme.accentText
                ToolTip.visible: hovered && !popup.visible
                ToolTip.text: "Modo de execução: " + currentText
                onActivated: function(idx) { app.currentExecutionMode = modeKeys[idx] }

                TextMetrics {
                    id: modeMetrics
                    font.pixelSize: 12
                    font.family: Theme.fontSans
                    font.weight: Font.Medium
                    text: modeBox.currentText || "Agente"
                }
            }

            // Reasoning Effort Selector Pill (concise icon + level — never truncates with '...')
            DarkComboBox {
                id: effortBox
                objectName: "composerEffortBox"
                pillStyle: true
                Layout.preferredHeight: 32
                Layout.minimumWidth: 92
                Layout.preferredWidth: Math.max(92, Math.ceil(effortMetrics.advanceWidth) + 58)
                model: ["off", "low", "high", "xhigh"]
                currentIndex: Math.max(0, model.indexOf(app.currentEffort))
                iconName: "sparkles"
                iconColor: app.currentEffort === "off" ? Theme.textMuted : Theme.accentText
                ToolTip.visible: hovered && !popup.visible
                ToolTip.text: "Nível de pensamento (reasoning_effort): " + currentText
                onActivated: function(idx) { app.currentEffort = model[idx] }

                TextMetrics {
                    id: effortMetrics
                    font.pixelSize: 12
                    font.family: Theme.fontSans
                    font.weight: Font.Medium
                    text: effortBox.currentText || "xhigh"
                }
            }

            // Active Web Search badge
            Button {
                id: webBadgeBtn
                visible: app.currentWebSearch
                Layout.preferredHeight: 32
                leftPadding: 11
                rightPadding: 11
                hoverEnabled: true
                onClicked: app.currentWebSearch = false
                ToolTip.visible: hovered
                ToolTip.text: "Pesquisa Web ativa (clique para desligar)"
                background: Rectangle {
                    radius: 16
                    color: webBadgeBtn.hovered ? Theme.bgHover : Theme.accentMuted
                    border.color: Theme.accentBorder
                    border.width: 1
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                }
                contentItem: RowLayout {
                    spacing: 5
                    AppIcon { name: "globe"; size: Theme.iconXs; color: Theme.accentText }
                    Label { text: "Web"; color: Theme.accentText; font.pixelSize: 12; font.weight: Font.Medium }
                }
            }

            Item { Layout.fillWidth: true }

            // Microphone Button
            Rectangle {
                Layout.preferredHeight: 32
                Layout.preferredWidth: 34
                radius: Theme.radiusSm
                color: whisperWorker.state === "recording" ? Theme.accent
                       : (micMouse.containsMouse ? Theme.bgHover : Theme.bgElevated)
                border.color: whisperWorker.state === "recording" ? Theme.accentHover : Theme.borderSubtle
                border.width: 1

                AppIcon {
                    anchors.centerIn: parent
                    name: whisperWorker.state === "recording" ? "stop" : "mic"
                    size: Theme.iconSm
                    color: whisperWorker.state === "recording" ? Theme.textOnAccent : Theme.textSecondary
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

            // Send / Stop Button
            Button {
                id: sendBtn
                Layout.preferredHeight: 32
                Layout.preferredWidth: 84
                hoverEnabled: true
                enabled: app.isGenerating || root.canSend
                onClicked: {
                    if (app.isGenerating) app.stopGeneration();
                    else root.triggerSend();
                }

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: app.isGenerating ? Theme.danger
                           : (!sendBtn.enabled ? Theme.bgElevated
                              : (sendBtn.hovered ? Theme.accentHover : Theme.accent))
                    border.color: (!app.isGenerating && !sendBtn.enabled) ? Theme.borderSubtle : "transparent"
                    border.width: 1
                }

                contentItem: RowLayout {
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    AppIcon {
                        name: app.isGenerating ? "stop" : "send"
                        size: Theme.iconXs
                        color: (app.isGenerating || sendBtn.enabled) ? Theme.textOnAccent : Theme.textMuted
                    }
                    Label {
                        text: app.isGenerating ? "Parar" : "Enviar"
                        color: (app.isGenerating || sendBtn.enabled) ? Theme.textOnAccent : Theme.textMuted
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                }
            }
        }
    }
}
