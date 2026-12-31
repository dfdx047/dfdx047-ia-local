// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    property string markdownText: ""
    property bool showPromoteButton: true
    property bool isStreaming: false
    property bool documentStyle: false
    property string baseDir: ""
    property color textColor: Theme.textPrimary
    property int baseFontSize: 14
    property real availableWidth: 600
    readonly property real effectiveWidth: width > 0 ? width : Math.max(200, availableWidth)

    signal promoteCodeRequested(string language, string code)
    signal localMarkdownLinkActivated(string relativePath)

    function handleLinkClick(link) {
        var s = String(link || "").trim();
        if (s.length === 0) return;
        if (/^https?:\/\//i.test(s) || /^mailto:/i.test(s)) {
            app.openUrl(s);
            return;
        }
        var noHash = s.split("#")[0];
        if (/\.(md|markdown|mdx)$/i.test(noHash)) {
            root.localMarkdownLinkActivated(s);
            return;
        }
        app.openUrl(s);
    }

    spacing: 0

    // Incremental rendering state: closed blocks are appended once to blocksModel
    // (never destroying/recreating prior delegates), while the active tail during streaming
    // renders in a single lightweight plain TextEdit.
    property int _committedLen: 0
    property string _committedPrefix: ""
    property string _lastSrc: ""
    property bool _wasStreaming: false
    property string streamingTailText: ""
    property bool expandFullLargeText: false
    property bool isLargeTextFolded: false
    property int hiddenLargeChars: 0
    readonly property int _foldThresholdChars: 24000
    readonly property int _foldPreviewChars: 6000
    readonly property int _maxParagraphChunkChars: 3000

    ListModel {
        id: blocksModel
    }

    function escapeHtml(s) {
        return String(s)
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/"/g, "&quot;");
    }

    function inlineToRichHtml(raw) {
        var text = String(raw || "");
        var codeTokens = [];
        var withPlaceholders = text.replace(/`([^`\n]+)`/g, function(_, code) {
            var idx = codeTokens.length;
            var bg = Theme.isGlass ? "#222736" : "#26262E";
            var fg = "#E8ECF4";
            codeTokens.push(
                "<span style=\"background-color:" + bg + ";color:" + fg
                + ";font-family:monospace;font-size:12px;\">&nbsp;"
                + root.escapeHtml(code) + "&nbsp;</span>"
            );
            return "\u0001CODE" + idx + "\u0002";
        });

        var html = root.escapeHtml(withPlaceholders);

        // Linked badges: [![alt](imgUrl)](targetUrl) -> clean clickable badge pill
        html = html.replace(/\[!\[([^\]]*)\]\(([^)\s]+)\)\]\(([^)\s]+)\)/g, function(_, alt, _img, target) {
            var label = alt && alt.trim().length > 0 ? alt.trim() : "Badge";
            var bg = Theme.isGlass ? "#222736" : "#26262E";
            return "<a href=\"" + target + "\" style=\"background-color:" + bg + ";color:" + Theme.info
                   + ";text-decoration:none;font-size:11px;font-weight:600;\">&nbsp;" + label + "&nbsp;</a>";
        });

        // Standalone inline image: ![alt](url) -> clean muted chip
        html = html.replace(/!\[([^\]]*)\]\(([^)\s]+)\)/g, function(_, alt, url) {
            var label = alt && alt.trim().length > 0 ? alt.trim() : "Imagem";
            var bg = Theme.isGlass ? "#222736" : "#26262E";
            return "<a href=\"" + url + "\" style=\"background-color:" + bg + ";color:" + Theme.textSecondary
                   + ";text-decoration:none;font-size:11px;\">&nbsp;[" + label + "]&nbsp;</a>";
        });

        // Standard Markdown links (HTTP/HTTPS + relative .md links)
        html = html.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, function(_, label, url) {
            return "<a href=\"" + url + "\" style=\"color:" + Theme.info + ";text-decoration:none;\">" + label + "</a>";
        });

        html = html.replace(/\*\*\*([^*]+)\*\*\*/g, "<b><i>$1</i></b>");
        html = html.replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>");
        html = html.replace(/(^|[^*])\*([^*\n]+)\*/g, "$1<i>$2</i>");
        html = html.replace(/~~([^~]+)~~/g, "<s>$1</s>");

        html = html.replace(/\n/g, "<br/>");

        html = html.replace(/\u0001CODE(\d+)\u0002/g, function(_, idx) {
            return codeTokens[parseInt(idx, 10)] || "";
        });

        return html;
    }

    function isTableSeparator(line) {
        var t = line.trim();
        if (t.indexOf("|") < 0) return false;
        return /^\|?(\s*:?-{2,}:?\s*\|)+\s*:?-{2,}:?\s*\|?$/.test(t);
    }

    function splitTableRow(line) {
        var t = line.trim();
        if (t.startsWith("|")) t = t.slice(1);
        if (t.endsWith("|")) t = t.slice(0, -1);
        var parts = t.split("|");
        var out = [];
        for (var i = 0; i < parts.length; ++i) {
            out.push(parts[i].trim());
        }
        return out;
    }

    function parseBlocks(srcText) {
        var src = String(srcText || "");
        if (src.trim().length === 0) return [];

        var lines = src.split("\n");
        var blocks = [];
        var i = 0;
        var n = lines.length;

        while (i < n) {
            var line = lines[i];
            var trimmed = line.trim();

            if (trimmed.length === 0) {
                ++i;
                continue;
            }

            var fenceMatch = trimmed.match(/^(```|~~~)([a-zA-Z0-9_+#.-]*)\s*$/);
            if (fenceMatch) {
                var fenceMark = fenceMatch[1];
                var lang = fenceMatch[2] || "code";
                ++i;
                var codeLines = [];
                while (i < n && lines[i].trim().indexOf(fenceMark) !== 0) {
                    codeLines.push(lines[i]);
                    ++i;
                }
                if (i < n) ++i;
                blocks.push({
                    type: "code",
                    lang: lang,
                    text: codeLines.join("\n")
                });
                continue;
            }

            if (/^(\*{3,}|-{3,}|_{3,})$/.test(trimmed)) {
                blocks.push({ type: "hr" });
                ++i;
                continue;
            }

            var headMatch = trimmed.match(/^(#{1,6})\s+(.+)$/);
            if (headMatch) {
                blocks.push({
                    type: "heading",
                    level: headMatch[1].length,
                    text: headMatch[2].trim()
                });
                ++i;
                continue;
            }

            if (trimmed.startsWith(">")) {
                var quoteLines = [];
                while (i < n && lines[i].trim().startsWith(">")) {
                    quoteLines.push(lines[i].trim().replace(/^>\s?/, ""));
                    ++i;
                }
                var alertType = "";
                if (quoteLines.length > 0) {
                    var am = quoteLines[0].trim().match(/^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]$/i);
                    if (am) {
                        alertType = am[1].toUpperCase();
                        quoteLines.shift();
                    }
                }
                blocks.push({
                    type: "quote",
                    alertType: alertType,
                    text: quoteLines.join("\n")
                });
                continue;
            }

            if (trimmed.indexOf("|") >= 0 && (i + 1 < n) && root.isTableSeparator(lines[i + 1])) {
                var headers = root.splitTableRow(lines[i]);
                i += 2;
                var rows = [];
                while (i < n && lines[i].trim().length > 0 && lines[i].indexOf("|") >= 0) {
                    rows.push(root.splitTableRow(lines[i]));
                    ++i;
                }
                blocks.push({
                    type: "table",
                    headers: headers,
                    rows: rows
                });
                continue;
            }

            var ulMatch = line.match(/^\s*[-*+]\s+(.+)$/);
            var olMatch = line.match(/^\s*(\d+)[.)]\s+(.+)$/);
            if (ulMatch || olMatch) {
                var items = [];
                var ordered = !!olMatch;
                while (i < n) {
                    var cur = lines[i];
                    var mUl = cur.match(/^\s*[-*+]\s+(.+)$/);
                    var mOl = cur.match(/^\s*(\d+)[.)]\s+(.+)$/);
                    if (mUl) {
                        var bodyUl = mUl[1].trim();
                        var taskM = bodyUl.match(/^\[([ xX])\]\s+(.+)$/);
                        if (taskM) {
                            var doneTask = (taskM[1].toLowerCase() === "x");
                            items.push({
                                marker: doneTask ? "✓" : "○",
                                text: taskM[2].trim(),
                                ordered: false,
                                isTask: true,
                                checked: doneTask
                            });
                        } else {
                            items.push({ marker: "•", text: bodyUl, ordered: false, isTask: false, checked: false });
                        }
                        ++i;
                    } else if (mOl) {
                        items.push({ marker: mOl[1] + ".", text: mOl[2].trim(), ordered: true, isTask: false, checked: false });
                        ++i;
                    } else if (items.length > 0 && /^\s{2,}\S/.test(cur) && !cur.trim().startsWith("```")) {
                        items[items.length - 1].text += "\n" + cur.trim();
                        ++i;
                    } else {
                        break;
                    }
                }
                blocks.push({
                    type: "list",
                    ordered: ordered,
                    items: items
                });
                continue;
            }

            var paraLines = [];
            while (i < n) {
                var pl = lines[i];
                var pt = pl.trim();
                if (paraLines.length > 0) {
                    if (pt.length === 0) break;
                    if (/^(```|~~~)/.test(pt)) break;
                    if (/^#{1,6}\s+/.test(pt)) break;
                    if (/^(\*{3,}|-{3,}|_{3,})$/.test(pt)) break;
                    if (pt.startsWith(">")) break;
                    if (/^\s*[-*+]\s+/.test(pl) || /^\s*\d+[.)]\s+/.test(pl)) break;
                    if (pt.indexOf("|") >= 0 && (i + 1 < n) && root.isTableSeparator(lines[i + 1])) break;
                }
                paraLines.push(pl);
                ++i;
            }
            if (paraLines.length > 0) {
                root.pushChunkedParagraph(blocks, paraLines.join("\n"));
            }
        }
        return blocks;
    }

    // Split oversized single paragraphs into <= 3000-char chunks so QQuickTextEdit RichText never stalls
    function pushChunkedParagraph(blocks, rawText) {
        var maxChunk = root._maxParagraphChunkChars;
        if (!rawText || rawText.length <= maxChunk) {
            blocks.push({
                type: "paragraph",
                text: rawText
            });
            return;
        }
        var offset = 0;
        var total = rawText.length;
        while (offset < total) {
            var remaining = total - offset;
            if (remaining <= maxChunk) {
                blocks.push({
                    type: "paragraph",
                    text: rawText.slice(offset),
                    plainOnly: true
                });
                break;
            }
            var end = offset + maxChunk;
            var nlCut = rawText.lastIndexOf("\n", end);
            var spCut = rawText.lastIndexOf(" ", end);
            var cut = (nlCut > offset + 800) ? (nlCut + 1) : ((spCut > offset + 800) ? (spCut + 1) : end);
            blocks.push({
                type: "paragraph",
                text: rawText.slice(offset, cut).trim(),
                plainOnly: true
            });
            offset = cut;
        }
    }

    // Finds the last safe blank-line boundary outside any open fenced code block
    function findSafeSplitOffset(tail) {
        var inFence = false;
        var fenceMark = "";
        var pos = 0;
        var safeOffset = 0;
        var len = tail.length;

        while (pos < len) {
            var nl = tail.indexOf("\n", pos);
            if (nl < 0) break;
            var line = tail.slice(pos, nl);
            var trimmed = line.trim();
            pos = nl + 1;

            if (!inFence) {
                var openMatch = trimmed.match(/^(```|~~~)/);
                if (openMatch) {
                    inFence = true;
                    fenceMark = openMatch[1];
                } else if (trimmed.length === 0) {
                    safeOffset = pos;
                }
            } else {
                if (trimmed.indexOf(fenceMark) === 0) {
                    inFence = false;
                    fenceMark = "";
                    safeOffset = pos;
                }
            }
        }

        // Prevent streamingTailText from growing unbounded on huge single-paragraph outputs
        if (safeOffset === 0 && !inFence && len > 4200) {
            var sp = tail.lastIndexOf(" ", 3000);
            var nlFallback = tail.lastIndexOf("\n", 3000);
            if (nlFallback > 800) {
                safeOffset = nlFallback + 1;
            } else if (sp > 800) {
                safeOffset = sp + 1;
            } else {
                safeOffset = 3000;
            }
        }
        return safeOffset;
    }

    function appendParsedBlocks(blocks) {
        for (var i = 0; i < blocks.length; ++i) {
            blocksModel.append({
                blockType: blocks[i].type || "paragraph",
                payloadJson: JSON.stringify(blocks[i])
            });
        }
    }

    function syncMarkdown() {
        var src = String(root.markdownText || "").replace(/\r\n/g, "\n").replace(/\r/g, "\n");

        if (root.isStreaming) {
            root.isLargeTextFolded = false;
            root.hiddenLargeChars = 0;
            // Reset only if message text was replaced rather than appended
            if (src.length < root._committedLen || !src.startsWith(root._committedPrefix)) {
                blocksModel.clear();
                root._committedLen = 0;
                root._committedPrefix = "";
                root.expandFullLargeText = false;
            }
            var tail = src.slice(root._committedLen);
            var splitRel = root.findSafeSplitOffset(tail);
            if (splitRel > 0) {
                var readyChunk = tail.slice(0, splitRel);
                root.appendParsedBlocks(root.parseBlocks(readyChunk));
                root._committedLen += splitRel;
                root._committedPrefix = src.slice(0, root._committedLen);
                tail = src.slice(root._committedLen);
            }
            root.streamingTailText = tail;
            root._lastSrc = src;
            root._wasStreaming = true;
            return;
        }

        // Non-streaming (completed or loaded from SQLite): fold giant messages by default for instant 60fps scroll
        var shouldFold = !root.expandFullLargeText && src.length > root._foldThresholdChars;

        if (!shouldFold && root._wasStreaming && src.startsWith(root._committedPrefix) && !root.isLargeTextFolded) {
            var remaining = src.slice(root._committedLen);
            root.streamingTailText = "";
            if (remaining.trim().length > 0) {
                root.appendParsedBlocks(root.parseBlocks(remaining));
            }
            root._committedLen = src.length;
            root._committedPrefix = src;
            root._lastSrc = src;
            root._wasStreaming = false;
            return;
        }

        if (!root._wasStreaming && src === root._lastSrc && root.streamingTailText.length === 0
            && root.isLargeTextFolded === shouldFold) {
            return;
        }

        if (src !== root._lastSrc && !src.startsWith(root._lastSrc)) {
            root.expandFullLargeText = false;
            shouldFold = src.length > root._foldThresholdChars;
        }

        root.streamingTailText = "";
        blocksModel.clear();

        if (shouldFold) {
            var cutIdx = root._foldPreviewChars;
            var nlCut = src.lastIndexOf("\n", cutIdx);
            var spCut = src.lastIndexOf(" ", cutIdx);
            if (nlCut > 2400) cutIdx = nlCut;
            else if (spCut > 2400) cutIdx = spCut;
            var preview = src.slice(0, cutIdx);
            root.appendParsedBlocks(root.parseBlocks(preview));
            root.isLargeTextFolded = true;
            root.hiddenLargeChars = Math.max(0, src.length - preview.length);
            root._committedLen = preview.length;
            root._committedPrefix = preview;
        } else {
            root.appendParsedBlocks(root.parseBlocks(src));
            root.isLargeTextFolded = false;
            root.hiddenLargeChars = 0;
            root._committedLen = src.length;
            root._committedPrefix = src;
        }
        root._lastSrc = src;
        root._wasStreaming = false;
    }

    onMarkdownTextChanged: syncMarkdown()
    onIsStreamingChanged: syncMarkdown()
    onExpandFullLargeTextChanged: syncMarkdown()
    Component.onCompleted: syncMarkdown()

    Repeater {
        model: blocksModel
        delegate: Loader {
            id: blockLoader
            required property string blockType
            required property string payloadJson
            required property int index

            readonly property var blockData: {
                try { return JSON.parse(payloadJson || "{}"); } catch (e) { return {}; }
            }

            readonly property string bType: blockType || "paragraph"
            readonly property int topGap: {
                if (index === 0) return 0;
                if (bType === "heading") return 16;
                if (bType === "code" || bType === "table" || bType === "quote" || bType === "list") return 11;
                if (bType === "hr") return 12;
                return 13;
            }
            readonly property int bottomGap: {
                if (bType === "heading") return 6;
                if (bType === "code" || bType === "table" || bType === "quote" || bType === "list") return 3;
                if (bType === "hr") return 6;
                return 0;
            }

            Layout.fillWidth: true
            width: root.effectiveWidth
            Layout.topMargin: topGap
            Layout.bottomMargin: bottomGap
            Layout.preferredHeight: item ? item.implicitHeight : 0

            sourceComponent: {
                if (bType === "heading") return headingComp;
                if (bType === "code") return codeBlockComp;
                if (bType === "list") return listComp;
                if (bType === "quote") return quoteComp;
                if (bType === "table") return tableComp;
                if (bType === "hr") return hrComp;
                return paragraphComp;
            }
        }
    }

    // Folded giant message banner (keeps ChatView 60fps even on 65k+ char messages)
    Rectangle {
        visible: !root.isStreaming && root.isLargeTextFolded
        Layout.fillWidth: true
        Layout.topMargin: 10
        implicitHeight: foldRow.implicitHeight + 14
        radius: Theme.radiusSm
        color: Theme.bgSurface
        border.color: Theme.borderSubtle
        border.width: 1

        RowLayout {
            id: foldRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 10
            anchors.rightMargin: 8
            spacing: 8

            AppIcon { name: "file-text"; size: Theme.iconXs; color: Theme.textMuted }
            Label {
                text: "Texto muito longo (+" + root.hiddenLargeChars + " caracteres ocultos para manter fluidez)"
                color: Theme.textSecondary
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            UiButton {
                compact: true
                variant: "accentOutline"
                iconName: "eye"
                text: "Mostrar tudo"
                onClicked: root.expandFullLargeText = true
            }
        }
    }

    // Lightweight live tail rendered as PlainText during active streaming (zero per-token regex/HTML cost)
    TextEdit {
        visible: root.isStreaming && root.streamingTailText.length > 0
        Layout.fillWidth: true
        width: root.effectiveWidth
        Layout.topMargin: blocksModel.count > 0 ? 10 : 0
        text: root.streamingTailText
        textFormat: TextEdit.PlainText
        color: root.textColor
        font.pixelSize: root.baseFontSize
        font.family: Theme.fontSans
        wrapMode: TextEdit.Wrap
        readOnly: true
        selectByMouse: true
        selectedTextColor: Theme.textPrimary
        selectionColor: Theme.accentMuted
    }

    Component {
        id: headingComp
        Column {
            id: headWrap
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            spacing: (root.documentStyle && headTxt.lvl <= 2) ? 6 : 0

            TextEdit {
                id: headTxt
                objectName: "markdownHeading"
                width: headWrap.width
                readonly property int lvl: blockData.level || 2
                readonly property string plainHeadingText: blockData.text || ""
                text: root.inlineToRichHtml(blockData.text || "")
                textFormat: TextEdit.RichText
                color: lvl >= 5 ? Theme.textSecondary : Theme.textPrimary
                font.pixelSize: lvl === 1 ? (root.documentStyle ? 22 : 20)
                                : (lvl === 2 ? (root.documentStyle ? 18 : 17)
                                   : (lvl === 3 ? 15 : (lvl === 4 ? 14 : 13)))
                font.family: Theme.fontSans
                font.weight: lvl <= 2 ? Font.Bold : Font.DemiBold
                wrapMode: TextEdit.Wrap
                readOnly: true
                selectByMouse: true
                selectedTextColor: Theme.textPrimary
                selectionColor: Theme.accentMuted
                onLinkActivated: function(link) { root.handleLinkClick(link) }
            }

            Rectangle {
                visible: root.documentStyle && headTxt.lvl <= 2
                width: headWrap.width
                height: 1
                color: Theme.borderSubtle
                opacity: headTxt.lvl === 1 ? 0.9 : 0.55
            }
        }
    }

    Component {
        id: paragraphComp
        TextEdit {
            readonly property bool usePlain: !!blockData.plainOnly
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            text: usePlain
                  ? String(blockData.text || "")
                  : ("<div style=\"line-height:155%;\">" + root.inlineToRichHtml(blockData.text || "") + "</div>")
            textFormat: usePlain ? TextEdit.PlainText : TextEdit.RichText
            color: root.textColor
            font.pixelSize: root.baseFontSize
            font.family: Theme.fontSans
            wrapMode: TextEdit.Wrap
            readOnly: true
            selectByMouse: true
            selectedTextColor: Theme.textPrimary
            selectionColor: Theme.accentMuted
            onLinkActivated: function(link) { root.handleLinkClick(link) }
        }
    }

    Component {
        id: listComp
        ColumnLayout {
            id: listCol
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            spacing: 6

            Repeater {
                model: blockData.items || []
                delegate: Item {
                    id: listItemRow
                    required property var modelData
                    readonly property bool isTaskItem: !!modelData.isTask
                    readonly property bool isCheckedTask: !!modelData.checked
                    readonly property real markerW: modelData.ordered ? 22 : (isTaskItem ? 16 : 12)
                    readonly property real rowW: listCol.width > 0 ? listCol.width : root.effectiveWidth
                    Layout.fillWidth: true
                    width: rowW
                    implicitHeight: Math.max(markerLbl.implicitHeight + (modelData.ordered ? 3 : 1), listItemEdit.implicitHeight)

                    Rectangle {
                        visible: listItemRow.isTaskItem
                        x: 3
                        y: 4
                        width: 14
                        height: 14
                        radius: 3
                        color: listItemRow.isCheckedTask ? Theme.accent : "transparent"
                        border.color: listItemRow.isCheckedTask ? Theme.accent : Theme.borderStrong
                        border.width: 1

                        AppIcon {
                            visible: listItemRow.isCheckedTask
                            anchors.centerIn: parent
                            name: "check"
                            size: 10
                            color: Theme.textOnAccent
                        }
                    }

                    Label {
                        id: markerLbl
                        visible: !listItemRow.isTaskItem
                        x: 4
                        y: modelData.ordered ? 3 : 1
                        width: listItemRow.markerW
                        text: modelData.marker || "•"
                        color: Theme.accentText
                        font.pixelSize: modelData.ordered ? 12 : 14
                        font.family: modelData.ordered ? Theme.fontMono : Theme.fontSans
                        font.bold: true
                        horizontalAlignment: modelData.ordered ? Text.AlignRight : Text.AlignHCenter
                    }

                    TextEdit {
                        id: listItemEdit
                        x: 4 + listItemRow.markerW + 9
                        width: Math.max(120, listItemRow.rowW - x)
                        text: "<div style=\"line-height:155%;\">" + root.inlineToRichHtml(modelData.text || "") + "</div>"
                        textFormat: TextEdit.RichText
                        color: (listItemRow.isTaskItem && listItemRow.isCheckedTask) ? Theme.textMuted : root.textColor
                        font.pixelSize: root.baseFontSize
                        font.family: Theme.fontSans
                        wrapMode: TextEdit.Wrap
                        readOnly: true
                        selectByMouse: true
                        selectedTextColor: Theme.textPrimary
                        selectionColor: Theme.accentMuted
                        onLinkActivated: function(link) { root.handleLinkClick(link) }
                    }
                }
            }
        }
    }

    Component {
        id: quoteComp
        Rectangle {
            id: quoteBox
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            implicitHeight: quoteInnerCol.implicitHeight + 20
            readonly property string alertKind: String(blockData.alertType || "")
            readonly property color barColor: {
                if (alertKind === "WARNING") return Theme.warning;
                if (alertKind === "CAUTION") return Theme.danger;
                if (alertKind === "TIP") return Theme.success;
                if (alertKind === "NOTE" || alertKind === "IMPORTANT") return Theme.info;
                return Theme.accent;
            }
            radius: Theme.radiusSm
            color: Theme.isGlass ? Qt.rgba(1, 1, 1, 0.035) : Theme.bgSurface
            border.color: alertKind.length > 0 ? Theme.withAlpha(barColor, 0.45) : Theme.borderSubtle
            border.width: 1

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: 1
                width: 3
                radius: 1.5
                color: quoteBox.barColor
            }

            ColumnLayout {
                id: quoteInnerCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 15
                anchors.rightMargin: 12
                anchors.topMargin: 10
                spacing: 4

                Label {
                    visible: quoteBox.alertKind.length > 0
                    text: quoteBox.alertKind
                    color: quoteBox.barColor
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.6
                }

                TextEdit {
                    id: quoteEdit
                    Layout.fillWidth: true
                    text: "<div style=\"line-height:155%;\">" + root.inlineToRichHtml(blockData.text || "") + "</div>"
                    textFormat: TextEdit.RichText
                    color: Theme.textSecondary
                    font.pixelSize: 13
                    font.family: Theme.fontSans
                    wrapMode: TextEdit.Wrap
                    readOnly: true
                    selectByMouse: true
                    selectedTextColor: Theme.textPrimary
                    selectionColor: Theme.accentMuted
                    onLinkActivated: function(link) { root.handleLinkClick(link) }
                }
            }
        }
    }

    Component {
        id: hrComp
        Rectangle {
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            implicitHeight: 1
            height: 1
            color: Theme.borderSubtle
        }
    }

    Component {
        id: tableComp
        GlassSurface {
            id: tableCard
            variant: "card"
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            readonly property int colCount: Math.max(1, (blockData.headers || []).length)
            readonly property real estColWidth: Math.max(60, Math.floor((width - 22 - Math.max(0, colCount - 1) * 10) / colCount))
            radius: Theme.radiusSm
            clip: true
            implicitHeight: tblCol.implicitHeight + 2

            ColumnLayout {
                id: tblCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 1
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    width: Math.max(120, tableCard.width - 2)
                    implicitHeight: hdrRow.implicitHeight + 14
                    color: Theme.bgElevated

                    RowLayout {
                        id: hdrRow
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Repeater {
                            model: blockData.headers || []
                            delegate: Label {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: tableCard.estColWidth
                                width: tableCard.estColWidth
                                text: String(modelData)
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: Theme.fontSans
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                Repeater {
                    model: blockData.rows || []
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        width: Math.max(120, tableCard.width - 2)
                        implicitHeight: dataRow.implicitHeight + 12
                        color: (index % 2 === 1) ? Qt.rgba(1, 1, 1, 0.022) : "transparent"

                        RowLayout {
                            id: dataRow
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 10

                            Repeater {
                                model: modelData || []
                                delegate: Label {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: tableCard.estColWidth
                                    width: tableCard.estColWidth
                                    text: root.inlineToRichHtml(String(modelData))
                                    textFormat: Text.RichText
                                    color: Theme.textSecondary
                                    font.pixelSize: 12
                                    font.family: Theme.fontSans
                                    wrapMode: Text.Wrap
                                    onLinkActivated: function(link) { root.handleLinkClick(link) }
                                }
                            }
                        }

                        Rectangle {
                            visible: index < ((blockData.rows || []).length - 1)
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Theme.borderSubtle
                            opacity: 0.55
                        }
                    }
                }
            }
        }
    }

    Component {
        id: codeBlockComp
        GlassSurface {
            id: codeCard
            variant: "card"
            width: (parent && parent.width > 0) ? parent.width : root.effectiveWidth
            implicitHeight: codeCardCol.implicitHeight + 2
            radius: Theme.radiusSm
            color: Theme.bgCode
            border.color: Theme.borderStrong
            showTopHighlight: true
            clip: true

            property bool codeCopied: false
            Timer {
                id: codeCopyTimer
                interval: 1500
                onTriggered: codeCard.codeCopied = false
            }

            ColumnLayout {
                id: codeCardCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 1
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: Theme.isGlass ? Qt.rgba(1, 1, 1, 0.04) : "#19191E"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 6

                        AppIcon {
                            name: "code"
                            size: 13
                            color: Theme.accentText
                        }

                        Label {
                            text: (blockData.lang || "code").toLowerCase()
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                        }

                        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                        UiButton {
                            visible: root.showPromoteButton
                            compact: true
                            variant: "ghost"
                            iconName: "layers"
                            iconSize: 12
                            text: codeCard.width < 400 ? "Artefato" : "Abrir como Artefato"
                            onClicked: root.promoteCodeRequested(blockData.lang || "code", blockData.text || "")
                        }

                        UiButton {
                            compact: true
                            variant: "ghost"
                            iconName: codeCard.codeCopied ? "check" : "copy"
                            iconSize: 12
                            text: codeCard.codeCopied ? "Copiado" : "Copiar"
                            onClicked: {
                                app.copyToClipboard(blockData.text || "");
                                codeCard.codeCopied = true;
                                codeCopyTimer.restart();
                            }
                        }
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 1
                        color: Theme.borderSubtle
                    }
                }

                Flickable {
                    id: codeFlick
                    Layout.fillWidth: true
                    Layout.preferredHeight: codeTextEdit.implicitHeight + 24
                    clip: true
                    contentWidth: Math.max(width, codeTextEdit.implicitWidth + 24)
                    contentHeight: codeTextEdit.implicitHeight + 24
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.horizontal: ScrollBar {
                        policy: ScrollBar.AsNeeded
                        height: 6
                        contentItem: Rectangle {
                            radius: 3
                            color: Theme.borderStrong
                        }
                        background: Item {}
                    }

                    TextEdit {
                        id: codeTextEdit
                        x: 12
                        y: 12
                        text: "<div style=\"white-space:pre;line-height:145%;\">" + root.escapeHtml(blockData.text || "") + "</div>"
                        textFormat: TextEdit.RichText
                        color: "#E6EDF6"
                        font.pixelSize: 12
                        font.family: Theme.fontMono
                        wrapMode: TextEdit.NoWrap
                        readOnly: true
                        selectByMouse: true
                        selectedTextColor: Theme.textPrimary
                        selectionColor: Theme.accentMuted
                    }
                }
            }
        }
    }
}
