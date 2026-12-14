import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    width: ListView.view ? ListView.view.width : 800
    height: container.implicitHeight + 8

    property var msgId: 0
    property string role: "assistant"
    property string content: ""
    property string reasoningContent: ""
    property string attachmentsJson: "[]"
    property string toolCallsJson: "[]"
    property string sourcesJson: "[]"
    property int promptTokens: 0
    property int completionTokens: 0
    property real tokPerSec: 0
    property var elapsedMs: 0
    property bool isStreaming: false

    property bool reasoningExpanded: isStreaming && reasoningContent.length > 0 && content.length === 0
    property bool editing: false
    property bool justCopied: false

    Timer {
        id: copiedResetTimer
        interval: 1500
        onTriggered: root.justCopied = false
    }

    // Split content into alternating prose / fenced code segments
    readonly property var contentSegments: {
        var txt = root.content || "";
        if (txt.length === 0) return [];
        var segments = [];
        var re = /```([a-zA-Z0-9_+-]*)\n([\s\S]*?)```/g;
        var lastIdx = 0;
        var m;
        while ((m = re.exec(txt)) !== null) {
            if (m.index > lastIdx) {
                var prose = txt.slice(lastIdx, m.index).trim();
                if (prose.length > 0) segments.push({ isCode: false, lang: "", text: prose });
            }
            segments.push({ isCode: true, lang: m[1] || "code", text: m[2].replace(/\n$/, "") });
            lastIdx = re.lastIndex;
        }
        if (lastIdx < txt.length) {
            var tail = txt.slice(lastIdx).trim();
            if (tail.length > 0) segments.push({ isCode: false, lang: "", text: tail });
        }
        return segments;
    }

    readonly property var parsedAttachments: {
        try { return JSON.parse(root.attachmentsJson || "[]"); } catch (e) { return []; }
    }
    readonly property var parsedToolCalls: {
        try { return JSON.parse(root.toolCallsJson || "[]"); } catch (e) { return []; }
    }
    readonly property var parsedSources: {
        try { return JSON.parse(root.sourcesJson || "[]"); } catch (e) { return []; }
    }

    Rectangle {
        id: container
        width: Math.min(parent.width - 40, 840)
        anchors.horizontalCenter: parent.horizontalCenter
        implicitHeight: col.implicitHeight + 24
        radius: Theme.radiusMd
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
                }

                Item { Layout.fillWidth: true }

                // Clean Action Buttons
                RowLayout {
                    visible: !root.isStreaming
                    spacing: 4

                    UiButton {
                        visible: root.content.length > 0
                        compact: true
                        variant: "ghost"
                        iconName: root.justCopied ? "check" : "copy"
                        iconSize: 13
                        text: root.justCopied ? "Copiado" : "Copiar"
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
                        text: root.editing ? "Cancelar" : "Editar"
                        onClicked: {
                            editBox.text = root.content;
                            root.editing = !root.editing;
                        }
                    }

                    UiButton {
                        visible: root.role === "assistant" && ListView.view && index === (ListView.view.count - 1) && !app.isGenerating
                        compact: true
                        variant: "ghost"
                        iconName: "rotate-ccw"
                        iconSize: 13
                        text: "Regenerar"
                        onClicked: app.regenerateLast()
                    }
                }
            }

            // Attachments preview
            Flow {
                visible: root.parsedAttachments.length > 0
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: root.parsedAttachments
                    delegate: Rectangle {
                        width: 160
                        height: 36
                        radius: Theme.radiusSm
                        color: Theme.bgSurface
                        border.color: Theme.borderSubtle
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 6
                            AppIcon {
                                name: modelData.kind === "video" ? "video" : "image"
                                size: Theme.iconXs
                                color: Theme.textSecondary
                            }
                            Label {
                                text: modelData.name || "anexo"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            // Collapsible Thinking / Reasoning block
            Rectangle {
                visible: root.role === "assistant" && (root.reasoningContent.length > 0 || (root.isStreaming && root.content.length === 0))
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
                                      ? "Pensando..."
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

                    TextEdit {
                        visible: root.reasoningExpanded && root.reasoningContent.length > 0
                        Layout.fillWidth: true
                        text: root.reasoningContent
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

            // Tool Calls Timeline
            ColumnLayout {
                visible: root.role === "assistant" && root.parsedToolCalls.length > 0
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.parsedToolCalls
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

            // Rendered Content Segments (Prose Markdown + Code Blocks)
            ColumnLayout {
                visible: !root.editing && root.content.length > 0
                Layout.fillWidth: true
                spacing: 10

                Repeater {
                    model: root.contentSegments
                    delegate: Loader {
                        Layout.fillWidth: true
                        Layout.preferredHeight: item ? item.implicitHeight : 0
                        sourceComponent: modelData.isCode ? codeBlockComp : proseComp
                        property string segText: modelData.text
                        property string segLang: modelData.lang
                    }
                }
            }

            // Web Sources Chips
            Flow {
                visible: root.parsedSources.length > 0
                Layout.fillWidth: true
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
                                Layout.maximumWidth: 260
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
        }
    }

    Component {
        id: proseComp
        TextEdit {
            width: parent ? parent.width : 600
            text: segText
            textFormat: TextEdit.MarkdownText
            color: Theme.textPrimary
            font.pixelSize: 14
            font.family: Theme.fontSans
            wrapMode: TextEdit.Wrap
            readOnly: true
            selectByMouse: true
            selectedTextColor: Theme.textPrimary
            selectionColor: Theme.accentMuted
            onLinkActivated: function(link) { app.openUrl(link) }
        }
    }

    Component {
        id: codeBlockComp
        Rectangle {
            id: codeCard
            width: parent ? parent.width : 600
            implicitHeight: codeCol.implicitHeight + 18
            radius: Theme.radiusSm
            color: Theme.bgCode
            border.color: Theme.borderSubtle

            property bool codeCopied: false
            Timer {
                id: codeCopyTimer
                interval: 1500
                onTriggered: codeCard.codeCopied = false
            }

            ColumnLayout {
                id: codeCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 9
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: segLang
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                    }
                    Item { Layout.fillWidth: true }
                    UiButton {
                        compact: true
                        variant: "ghost"
                        iconName: codeCard.codeCopied ? "check" : "copy"
                        iconSize: 12
                        text: codeCard.codeCopied ? "Copiado" : "Copiar"
                        onClicked: {
                            app.copyToClipboard(segText);
                            codeCard.codeCopied = true;
                            codeCopyTimer.restart();
                        }
                    }
                }

                TextEdit {
                    Layout.fillWidth: true
                    text: segText
                    color: "#E2E8F0"
                    font.pixelSize: 12
                    font.family: Theme.fontMono
                    wrapMode: TextEdit.WrapAnywhere
                    readOnly: true
                    selectByMouse: true
                    selectedTextColor: Theme.textPrimary
                    selectionColor: Theme.accentMuted
                }
            }
        }
    }
}
