// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GlassSurface {
    id: root
    objectName: "composerBar"
    variant: "composer"
    radius: Theme.radiusLg
    clip: true
    focused: inputArea.activeFocus
    property bool externalDragActive: false
    accentBordered: dropArea.containsDrag || root.externalDragActive
    implicitHeight: mainCol.implicitHeight + 20

    property var pendingAttachments: []
    readonly property bool isBusy: app.isGenerating || app.isCompacting
    readonly property bool canSend: inputArea.text.trim().length > 0 || root.pendingAttachments.length > 0
    readonly property bool hasAutoPathLargeFile: {
        for (var i = 0; i < pendingAttachments.length; ++i) {
            if (pendingAttachments[i].attachMode === "path" && pendingAttachments[i].autoPathHint && pendingAttachments[i].autoPathHint.length > 0) {
                return true;
            }
        }
        return false;
    }

    onPendingAttachmentsChanged: {
        app.setPendingAttachments(pendingAttachments);
    }

    signal sendRequested(string text, var attachments)
    signal enqueueRequested(string text, var attachments)
    signal forceSendRequested(string text, var attachments)

    function appendTranscript(text) {
        if (inputArea.text.length > 0 && !inputArea.text.endsWith(" ")) {
            inputArea.text += " ";
        }
        inputArea.text += text;
        if (settings.sttAutoSend) {
            triggerSend();
        }
    }

    function appendPreparedAttachments(items) {
        if (!items || items.length === 0) return;
        var next = root.pendingAttachments.slice();
        var changed = false;
        for (var i = 0; i < items.length; ++i) {
            var meta = items[i];
            if (!meta || !meta.path) continue;
            var dup = false;
            for (var j = 0; j < next.length; ++j) {
                if (next[j].path === meta.path) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                next.push(meta);
                changed = true;
            }
        }
        if (changed) {
            root.pendingAttachments = next;
        }
    }

    function addAttachmentPath(pathOrUrl) {
        var meta = app.prepareAttachmentFromPath(pathOrUrl);
        if (meta && meta.path) {
            root.appendPreparedAttachments([meta]);
        }
    }

    function addAttachmentUrls(urls) {
        if (!urls || urls.length === 0) return;
        var list = [];
        for (var i = 0; i < urls.length; ++i) {
            var s = urls[i] ? urls[i].toString() : "";
            if (s.length > 0) list.push(s);
        }
        if (list.length > 0) {
            app.prepareAttachmentsAsync(list);
        }
    }

    function toggleAttachmentModeAt(idx) {
        if (idx < 0 || idx >= root.pendingAttachments.length) return;
        var cur = root.pendingAttachments[idx];
        if (!cur || !cur.canToggleMode) return;
        var updated = app.toggleAttachmentMode(cur);
        var next = root.pendingAttachments.slice();
        next[idx] = updated;
        root.pendingAttachments = next;
    }

    function pasteFromClipboard() {
        var clipMeta = app.captureClipboardImage();
        if (clipMeta && clipMeta.path) {
            root.appendPreparedAttachments([clipMeta]);
            return true;
        }
        return false;
    }

    function removeAttachmentAt(idx) {
        var next = root.pendingAttachments.slice();
        next.splice(idx, 1);
        root.pendingAttachments = next;
    }

    function restoreDraft(text, attachments) {
        if (text && text.length > 0) {
            inputArea.text = text;
            inputArea.cursorPosition = inputArea.text.length;
        }
        if (attachments && attachments.length > 0) {
            root.pendingAttachments = attachments.slice();
        }
        inputArea.forceActiveFocus();
    }

    function triggerSend() {
        var t = inputArea.text.trim();
        if (t.length === 0 && root.pendingAttachments.length === 0) return;
        root.sendRequested(t, root.pendingAttachments);
        inputArea.clear();
        root.pendingAttachments = [];
    }

    function triggerEnqueue() {
        var t = inputArea.text.trim();
        if (t.length === 0 && root.pendingAttachments.length === 0) return;
        root.enqueueRequested(t, root.pendingAttachments);
        inputArea.clear();
        root.pendingAttachments = [];
    }

    function triggerForceSend() {
        var t = inputArea.text.trim();
        if (t.length === 0 && root.pendingAttachments.length === 0) return;
        root.forceSendRequested(t, root.pendingAttachments);
        inputArea.clear();
        root.pendingAttachments = [];
    }

    Connections {
        target: app
        function onAttachmentsPrepared(items) {
            root.appendPreparedAttachments(items);
        }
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
                    if (item.selectedFiles && item.selectedFiles.length > 0) {
                        root.addAttachmentUrls(item.selectedFiles);
                    } else if (item.selectedFile) {
                        root.addAttachmentUrls([item.selectedFile]);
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
        objectName: "composerDropArea"
        anchors.fill: parent
        onEntered: function(drag) {
            if (drag.hasUrls) {
                drag.accept(Qt.CopyAction);
            } else {
                drag.accepted = false;
            }
        }
        onDropped: function(drop) {
            if (drop.hasUrls) {
                root.addAttachmentUrls(drop.urls);
                drop.acceptProposedAction();
            }
        }
    }

    ColumnLayout {
        id: mainCol
        x: 10
        y: 10
        width: Math.max(0, root.width - 20)
        spacing: 8

        // Pending Attachments Preview Row
        ColumnLayout {
            visible: root.pendingAttachments.length > 0
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 5

            Flow {
                id: pendingAttachmentsFlow
                objectName: "pendingAttachmentsFlow"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 8

                Repeater {
                    model: root.pendingAttachments
                    delegate: Rectangle {
                        id: chipRect
                        objectName: "attachmentChip_" + index
                        readonly property bool isMedia: modelData.kind === "image" || modelData.kind === "video"
                        readonly property bool isFolder: modelData.kind === "folder"
                        readonly property bool isContentMode: modelData.attachMode === "content"
                        readonly property bool canToggle: !!modelData.canToggleMode
                        width: Math.min(Math.max(160, pendingAttachmentsFlow.width), isMedia ? 196 : 254)
                        height: 48
                        radius: Theme.radiusSm
                        color: Theme.bgElevated
                        border.color: isContentMode ? Theme.accentBorder : Theme.borderSubtle
                        border.width: 1

                        HoverHandler { id: chipHover }
                        ToolTip.visible: chipHover.hovered && !modeBadgeBtn.hovered && !removeAttBtn.hovered
                        ToolTip.delay: 350
                        ToolTip.text: (modelData.path || "")
                                      + (modelData.autoPathHint && !isContentMode ? ("\n" + modelData.autoPathHint) : "")

                        RowLayout {
                            id: chipRow
                            anchors.fill: parent
                            anchors.margins: 5
                            spacing: 6

                            Image {
                                visible: modelData.kind === "image"
                                source: modelData.kind === "image"
                                        ? ("file://" + (modelData.path || "").replace(/%/g, "%25").replace(/#/g, "%23"))
                                        : ""
                                sourceSize.width: 64
                                sourceSize.height: 64
                                fillMode: Image.PreserveAspectCrop
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 36
                            }

                            Rectangle {
                                visible: modelData.kind !== "image"
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                radius: Theme.radiusXs
                                color: chipRect.isContentMode ? Theme.accentMuted : Theme.bgSurface
                                border.color: chipRect.isContentMode ? Theme.accentBorder : "transparent"
                                AppIcon {
                                    anchors.centerIn: parent
                                    name: modelData.kind === "video" ? "video"
                                          : (modelData.kind === "folder" ? "folder"
                                             : (modelData.isTextFile ? "file-text" : "box"))
                                    size: Theme.iconSm
                                    color: chipRect.isContentMode ? Theme.accentText : Theme.textSecondary
                                }
                            }

                            ColumnLayout {
                                spacing: 2
                                Layout.fillWidth: true
                                clip: true
                                Label {
                                    text: modelData.name || ""
                                    color: Theme.textPrimary
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                RowLayout {
                                    spacing: 5
                                    Layout.fillWidth: true
                                    Label {
                                        visible: (modelData.sizeText || "").length > 0 && !chipRect.isFolder
                                        text: modelData.sizeText || ""
                                        color: Theme.textMuted
                                        font.pixelSize: 10
                                        font.family: Theme.fontMono
                                    }

                                    // 1-click mode badge (Conteúdo <-> Só caminho) for text files, static badge for binary/folder
                                    Button {
                                        id: modeBadgeBtn
                                        objectName: "attachmentModeBadge_" + index
                                        visible: !chipRect.isMedia
                                        enabled: chipRect.canToggle
                                        hoverEnabled: chipRect.canToggle
                                        Layout.preferredHeight: 18
                                        leftPadding: 6
                                        rightPadding: 6
                                        topPadding: 0
                                        bottomPadding: 0
                                        onClicked: root.toggleAttachmentModeAt(index)

                                        ToolTip.visible: hovered && chipRect.canToggle
                                        ToolTip.delay: 250
                                        ToolTip.text: chipRect.isContentMode
                                                      ? "Clique para alternar para Só caminho (economiza contexto)"
                                                      : "Clique para alternar para Conteúdo (incluir texto no prompt)"

                                        background: Rectangle {
                                            radius: 9
                                            color: chipRect.isContentMode
                                                   ? (modeBadgeBtn.hovered ? Theme.accent : Theme.accentMuted)
                                                   : (modeBadgeBtn.hovered ? Theme.bgHover : Theme.bgSurface)
                                            border.color: chipRect.isContentMode ? Theme.accentBorder : Theme.borderStrong
                                            border.width: 1
                                        }
                                        contentItem: Label {
                                            text: chipRect.isFolder ? "Pasta"
                                                  : (chipRect.isContentMode ? "Conteúdo" : "Só caminho")
                                            color: chipRect.isContentMode
                                                   ? (modeBadgeBtn.hovered ? Theme.textOnAccent : Theme.accentText)
                                                   : Theme.textSecondary
                                            font.pixelSize: 9
                                            font.weight: Font.DemiBold
                                            verticalAlignment: Text.AlignVCenter
                                            horizontalAlignment: Text.AlignHCenter
                                        }
                                    }

                                    Item { Layout.fillWidth: true }
                                }
                            }

                            ToolButton {
                                id: removeAttBtn
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                                onClicked: root.removeAttachmentAt(index)
                                ToolTip.visible: hovered
                                ToolTip.text: "Remover anexo"
                                contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textMuted } }
                                background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                            }
                        }
                    }
                }
            }

            Label {
                objectName: "largeFileAutoPathHint"
                visible: root.hasAutoPathLargeFile
                text: "Arquivo grande — enviado só o caminho para leitura sob demanda (clique no badge para alternar)."
                color: Theme.textMuted
                font.pixelSize: 10
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                leftPadding: 2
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
            Layout.minimumWidth: 0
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
                    objectName: "composerInputArea"
                    width: Math.max(0, inputScroll.width - 8)
                    placeholderText: root.isBusy
                                     ? "Digite para colocar em espera (Enter enfileira · Ctrl+Enter força agora)..."
                                     : "Mensagem para DFDX047 (arraste arquivos/pastas/mídia, Ctrl+V print, Enter envia)..."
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
                        if (event.key === Qt.Key_Escape && root.isBusy) {
                            app.stopGeneration();
                            event.accepted = true;
                            return;
                        }
                        if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_V) {
                            if (root.pasteFromClipboard()) {
                                event.accepted = true;
                            }
                        }
                    }

                    Keys.onReturnPressed: function(event) {
                        if (event.modifiers & Qt.ShiftModifier) {
                            event.accepted = false;
                        } else if (root.isBusy && (event.modifiers & Qt.ControlModifier)) {
                            event.accepted = true;
                            root.triggerForceSend();
                        } else {
                            event.accepted = true;
                            if (root.isBusy) root.triggerEnqueue();
                            else root.triggerSend();
                        }
                    }
                }
            }
        }

        // Clean Adaptive Bottom Controls Bar (1 row when wide, wraps cleanly into 2 rows when narrow)
        Item {
            id: bottomControlsBar
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            readonly property real leftNeededW:
                plusBtn.width + 6
                + modeBox.width + 6
                + effortBox.width + 6
                + (webBadgeBtn.visible ? (Math.max(webBadgeBtn.width, webBadgeBtn.implicitWidth) + 6) : 0)
                + Math.max(mdSummaryPillBtn.width, mdSummaryPillBtn.implicitWidth)
            readonly property real rightNeededW: rightActionsRow.implicitWidth
            readonly property bool stacked: width < (leftNeededW + rightNeededW + 12)
            implicitHeight: stacked
                            ? (leftControlsFlow.implicitHeight + 6 + Math.max(32, rightActionsRow.implicitHeight))
                            : Math.max(leftControlsFlow.implicitHeight, rightActionsRow.implicitHeight, 32)

            Flow {
                id: leftControlsFlow
                x: 0
                y: 0
                width: bottomControlsBar.stacked
                       ? bottomControlsBar.width
                       : Math.max(0, bottomControlsBar.width - bottomControlsBar.rightNeededW - 8)
                spacing: 6

            // Unified '+' Menu Button
            Button {
                id: plusBtn
                height: 32
                width: 32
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
                                Label { text: "Anexar Arquivo(s) do PC..."; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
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
                            objectName: "composerArtifactsToggleBtn"
                            Layout.fillWidth: true; Layout.preferredHeight: 34; hoverEnabled: true
                            onClicked: app.currentArtifactsEnabled = !app.currentArtifactsEnabled
                            background: Rectangle {
                                radius: Theme.radiusXs
                                color: app.currentArtifactsEnabled ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "layers"; size: Theme.iconXs; color: app.currentArtifactsEnabled ? Theme.accentHover : Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Artefatos (neste chat)"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                                Label {
                                    text: app.currentArtifactsEnabled ? "LIGADO" : "OFF"
                                    color: app.currentArtifactsEnabled ? Theme.accentHover : Theme.textMuted
                                    font.pixelSize: 11
                                    font.bold: true
                                    rightPadding: 4
                                }
                            }
                        }

                        Button {
                            objectName: "composerMdSummaryMenuBtn"
                            Layout.fillWidth: true; Layout.preferredHeight: 38; hoverEnabled: true
                            onClicked: app.currentMarkdownSummaryEnabled = !app.currentMarkdownSummaryEnabled
                            ToolTip.visible: hovered
                            ToolTip.delay: 300
                            ToolTip.text: "Atualiza o mesmo arquivo RESUMO_SESSAO.md na pasta ativa e exibe no visualizador .md (pode ligar ou desligar antes de enviar ou durante a tarefa)."
                            background: Rectangle {
                                radius: Theme.radiusXs
                                color: app.currentMarkdownSummaryEnabled ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "file-text"; size: Theme.iconXs; color: app.currentMarkdownSummaryEnabled ? Theme.accentHover : Theme.textSecondary; Layout.leftMargin: 4 }
                                ColumnLayout {
                                    spacing: 0
                                    Layout.fillWidth: true
                                    Label { text: "Resumo .md (sessão)"; color: Theme.textPrimary; font.pixelSize: 12 }
                                    Label { text: "Atualiza RESUMO_SESSAO.md"; color: Theme.textMuted; font.pixelSize: 9; elide: Text.ElideRight; Layout.fillWidth: true }
                                }
                                Label {
                                    text: app.currentMarkdownSummaryEnabled ? "LIGADO" : "OFF"
                                    color: app.currentMarkdownSummaryEnabled ? Theme.accentHover : Theme.textMuted
                                    font.pixelSize: 11
                                    font.bold: true
                                    rightPadding: 4
                                }
                            }
                        }

                        Button {
                            objectName: "composerStepLimitBtn"
                            Layout.fillWidth: true; Layout.preferredHeight: 34; hoverEnabled: true
                            onClicked: {
                                if (!settings.agentStepLimitEnabled && settings.agentMaxSteps <= 0) {
                                    settings.agentMaxSteps = 25;
                                }
                                settings.agentStepLimitEnabled = !settings.agentStepLimitEnabled;
                            }
                            background: Rectangle {
                                radius: Theme.radiusXs
                                color: settings.agentStepLimitEnabled ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : "transparent")
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                AppIcon { name: "sliders"; size: Theme.iconXs; color: settings.agentStepLimitEnabled ? Theme.accentHover : Theme.textSecondary; Layout.leftMargin: 4 }
                                Label { text: "Limite de Passos"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
                                Label {
                                    objectName: "composerStepLimitLabel"
                                    text: settings.agentStepLimitEnabled
                                          ? ("Passos: " + settings.agentMaxSteps)
                                          : "Passos: Ilimitado"
                                    color: settings.agentStepLimitEnabled ? Theme.accentHover : Theme.textMuted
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
                height: 32
                width: Math.max(96, Math.ceil(modeMetrics.advanceWidth) + 54)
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

            // Reasoning Effort Selector Pill (engine-aware: Qwen4 off/low/high/xhigh vs Glimmer low/medium/high/xhigh)
            DarkComboBox {
                id: effortBox
                objectName: "composerEffortBox"
                pillStyle: true
                height: 32
                width: Math.max(84, Math.ceil(effortMetrics.advanceWidth) + 54)
                model: app.availableReasoningEfforts
                currentIndex: Math.max(0, model.indexOf(app.currentEffort))
                iconName: "sparkles"
                iconColor: app.currentEffort === "off" ? Theme.textMuted : Theme.accentText
                ToolTip.visible: hovered && !popup.visible
                ToolTip.text: app.isGlimmerActive
                              ? ("Nível de pensamento (Muse Glimmer 1.5): " + currentText + " — Glimmer mantém pensamento ativo mesmo em low")
                              : ("Nível de pensamento (reasoning_effort): " + currentText)
                onActivated: function(idx) { app.currentEffort = model[idx] }

                TextMetrics {
                    id: effortMetrics
                    font.pixelSize: 12
                    font.family: Theme.fontSans
                    font.weight: Font.Medium
                    text: effortBox.currentText || "medium"
                }
            }

            // Active Web Search badge
            Button {
                id: webBadgeBtn
                visible: app.currentWebSearch
                height: 32
                leftPadding: 10
                rightPadding: 10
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

            // Ultra-clean 1-click per-chat Resumo .md toggle pill (works before sending or mid-task!)
            Button {
                id: mdSummaryPillBtn
                objectName: "composerMdSummaryBtn"
                height: 32
                leftPadding: 10
                rightPadding: 10
                hoverEnabled: true
                onClicked: app.currentMarkdownSummaryEnabled = !app.currentMarkdownSummaryEnabled
                ToolTip.visible: hovered
                ToolTip.delay: 250
                ToolTip.text: app.currentMarkdownSummaryEnabled
                              ? "Resumo .md LIGADO neste chat (atualiza RESUMO_SESSAO.md na pasta ativa). Clique para desligar."
                              : "Resumo .md desligado neste chat. Clique para ligar (pode alternar antes de enviar ou durante a tarefa)."
                background: Rectangle {
                    radius: 16
                    color: app.currentMarkdownSummaryEnabled
                           ? (mdSummaryPillBtn.hovered ? Theme.bgHover : Theme.accentMuted)
                           : (mdSummaryPillBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.color: app.currentMarkdownSummaryEnabled ? Theme.accentBorder : Theme.borderSubtle
                    border.width: 1
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                }
                contentItem: RowLayout {
                    spacing: 5
                    AppIcon {
                        name: "file-text"
                        size: Theme.iconXs
                        color: app.currentMarkdownSummaryEnabled ? Theme.accentText : Theme.textMuted
                    }
                    Label {
                        text: ".md"
                        color: app.currentMarkdownSummaryEnabled ? Theme.accentText : Theme.textSecondary
                        font.pixelSize: 12
                        font.weight: app.currentMarkdownSummaryEnabled ? Font.DemiBold : Font.Medium
                    }
                }
            }
            }

            RowLayout {
                id: rightActionsRow
                anchors.right: parent.right
                y: bottomControlsBar.stacked
                   ? (leftControlsFlow.implicitHeight + 6)
                   : Math.max(0, Math.round((bottomControlsBar.implicitHeight - implicitHeight) / 2))
                spacing: 6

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

            // Force-Send Now Button (visible while generating when user has typed/attached a message)
            UiButton {
                id: forceSendBtn
                objectName: "composerForceSendBtn"
                visible: root.isBusy && root.canSend
                Layout.preferredHeight: 32
                compact: true
                variant: "accentOutline"
                iconName: "zap"
                text: "Forçar"
                ToolTip.visible: hovered
                ToolTip.text: "Interromper geração atual e enviar agora (Ctrl+Enter)"
                onClicked: root.triggerForceSend()
            }

            // Enqueue Button (visible while generating when user has typed/attached a message)
            UiButton {
                id: enqueueBtn
                objectName: "composerQueueBtn"
                visible: root.isBusy && root.canSend
                Layout.preferredHeight: 32
                compact: true
                variant: "primary"
                iconName: "layers"
                text: "Fila"
                ToolTip.visible: hovered
                ToolTip.text: "Colocar mensagem na fila de espera (Enter)"
                onClicked: root.triggerEnqueue()
            }

            // Send / Stop Button
            Button {
                id: sendBtn
                objectName: "composerSendStopBtn"
                Layout.preferredHeight: 32
                Layout.preferredWidth: (root.isBusy && root.canSend) ? 74 : 84
                hoverEnabled: true
                enabled: root.isBusy || root.canSend
                onClicked: {
                    if (root.isBusy) app.stopGeneration();
                    else root.triggerSend();
                }

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: root.isBusy ? Theme.danger
                           : (!sendBtn.enabled ? Theme.bgElevated
                              : (sendBtn.hovered ? Theme.accentHover : Theme.accent))
                    border.color: (!root.isBusy && !sendBtn.enabled) ? Theme.borderSubtle : "transparent"
                    border.width: 1
                }

                contentItem: RowLayout {
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    AppIcon {
                        name: root.isBusy ? "stop" : "send"
                        size: Theme.iconXs
                        color: (root.isBusy || sendBtn.enabled) ? Theme.textOnAccent : Theme.textMuted
                    }
                    Label {
                        text: root.isBusy ? "Parar" : "Enviar"
                        color: (root.isBusy || sendBtn.enabled) ? Theme.textOnAccent : Theme.textMuted
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                }
            }
            }
        }
    }
}
