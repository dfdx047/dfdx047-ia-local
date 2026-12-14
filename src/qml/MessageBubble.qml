import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    width: ListView.view ? ListView.view.width : 800
    height: container.implicitHeight + 12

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
        width: Math.min(parent.width - 32, 880)
        anchors.horizontalCenter: parent.horizontalCenter
        implicitHeight: col.implicitHeight + 20
        radius: Theme.radiusMd
        color: root.role === "user" ? Theme.bgUserBubble : "transparent"
        border.color: root.role === "user" ? Theme.borderSubtle : "transparent"

        ColumnLayout {
            id: col
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            spacing: 8

            // Header Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: root.role === "user" ? "Você" : "DFDX047"
                    color: root.role === "user" ? Theme.textSecondary : Theme.accent
                    font.pixelSize: 12
                    font.bold: true
                }

                Label {
                    visible: root.isStreaming
                    text: {
                        var secs = (app.liveElapsedMs / 1000.0).toFixed(1) + "s";
                        var tps = app.liveTokPerSec > 0 ? (" · " + app.liveTokPerSec.toFixed(1) + " tok/s") : "";
                        return "Gerando (" + secs + tps + ")";
                    }
                    color: Theme.textMuted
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
                }

                Item { Layout.fillWidth: true }

                // Action buttons on hover/complete
                RowLayout {
                    visible: !root.isStreaming
                    spacing: 4

                    ToolButton {
                        visible: root.content.length > 0
                        Layout.preferredHeight: 24
                        onClicked: app.copyToClipboard(root.content)
                        contentItem: Label {
                            text: "Copiar"
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? Theme.bgHover : "transparent"
                        }
                    }

                    ToolButton {
                        visible: root.role === "user" && !app.isGenerating
                        Layout.preferredHeight: 24
                        onClicked: {
                            editBox.text = root.content;
                            root.editing = !root.editing;
                        }
                        contentItem: Label {
                            text: root.editing ? "Cancelar" : "Editar"
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? Theme.bgHover : "transparent"
                        }
                    }

                    ToolButton {
                        visible: root.role === "assistant" && ListView.view && index === (ListView.view.count - 1) && !app.isGenerating
                        Layout.preferredHeight: 24
                        onClicked: app.regenerateLast()
                        contentItem: Label {
                            text: "Regenerar"
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? Theme.bgHover : "transparent"
                        }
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
                        width: 140
                        height: 38
                        radius: Theme.radiusSm
                        color: Theme.bgSurface
                        border.color: Theme.borderSubtle
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 6
                            spacing: 6
                            OutlineIcon {
                                name: modelData.kind === "video" ? "video" : "image"
                                size: 14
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
                implicitHeight: thinkCol.implicitHeight + 14
                radius: Theme.radiusSm
                color: Theme.bgSurface
                border.color: Theme.borderSubtle

                ColumnLayout {
                    id: thinkCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 7
                    spacing: 6

                    MouseArea {
                        Layout.fillWidth: true
                        height: 22
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.reasoningExpanded = !root.reasoningExpanded

                        RowLayout {
                            anchors.fill: parent
                            spacing: 8

                            Rectangle {
                                width: 8; height: 8; radius: 4
                                color: root.isStreaming && root.content.length === 0 ? Theme.accent : Theme.textMuted
                                SequentialAnimation on opacity {
                                    running: root.isStreaming && root.content.length === 0
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 0.25; duration: 550 }
                                    NumberAnimation { to: 1.0; duration: 550 }
                                }
                            }

                            Label {
                                text: root.isStreaming && root.content.length === 0
                                      ? "Pensando..."
                                      : ("Raciocínio (" + root.reasoningContent.length + " chars)")
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                Layout.fillWidth: true
                            }

                            Label {
                                text: root.reasoningExpanded ? "▾" : "▸"
                                color: Theme.textMuted
                                font.pixelSize: 12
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
                spacing: 6

                TextArea {
                    id: editBox
                    Layout.fillWidth: true
                    wrapMode: TextEdit.Wrap
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: Theme.bgSurface
                        border.color: Theme.borderFocus
                    }
                }
                RowLayout {
                    Item { Layout.fillWidth: true }
                    Button {
                        text: "Salvar e Reenviar"
                        onClicked: {
                            root.editing = false
                            app.editAndResend(root.msgId, editBox.text)
                        }
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }
            }

            // Rendered Content Segments (Prose Markdown + Code Blocks)
            ColumnLayout {
                visible: !root.editing && root.content.length > 0
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: root.contentSegments
                    delegate: Loader {
                        Layout.fillWidth: true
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
                        height: 24
                        onClicked: app.openUrl(modelData.url)
                        contentItem: RowLayout {
                            spacing: 5
                            OutlineIcon { name: "link"; size: 12 }
                            Label {
                                text: modelData.title || modelData.url
                                color: Theme.info
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                        background: Rectangle {
                            radius: 12
                            color: parent.hovered ? Theme.bgHover : Theme.bgSurface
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
            width: parent ? parent.width : 600
            implicitHeight: codeCol.implicitHeight + 12
            radius: Theme.radiusSm
            color: Theme.bgCode
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: codeCol
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: segLang
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        height: 22
                        onClicked: app.copyToClipboard(segText)
                        contentItem: Label {
                            text: "Copiar código"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? Theme.bgHover : Theme.bgElevated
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
