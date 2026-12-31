// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "artifactsTabView"
    clip: true

    // 0: Preview | 1: Código/Editor | 2: Diff | 3: Dividido (Markdown Split View)
    property int viewMode: 0
    property real svgZoom: 1.0
    property string svgBgMode: "checker" // "checker" | "dark" | "light"
    property string csvFilter: ""
    property bool renaming: false
    property bool justCopied: false
    property string lastExportPath: ""
    property bool mdWrapLines: true
    property string liveMdDraft: ""
    property string liveMdPreviewText: ""

    readonly property var curArt: artifactManager.currentArtifact || ({})
    readonly property string curId: curArt.id || ""
    readonly property string curTitle: curArt.title || ""
    readonly property string curKind: curArt.kind || "code"
    readonly property string curLang: curArt.language || ""
    readonly property string curContent: curArt.content || ""
    readonly property string curFilePath: curArt.filePath || ""
    readonly property string curDisplayPath: curArt.displayPath || ""
    readonly property bool curIsSessionSummary: !!curArt.isSessionSummary
    readonly property bool curIsReadme: !!curArt.isReadme
    readonly property string curBaseDir: curArt.baseDir || artifactManager.activeWorkingDir || ""
    readonly property int curVersion: curArt.viewingVersion || 1
    readonly property int latestVersion: curArt.currentVersion || 1
    readonly property var curVersions: curArt.versions || []
    readonly property bool isMarkdown: curKind === "markdown"
    readonly property bool isDirty: liveMdDraft !== curContent

    Timer {
        id: copyResetTimer
        interval: 1500
        onTriggered: root.justCopied = false
    }

    Timer {
        id: livePreviewDebounce
        interval: 120
        repeat: false
        onTriggered: root.liveMdPreviewText = root.liveMdDraft
    }

    Loader {
        id: saveAsDialogLoader
        active: false
        source: "qrc:/qt/qml/DFDX047/src/qml/SaveArtifactDialog.qml"
        onLoaded: {
            if (item) {
                item.accepted.connect(function() {
                    if (item.selectedFile && root.curId.length > 0) {
                        var res = artifactManager.saveArtifactCopyAs(root.curId, item.selectedFile.toString());
                        if (res && res.ok && res.filePath) {
                            root.lastExportPath = res.filePath;
                        }
                    }
                });
                item.open();
            }
        }
    }

    function openSaveAsDialog() {
        if (!saveAsDialogLoader.active) {
            saveAsDialogLoader.active = true;
        } else if (saveAsDialogLoader.item) {
            saveAsDialogLoader.item.open();
        }
    }

    function syncDraftFromModel() {
        root.liveMdDraft = root.curContent;
        root.liveMdPreviewText = root.curContent;
        if (codeEditor.text !== root.curContent) {
            codeEditor.text = root.curContent;
        }
        if (splitEditor.text !== root.curContent) {
            splitEditor.text = root.curContent;
        }
    }

    function setDraftText(nextText, fromSplit) {
        root.liveMdDraft = nextText;
        if (fromSplit) {
            if (codeEditor.text !== nextText) codeEditor.text = nextText;
        } else {
            if (splitEditor.text !== nextText) splitEditor.text = nextText;
        }
        livePreviewDebounce.restart();
    }

    function saveDraftToArtifact() {
        if (!root.isDirty || root.curId.length === 0) return;
        var msg = root.curFilePath.length > 0
            ? "Edição manual salva em " + root.curDisplayPath
            : "Edição manual no editor";
        artifactManager.saveManualEdit(root.curId, root.liveMdDraft, msg);
    }

    function insertMarkdownWrap(targetEdit, prefix, suffix, placeholder) {
        if (!targetEdit) return;
        var s = targetEdit.selectionStart;
        var e = targetEdit.selectionEnd;
        var txt = targetEdit.text;
        var sel = (e > s) ? txt.slice(s, e) : (placeholder || "");
        var inserted = prefix + sel + suffix;
        targetEdit.text = txt.slice(0, s) + inserted + txt.slice(e);
        targetEdit.cursorPosition = s + prefix.length + sel.length;
        targetEdit.forceActiveFocus();
    }

    Shortcut {
        sequence: "Ctrl+S"
        enabled: root.visible && root.isDirty && (root.viewMode === 1 || root.viewMode === 3)
        onActivated: root.saveDraftToArtifact()
    }

    onCurContentChanged: syncDraftFromModel()

    onCurIdChanged: {
        root.renaming = false;
        root.svgZoom = 1.0;
        root.csvFilter = "";
        syncDraftFromModel();
        if (root.curKind === "code") {
            root.viewMode = 1;
        } else if (root.curKind !== "markdown" && root.viewMode === 3) {
            root.viewMode = 0;
        } else {
            root.viewMode = 0;
        }
    }

    // Parse CSV for native table preview
    function parseCsvLine(line) {
        var cells = [];
        var cur = "";
        var inQuotes = false;
        for (var i = 0; i < line.length; ++i) {
            var ch = line.charAt(i);
            if (ch === '"') {
                if (inQuotes && i + 1 < line.length && line.charAt(i + 1) === '"') {
                    cur += '"';
                    ++i;
                } else {
                    inQuotes = !inQuotes;
                }
            } else if (ch === ',' && !inQuotes) {
                cells.push(cur.trim());
                cur = "";
            } else {
                cur += ch;
            }
        }
        cells.push(cur.trim());
        return cells;
    }

    readonly property var parsedCsv: {
        if (root.curKind !== "csv" || root.curContent.trim().length === 0) {
            return { headers: [], rows: [] };
        }
        var lines = root.curContent.replace(/\r\n/g, "\n").split("\n");
        var nonEmpty = [];
        for (var i = 0; i < lines.length; ++i) {
            if (lines[i].trim().length > 0) nonEmpty.push(lines[i]);
        }
        if (nonEmpty.length === 0) return { headers: [], rows: [] };
        var headers = root.parseCsvLine(nonEmpty[0]);
        var rows = [];
        var q = root.csvFilter.trim().toLowerCase();
        for (var r = 1; r < nonEmpty.length; ++r) {
            var row = root.parseCsvLine(nonEmpty[r]);
            if (q.length === 0 || row.join(" ").toLowerCase().indexOf(q) >= 0) {
                rows.push(row);
            }
        }
        return { headers: headers, rows: rows };
    }

    function exportFormat(fmt) {
        var res = artifactManager.exportCurrentArtifact(fmt, "");
        if (res && res.ok && res.filePath) {
            root.lastExportPath = res.filePath;
        }
    }

    function kindIcon(k) {
        if (k === "html" || k === "react") return "globe";
        if (k === "qml") return "layers";
        if (k === "svg") return "image";
        if (k === "markdown") return "file-text";
        if (k === "csv") return "chart";
        return "code";
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Empty State when chat has no artifacts yet
        Item {
            visible: artifactManager.artifactCount === 0
            Layout.fillWidth: true
            Layout.fillHeight: true

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 36, 300)
                spacing: 10

                AppIcon {
                    name: "layers"
                    size: 28
                    color: Theme.textMuted
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: "Nenhum artefato ainda"
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: "Peça interfaces HTML/React/QML, gráficos SVG, documentos Markdown ou tabelas CSV — ou abra diretamente o README.md e arquivos .md da pasta do projeto."
                    color: Theme.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: artifactManager.hasProjectReadme || artifactManager.projectMarkdownFiles.length > 0
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    spacing: 8

                    UiButton {
                        objectName: "openReadmeEmptyBtn"
                        visible: artifactManager.hasProjectReadme
                        compact: true
                        variant: "primary"
                        iconName: "file-text"
                        text: "Abrir README.md"
                        onClicked: artifactManager.openProjectReadme()
                    }

                    UiButton {
                        objectName: "browseProjectMdEmptyBtn"
                        visible: artifactManager.projectMarkdownFiles.length > 0
                        compact: true
                        variant: "secondary"
                        iconName: "folder"
                        text: "Arquivos .md (" + artifactManager.projectMarkdownFiles.length + ")"
                        onClicked: {
                            artifactManager.refreshProjectMarkdownFiles();
                            projectMdPopup.open();
                        }
                    }
                }
            }
        }

        // Main Artifact Workspace (when >= 1 artifact exists)
        ColumnLayout {
            visible: artifactManager.artifactCount > 0 && root.curId.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Header: Selector + Title + Version + Actions
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: artHdrCol.implicitHeight + 16
                color: Theme.bgSurface

                ColumnLayout {
                    id: artHdrCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    spacing: 8

                    // Row 1: Artifact selector / title + rename / delete
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        AppIcon {
                            name: root.kindIcon(root.curKind)
                            size: Theme.iconSm
                            color: Theme.accentText
                        }

                        DarkComboBox {
                            visible: !root.renaming && artifactManager.artifactCount > 1
                            Layout.fillWidth: true
                            Layout.preferredHeight: 28
                            model: {
                                var names = [];
                                for (var i = 0; i < artifactManager.artifacts.length; ++i) {
                                    var a = artifactManager.artifacts[i];
                                    names.push((a.title || "Artefato") + " (v" + (a.currentVersion || 1) + ")");
                                }
                                return names;
                            }
                            currentIndex: {
                                for (var i = 0; i < artifactManager.artifacts.length; ++i) {
                                    if (artifactManager.artifacts[i].id === root.curId) return i;
                                }
                                return 0;
                            }
                            onActivated: function(idx) {
                                if (artifactManager.artifacts[idx]) {
                                    artifactManager.selectArtifact(artifactManager.artifacts[idx].id, 0);
                                }
                            }
                        }

                        Label {
                            visible: !root.renaming && artifactManager.artifactCount === 1
                            text: root.curTitle
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        UiTextField {
                            id: renameField
                            visible: root.renaming
                            Layout.fillWidth: true
                            Layout.preferredHeight: 28
                            text: root.curTitle
                            onAccepted: {
                                artifactManager.renameArtifact(root.curId, text);
                                root.renaming = false;
                            }
                        }

                        // Version Selector (v1, v2...)
                        DarkComboBox {
                            id: versionCombo
                            visible: !root.renaming
                            Layout.preferredHeight: 28
                            Layout.preferredWidth: 68
                            model: {
                                var vs = [];
                                for (var i = 0; i < root.curVersions.length; ++i) {
                                    vs.push("v" + root.curVersions[i].version);
                                }
                                return vs.length > 0 ? vs : ["v1"];
                            }
                            onModelChanged: currentIndex = Math.max(0, Math.min(count - 1, root.curVersion - 1))
                            currentIndex: Math.max(0, Math.min(count - 1, root.curVersion - 1))
                            onActivated: function(idx) {
                                if (root.curVersions[idx]) {
                                    artifactManager.selectVersion(root.curVersions[idx].version);
                                }
                            }
                        }

                        UiButton {
                            objectName: "openProjectMdHeaderBtn"
                            visible: !root.renaming && artifactManager.projectMarkdownFiles.length > 0
                            compact: true
                            variant: "ghost"
                            iconName: "file-text"
                            text: root.width >= 420 ? ".md" : ""
                            ToolTip.visible: hovered
                            ToolTip.text: "Abrir README.md ou arquivos .md da pasta ativa"
                            onClicked: {
                                artifactManager.refreshProjectMarkdownFiles();
                                projectMdPopup.open();
                            }
                        }

                        UiButton {
                            compact: true
                            variant: "ghost"
                            iconName: root.renaming ? "check" : "edit"
                            ToolTip.visible: hovered
                            ToolTip.text: root.renaming ? "Salvar nome" : "Renomear artefato"
                            onClicked: {
                                if (root.renaming) {
                                    artifactManager.renameArtifact(root.curId, renameField.text);
                                    root.renaming = false;
                                } else {
                                    renameField.text = root.curTitle;
                                    root.renaming = true;
                                    renameField.forceActiveFocus();
                                }
                            }
                        }

                        UiButton {
                            compact: true
                            variant: "ghost"
                            iconName: "trash"
                            ToolTip.visible: hovered
                            ToolTip.text: "Excluir artefato"
                            onClicked: artifactManager.deleteArtifact(root.curId)
                        }
                    }

                    // Row 2: Mode Tabs (Preview | Dividido (MD) | Editor/Código | Diff) + Copiar + Baixar/Exportar
                    Flow {
                        Layout.fillWidth: true
                        spacing: 5

                        Repeater {
                            model: root.isMarkdown
                                   ? [
                                       { idx: 0, icon: "eye",     label: "Preview" },
                                       { idx: 3, icon: "columns", label: "Dividido" },
                                       { idx: 1, icon: "code",    label: "Editor" },
                                       { idx: 2, icon: "diff",    label: "Diff" }
                                     ]
                                   : [
                                       { idx: 0, icon: "eye",  label: "Preview" },
                                       { idx: 1, icon: "code", label: "Código" },
                                       { idx: 2, icon: "diff", label: "Diff" }
                                     ]
                            delegate: UiButton {
                                required property var modelData
                                objectName: "artifactModeBtn_" + modelData.idx
                                compact: true
                                variant: root.viewMode === modelData.idx ? "accentOutline" : "ghost"
                                iconName: modelData.icon
                                text: modelData.label
                                onClicked: root.viewMode = modelData.idx
                            }
                        }

                        UiButton {
                            compact: true
                            variant: "ghost"
                            iconName: root.justCopied ? "check" : "copy"
                            text: root.width < 360 ? "" : (root.justCopied ? "Copiado" : "Copiar")
                            ToolTip.visible: hovered && root.width < 360
                            ToolTip.text: "Copiar conteúdo"
                            onClicked: {
                                app.copyToClipboard(root.curContent);
                                root.justCopied = true;
                                copyResetTimer.restart();
                            }
                        }

                        Button {
                            id: exportBtn
                            height: 28
                            leftPadding: 8
                            rightPadding: 8
                            hoverEnabled: true
                            onClicked: exportMenu.open()

                            background: Rectangle {
                                radius: Theme.radiusSm
                                color: exportMenu.opened ? Theme.accentMuted : (exportBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                                border.color: exportMenu.opened ? Theme.accentBorder : Theme.borderSubtle
                                border.width: 1
                            }
                            contentItem: RowLayout {
                                spacing: 5
                                AppIcon { name: "download"; size: Theme.iconXs; color: Theme.textPrimary }
                                Label { text: root.isMarkdown ? "Baixar" : "Exportar"; color: Theme.textPrimary; font.pixelSize: 11; font.weight: Font.Medium }
                            }

                            Popup {
                                id: exportMenu
                                x: Math.max(-exportBtn.x + 8, exportBtn.width - width)
                                y: exportBtn.height + 6
                                width: 214
                                padding: 8
                                background: GlassSurface {
                                    variant: "popup"
                                    radius: Theme.radiusMd
                                    focused: true
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    spacing: 4

                                    Label {
                                        text: "BAIXAR / EXPORTAR ARQUIVO"
                                        color: Theme.textMuted
                                        font.pixelSize: 9
                                        font.bold: true
                                        font.letterSpacing: 0.6
                                        leftPadding: 6
                                    }

                                    Button {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 30
                                        hoverEnabled: true
                                        onClicked: {
                                            exportMenu.close();
                                            root.openSaveAsDialog();
                                        }
                                        background: Rectangle {
                                            radius: Theme.radiusXs
                                            color: parent.hovered ? Theme.bgHover : "transparent"
                                        }
                                        contentItem: RowLayout {
                                            spacing: 6
                                            AppIcon { name: "download"; size: 12; color: Theme.accentText; Layout.leftMargin: 6 }
                                            Label {
                                                text: "Salvar cópia como..."
                                                color: Theme.accentText
                                                font.pixelSize: 12
                                                font.weight: Font.Medium
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                                    Repeater {
                                        model: {
                                            var k = root.curKind;
                                            if (k === "svg") return [
                                                { fmt: "png", label: "Imagem PNG (HiDPI)" },
                                                { fmt: "svg", label: "Vetor SVG (.svg)" },
                                                { fmt: "zip", label: "Pacote ZIP (.zip)" }
                                            ];
                                            if (k === "csv") return [
                                                { fmt: "csv",  label: "Tabela CSV (.csv)" },
                                                { fmt: "xlsx", label: "Planilha Excel (.xlsx)" },
                                                { fmt: "pdf",  label: "Documento PDF (.pdf)" },
                                                { fmt: "zip",  label: "Pacote ZIP (.zip)" }
                                            ];
                                            if (k === "markdown") return [
                                                { fmt: "md",   label: "Markdown (.md)" },
                                                { fmt: "pdf",  label: "Documento PDF (.pdf)" },
                                                { fmt: "docx", label: "Word DOCX (.docx)" },
                                                { fmt: "zip",  label: "Pacote ZIP (.zip)" }
                                            ];
                                            if (k === "html" || k === "react") return [
                                                { fmt: "html", label: "Página HTML (.html)" },
                                                { fmt: "zip",  label: "Pacote ZIP (.zip)" },
                                                { fmt: "pdf",  label: "Documento PDF (.pdf)" }
                                            ];
                                            return [
                                                { fmt: root.curLang || "txt", label: "Código-fonte (." + (root.curLang || "txt") + ")" },
                                                { fmt: "md",   label: "Markdown (.md)" },
                                                { fmt: "zip",  label: "Pacote ZIP (.zip)" },
                                                { fmt: "pdf",  label: "Documento PDF (.pdf)" }
                                            ];
                                        }
                                        delegate: Button {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 30
                                            hoverEnabled: true
                                            onClicked: {
                                                exportMenu.close();
                                                root.exportFormat(modelData.fmt);
                                            }
                                            background: Rectangle {
                                                radius: Theme.radiusXs
                                                color: parent.hovered ? Theme.bgHover : "transparent"
                                            }
                                            contentItem: Label {
                                                text: modelData.label
                                                color: Theme.textPrimary
                                                font.pixelSize: 12
                                                leftPadding: 6
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                }
                            }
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

            // Disk-Linked File Info Bar (for RESUMO_SESSAO.md, README.md, RELEASE_*.md, etc.)
            Rectangle {
                objectName: "artifactDiskBar"
                visible: root.curFilePath.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                color: Theme.bgElevated

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 6

                    Rectangle {
                        Layout.preferredHeight: 18
                        Layout.preferredWidth: diskTagLbl.implicitWidth + 10
                        radius: 4
                        color: root.curIsSessionSummary ? Theme.accentMuted
                               : (root.curIsReadme ? Theme.successMuted : Theme.bgSurface)
                        border.color: root.curIsSessionSummary ? Theme.accentBorder : Theme.borderSubtle
                        Label {
                            id: diskTagLbl
                            anchors.centerIn: parent
                            text: root.curIsSessionSummary ? "Sessão" : (root.curIsReadme ? "README" : "Disco")
                            color: root.curIsSessionSummary ? Theme.accentText
                                   : (root.curIsReadme ? Theme.success : Theme.textSecondary)
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                        }
                    }

                    Label {
                        text: root.curDisplayPath || root.curFilePath
                        color: Theme.textSecondary
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                        ToolTip.visible: diskPathHover.hovered
                        ToolTip.text: root.curFilePath
                        HoverHandler { id: diskPathHover }
                    }

                    UiButton {
                        compact: true
                        variant: "ghost"
                        iconName: "refresh"
                        iconSize: 12
                        ToolTip.visible: hovered
                        ToolTip.text: "Recarregar alterações do disco"
                        onClicked: artifactManager.reloadArtifactFromDisk(root.curId)
                    }

                    UiButton {
                        compact: true
                        variant: "ghost"
                        iconName: "folder"
                        iconSize: 12
                        ToolTip.visible: hovered
                        ToolTip.text: "Abrir pasta do arquivo"
                        onClicked: artifactManager.openExportedFolder(root.curFilePath)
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

            // Export Notice Banner
            Rectangle {
                visible: artifactManager.lastExportMessage.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: Theme.accentMuted

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 6

                    Label {
                        text: artifactManager.lastExportMessage
                        color: Theme.accentText
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    UiButton {
                        visible: root.lastExportPath.length > 0
                        compact: true
                        variant: "ghost"
                        iconName: "external-link"
                        text: "Abrir"
                        onClicked: artifactManager.openExportedPath(root.lastExportPath)
                    }
                    UiButton {
                        visible: root.lastExportPath.length > 0
                        compact: true
                        variant: "ghost"
                        iconName: "folder"
                        text: "Pasta"
                        onClicked: artifactManager.openExportedFolder(root.lastExportPath)
                    }
                    UiButton {
                        compact: true
                        variant: "ghost"
                        iconName: "close"
                        onClicked: artifactManager.clearExportNotice()
                    }
                }
            }

            // Content Stack: 0=Preview | 1=Código | 2=Diff
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.viewMode
                clip: true

                // =========================================================
                // VIEW 0: PREVIEW (Native Qt Quick + Live Server)
                // =========================================================
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    // A) HTML / React Live Preview Card
                    Flickable {
                        visible: root.curKind === "html" || root.curKind === "react"
                        anchors.fill: parent
                        clip: true
                        contentWidth: width
                        contentHeight: webPrevCol.implicitHeight + 28
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: parent; stepPx: 120 }

                        ColumnLayout {
                            id: webPrevCol
                            width: Math.max(0, parent.width - 24)
                            x: 12
                            y: 12
                            spacing: 12

                            GlassSurface {
                                variant: "card"
                                accentBordered: true
                                Layout.fillWidth: true
                                implicitHeight: liveBoxCol.implicitHeight + 28

                                ColumnLayout {
                                    id: liveBoxCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 14
                                    spacing: 10

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        AppIcon { name: "globe"; size: Theme.iconMd; color: Theme.accentText }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Label {
                                                text: root.curKind === "react" ? "Protótipo React / JSX · Live Server" : "Interface HTML/CSS/JS · Live Server"
                                                color: Theme.textPrimary
                                                font.pixelSize: 13
                                                font.weight: Font.DemiBold
                                            }
                                            Label {
                                                text: artifactManager.previewServerRunning
                                                      ? ("Servidor local ativo em 127.0.0.1 · Live Reload SSE (v" + root.curVersion + ")")
                                                      : "Servidor HTTP/SSE ultraleve (< 1 MiB RAM, zero Chromium embarcado)."
                                                color: artifactManager.previewServerRunning ? Theme.success : Theme.textSecondary
                                                font.pixelSize: 11
                                                wrapMode: Text.Wrap
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }

                                    Label {
                                        text: "Abre em janela limpa (--app) com barra de Viewport (Desktop · Tablet 768px · Mobile 390px) e recarga automática a cada nova versão."
                                        color: Theme.textMuted
                                        font.pixelSize: 11
                                        wrapMode: Text.Wrap
                                        Layout.fillWidth: true
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 8

                                        UiButton {
                                            variant: "primary"
                                            iconName: "external-link"
                                            text: "Abrir Preview Live"
                                            onClicked: artifactManager.openLivePreview(root.curId)
                                        }

                                        UiButton {
                                            variant: "secondary"
                                            iconName: "copy"
                                            text: "Copiar URL"
                                            onClicked: {
                                                var u = artifactManager.startLivePreview(root.curId);
                                                if (u && u.length > 0) app.copyToClipboard(u);
                                            }
                                        }

                                        UiButton {
                                            visible: artifactManager.previewServerRunning
                                            variant: "ghost"
                                            iconName: "stop"
                                            text: "Parar"
                                            onClicked: artifactManager.stopLivePreview()
                                        }
                                    }

                                    Rectangle {
                                        visible: artifactManager.livePreviewUrl.length > 0
                                        Layout.fillWidth: true
                                        implicitHeight: 28
                                        radius: Theme.radiusXs
                                        color: Theme.bgCode
                                        border.color: Theme.borderSubtle
                                        Label {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            verticalAlignment: Text.AlignVCenter
                                            text: artifactManager.livePreviewUrl
                                            color: Theme.info
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            elide: Text.ElideMiddle
                                        }
                                    }
                                }
                            }

                            // Quick Code Summary Preview
                            GlassSurface {
                                variant: "card"
                                Layout.fillWidth: true
                                implicitHeight: srcSumCol.implicitHeight + 20
                                ColumnLayout {
                                    id: srcSumCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 10
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Label {
                                            text: "Resumo do Código (" + root.curContent.split("\n").length + " linhas)"
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                            Layout.fillWidth: true
                                        }
                                        UiButton {
                                            compact: true
                                            variant: "ghost"
                                            iconName: "code"
                                            text: "Editar Código"
                                            onClicked: root.viewMode = 1
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: Math.min(260, snippetTxt.implicitHeight + 16)
                                        radius: Theme.radiusXs
                                        color: Theme.bgCode
                                        clip: true
                                        Text {
                                            id: snippetTxt
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            anchors.margins: 8
                                            text: root.curContent.slice(0, 1400)
                                            color: "#CBD5E1"
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            wrapMode: Text.WrapAnywhere
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // B) QML Live Isolated Sandbox Preview
                    QmlSandboxPreview {
                        visible: root.curKind === "qml" && root.viewMode === 0
                        anchors.fill: parent
                        anchors.margins: 10
                        qmlCode: root.curKind === "qml" ? root.curContent : ""
                    }

                    // C) SVG Vector Preview (QSvgRenderer + Zoom + Pan + Bg Switcher + Export PNG)
                    ColumnLayout {
                        visible: root.curKind === "svg"
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        Flow {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 5

                            UiButton {
                                compact: true
                                variant: "secondary"
                                iconName: "minus"
                                onClicked: root.svgZoom = Math.max(0.5, Number((root.svgZoom - 0.25).toFixed(2)))
                            }
                            Label {
                                height: 28
                                width: 42
                                verticalAlignment: Text.AlignVCenter
                                text: Math.round(root.svgZoom * 100) + "%"
                                color: Theme.textPrimary
                                font.pixelSize: 11
                                font.family: Theme.fontMono
                                horizontalAlignment: Text.AlignHCenter
                            }
                            UiButton {
                                compact: true
                                variant: "secondary"
                                iconName: "plus"
                                onClicked: root.svgZoom = Math.min(4.0, Number((root.svgZoom + 0.25).toFixed(2)))
                            }

                            Repeater {
                                model: [
                                    { key: "checker", label: "Grade" },
                                    { key: "dark",    label: "Escuro" },
                                    { key: "light",   label: "Claro" }
                                ]
                                delegate: UiButton {
                                    required property var modelData
                                    compact: true
                                    variant: root.svgBgMode === modelData.key ? "accentOutline" : "ghost"
                                    text: modelData.label
                                    onClicked: root.svgBgMode = modelData.key
                                }
                            }

                            UiButton {
                                compact: true
                                variant: "primary"
                                iconName: "download"
                                text: "PNG"
                                onClicked: root.exportFormat("png")
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Theme.radiusSm
                            border.color: Theme.borderSubtle
                            border.width: 1
                            clip: true
                            color: root.svgBgMode === "light" ? "#F4F5F7"
                                   : (root.svgBgMode === "dark" ? "#0E1015" : "#1E212B")

                            // Subtle checkerboard pattern when svgBgMode === "checker"
                            Canvas {
                                visible: root.svgBgMode === "checker"
                                anchors.fill: parent
                                onPaint: {
                                    var ctx = getContext("2d");
                                    var sz = 14;
                                    for (var y = 0; y < height; y += sz) {
                                        for (var x = 0; x < width; x += sz) {
                                            ctx.fillStyle = (((x / sz) + (y / sz)) % 2 === 0) ? "#232734" : "#181B24";
                                            ctx.fillRect(x, y, sz, sz);
                                        }
                                    }
                                }
                            }

                            Flickable {
                                id: svgFlick
                                anchors.fill: parent
                                clip: true
                                contentWidth: Math.max(width, svgImg.width + 32)
                                contentHeight: Math.max(height, svgImg.height + 32)
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: StyledScrollBar {}
                                SmoothWheelHandler { flickable: svgFlick; stepPx: 110 }

                                Image {
                                    id: svgImg
                                    x: Math.max(16, (svgFlick.width - width) / 2)
                                    y: Math.max(16, (svgFlick.height - height) / 2)
                                    width: Math.max(64, Math.round(Math.min(svgFlick.width - 32, 460) * root.svgZoom))
                                    height: width
                                    source: (root.curKind === "svg" && root.curId.length > 0)
                                            ? ("image://artifactsvg/" + encodeURIComponent(root.curId) + "/" + root.curVersion + "/" + artifactManager.svgRevision)
                                            : ""
                                    sourceSize.width: Math.min(2048, Math.max(256, Math.round(width * 2)))
                                    sourceSize.height: Math.min(2048, Math.max(256, Math.round(height * 2)))
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                    cache: false
                                }
                            }
                        }
                    }

                    // D) Markdown / README Typographic Preview (Android Studio style)
                    ColumnLayout {
                        visible: root.curKind === "markdown"
                        anchors.fill: parent
                        spacing: 0

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 10
                            Layout.bottomMargin: 4
                            spacing: 6
                            Label {
                                text: root.curIsReadme ? "Visualização README" : (root.curIsSessionSummary ? "Resumo da Sessão (.md)" : "Visualização Markdown")
                                color: Theme.textMuted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            UiButton { compact: true; variant: "ghost"; iconName: "columns"; text: root.width >= 410 ? "Dividido" : ""; ToolTip.visible: hovered && root.width < 410; ToolTip.text: "Abrir editor + preview lado a lado"; onClicked: root.viewMode = 3 }
                            UiButton { compact: true; variant: "ghost"; iconName: "edit"; text: root.width >= 460 ? "Editar" : ""; ToolTip.visible: hovered && root.width < 460; ToolTip.text: "Editar Markdown"; onClicked: root.viewMode = 1 }
                            UiButton { compact: true; variant: "ghost"; text: ".MD"; onClicked: root.exportFormat("md") }
                            UiButton { compact: true; variant: "ghost"; text: ".PDF"; onClicked: root.exportFormat("pdf") }
                        }

                        Flickable {
                            id: mdPrevFlick
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: width
                            contentHeight: mdPrevView.implicitHeight + 32
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: StyledScrollBar {}
                            SmoothWheelHandler { flickable: mdPrevFlick; stepPx: 135 }

                            MarkdownBlocksView {
                                id: mdPrevView
                                width: Math.max(0, mdPrevFlick.width - 28)
                                x: 14
                                y: 8
                                documentStyle: true
                                baseDir: root.curBaseDir
                                markdownText: root.curKind === "markdown" ? root.curContent : ""
                                showPromoteButton: false
                                onLocalMarkdownLinkActivated: function(relPath) {
                                    artifactManager.openMarkdownFile(relPath, root.curBaseDir);
                                }
                            }
                        }
                    }

                    // E) CSV Table Preview (sticky header + search/filter + .csv/.xlsx export)
                    ColumnLayout {
                        visible: root.curKind === "csv"
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            UiTextField {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                placeholderText: "Filtrar linhas..."
                                text: root.csvFilter
                                onTextChanged: root.csvFilter = text
                            }

                            Label {
                                text: (root.parsedCsv.rows || []).length + " linhas"
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontMono
                            }

                            UiButton { compact: true; variant: "ghost"; text: ".CSV"; onClicked: root.exportFormat("csv") }
                            UiButton { compact: true; variant: "secondary"; text: ".XLSX"; onClicked: root.exportFormat("xlsx") }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Theme.radiusSm
                            color: Theme.bgSurface
                            border.color: Theme.borderSubtle
                            clip: true

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 0

                                // Sticky Header
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    color: Theme.bgElevated
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8
                                        Repeater {
                                            model: root.parsedCsv.headers || []
                                            delegate: Label {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                text: String(modelData)
                                                color: Theme.textPrimary
                                                font.pixelSize: 12
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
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

                                ListView {
                                    id: csvList
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    model: root.parsedCsv.rows || []
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: csvList; stepPx: 120 }

                                    delegate: Rectangle {
                                        required property var modelData
                                        required property int index
                                        width: csvList.width
                                        height: 30
                                        color: (index % 2 === 1) ? Qt.rgba(1, 1, 1, 0.025) : "transparent"

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 10
                                            spacing: 8
                                            Repeater {
                                                model: modelData || []
                                                delegate: Label {
                                                    required property var modelData
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    text: String(modelData)
                                                    color: Theme.textSecondary
                                                    font.pixelSize: 12
                                                    elide: Text.ElideRight
                                                }
                                            }
                                        }
                                        Rectangle {
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            height: 1
                                            color: Theme.borderSubtle
                                            opacity: 0.45
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // F) Generic Code Preview fallback (redirects cleanly to clean viewer)
                    Rectangle {
                        visible: root.curKind === "code"
                        anchors.fill: parent
                        anchors.margins: 10
                        radius: Theme.radiusSm
                        color: Theme.bgCode
                        border.color: Theme.borderSubtle
                        clip: true

                        Flickable {
                            id: codePrevFlick
                            anchors.fill: parent
                            anchors.margins: 10
                            clip: true
                            contentWidth: Math.max(width, codePrevEdit.implicitWidth)
                            contentHeight: codePrevEdit.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: StyledScrollBar {}
                            SmoothWheelHandler { flickable: codePrevFlick; stepPx: 120 }

                            TextEdit {
                                id: codePrevEdit
                                text: root.curKind === "code" ? root.curContent : ""
                                color: "#E6EDF6"
                                font.pixelSize: 12
                                font.family: Theme.fontMono
                                wrapMode: TextEdit.NoWrap
                                readOnly: true
                                selectByMouse: true
                            }
                        }
                    }
                }

                // =========================================================
                // VIEW 1: CÓDIGO / EDITOR MARKDOWN (Line Numbers + Direct Save)
                // =========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Clean Markdown Mini-Formatting Bar (shown ONLY for Markdown artifacts)
                    Rectangle {
                        visible: root.isMarkdown
                        Layout.fillWidth: true
                        implicitHeight: mdFmtFlow.implicitHeight + 10
                        color: Theme.bgSurface

                        Flow {
                            id: mdFmtFlow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 3

                            Repeater {
                                model: [
                                    { label: "H1",  pre: "# ",     suf: "",    ph: "Título" },
                                    { label: "H2",  pre: "## ",    suf: "",    ph: "Seção" },
                                    { label: "B",   pre: "**",     suf: "**",  ph: "negrito" },
                                    { label: "I",   pre: "*",      suf: "*",   ph: "itálico" },
                                    { label: "</>", pre: "`",      suf: "`",   ph: "código" },
                                    { label: "•",   pre: "- ",     suf: "",    ph: "item" },
                                    { label: "[ ]", pre: "- [ ] ", suf: "",    ph: "tarefa" }
                                ]
                                delegate: UiButton {
                                    required property var modelData
                                    compact: true
                                    variant: "ghost"
                                    text: modelData.label
                                    onClicked: root.insertMarkdownWrap(codeEditor, modelData.pre, modelData.suf, modelData.ph)
                                }
                            }

                            UiButton {
                                compact: true
                                variant: root.mdWrapLines ? "accentOutline" : "ghost"
                                text: "Wrap"
                                ToolTip.visible: hovered
                                ToolTip.text: "Quebra automática de linha"
                                onClicked: root.mdWrapLines = !root.mdWrapLines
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

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.bgCode
                        clip: true

                        Flickable {
                            id: codeEditFlick
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            readonly property bool wrapOn: root.isMarkdown && root.mdWrapLines
                            contentWidth: wrapOn ? width : Math.max(width, codeRow.implicitWidth)
                            contentHeight: Math.max(height, codeEditor.implicitHeight + 16)
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: StyledScrollBar {}
                            SmoothWheelHandler { flickable: codeEditFlick; stepPx: 120 }

                            Row {
                                id: codeRow
                                spacing: 10
                                width: codeEditFlick.wrapOn ? codeEditFlick.width : implicitWidth

                                // Line numbers gutter (hidden when wrapOn to prevent line-height mismatch)
                                Text {
                                    visible: !codeEditFlick.wrapOn
                                    width: 36
                                    topPadding: 4
                                    text: {
                                        var lines = codeEditor.text.split("\n").length;
                                        var out = [];
                                        for (var i = 1; i <= lines; ++i) out.push(String(i));
                                        return out.join("\n");
                                    }
                                    color: Theme.textMuted
                                    font.pixelSize: 12
                                    font.family: Theme.fontMono
                                    horizontalAlignment: Text.AlignRight
                                }

                                Rectangle {
                                    visible: !codeEditFlick.wrapOn
                                    width: 1
                                    height: Math.max(codeEditFlick.height, codeEditor.implicitHeight + 16)
                                    color: Theme.borderSubtle
                                }

                                TextEdit {
                                    id: codeEditor
                                    objectName: "artifactCodeEditor"
                                    width: codeEditFlick.wrapOn
                                           ? Math.max(120, codeEditFlick.width - 12)
                                           : Math.max(codeEditFlick.width - 64, implicitWidth + 24)
                                    topPadding: 4
                                    text: root.curContent
                                    color: "#E6EDF6"
                                    font.pixelSize: 12
                                    font.family: Theme.fontMono
                                    wrapMode: codeEditFlick.wrapOn ? TextEdit.Wrap : TextEdit.NoWrap
                                    selectByMouse: true
                                    selectedTextColor: Theme.textPrimary
                                    selectionColor: Theme.accentMuted
                                    onTextChanged: {
                                        if (text !== root.liveMdDraft) {
                                            root.setDraftText(text, false);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Bottom Apply Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 44
                        color: Theme.bgSurface

                        Rectangle {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Theme.borderSubtle
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            Label {
                                text: root.isDirty
                                      ? (root.curFilePath.length > 0
                                         ? ("Alterações não salvas → gravará em " + root.curDisplayPath + " (v" + (root.latestVersion + 1) + ")")
                                         : ("Alterações locais pendentes → criará v" + (root.latestVersion + 1)))
                                      : ("Versão v" + root.curVersion + (root.curFilePath.length > 0 ? " sincronizada com o disco" : " sincronizada"))
                                color: root.isDirty ? Theme.warning : Theme.textMuted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            UiButton {
                                visible: root.isDirty
                                compact: true
                                variant: "ghost"
                                text: "Reverter"
                                onClicked: root.syncDraftFromModel()
                            }

                            UiButton {
                                objectName: "artifactSaveEditBtn"
                                compact: true
                                variant: "primary"
                                iconName: "check"
                                enabled: root.isDirty
                                text: (root.curKind === "html" || root.curKind === "react")
                                      ? "Aplicar & Atualizar Live"
                                      : (root.curFilePath.length > 0
                                         ? ("Salvar arquivo (v" + (root.latestVersion + 1) + ")")
                                         : ("Salvar v" + (root.latestVersion + 1)))
                                onClicked: root.saveDraftToArtifact()
                            }
                        }
                    }
                }

                // =========================================================
                // VIEW 2: DIFF (Version-to-version colored line diff)
                // =========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: 10
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: root.curVersion > 1
                                  ? ("Comparando v" + (root.curVersion - 1) + " → v" + root.curVersion)
                                  : "Versão inicial (v1)"
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }

                        Label {
                            visible: artifactManager.diffAdded > 0
                            text: "+" + artifactManager.diffAdded
                            color: Theme.success
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            font.bold: true
                        }
                        Label {
                            visible: artifactManager.diffRemoved > 0
                            text: "-" + artifactManager.diffRemoved
                            color: Theme.danger
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            font.bold: true
                        }
                    }

                    DiffViewer {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        maxVisibleHeight: 2000
                        diffLines: artifactManager.currentDiffLines
                        emptyText: "Nenhuma diferença entre as versões."
                    }
                }

                // =========================================================
                // VIEW 3: DIVIDIDO / ANDROID STUDIO SPLIT VIEW (Markdown)
                // =========================================================
                ColumnLayout {
                    objectName: "markdownSplitView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        columns: root.width >= 540 ? 2 : 1
                        rowSpacing: 0
                        columnSpacing: 0

                        // Pane A: Live Markdown Editor
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 1
                            color: Theme.bgCode
                            clip: true

                            Flickable {
                                id: splitEditFlick
                                anchors.fill: parent
                                anchors.margins: 10
                                clip: true
                                contentWidth: width
                                contentHeight: Math.max(height, splitEditor.implicitHeight + 20)
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: StyledScrollBar {}
                                SmoothWheelHandler { flickable: splitEditFlick; stepPx: 120 }

                                TextEdit {
                                    id: splitEditor
                                    objectName: "markdownSplitEditor"
                                    width: Math.max(120, splitEditFlick.width - 8)
                                    text: root.curContent
                                    color: "#E6EDF6"
                                    font.pixelSize: 12
                                    font.family: Theme.fontMono
                                    wrapMode: TextEdit.Wrap
                                    selectByMouse: true
                                    selectedTextColor: Theme.textPrimary
                                    selectionColor: Theme.accentMuted
                                    onTextChanged: {
                                        if (text !== root.liveMdDraft) {
                                            root.setDraftText(text, true);
                                        }
                                    }
                                }
                            }

                            // Divider border between Editor and Preview
                            Rectangle {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: root.width >= 540 ? 1 : 0
                                color: Theme.borderSubtle
                            }
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: root.width >= 540 ? 0 : 1
                                color: Theme.borderSubtle
                            }
                        }

                        // Pane B: Real-Time Rendered Preview
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 1
                            color: Theme.bgBase
                            clip: true

                            Flickable {
                                id: splitPrevFlick
                                anchors.fill: parent
                                clip: true
                                contentWidth: width
                                contentHeight: splitPrevView.implicitHeight + 28
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: StyledScrollBar {}
                                SmoothWheelHandler { flickable: splitPrevFlick; stepPx: 135 }

                                MarkdownBlocksView {
                                    id: splitPrevView
                                    width: Math.max(120, splitPrevFlick.width - 24)
                                    x: 12
                                    y: 10
                                    documentStyle: true
                                    baseDir: root.curBaseDir
                                    markdownText: (root.curKind === "markdown" && root.viewMode === 3) ? root.liveMdPreviewText : ""
                                    showPromoteButton: false
                                    onLocalMarkdownLinkActivated: function(relPath) {
                                        artifactManager.openMarkdownFile(relPath, root.curBaseDir);
                                    }
                                }
                            }
                        }
                    }

                    // Split Bottom Save Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 42
                        color: Theme.bgSurface

                        Rectangle {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Theme.borderSubtle
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            Label {
                                text: root.isDirty
                                      ? ("Preview ao vivo · Ctrl+S salva" + (root.curFilePath.length > 0 ? (" em " + root.curDisplayPath) : (" v" + (root.latestVersion + 1))))
                                      : ("Editor + Preview sincronizados (v" + root.curVersion + ")")
                                color: root.isDirty ? Theme.warning : Theme.textMuted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            UiButton {
                                visible: root.isDirty
                                compact: true
                                variant: "ghost"
                                text: "Reverter"
                                onClicked: root.syncDraftFromModel()
                            }

                            UiButton {
                                compact: true
                                variant: "primary"
                                iconName: "check"
                                enabled: root.isDirty
                                text: root.curFilePath.length > 0
                                      ? ("Salvar arquivo (v" + (root.latestVersion + 1) + ")")
                                      : ("Salvar v" + (root.latestVersion + 1))
                                onClicked: root.saveDraftToArtifact()
                            }
                        }
                    }
                }
            }
        }
    }

    // Project README & Markdown Files Quick Picker Popup
    Popup {
        id: projectMdPopup
        objectName: "projectMdPopup"
        x: Math.max(10, Math.min(root.width - width - 10, (root.width - width) / 2))
        y: 52
        width: Math.min(340, Math.max(240, root.width - 20))
        height: Math.min(380, mdPopupCol.implicitHeight + 20)
        padding: 10
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        ColumnLayout {
            id: mdPopupCol
            anchors.fill: parent
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                AppIcon { name: "file-text"; size: Theme.iconXs; color: Theme.accentText }
                Label {
                    text: "MARKDOWN NA PASTA ATIVA"
                    color: Theme.textMuted
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.7
                    Layout.fillWidth: true
                }
                UiButton {
                    compact: true
                    variant: "ghost"
                    iconName: "refresh"
                    iconSize: 12
                    ToolTip.visible: hovered
                    ToolTip.text: "Reescanear arquivos .md"
                    onClicked: artifactManager.refreshProjectMarkdownFiles()
                }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

            ListView {
                id: projectMdList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(280, Math.max(36, contentHeight))
                clip: true
                spacing: 3
                model: artifactManager.projectMarkdownFiles
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: StyledScrollBar {}
                SmoothWheelHandler { flickable: projectMdList; stepPx: 100 }

                delegate: Button {
                    required property var modelData
                    width: projectMdList.width
                    height: 34
                    hoverEnabled: true
                    onClicked: {
                        projectMdPopup.close();
                        artifactManager.openMarkdownFile(modelData.absPath || "");
                    }
                    background: Rectangle {
                        radius: Theme.radiusXs
                        color: (root.curFilePath === (modelData.absPath || ""))
                               ? Theme.accentMuted
                               : (parent.hovered ? Theme.bgHover : "transparent")
                        border.color: (root.curFilePath === (modelData.absPath || "")) ? Theme.accentBorder : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 7
                        AppIcon {
                            name: "file-text"
                            size: 13
                            color: modelData.isReadme ? Theme.success
                                   : (modelData.isSessionSummary ? Theme.accentText : Theme.textSecondary)
                            Layout.leftMargin: 4
                        }
                        Label {
                            text: modelData.relPath || modelData.name || ""
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.family: Theme.fontMono
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Rectangle {
                            visible: !!modelData.isReadme || !!modelData.isSessionSummary
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: mdBadgeLbl.implicitWidth + 8
                            radius: 4
                            color: modelData.isReadme ? Theme.successMuted : Theme.accentMuted
                            Label {
                                id: mdBadgeLbl
                                anchors.centerIn: parent
                                text: modelData.isReadme ? "README" : "Sessão"
                                color: modelData.isReadme ? Theme.success : Theme.accentText
                                font.pixelSize: 9
                                font.weight: Font.DemiBold
                            }
                        }
                        Label {
                            text: modelData.sizeText || ""
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontMono
                            rightPadding: 4
                        }
                    }
                }
            }
        }
    }
}
