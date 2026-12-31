// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    width: ListView.view ? ListView.view.width : 800
    readonly property real bubbleWidth: {
        var avail = width > 0 ? width : 800;
        var margin = avail < 560 ? 20 : 40;
        var usable = Math.max(240, avail - margin);
        var fluidCap = Math.max(820, Math.min(1260, Math.round(avail * 0.92)));
        return Math.min(usable, fluidCap);
    }
    readonly property real innerWidth: Math.max(200, bubbleWidth - (root.role === "user" ? 32 : 12))
    height: (root.role === "compaction" ? (compactionLoader.item ? compactionLoader.item.implicitHeight : 0) : container.implicitHeight) + 8

    property var msgId: 0
    property string role: "assistant"
    property bool isLastMessage: false
    property string content: ""
    property string reasoningContent: ""
    property string attachmentsJson: "[]"
    property string toolCallsJson: "[]"
    property string sourcesJson: "[]"
    property string segmentsJson: "[]"
    property int promptTokens: 0
    property int completionTokens: 0
    property real tokPerSec: 0
    property var elapsedMs: 0
    property bool isStreaming: false
    property string msgStatus: "done"

    property bool reasoningExpanded: false
    property bool compactionExpanded: false
    property bool editing: false
    property bool justCopied: false
    property string lightboxPath: ""
    property string lightboxTitle: ""

    function isImageExportCard(meta) {
        if (!meta || meta.cardType === "artifact") return false;
        if (meta.isImage) return true;
        var p = String(meta.filePath || "").toLowerCase();
        return p.endsWith(".png") || p.endsWith(".jpg") || p.endsWith(".jpeg") || p.endsWith(".webp");
    }

    readonly property var compactionMeta: {
        if (root.role !== "compaction") return ({});
        try {
            var parsed = JSON.parse(root.segmentsJson || "{}");
            return (parsed && typeof parsed === "object" && !Array.isArray(parsed)) ? parsed : ({});
        } catch (e) {
            return ({});
        }
    }

    function formatCompactTok(n) {
        var v = Math.max(0, Math.round(n || 0));
        if (v < 1000) return String(v);
        if (v < 100000) return (v / 1000.0).toFixed(1) + "k";
        return Math.round(v / 1000.0) + "k";
    }

    function cleanMessageMarkdown() {
        var c = String(root.content || "").trim();
        if (c.length > 0) return c;
        var parts = [];
        try {
            var arr = JSON.parse(root.segmentsJson || "[]");
            if (Array.isArray(arr)) {
                for (var i = 0; i < arr.length; ++i) {
                    if (arr[i] && arr[i].type === "text" && arr[i].text) {
                        var t = String(arr[i].text).trim();
                        if (t.length > 0) parts.push(t);
                    }
                }
            }
        } catch (e) {}
        return parts.join("\n\n");
    }

    readonly property bool hasActionableContent: root.cleanMessageMarkdown().length > 0
    readonly property bool isSpeakingThis: speechController && speechController.speaking && speechController.activeMessageId === root.msgId
    readonly property bool showGeminiFooterBar: root.role === "assistant" && !root.isStreaming && root.hasActionableContent

    signal openArtifactRequested(string artifactId)

    Timer {
        id: copiedResetTimer
        interval: 1500
        onTriggered: root.justCopied = false
    }

    readonly property var parsedAttachments: {
        try { return JSON.parse(root.attachmentsJson || "[]"); } catch (e) { return []; }
    }
    readonly property var parsedToolCalls: {
        try { return JSON.parse(root.toolCallsJson || "[]"); } catch (e) { return []; }
    }
    readonly property var regularToolCalls: {
        var out = [];
        for (var i = 0; i < parsedToolCalls.length; ++i) {
            var tc = parsedToolCalls[i];
            var ct = (tc && tc.meta && tc.meta.cardType) ? tc.meta.cardType : "";
            if (ct !== "artifact" && ct !== "export") out.push(tc);
        }
        return out;
    }
    readonly property var artifactAndExportCards: {
        var out = [];
        for (var i = 0; i < parsedToolCalls.length; ++i) {
            var tc = parsedToolCalls[i];
            var ct = (tc && tc.meta && tc.meta.cardType) ? tc.meta.cardType : "";
            if ((ct === "artifact" || ct === "export") && tc.status === "done") out.push(tc.meta);
        }
        return out;
    }
    readonly property var parsedSources: {
        try { return JSON.parse(root.sourcesJson || "[]"); } catch (e) { return []; }
    }
    readonly property var toolCallsById: {
        var map = {};
        for (var i = 0; i < parsedToolCalls.length; ++i) {
            var tc = parsedToolCalls[i];
            if (tc && tc.id) map[tc.id] = tc;
        }
        return map;
    }

    function findToolCall(toolCallId, fallbackIndex) {
        if (toolCallId && toolCallsById.hasOwnProperty(toolCallId)) {
            return toolCallsById[toolCallId];
        }
        if (fallbackIndex >= 0 && fallbackIndex < parsedToolCalls.length) {
            return parsedToolCalls[fallbackIndex];
        }
        return null;
    }

    // Incremental chronological segments model (never destroys/re-parses finalized segments during live streaming)
    property var _lastSyncedMsgId: -1
    property string _lastSyncedSegmentsJson: ""
    property bool _lastSyncedStreaming: false

    ListModel {
        id: segmentsModel
    }

    readonly property bool useChronologicalSegments: root.role === "assistant" && !root.editing && segmentsModel.count > 0

    function syncSegments() {
        if (root.role !== "assistant") {
            if (segmentsModel.count > 0) segmentsModel.clear();
            root._lastSyncedMsgId = root.msgId;
            root._lastSyncedSegmentsJson = "[]";
            root._lastSyncedStreaming = root.isStreaming;
            return;
        }

        var rawJson = root.segmentsJson || "[]";
        if (root._lastSyncedMsgId === root.msgId
            && root._lastSyncedSegmentsJson === rawJson
            && root._lastSyncedStreaming === root.isStreaming) {
            return;
        }

        if (root._lastSyncedMsgId !== root.msgId) {
            segmentsModel.clear();
            root.reasoningExpanded = false;
        }

        var arr = [];
        try {
            var parsed = JSON.parse(rawJson);
            if (Array.isArray(parsed)) arr = parsed;
        } catch (e) {
            arr = [];
        }

        var valid = [];
        var lastToolIdx = -1;
        var toolSeq = 0;
        for (var i = 0; i < arr.length; ++i) {
            var s = arr[i];
            if (!s || !s.type) continue;
            if (s.type === "tool") {
                lastToolIdx = valid.length;
                valid.push({
                    segType: "tool",
                    segText: "",
                    toolCallId: String(s.toolCallId || ""),
                    toolIndex: toolSeq++
                });
            } else if (s.type === "text" || s.type === "reasoning") {
                var txt = String(s.text || "");
                if (txt.length === 0) continue;
                valid.push({
                    segType: s.type,
                    segText: txt,
                    toolCallId: "",
                    toolIndex: -1
                });
            }
        }

        var canUpdateInPlace = (valid.length >= segmentsModel.count);
        if (canUpdateInPlace) {
            for (var k = 0; k < segmentsModel.count; ++k) {
                var cur = segmentsModel.get(k);
                var nxt = valid[k];
                if (cur.segType !== nxt.segType || cur.toolCallId !== nxt.toolCallId) {
                    canUpdateInPlace = false;
                    break;
                }
            }
        }

        if (!canUpdateInPlace) {
            segmentsModel.clear();
        }

        var firstTextAfterLastTool = -1;
        if (lastToolIdx >= 0) {
            for (var j = lastToolIdx + 1; j < valid.length; ++j) {
                if (valid[j].segType === "text") {
                    firstTextAfterLastTool = j;
                    break;
                }
            }
        }

        for (var idx = 0; idx < valid.length; ++idx) {
            var item = valid[idx];
            var isLast = (idx === valid.length - 1);
            var isStepActive = root.isStreaming && isLast;
            var isIntermediate = (item.segType === "text") && (lastToolIdx >= 0) && (idx < lastToolIdx);
            var isFinalAnswer = (item.segType === "text") && (lastToolIdx >= 0) && (idx > lastToolIdx);
            var showDividerBefore = (idx === firstTextAfterLastTool);

            if (idx < segmentsModel.count) {
                var existing = segmentsModel.get(idx);
                if (existing.segText !== item.segText)
                    segmentsModel.setProperty(idx, "segText", item.segText);
                if (existing.toolIndex !== item.toolIndex)
                    segmentsModel.setProperty(idx, "toolIndex", item.toolIndex);
                if (existing.isStepActive !== isStepActive)
                    segmentsModel.setProperty(idx, "isStepActive", isStepActive);
                if (existing.isIntermediate !== isIntermediate)
                    segmentsModel.setProperty(idx, "isIntermediate", isIntermediate);
                if (existing.isFinalAnswer !== isFinalAnswer)
                    segmentsModel.setProperty(idx, "isFinalAnswer", isFinalAnswer);
                if (existing.showDividerBefore !== showDividerBefore)
                    segmentsModel.setProperty(idx, "showDividerBefore", showDividerBefore);
            } else {
                segmentsModel.append({
                    segType: item.segType,
                    segText: item.segText,
                    toolCallId: item.toolCallId,
                    toolIndex: item.toolIndex,
                    isStepActive: isStepActive,
                    isIntermediate: isIntermediate,
                    isFinalAnswer: isFinalAnswer,
                    showDividerBefore: showDividerBefore
                });
            }
        }

        root._lastSyncedMsgId = root.msgId;
        root._lastSyncedSegmentsJson = rawJson;
        root._lastSyncedStreaming = root.isStreaming;
    }

    onSegmentsJsonChanged: syncSegments()
    onIsStreamingChanged: syncSegments()
    onMsgIdChanged: syncSegments()
    onRoleChanged: syncSegments()
    Component.onCompleted: syncSegments()

    // Clean Visual Compaction Divider Card (lazy-loaded only for role === "compaction", 0 cost on user/assistant bubbles)
    Loader {
        id: compactionLoader
        active: root.role === "compaction"
        visible: active
        width: root.bubbleWidth
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 4
        height: item ? item.implicitHeight : 0

        sourceComponent: ColumnLayout {
            id: compactionCard
            objectName: "compactionDividerCard"
            width: compactionLoader.width
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderSubtle
                }

                Rectangle {
                    id: compactionPill
                    objectName: "compactionDividerPill"
                    Layout.preferredHeight: 30
                    Layout.maximumWidth: Math.max(200, compactionCard.width - 48)
                    Layout.preferredWidth: Math.min(Layout.maximumWidth, compactionPillRow.implicitWidth + 22)
                    radius: 15
                    color: compactionHover.hovered ? Theme.bgHover : Theme.bgSurface
                    border.color: root.compactionExpanded ? Theme.accentBorder : Theme.borderSubtle
                    border.width: 1

                    HoverHandler { id: compactionHover }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.compactionExpanded = !root.compactionExpanded
                    }

                    RowLayout {
                        id: compactionPillRow
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 6

                        AppIcon {
                            name: "layers"
                            size: Theme.iconXs
                            color: Theme.accentHover
                        }

                        Label {
                            objectName: "compactionDividerLabel"
                            text: {
                                var m = root.compactionMeta;
                                var modeTxt = m.manual ? "manualmente" : (m.forced ? "(limite rígido)" : "automaticamente");
                                var tokPart = (m.beforeTokens > 0 || m.afterTokens > 0)
                                              ? (" (" + root.formatCompactTok(m.beforeTokens) + " → " + root.formatCompactTok(m.afterTokens) + " tokens)")
                                              : "";
                                var memPart = m.savedToMemory ? " · Resumo salvo na memória" : "";
                                return "Contexto compactado " + modeTxt + tokPart + memPart;
                            }
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        AppIcon {
                            name: root.compactionExpanded ? "chevron-down" : "chevron-right"
                            size: Theme.iconXs
                            color: Theme.textMuted
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderSubtle
                }
            }

            // Lazy-loaded summary preview (0 layout cost while collapsed)
            Loader {
                active: root.compactionExpanded && root.content.length > 0
                visible: active
                Layout.fillWidth: true
                Layout.preferredHeight: item ? item.implicitHeight : 0

                sourceComponent: GlassSurface {
                    variant: "elevated"
                    radius: Theme.radiusSm
                    width: compactionCard.width
                    implicitHeight: summaryText.implicitHeight + 20

                    TextEdit {
                        id: summaryText
                        objectName: "compactionSummaryText"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        text: root.content
                        textFormat: TextEdit.PlainText
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontSans
                        wrapMode: TextEdit.Wrap
                        readOnly: true
                        selectByMouse: true
                        selectedTextColor: Theme.textPrimary
                        selectionColor: Theme.accentMuted
                    }
                }
            }
        }
    }

    Rectangle {
        id: container
        visible: root.role !== "compaction"
        width: root.bubbleWidth
        anchors.horizontalCenter: parent.horizontalCenter
        implicitHeight: col.implicitHeight + 24
        radius: Theme.radiusMd
        clip: true
        color: root.role === "user" ? Theme.bgUserBubble : "transparent"
        border.color: root.role === "user" ? Theme.borderSubtle : "transparent"
        border.width: root.role === "user" ? 1 : 0

        ColumnLayout {
            id: col
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: root.role === "user" ? 16 : 6
            anchors.rightMargin: root.role === "user" ? 16 : 6
            anchors.topMargin: 12
            anchors.bottomMargin: 12
            spacing: 10

            // Header Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    visible: root.role === "assistant"
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 20
                    radius: 6
                    color: Theme.accentMuted
                    border.color: Theme.accentBorder
                    AppIcon {
                        anchors.centerIn: parent
                        name: "sparkles"
                        size: 12
                        color: Theme.accentHover
                    }
                }

                Label {
                    text: root.role === "user" ? "Você" : "DFDX047"
                    color: root.role === "user" ? Theme.textSecondary : Theme.textPrimary
                    font.pixelSize: 12
                    font.family: Theme.fontSans
                    font.weight: Font.DemiBold
                }

                Label {
                    visible: root.isStreaming
                    text: {
                        var secs = (app.liveElapsedMs / 1000.0).toFixed(1) + "s";
                        var tps = app.liveTokPerSec > 0 ? (" · " + app.liveTokPerSec.toFixed(1) + " tok/s") : "";
                        return "Gerando (" + secs + tps + ")";
                    }
                    color: Theme.accentHover
                    font.pixelSize: 11
                    font.family: Theme.fontMono
                    elide: Text.ElideRight
                    Layout.minimumWidth: 0
                }

                Label {
                    visible: !root.isStreaming && root.role === "assistant" && (root.tokPerSec > 0 || root.elapsedMs > 0)
                    text: {
                        var parts = [];
                        if (root.tokPerSec > 0) parts.push(root.tokPerSec.toFixed(1) + " tok/s");
                        if (root.completionTokens > 0) parts.push(root.completionTokens + " tok");
                        if (root.elapsedMs > 0) parts.push((root.elapsedMs / 1000.0).toFixed(1) + "s");
                        return parts.join(" · ");
                    }
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontMono
                    elide: Text.ElideRight
                    Layout.minimumWidth: 0
                    Layout.fillWidth: true
                }

                Label {
                    visible: !root.isStreaming && root.role === "assistant" && root.msgStatus === "interrupted"
                    text: "Interrompido pelo usuário"
                    color: Theme.warning
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    Layout.minimumWidth: 0
                }

                Item {
                    Layout.fillWidth: !( !root.isStreaming && root.role === "assistant" && (root.tokPerSec > 0 || root.elapsedMs > 0) )
                    Layout.minimumWidth: 0
                }

                // Clean Header Action Buttons (User messages only; assistant actions live in the Gemini-style footer bar)
                RowLayout {
                    visible: !root.isStreaming && root.role === "user"
                    spacing: 4

                    UiButton {
                        visible: root.content.length > 0
                        compact: true
                        variant: "ghost"
                        iconName: root.justCopied ? "check" : "copy"
                        iconSize: 13
                        text: root.bubbleWidth < 380 ? "" : (root.justCopied ? "Copiado" : "Copiar")
                        ToolTip.visible: hovered && root.bubbleWidth < 380
                        ToolTip.text: "Copiar"
                        onClicked: {
                            app.copyToClipboard(root.content);
                            root.justCopied = true;
                            copiedResetTimer.restart();
                        }
                    }

                    UiButton {
                        visible: root.role === "user" && !app.isGenerating
                        compact: true
                        variant: "ghost"
                        iconName: root.editing ? "close" : "edit"
                        iconSize: 13
                        text: root.bubbleWidth < 380 ? "" : (root.editing ? "Cancelar" : "Editar")
                        ToolTip.visible: hovered && root.bubbleWidth < 380
                        ToolTip.text: root.editing ? "Cancelar" : "Editar"
                        onClicked: {
                            editBox.text = root.content;
                            root.editing = !root.editing;
                        }
                    }
                }
            }

            // Attachments preview
            Flow {
                id: sentAttFlow
                visible: root.parsedAttachments.length > 0
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 8

                Repeater {
                    model: root.parsedAttachments
                    delegate: Rectangle {
                        id: sentAttChip
                        readonly property bool isMedia: modelData.kind === "image" || modelData.kind === "video"
                        readonly property bool isFolder: modelData.kind === "folder"
                        readonly property bool isContentMode: modelData.attachMode === "content"
                        width: Math.min(Math.max(150, sentAttFlow.width), isMedia ? 168 : 228)
                        height: 36
                        radius: Theme.radiusSm
                        color: Theme.bgSurface
                        border.color: isContentMode ? Theme.accentBorder : Theme.borderSubtle

                        HoverHandler { id: sentAttHover }
                        ToolTip.visible: sentAttHover.hovered && (modelData.path || "").length > 0
                        ToolTip.delay: 350
                        ToolTip.text: modelData.path || ""

                        RowLayout {
                            id: sentAttRow
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 6
                            AppIcon {
                                name: modelData.kind === "video" ? "video"
                                      : (modelData.kind === "image" ? "image"
                                         : (modelData.kind === "folder" ? "folder"
                                            : (modelData.isTextFile ? "file-text" : "box")))
                                size: Theme.iconXs
                                color: sentAttChip.isContentMode ? Theme.accentText : Theme.textSecondary
                            }
                            Label {
                                text: modelData.name || "anexo"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                visible: !sentAttChip.isMedia
                                Layout.preferredHeight: 18
                                Layout.preferredWidth: sentBadgeLbl.implicitWidth + 10
                                radius: 9
                                color: sentAttChip.isContentMode ? Theme.accentMuted : Theme.bgElevated
                                border.color: sentAttChip.isContentMode ? Theme.accentBorder : Theme.borderSubtle
                                Label {
                                    id: sentBadgeLbl
                                    anchors.centerIn: parent
                                    text: sentAttChip.isFolder ? "Pasta"
                                          : (sentAttChip.isContentMode ? "Conteúdo" : "Só caminho")
                                    color: sentAttChip.isContentMode ? Theme.accentText : Theme.textMuted
                                    font.pixelSize: 9
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }
                }
            }

            // Chronological Multi-Step Assistant Timeline (text / reasoning / tool cards in exact execution order)
            ColumnLayout {
                id: segmentsCol
                objectName: "messageSegmentsColumn"
                visible: root.useChronologicalSegments
                Layout.fillWidth: true
                width: root.innerWidth
                spacing: 10

                Repeater {
                    model: segmentsModel
                    delegate: Loader {
                        id: segLoader
                        required property int index
                        required property string segType
                        required property string segText
                        required property string toolCallId
                        required property int toolIndex
                        required property bool isStepActive
                        required property bool isIntermediate
                        required property bool isFinalAnswer
                        required property bool showDividerBefore

                        objectName: segType === "tool"
                                    ? ("segment_tool_" + toolCallId)
                                    : (segType === "reasoning"
                                       ? ("segment_reasoning_" + index)
                                       : (isFinalAnswer
                                          ? ("segment_final_text_" + index)
                                          : (isIntermediate
                                             ? ("segment_intermediate_text_" + index)
                                             : ("segment_text_" + index))))

                        Layout.fillWidth: true
                        width: root.innerWidth
                        Layout.topMargin: showDividerBefore ? 4 : (isIntermediate && index > 0 ? 2 : 0)
                        Layout.preferredHeight: item ? item.implicitHeight : 0

                        sourceComponent: {
                            if (segType === "reasoning") return segReasoningComp;
                            if (segType === "tool") return segToolComp;
                            return segTextComp;
                        }
                    }
                }
            }

            // Collapsible Thinking / Reasoning block (Legacy messages without segmentsJson, or initial waiting-for-first-token state)
            Rectangle {
                visible: !root.useChronologicalSegments && root.role === "assistant" && (root.reasoningContent.length > 0 || (root.isStreaming && root.content.length === 0))
                Layout.fillWidth: true
                implicitHeight: thinkCol.implicitHeight + 16
                radius: Theme.radiusSm
                color: Theme.bgSurface
                border.color: Theme.borderSubtle

                ColumnLayout {
                    id: thinkCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    spacing: 8

                    MouseArea {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 22
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.reasoningExpanded = !root.reasoningExpanded

                        RowLayout {
                            anchors.fill: parent
                            spacing: 8

                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 3.5
                                color: root.isStreaming && root.content.length === 0 ? Theme.accent : Theme.textMuted
                                Layout.alignment: Qt.AlignVCenter
                            }

                            Label {
                                text: root.isStreaming && root.content.length === 0
                                      ? ("Pensando..." + (root.reasoningContent.length > 0 ? (" (" + root.reasoningContent.length + " chars)") : ""))
                                      : ("Raciocínio (" + root.reasoningContent.length + " chars)")
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            AppIcon {
                                name: root.reasoningExpanded ? "chevron-down" : "chevron-right"
                                size: Theme.iconXs
                                color: Theme.textMuted
                            }
                        }
                    }

                    // Lazy-loaded only when expanded so large reasoning blocks consume 0 layout CPU while collapsed
                    Loader {
                        active: root.reasoningExpanded && root.reasoningContent.length > 0
                        visible: active
                        Layout.fillWidth: true
                        Layout.preferredHeight: item ? item.implicitHeight : 0

                        sourceComponent: TextEdit {
                            width: (parent && parent.width > 0) ? parent.width : Math.max(180, root.innerWidth - 16)
                            text: root.reasoningContent
                            textFormat: TextEdit.PlainText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontSans
                            wrapMode: TextEdit.Wrap
                            readOnly: true
                            selectByMouse: true
                            selectedTextColor: Theme.textPrimary
                            selectionColor: Theme.accentMuted
                        }
                    }
                }
            }

            // Tool Calls Timeline (Legacy messages without segmentsJson)
            ColumnLayout {
                visible: !root.useChronologicalSegments && root.role === "assistant" && root.regularToolCalls.length > 0
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.useChronologicalSegments ? [] : root.regularToolCalls
                    delegate: ToolCallCard {
                        Layout.fillWidth: true
                        toolId: modelData.id || ""
                        toolName: modelData.name || ""
                        argumentsJson: modelData.arguments || "{}"
                        status: modelData.status || "running"
                        summary: modelData.summary || ""
                        output: modelData.output || ""
                    }
                }
            }

            // Compact Artifact & Export Cards (Legacy messages without segmentsJson)
            ColumnLayout {
                visible: !root.useChronologicalSegments && root.role === "assistant" && root.artifactAndExportCards.length > 0
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: root.useChronologicalSegments ? [] : root.artifactAndExportCards
                    delegate: GlassSurface {
                        required property var modelData
                        readonly property bool isArtifact: modelData.cardType === "artifact"
                        readonly property bool isImgCard: root.isImageExportCard(modelData)
                        readonly property bool imgExists: isImgCard && nativeDialog.fileExists(modelData.filePath || "")
                        variant: "elevated"
                        accentBordered: isArtifact
                        Layout.fillWidth: true
                        implicitHeight: cardInnerCol.implicitHeight + 18
                        radius: Theme.radiusSm

                        ColumnLayout {
                            id: cardInnerCol
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            anchors.topMargin: 9
                            anchors.bottomMargin: 9
                            spacing: 8

                            // Strictly additive inline image preview (Claude/Gemini style)
                            Rectangle {
                                objectName: "inlineChatImagePreview"
                                visible: isImgCard
                                Layout.fillWidth: true
                                Layout.preferredHeight: imgExists ? 260 : 42
                                radius: Theme.radiusSm
                                color: Theme.bgCode
                                border.color: Theme.borderSubtle
                                border.width: 1
                                clip: true

                                Image {
                                    visible: imgExists
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    fillMode: Image.PreserveAspectFit
                                    source: imgExists ? ("file://" + modelData.filePath) : ""
                                    cache: false
                                    smooth: true
                                }
                                MouseArea {
                                    visible: imgExists
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.lightboxPath = modelData.filePath || "";
                                        root.lightboxTitle = modelData.title || modelData.fileName || "Imagem";
                                        imageLightboxPopup.open();
                                    }
                                }
                                Label {
                                    visible: !imgExists
                                    anchors.centerIn: parent
                                    text: "Imagem salva no servidor: " + (modelData.fileName || "")
                                    color: Theme.textMuted
                                    font.pixelSize: 11
                                }
                            }

                            RowLayout {
                                id: cardInnerRow
                                Layout.fillWidth: true
                                spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                radius: Theme.radiusXs
                                color: isArtifact ? Theme.accentMuted : Theme.infoMuted
                                border.color: isArtifact ? Theme.accentBorder : Theme.borderSubtle
                                AppIcon {
                                    anchors.centerIn: parent
                                    name: isArtifact ? ((modelData.kind === "markdown") ? "file-text" : "layers") : (isImgCard ? "image" : "file-text")
                                    size: Theme.iconSm
                                    color: isArtifact ? Theme.accentText : Theme.info
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Label {
                                        text: isArtifact ? (modelData.title || "Artefato") : (modelData.title || modelData.fileName || "Arquivo")
                                        color: Theme.textPrimary
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Rectangle {
                                        visible: isArtifact
                                        Layout.preferredHeight: 18
                                        Layout.preferredWidth: verTxt.implicitWidth + 12
                                        radius: 9
                                        color: Theme.accentMuted
                                        border.color: Theme.accentBorder
                                        Label {
                                            id: verTxt
                                            anchors.centerIn: parent
                                            text: "v" + (modelData.version || 1)
                                            color: Theme.accentText
                                            font.pixelSize: 10
                                            font.family: Theme.fontMono
                                            font.bold: true
                                        }
                                    }
                                }

                                Label {
                                    text: isArtifact
                                          ? ((modelData.kind || "code").toUpperCase()
                                             + (modelData.fileName ? (" · " + modelData.fileName)
                                                : (modelData.language ? (" · " + modelData.language) : "")))
                                          : ((modelData.format || "").toUpperCase() + (modelData.sizeText ? (" · " + modelData.sizeText) : ""))
                                    color: Theme.textMuted
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            UiButton {
                                visible: isArtifact
                                compact: true
                                variant: "accentOutline"
                                iconName: "eye"
                                text: "Abrir"
                                onClicked: {
                                    if (modelData.artifactId) {
                                        artifactManager.selectArtifact(modelData.artifactId, modelData.version || 0);
                                        root.openArtifactRequested(modelData.artifactId);
                                    }
                                }
                            }

                            UiButton {
                                objectName: "inlineImageSaveAsBtn"
                                visible: isImgCard && imgExists
                                compact: true
                                variant: "accentOutline"
                                iconName: "download"
                                text: "Salvar como..."
                                onClicked: nativeDialog.saveFileCopy(modelData.filePath || "", modelData.fileName || "imagem.png", "Salvar imagem como...")
                            }

                            UiButton {
                                visible: !isArtifact
                                compact: true
                                variant: "secondary"
                                iconName: "external-link"
                                text: "Abrir"
                                onClicked: artifactManager.openExportedPath(modelData.filePath || "")
                            }

                            UiButton {
                                visible: !isArtifact
                                compact: true
                                variant: "ghost"
                                iconName: "folder"
                                text: "Pasta"
                                onClicked: artifactManager.openExportedFolder(modelData.filePath || "")
                            }
                        }
                        }
                    }
                }
            }

            // Inline Edit Box for user message
            ColumnLayout {
                visible: root.editing
                Layout.fillWidth: true
                spacing: 8

                TextArea {
                    id: editBox
                    Layout.fillWidth: true
                    wrapMode: TextEdit.Wrap
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.family: Theme.fontSans
                    padding: 10
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: Theme.bgSurface
                        border.color: Theme.accent
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                    visible: !root.isStreaming && root.role === "assistant" && root.msgStatus === "interrupted"
                    text: "Interrompido pelo usuário"
                    color: Theme.warning
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }

                Item { Layout.fillWidth: true }
                    UiButton {
                        text: "Cancelar"
                        variant: "secondary"
                        compact: true
                        onClicked: root.editing = false
                    }
                    UiButton {
                        text: "Salvar e Reenviar"
                        variant: "primary"
                        compact: true
                        onClicked: {
                            root.editing = false;
                            app.editAndResend(root.msgId, editBox.text);
                        }
                    }
                }
            }

            // Rendered Content Segments (User messages & legacy assistant messages without segmentsJson)
            MarkdownBlocksView {
                visible: !root.useChronologicalSegments && !root.editing && root.content.length > 0
                Layout.fillWidth: true
                width: root.innerWidth
                availableWidth: root.innerWidth
                markdownText: root.useChronologicalSegments ? "" : root.content
                isStreaming: root.useChronologicalSegments ? false : root.isStreaming
                showPromoteButton: root.role === "assistant"
                onPromoteCodeRequested: function(language, code) {
                    var artId = artifactManager.promoteCodeBlock(language, code, "");
                    if (artId && artId.length > 0) {
                        root.openArtifactRequested(artId);
                    }
                }
            }

            // Web Sources Chips
            Flow {
                visible: root.parsedSources.length > 0
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 6

                Repeater {
                    model: root.parsedSources
                    delegate: Button {
                        id: srcChip
                        height: 26
                        leftPadding: 9
                        rightPadding: 9
                        hoverEnabled: true
                        onClicked: app.openUrl(modelData.url)
                        contentItem: RowLayout {
                            spacing: 5
                            AppIcon { name: "link"; size: 12; color: Theme.info }
                            Label {
                                text: modelData.title || modelData.url
                                color: Theme.info
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.maximumWidth: Math.max(120, Math.min(380, root.innerWidth - 44))
                            }
                        }
                        background: Rectangle {
                            radius: 13
                            color: srcChip.hovered ? Theme.bgHover : Theme.bgSurface
                            border.color: Theme.borderSubtle
                        }
                    }
                }
            }

            // Gemini-style Footer Action Bar (only on completed assistant messages, smoothly fades in)
            RowLayout {
                id: geminiActionBar
                objectName: "geminiMessageActionBar"
                visible: root.showGeminiFooterBar
                opacity: root.showGeminiFooterBar ? 1.0 : 0.0
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 4

                Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

                // 1. Copiar Markdown limpo
                UiButton {
                    id: footerCopyBtn
                    objectName: "msgActionCopyBtn"
                    compact: true
                    variant: root.justCopied ? "accentOutline" : "ghost"
                    iconName: root.justCopied ? "check" : "copy"
                    iconSize: 14
                    text: root.justCopied ? "Copiado" : ""
                    ToolTip.visible: hovered
                    ToolTip.delay: 250
                    ToolTip.text: root.justCopied ? "Markdown copiado!" : "Copiar resposta (Markdown)"
                    onClicked: {
                        app.copyToClipboard(root.cleanMessageMarkdown());
                        root.justCopied = true;
                        copiedResetTimer.restart();
                    }
                }

                // 2. Ouvir em voz alta (TTS 100% CPU, 0 VRAM)
                UiButton {
                    id: footerSpeakBtn
                    objectName: "msgActionSpeakBtn"
                    compact: true
                    variant: root.isSpeakingThis ? "accentOutline" : "ghost"
                    iconName: root.isSpeakingThis ? "stop" : "volume-2"
                    iconSize: 14
                    text: root.isSpeakingThis ? "Parar" : ""
                    ToolTip.visible: hovered
                    ToolTip.delay: 250
                    ToolTip.text: root.isSpeakingThis
                                  ? "Parar leitura em voz alta"
                                  : ("Ouvir em voz alta (" + (speechController ? speechController.backendName : "TTS offline") + ")")
                    onClicked: {
                        if (speechController) {
                            speechController.toggleSpeak(root.msgId, root.cleanMessageMarkdown());
                        }
                    }
                }

                // 3. Ramificar em nova conversa (Branch / Fork no SQLite)
                UiButton {
                    id: footerBranchBtn
                    objectName: "msgActionBranchBtn"
                    compact: true
                    variant: "ghost"
                    iconName: "git-branch"
                    iconSize: 14
                    text: ""
                    enabled: !app.isGenerating && root.msgId > 0
                    ToolTip.visible: hovered
                    ToolTip.delay: 250
                    ToolTip.text: "Ramificar em nova conversa a partir daqui"
                    onClicked: app.branchChatFromMessage(root.msgId)
                }

                // 4. Exportar para documento (Menu compacto: .md, .pdf, .docx, .html, .txt)
                UiButton {
                    id: footerExportBtn
                    objectName: "msgActionExportBtn"
                    compact: true
                    variant: exportDocMenu.opened ? "accentOutline" : "ghost"
                    iconName: "file-down"
                    iconSize: 14
                    text: ""
                    enabled: root.msgId > 0
                    ToolTip.visible: hovered && !exportDocMenu.opened
                    ToolTip.delay: 250
                    ToolTip.text: "Exportar para documento (.md, .pdf, .docx, .html, .txt)"
                    onClicked: {
                        var ov = Overlay.overlay;
                        if (ov) {
                            var p = footerExportBtn.mapToItem(ov, 0, -exportDocMenu.implicitHeight - 6);
                            if (p.y < 12) p = footerExportBtn.mapToItem(ov, 0, footerExportBtn.height + 6);
                            exportDocMenu.x = Math.max(12, Math.min(p.x, ov.width - exportDocMenu.width - 12));
                            exportDocMenu.y = Math.max(12, Math.min(p.y, ov.height - exportDocMenu.implicitHeight - 12));
                        }
                        exportDocMenu.open();
                    }
                }

                // 5. Compartilhar (HTML rico, texto simples, cartão HTML, conversa até aqui)
                UiButton {
                    id: footerShareBtn
                    objectName: "msgActionShareBtn"
                    compact: true
                    variant: shareMsgMenu.opened ? "accentOutline" : "ghost"
                    iconName: "share-2"
                    iconSize: 14
                    text: ""
                    enabled: root.msgId > 0
                    ToolTip.visible: hovered && !shareMsgMenu.opened
                    ToolTip.delay: 250
                    ToolTip.text: "Compartilhar / Mais opções de cópia"
                    onClicked: {
                        var ov = Overlay.overlay;
                        if (ov) {
                            var p = footerShareBtn.mapToItem(ov, 0, -shareMsgMenu.implicitHeight - 6);
                            if (p.y < 12) p = footerShareBtn.mapToItem(ov, 0, footerShareBtn.height + 6);
                            shareMsgMenu.x = Math.max(12, Math.min(p.x, ov.width - shareMsgMenu.width - 12));
                            shareMsgMenu.y = Math.max(12, Math.min(p.y, ov.height - shareMsgMenu.implicitHeight - 12));
                        }
                        shareMsgMenu.open();
                    }
                }

                // 6. Regenerar (harmoniously integrated when last assistant message)
                UiButton {
                    id: footerRegenBtn
                    objectName: "msgActionRegenerateBtn"
                    visible: root.isLastMessage && !app.isGenerating
                    compact: true
                    variant: "ghost"
                    iconName: "rotate-ccw"
                    iconSize: 14
                    text: ""
                    ToolTip.visible: hovered
                    ToolTip.delay: 250
                    ToolTip.text: "Regenerar resposta"
                    onClicked: app.regenerateLast()
                }

                Item { Layout.fillWidth: true }
            }
        }
    }

    // Export Document Popover Menu
    Popup {
        id: exportDocMenu
        objectName: "msgExportDocPopup"
        parent: Overlay.overlay
        width: 224
        padding: 6
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        contentItem: ColumnLayout {
            spacing: 2

            Label {
                text: "Exportar resposta como"
                color: Theme.textMuted
                font.pixelSize: 10
                font.weight: Font.DemiBold
                leftPadding: 8
                topPadding: 4
                bottomPadding: 4
            }

            Repeater {
                model: [
                    { fmt: "md",   label: "Markdown (.md)",          icon: "file-text" },
                    { fmt: "pdf",  label: "Documento PDF (.pdf)",    icon: "file-down" },
                    { fmt: "docx", label: "Word (.docx)",            icon: "file-text" },
                    { fmt: "html", label: "HTML estilizado (.html)", icon: "code" },
                    { fmt: "txt",  label: "Texto puro (.txt)",       icon: "file-text" }
                ]
                delegate: Button {
                    id: expOptBtn
                    Layout.fillWidth: true
                    Layout.preferredHeight: 31
                    hoverEnabled: true
                    onClicked: {
                        exportDocMenu.close();
                        app.exportMessageToDocument(root.msgId, modelData.fmt);
                    }
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: expOptBtn.hovered ? Theme.bgHover : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        AppIcon { name: modelData.icon; size: 13; color: expOptBtn.hovered ? Theme.accentText : Theme.textSecondary }
                        Label {
                            text: modelData.label
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    // Share & Rich Copy Popover Menu
    Popup {
        id: shareMsgMenu
        objectName: "msgShareMenuPopup"
        parent: Overlay.overlay
        width: 264
        padding: 6
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        contentItem: ColumnLayout {
            spacing: 2

            Label {
                text: "Compartilhar e copiar"
                color: Theme.textMuted
                font.pixelSize: 10
                font.weight: Font.DemiBold
                leftPadding: 8
                topPadding: 4
                bottomPadding: 4
            }

            Button {
                id: shRichBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    shareMsgMenu.close();
                    app.copyRichHtmlToClipboard(root.cleanMessageMarkdown());
                }
                background: Rectangle { radius: Theme.radiusSm; color: shRichBtn.hovered ? Theme.bgHover : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "copy"; size: 13; color: shRichBtn.hovered ? Theme.accentText : Theme.textSecondary }
                    Label { text: "Copiar com formatação rica (HTML)"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                }
            }

            Button {
                id: shPlainBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    shareMsgMenu.close();
                    app.copyPlainTextToClipboard(root.cleanMessageMarkdown());
                }
                background: Rectangle { radius: Theme.radiusSm; color: shPlainBtn.hovered ? Theme.bgHover : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "file-text"; size: 13; color: shPlainBtn.hovered ? Theme.accentText : Theme.textSecondary }
                    Label { text: "Copiar texto simples (sem Markdown)"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle; Layout.topMargin: 2; Layout.bottomMargin: 2 }

            Button {
                id: shCardBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    shareMsgMenu.close();
                    app.exportShareableCardHtml(root.msgId);
                }
                background: Rectangle { radius: Theme.radiusSm; color: shCardBtn.hovered ? Theme.bgHover : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "share-2"; size: 13; color: shCardBtn.hovered ? Theme.accentText : Theme.textSecondary }
                    Label { text: "Exportar cartão HTML compartilhável"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                }
            }

            Button {
                id: shConvMdBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    shareMsgMenu.close();
                    app.exportConversationUntilMessage(root.msgId, "md");
                }
                background: Rectangle { radius: Theme.radiusSm; color: shConvMdBtn.hovered ? Theme.bgHover : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "file-down"; size: 13; color: shConvMdBtn.hovered ? Theme.accentText : Theme.textSecondary }
                    Label { text: "Exportar conversa até aqui (.md)"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                }
            }

            Button {
                id: shConvHtmlBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    shareMsgMenu.close();
                    app.exportConversationUntilMessage(root.msgId, "html");
                }
                background: Rectangle { radius: Theme.radiusSm; color: shConvHtmlBtn.hovered ? Theme.bgHover : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "external-link"; size: 13; color: shConvHtmlBtn.hovered ? Theme.accentText : Theme.textSecondary }
                    Label { text: "Exportar conversa até aqui (.html)"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                }
            }
        }
    }

    Component {
        id: segReasoningComp
        Rectangle {
            id: segReasonRect
            width: (parent && parent.width > 0) ? parent.width : root.innerWidth
            implicitHeight: segReasonCol.implicitHeight + 16
            radius: Theme.radiusSm
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            property bool expanded: false
            readonly property string reasonText: parent ? parent.segText : ""
            readonly property bool stepActive: parent ? parent.isStepActive : false

            ColumnLayout {
                id: segReasonCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 8
                spacing: 8

                MouseArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 22
                    cursorShape: Qt.PointingHandCursor
                    onClicked: segReasonRect.expanded = !segReasonRect.expanded

                    RowLayout {
                        anchors.fill: parent
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 7
                            Layout.preferredHeight: 7
                            radius: 3.5
                            color: segReasonRect.stepActive ? Theme.accent : Theme.textMuted
                            Layout.alignment: Qt.AlignVCenter
                        }

                        Label {
                            text: segReasonRect.stepActive
                                  ? ("Pensando..." + (segReasonRect.reasonText.length > 0 ? (" (" + segReasonRect.reasonText.length + " chars)") : ""))
                                  : ("Raciocínio (" + segReasonRect.reasonText.length + " chars)")
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        AppIcon {
                            name: segReasonRect.expanded ? "chevron-down" : "chevron-right"
                            size: Theme.iconXs
                            color: Theme.textMuted
                        }
                    }
                }

                // Lazy-loaded only when expanded (0 layout CPU while collapsed)
                Loader {
                    active: segReasonRect.expanded && segReasonRect.reasonText.length > 0
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredHeight: item ? item.implicitHeight : 0

                    sourceComponent: TextEdit {
                        width: (parent && parent.width > 0) ? parent.width : Math.max(180, root.innerWidth - 16)
                        text: segReasonRect.reasonText
                        textFormat: TextEdit.PlainText
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontSans
                        wrapMode: TextEdit.Wrap
                        readOnly: true
                        selectByMouse: true
                        selectedTextColor: Theme.textPrimary
                        selectionColor: Theme.accentMuted
                    }
                }
            }
        }
    }

    Component {
        id: segToolComp
        Item {
            id: segToolWrap
            width: (parent && parent.width > 0) ? parent.width : root.innerWidth
            implicitHeight: segToolCardLoader.active
                            ? (segToolCardLoader.item ? segToolCardLoader.item.implicitHeight : 0)
                            : (segArtCardLoader.item ? segArtCardLoader.item.implicitHeight : 0)

            readonly property string tcId: parent ? parent.toolCallId : ""
            readonly property int tcIdx: parent ? parent.toolIndex : -1
            readonly property var tc: root.findToolCall(tcId, tcIdx)
            readonly property string cardType: (tc && tc.meta && tc.meta.cardType) ? tc.meta.cardType : ""
            readonly property bool isArtifactOrExportDone: (cardType === "artifact" || cardType === "export") && tc && tc.status === "done"

            Loader {
                id: segToolCardLoader
                active: !segToolWrap.isArtifactOrExportDone
                visible: active
                anchors.left: parent.left
                anchors.right: parent.right
                sourceComponent: ToolCallCard {
                    toolId: (segToolWrap.tc && segToolWrap.tc.id) ? segToolWrap.tc.id : segToolWrap.tcId
                    toolName: (segToolWrap.tc && segToolWrap.tc.name) ? segToolWrap.tc.name : "tool"
                    argumentsJson: (segToolWrap.tc && segToolWrap.tc.arguments) ? segToolWrap.tc.arguments : "{}"
                    status: (segToolWrap.tc && segToolWrap.tc.status) ? segToolWrap.tc.status : "running"
                    summary: (segToolWrap.tc && segToolWrap.tc.summary) ? segToolWrap.tc.summary : ""
                    output: (segToolWrap.tc && segToolWrap.tc.output) ? segToolWrap.tc.output : ""
                }
            }

            Loader {
                id: segArtCardLoader
                active: segToolWrap.isArtifactOrExportDone
                visible: active
                anchors.left: parent.left
                anchors.right: parent.right
                sourceComponent: GlassSurface {
                    readonly property var cardMeta: (segToolWrap.tc && segToolWrap.tc.meta) ? segToolWrap.tc.meta : ({})
                    readonly property bool isArtifact: cardMeta.cardType === "artifact"
                    readonly property bool isImgCard: root.isImageExportCard(cardMeta)
                    readonly property bool imgExists: isImgCard && nativeDialog.fileExists(cardMeta.filePath || "")
                    variant: "elevated"
                    accentBordered: isArtifact
                    implicitHeight: segArtCol.implicitHeight + 18
                    radius: Theme.radiusSm

                    ColumnLayout {
                        id: segArtCol
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        anchors.topMargin: 9
                        anchors.bottomMargin: 9
                        spacing: 8

                        Rectangle {
                            objectName: "inlineSegChatImagePreview"
                            visible: isImgCard
                            Layout.fillWidth: true
                            Layout.preferredHeight: imgExists ? 260 : 42
                            radius: Theme.radiusSm
                            color: Theme.bgCode
                            border.color: Theme.borderSubtle
                            border.width: 1
                            clip: true

                            Image {
                                visible: imgExists
                                anchors.fill: parent
                                anchors.margins: 4
                                fillMode: Image.PreserveAspectFit
                                source: imgExists ? ("file://" + cardMeta.filePath) : ""
                                cache: false
                                smooth: true
                            }
                            MouseArea {
                                visible: imgExists
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.lightboxPath = cardMeta.filePath || "";
                                    root.lightboxTitle = cardMeta.title || cardMeta.fileName || "Imagem";
                                    imageLightboxPopup.open();
                                }
                            }
                            Label {
                                visible: !imgExists
                                anchors.centerIn: parent
                                text: "Imagem salva no servidor: " + (cardMeta.fileName || "")
                                color: Theme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        RowLayout {
                            id: segArtRow
                            Layout.fillWidth: true
                            spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: Theme.radiusXs
                            color: isArtifact ? Theme.accentMuted : Theme.infoMuted
                            border.color: isArtifact ? Theme.accentBorder : Theme.borderSubtle
                            AppIcon {
                                anchors.centerIn: parent
                                name: isArtifact ? ((cardMeta.kind === "markdown") ? "file-text" : "layers") : (isImgCard ? "image" : "file-text")
                                size: Theme.iconSm
                                color: isArtifact ? Theme.accentText : Theme.info
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Label {
                                    text: isArtifact ? (cardMeta.title || "Artefato") : (cardMeta.title || cardMeta.fileName || "Arquivo")
                                    color: Theme.textPrimary
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Rectangle {
                                    visible: isArtifact
                                    Layout.preferredHeight: 18
                                    Layout.preferredWidth: segVerTxt.implicitWidth + 12
                                    radius: 9
                                    color: Theme.accentMuted
                                    border.color: Theme.accentBorder
                                    Label {
                                        id: segVerTxt
                                        anchors.centerIn: parent
                                        text: "v" + (cardMeta.version || 1)
                                        color: Theme.accentText
                                        font.pixelSize: 10
                                        font.family: Theme.fontMono
                                        font.bold: true
                                    }
                                }
                            }

                            Label {
                                text: isArtifact
                                      ? ((cardMeta.kind || "code").toUpperCase()
                                         + (cardMeta.fileName ? (" · " + cardMeta.fileName)
                                            : (cardMeta.language ? (" · " + cardMeta.language) : "")))
                                      : ((cardMeta.format || "").toUpperCase() + (cardMeta.sizeText ? (" · " + cardMeta.sizeText) : ""))
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontMono
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        UiButton {
                            visible: isArtifact
                            compact: true
                            variant: "accentOutline"
                            iconName: "eye"
                            text: "Abrir"
                            onClicked: {
                                if (cardMeta.artifactId) {
                                    artifactManager.selectArtifact(cardMeta.artifactId, cardMeta.version || 0);
                                    root.openArtifactRequested(cardMeta.artifactId);
                                }
                            }
                        }

                        UiButton {
                            objectName: "inlineSegImageSaveAsBtn"
                            visible: isImgCard && imgExists
                            compact: true
                            variant: "accentOutline"
                            iconName: "download"
                            text: "Salvar como..."
                            onClicked: nativeDialog.saveFileCopy(cardMeta.filePath || "", cardMeta.fileName || "imagem.png", "Salvar imagem como...")
                        }

                        UiButton {
                            visible: !isArtifact
                            compact: true
                            variant: "secondary"
                            iconName: "external-link"
                            text: "Abrir"
                            onClicked: artifactManager.openExportedPath(cardMeta.filePath || "")
                        }

                        UiButton {
                            visible: !isArtifact
                            compact: true
                            variant: "ghost"
                            iconName: "folder"
                            text: "Pasta"
                            onClicked: artifactManager.openExportedFolder(cardMeta.filePath || "")
                        }
                    }
                    }
                }
            }
        }
    }

    Component {
        id: segTextComp
        ColumnLayout {
            id: segTextCol
            width: (parent && parent.width > 0) ? parent.width : root.innerWidth
            spacing: 0
            readonly property bool isInt: parent ? parent.isIntermediate : false
            readonly property bool isFinal: parent ? parent.isFinalAnswer : false
            readonly property bool showDiv: parent ? parent.showDividerBefore : false
            readonly property bool stepActive: parent ? parent.isStepActive : false
            readonly property string txt: parent ? parent.segText : ""

            // Clean separation divider between tool execution steps and final answer
            Rectangle {
                visible: segTextCol.showDiv
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: 4
                Layout.bottomMargin: 12
                color: Theme.borderSubtle
                opacity: 0.72
            }

            MarkdownBlocksView {
                objectName: segTextCol.isFinal
                            ? "finalAnswerMarkdownView"
                            : (segTextCol.isInt ? "intermediateStepMarkdownView" : "standardMarkdownView")
                Layout.fillWidth: true
                width: segTextCol.width > 0 ? segTextCol.width : root.innerWidth
                availableWidth: segTextCol.width > 0 ? segTextCol.width : root.innerWidth
                Layout.topMargin: segTextCol.isInt ? 2 : 0
                Layout.bottomMargin: segTextCol.isInt ? 2 : 0
                markdownText: segTextCol.txt
                isStreaming: segTextCol.stepActive
                textColor: segTextCol.isInt
                           ? Theme.mixColor(Theme.textPrimary, Theme.textSecondary, 0.65)
                           : Theme.textPrimary
                baseFontSize: segTextCol.isInt ? 13 : 14
                showPromoteButton: root.role === "assistant"
                onPromoteCodeRequested: function(language, code) {
                    var artId = artifactManager.promoteCodeBlock(language, code, "");
                    if (artId && artId.length > 0) {
                        root.openArtifactRequested(artId);
                    }
                }
            }
        }
    }

    // Fullscreen Lightbox Popup for inline chat images
    Popup {
        id: imageLightboxPopup
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: parent ? Math.min(parent.width - 48, 1120) : 960
        height: parent ? Math.min(parent.height - 48, 760) : 640
        modal: true
        padding: 14
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        contentItem: ColumnLayout {
            spacing: 10
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                AppIcon { name: "image"; size: Theme.iconSm; color: Theme.accentText }
                Label {
                    text: root.lightboxTitle
                    color: Theme.textPrimary; font.pixelSize: 14; font.weight: Font.DemiBold
                    elide: Text.ElideRight; Layout.fillWidth: true
                }
                UiButton {
                    compact: true; variant: "accentOutline"; iconName: "download"; text: "Salvar como..."
                    onClicked: nativeDialog.saveFileCopy(root.lightboxPath, nativeDialog.fileNameOf(root.lightboxPath), "Salvar imagem como...")
                }
                UiButton {
                    compact: true; variant: "ghost"; iconName: "close"; text: "Fechar"
                    onClicked: imageLightboxPopup.close()
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                radius: Theme.radiusSm; color: Theme.bgCode; border.color: Theme.borderSubtle; border.width: 1; clip: true
                Image {
                    anchors.fill: parent; anchors.margins: 8
                    fillMode: Image.PreserveAspectFit
                    source: root.lightboxPath.length > 0 ? ("file://" + root.lightboxPath) : ""
                    cache: false; smooth: true
                }
            }
        }
    }
}
