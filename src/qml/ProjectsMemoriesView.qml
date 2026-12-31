// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: root
    objectName: "projectsWorkspaceView"
    clip: true

    signal openChatRequested()
    signal openGlobalMemoryRequested()

    property var selectedProjectId: app.currentProjectId > 0
                                    ? app.currentProjectId
                                    : (app.projects.length > 0 ? app.projects[0].id : 0)
    // 0: Instruções & Contexto | 1: Memória do Projeto | 2: Configurações
    property int workspaceTab: 0
    property string projMemorySearch: ""
    property bool instructionsSavedToast: false
    property bool settingsSavedToast: false

    readonly property var selectedProject: {
        for (var i = 0; i < app.projects.length; ++i) {
            if (app.projects[i].id === root.selectedProjectId) return app.projects[i];
        }
        return null;
    }

    function memoryPolicyLabel(code) {
        if (code === "project_only") return "Isolada (Projeto)";
        if (code === "global_only") return "Memória Global";
        if (code === "global_and_project") return "Global + Projeto";
        if (code === "off") return "Sem Memória";
        return code || "Isolada (Projeto)";
    }

    function syncSelectedProjectFields() {
        var p = root.selectedProject;
        if (!p) return;
        wsInstructionsArea.text = p.instructions || "";
        cfgName.text = p.name || "";
        cfgDesc.text = p.description || "";
        cfgWorkDir.text = p.workingDir || "";
        cfgRulesFile.text = p.rulesFile || "";
        var memKeys = ["project_only", "global_only", "global_and_project", "off"];
        cfgMemMode.currentIndex = Math.max(0, memKeys.indexOf(p.memoryMode));
        var execKeys = ["", "chat", "plan", "agent"];
        cfgExecMode.currentIndex = Math.max(0, execKeys.indexOf(p.defaultExecutionMode || ""));
        var permKeys = ["ask_all", "read_free", "autonomous"];
        cfgPermMode.currentIndex = Math.max(0, permKeys.indexOf(p.permissionMode));
        reloadProjectMemories();
    }

    function reloadProjectMemories() {
        if (root.selectedProjectId > 0) {
            memoryManager.refresh("project", root.selectedProjectId, root.projMemorySearch);
        } else {
            memoryManager.refresh("project", -1, "");
        }
    }

    onSelectedProjectIdChanged: syncSelectedProjectFields()

    Connections {
        target: app
        function onProjectsChanged() {
            if (!root.selectedProject && app.projects.length > 0) {
                root.selectedProjectId = app.projects[0].id;
            }
            root.syncSelectedProjectFields();
        }
    }

    Component.onCompleted: syncSelectedProjectFields()

    Timer {
        id: instrToastTimer
        interval: 1800
        onTriggered: root.instructionsSavedToast = false
    }

    Timer {
        id: cfgToastTimer
        interval: 1800
        onTriggered: root.settingsSavedToast = false
    }

    FolderDialog {
        id: newWorkDirDialog
        onAccepted: newProjWorkDir.text = selectedFolder.toString().replace("file://", "")
    }

    FolderDialog {
        id: cfgWorkDirDialog
        onAccepted: cfgWorkDir.text = selectedFolder.toString().replace("file://", "")
    }

    FileDialog {
        id: cfgRulesFileDialog
        currentFolder: "file://" + settings.configsDir
        nameFilters: ["Markdown (*.md)", "Todos (*)"]
        onAccepted: cfgRulesFile.text = selectedFile.toString().replace("file://", "")
    }

    FileDialog {
        id: contextFileDialog
        title: "Anexar Arquivo de Contexto ao Projeto"
        nameFilters: ["Documentos (*.md *.txt *.json *.yaml *.yml *.csv *.xml *.toml)", "Todos (*)"]
        onAccepted: {
            if (root.selectedProjectId > 0) {
                for (var i = 0; i < selectedFiles.length; ++i) {
                    app.addProjectContextFile(root.selectedProjectId, selectedFiles[i].toString());
                }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 16

        // LEFT COLUMN: Projects List
        GlassSurface {
            variant: "card"
            Layout.preferredWidth: root.width < 760 ? 205 : Math.min(300, Math.max(220, Math.round(root.width * 0.29)))
            Layout.minimumWidth: 196
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "folder"; size: Theme.iconMd; color: Theme.accent }
                    Label {
                        text: "Projetos"
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    UiButton {
                        text: "Novo"
                        iconName: "plus"
                        variant: "primary"
                        compact: true
                        onClicked: {
                            newProjName.text = "";
                            newProjDesc.text = "";
                            newProjWorkDir.text = "";
                            newProjMemMode.currentIndex = 0;
                            newProjExecMode.currentIndex = 0;
                            newProjPopup.open();
                            newProjName.forceActiveFocus();
                        }
                    }
                }

                ListView {
                    id: projectsList
                    objectName: "projectsListView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    boundsBehavior: Flickable.StopAtBounds
                    model: app.projects

                    SmoothWheelHandler { flickable: projectsList; stepPx: 130 }
                    ScrollBar.vertical: StyledScrollBar {}

                    Label {
                        anchors.centerIn: parent
                        width: parent.width - 24
                        visible: projectsList.count === 0
                        text: "Nenhum projeto criado.\nCrie um projeto para definir instruções Markdown, arquivos de contexto e política de memória."
                        color: Theme.textMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                    }

                    delegate: GlassSurface {
                        variant: modelData.id === root.selectedProjectId ? "elevated" : "card"
                        accentBordered: modelData.id === root.selectedProjectId
                        hovered: projRowHover.hovered
                        width: ListView.view ? (ListView.view.width - 10) : 240
                        implicitHeight: pCol.implicitHeight + 18
                        radius: Theme.radiusSm
                        clip: true

                        HoverHandler { id: projRowHover }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.selectedProjectId = modelData.id;
                                app.selectProject(modelData.id);
                            }
                        }

                        ColumnLayout {
                            id: pCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 10
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Label {
                                    text: modelData.name
                                    color: Theme.textPrimary
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                ToolButton {
                                    Layout.preferredHeight: 24
                                    Layout.preferredWidth: 24
                                    hoverEnabled: true
                                    ToolTip.visible: hovered
                                    ToolTip.text: "Excluir projeto"
                                    onClicked: app.deleteProject(modelData.id)
                                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "trash"; size: 12; color: parent.hovered ? Theme.danger : Theme.textMuted } }
                                }
                            }

                            Label {
                                visible: modelData.description && modelData.description.length > 0
                                text: modelData.description
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Rectangle {
                                    Layout.preferredHeight: 18
                                    Layout.preferredWidth: polLbl.implicitWidth + 10
                                    radius: 9
                                    color: Theme.accentMuted
                                    border.color: Theme.accentBorder
                                    Label {
                                        id: polLbl
                                        anchors.centerIn: parent
                                        text: root.memoryPolicyLabel(modelData.memoryMode)
                                        color: Theme.accentText
                                        font.pixelSize: 10
                                        font.weight: Font.Medium
                                    }
                                }
                                Label {
                                    visible: modelData.contextFiles && modelData.contextFiles.length > 0
                                    text: modelData.contextFiles.length + " arq."
                                    color: Theme.textMuted
                                    font.pixelSize: 10
                                    font.family: Theme.fontMono
                                }
                            }
                        }
                    }
                }
            }
        }

        // RIGHT COLUMN: Dedicated Project Workspace
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.fillHeight: true
            clip: true

            // Empty State when no project is selected
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                visible: root.selectedProject === null
                spacing: 12

                AppIcon { name: "folder"; size: 32; color: Theme.accent; Layout.alignment: Qt.AlignHCenter }
                Label {
                    text: "Workspace de Projetos"
                    color: Theme.textPrimary
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    Layout.alignment: Qt.AlignHCenter
                }
                Label {
                    text: "Selecione um projeto à esquerda ou crie um novo para editar instruções Markdown, anexar arquivos de contexto, configurar política de memória e organizar seus chats."
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }
                UiButton {
                    text: "Criar Primeiro Projeto"
                    iconName: "plus"
                    variant: "primary"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: {
                        newProjName.text = "";
                        newProjDesc.text = "";
                        newProjWorkDir.text = "";
                        newProjMemMode.currentIndex = 0;
                        newProjExecMode.currentIndex = 0;
                        newProjPopup.open();
                        newProjName.forceActiveFocus();
                    }
                }
            }

            // Active Project Workspace
            ColumnLayout {
                visible: root.selectedProject !== null
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                // Workspace Header
                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 120
                        spacing: 2
                        Label {
                            text: root.selectedProject ? root.selectedProject.name : ""
                            color: Theme.textPrimary
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                        Label {
                            text: root.selectedProject
                                  ? ("Política de Memória: " + root.memoryPolicyLabel(root.selectedProject.memoryMode)
                                     + (root.selectedProject.workingDir ? ("  ·  " + root.selectedProject.workingDir) : ""))
                                  : ""
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                    }

                    UiButton {
                        text: "Abrir Chat"
                        iconName: "chat"
                        variant: "primary"
                        compact: true
                        onClicked: {
                            if (root.selectedProject) {
                                app.selectProject(root.selectedProject.id);
                                root.openChatRequested();
                            }
                        }
                    }
                }

                // Internal Project Workspace Sub-Tabs (wraps gracefully on 940px windows)
                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { idx: 0, icon: "plan",     label: "Instruções & Contexto" },
                            { idx: 1, icon: "sparkles", label: "Memória do Projeto" },
                            { idx: 2, icon: "sliders",  label: "Configurações" }
                        ]
                        delegate: Button {
                            id: wsTabBtn
                            height: 30
                            leftPadding: 11
                            rightPadding: 12
                            hoverEnabled: true
                            readonly property bool isActive: root.workspaceTab === modelData.idx
                            onClicked: {
                                root.workspaceTab = modelData.idx;
                                if (modelData.idx === 1) root.reloadProjectMemories();
                            }

                            background: Rectangle {
                                radius: 15
                                color: wsTabBtn.isActive ? Theme.accentMuted : (wsTabBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                                border.width: 1
                                border.color: wsTabBtn.isActive ? Theme.accentBorder : Theme.borderSubtle
                                Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                            }
                            contentItem: RowLayout {
                                spacing: 6
                                AppIcon { name: modelData.icon; size: Theme.iconXs; color: wsTabBtn.isActive ? Theme.accentText : Theme.textSecondary }
                                Label {
                                    text: modelData.label
                                    color: wsTabBtn.isActive ? Theme.accentText : Theme.textSecondary
                                    font.pixelSize: 12
                                    font.weight: wsTabBtn.isActive ? Font.DemiBold : Font.Medium
                                }
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Workspace Stack
                StackLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.fillHeight: true
                    currentIndex: root.workspaceTab
                    clip: true

                    // TAB 0: INSTRUÇÕES MARKDOWN + ARQUIVOS DE CONTEXTO ANEXÁVEIS
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 12

                        // Instructions Header
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 8
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 120
                                spacing: 1
                                Label { text: "Página de Instruções do Projeto (Markdown)"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 13; elide: Text.ElideRight; Layout.fillWidth: true; Layout.minimumWidth: 0 }
                                Label {
                                    text: "Salva no SQLite e injetada automaticamente no system prompt de todos os chats deste projeto (ideal para roteiros, estilo, arquitetura ou regras)."
                                    color: Theme.textMuted
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredWidth: 120
                                }
                            }
                            UiButton {
                                text: root.instructionsSavedToast ? "Salvo!" : "Salvar Instruções"
                                iconName: root.instructionsSavedToast ? "check" : "download"
                                variant: root.instructionsSavedToast ? "accentOutline" : "primary"
                                compact: true
                                onClicked: {
                                    if (root.selectedProject) {
                                        app.updateProjectInstructions(root.selectedProject.id, wsInstructionsArea.text);
                                        root.instructionsSavedToast = true;
                                        instrToastTimer.restart();
                                    }
                                }
                            }
                        }

                        // Large Markdown Editor
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 140
                            clip: true

                            Flickable {
                                id: instrScroll
                                anchors.fill: parent
                                clip: true
                                contentWidth: width
                                contentHeight: Math.max(height, wsInstructionsArea.implicitHeight)
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: StyledScrollBar {}
                                SmoothWheelHandler { flickable: instrScroll; stepPx: 120 }

                                TextArea {
                                    id: wsInstructionsArea
                                    objectName: "projectInstructionsArea"
                                    width: Math.max(0, instrScroll.width - 8)
                                    height: Math.max(instrScroll.height, implicitHeight)
                                    placeholderText: "Ex.: Você é co-roteirista desta série. Mantenha tom cinematográfico realista, diálogos curtos e consistência com a bíblia de personagens..."
                                    placeholderTextColor: Theme.textMuted
                                    color: Theme.textPrimary
                                    font.family: Theme.fontMono
                                    font.pixelSize: 12
                                    wrapMode: TextEdit.Wrap
                                    padding: 12
                                    background: Rectangle {
                                        radius: Theme.radiusSm
                                        color: Theme.bgCode
                                        border.color: wsInstructionsArea.activeFocus ? Theme.accent : Theme.borderSubtle
                                        border.width: 1
                                    }
                                }
                            }
                        }

                        // Attachable Context Files Section
                        GlassSurface {
                            variant: "elevated"
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(180, Math.max(96, ctxFilesCol.implicitHeight + 22))
                            radius: Theme.radiusSm
                            clip: true

                            ColumnLayout {
                                id: ctxFilesCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 8
                                    AppIcon { name: "paperclip"; size: Theme.iconXs; color: Theme.accent }
                                    Label {
                                        text: "Arquivos de Contexto Anexados (.md, .txt, .json...)"
                                        color: Theme.textPrimary
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 12
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        Layout.preferredWidth: 100
                                        elide: Text.ElideRight
                                    }
                                    UiButton {
                                        text: "Anexar..."
                                        iconName: "plus"
                                        variant: "secondary"
                                        compact: true
                                        onClicked: contextFileDialog.open()
                                    }
                                }

                                Label {
                                    visible: !root.selectedProject || !root.selectedProject.contextFiles || root.selectedProject.contextFiles.length === 0
                                    text: "Nenhum arquivo anexado. Anexe bíblias de projeto, especificações ou notas sem precisar configurar pasta de código."
                                    color: Theme.textMuted
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredWidth: 100
                                }

                                ListView {
                                    visible: root.selectedProject && root.selectedProject.contextFiles && root.selectedProject.contextFiles.length > 0
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    spacing: 4
                                    boundsBehavior: Flickable.StopAtBounds
                                    model: root.selectedProject ? root.selectedProject.contextFiles : []
                                    ScrollBar.vertical: StyledScrollBar {}

                                    delegate: Rectangle {
                                        width: ListView.view ? (ListView.view.width - 8) : 360
                                        height: 30
                                        radius: Theme.radiusXs
                                        color: Theme.bgSurface
                                        border.color: Theme.borderSubtle
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 4
                                            spacing: 8
                                            AppIcon { name: "box"; size: 12; color: Theme.accentText }
                                            Label { text: modelData.name; color: Theme.textPrimary; font.pixelSize: 11; font.weight: Font.Medium; elide: Text.ElideMiddle; Layout.fillWidth: true }
                                            Label { text: modelData.sizeText || ""; color: Theme.textMuted; font.family: Theme.fontMono; font.pixelSize: 10 }
                                            ToolButton {
                                                Layout.preferredWidth: 22; Layout.preferredHeight: 22; hoverEnabled: true
                                                ToolTip.visible: hovered; ToolTip.text: "Remover arquivo do projeto"
                                                onClicked: {
                                                    if (root.selectedProject) {
                                                        app.removeProjectContextFile(root.selectedProject.id, modelData.path);
                                                    }
                                                }
                                                background: Rectangle { radius: 4; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                                contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 11; color: parent.hovered ? Theme.danger : Theme.textMuted } }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // TAB 1: MEMÓRIA ESPECÍFICA DESTE PROJETO
                    ColumnLayout {
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                text: "Memórias Isoladas de " + (root.selectedProject ? root.selectedProject.name : "")
                                color: Theme.textPrimary
                                font.weight: Font.DemiBold
                                font.pixelSize: 13
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            UiButton {
                                text: "Memória Global..."
                                iconName: "settings"
                                variant: "ghost"
                                compact: true
                                onClicked: root.openGlobalMemoryRequested()
                            }
                            UiButton {
                                text: "Nova Memória"
                                iconName: "plus"
                                variant: "primary"
                                compact: true
                                onClicked: {
                                    projMemIdField.text = "0";
                                    projMemTitle.text = "";
                                    projMemContent.text = "";
                                    projMemPinned.checked = false;
                                    projMemPopup.open();
                                    projMemTitle.forceActiveFocus();
                                }
                            }
                        }

                        UiTextField {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
                            placeholderText: "Buscar nas memórias deste projeto..."
                            onTextChanged: { root.projMemorySearch = text; root.reloadProjectMemories() }
                        }

                        ListView {
                            id: projMemList
                            objectName: "projectMemoriesListView"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 8
                            boundsBehavior: Flickable.StopAtBounds
                            model: memoryManager.memories

                            SmoothWheelHandler { flickable: projMemList; stepPx: 135 }
                            ScrollBar.vertical: StyledScrollBar {}

                            Label {
                                anchors.centerIn: parent
                                width: parent.width - 32
                                visible: projMemList.count === 0
                                text: "Nenhuma memória registrada neste projeto ainda."
                                color: Theme.textMuted
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                            }

                            delegate: GlassSurface {
                                variant: "elevated"
                                accentBordered: modelData.pinned
                                width: ListView.view ? (ListView.view.width - 10) : 380
                                implicitHeight: pmCol.implicitHeight + 18
                                radius: Theme.radiusSm

                                ColumnLayout {
                                    id: pmCol
                                    anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                    anchors.margins: 10
                                    spacing: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label { text: modelData.title; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideRight }
                                        ToolButton {
                                            Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                            onClicked: { memoryManager.togglePin(modelData.id); root.reloadProjectMemories(); }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "pin"; size: 12; color: modelData.pinned ? Theme.accent : Theme.textMuted } }
                                        }
                                        ToolButton {
                                            Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                            onClicked: {
                                                projMemIdField.text = String(modelData.id);
                                                projMemTitle.text = modelData.title;
                                                projMemContent.text = modelData.content;
                                                projMemPinned.checked = modelData.pinned;
                                                projMemPopup.open();
                                            }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "edit"; size: 12; color: Theme.textSecondary } }
                                        }
                                        ToolButton {
                                            Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                            onClicked: { memoryManager.removeMemory(modelData.id); root.reloadProjectMemories(); }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "trash"; size: 12; color: parent.hovered ? Theme.danger : Theme.textMuted } }
                                        }
                                    }

                                    Label {
                                        text: modelData.content
                                        color: Theme.textSecondary
                                        font.pixelSize: 12
                                        wrapMode: Text.Wrap
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }

                    // TAB 2: CONFIGURAÇÕES DO PROJETO
                    Flickable {
                        id: projCfgScroll
                        clip: true
                        contentWidth: width
                        contentHeight: projCfgCol.implicitHeight + 24
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: projCfgScroll; stepPx: 120 }

                        ColumnLayout {
                            id: projCfgCol
                            width: Math.max(0, projCfgScroll.width - 12)
                            spacing: 10

                            Label { text: "Nome do Projeto:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            UiTextField { id: cfgName; Layout.fillWidth: true; placeholderText: "Nome do projeto" }

                            Label { text: "Descrição:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            UiTextField { id: cfgDesc; Layout.fillWidth: true; placeholderText: "Descrição curta opcional" }

                            Label { text: "Política de Memória do Projeto:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            DarkComboBox {
                                id: cfgMemMode
                                Layout.fillWidth: true
                                model: [
                                    "Memória Própria do Projeto (Isolada)",
                                    "Memória Global",
                                    "Global + Projeto (Combina ambas)",
                                    "Sem Memória (Efêmero)"
                                ]
                            }

                            Label { text: "Modo de Execução Padrão (novos chats):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            DarkComboBox {
                                id: cfgExecMode
                                Layout.fillWidth: true
                                model: [
                                    "Herdar padrão global",
                                    "Chat Puro",
                                    "Modo Plano (analisa e pergunta)",
                                    "Modo Agente (executa automático)"
                                ]
                            }

                            Label { text: "Pasta raiz no PC (working_dir — opcional):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                UiTextField { id: cfgWorkDir; Layout.fillWidth: true; placeholderText: "Opcional para projetos de código" }
                                UiButton { text: "Pasta..."; compact: true; onClicked: cfgWorkDirDialog.open() }
                            }

                            Label { text: "Arquivo de regras externo (.md — opcional):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                UiTextField { id: cfgRulesFile; Layout.fillWidth: true; placeholderText: "Opcional" }
                                UiButton { text: "Arquivo..."; compact: true; onClicked: cfgRulesFileDialog.open() }
                            }

                            Label { text: "Permissões de Ferramentas (Modo Plano / Fallback):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            DarkComboBox {
                                id: cfgPermMode
                                Layout.fillWidth: true
                                model: [
                                    "Perguntar tudo (ask_all)",
                                    "Leitura livre / Confirmar escrita e shell (read_free)",
                                    "Autônomo no working_dir (autonomous)"
                                ]
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 6
                                spacing: 8
                                Item { Layout.fillWidth: true }
                                UiButton {
                                    text: root.settingsSavedToast ? "Configurações Salvas!" : "Salvar Configurações do Projeto"
                                    iconName: root.settingsSavedToast ? "check" : "download"
                                    variant: "primary"
                                    onClicked: {
                                        if (!root.selectedProject) return;
                                        var memKeys = ["project_only", "global_only", "global_and_project", "off"];
                                        var execKeys = ["", "chat", "plan", "agent"];
                                        var permKeys = ["ask_all", "read_free", "autonomous"];
                                        app.updateProject(
                                            root.selectedProject.id,
                                            cfgName.text,
                                            cfgDesc.text,
                                            cfgWorkDir.text,
                                            cfgRulesFile.text,
                                            memKeys[cfgMemMode.currentIndex],
                                            permKeys[cfgPermMode.currentIndex],
                                            "__KEEP__",
                                            execKeys[cfgExecMode.currentIndex]
                                        );
                                        root.settingsSavedToast = true;
                                        cfgToastTimer.restart();
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // New Project Popup
    Popup {
        id: newProjPopup
        anchors.centerIn: parent
        width: Math.min(480, root.width - 40)
        modal: true
        padding: 16
        background: GlassSurface { variant: "popup"; radius: Theme.radiusMd; focused: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label { text: "Novo Projeto"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }
            UiTextField { id: newProjName; Layout.fillWidth: true; placeholderText: "Nome do Projeto (ex.: Roteiro Curta-Metragem)" }
            UiTextField { id: newProjDesc; Layout.fillWidth: true; placeholderText: "Descrição opcional" }

            Label { text: "Política de Memória:"; color: Theme.textSecondary; font.pixelSize: 12 }
            DarkComboBox {
                id: newProjMemMode
                Layout.fillWidth: true
                model: [
                    "Memória Própria do Projeto (Isolada)",
                    "Memória Global",
                    "Global + Projeto",
                    "Sem Memória"
                ]
            }

            Label { text: "Modo de Execução Padrão:"; color: Theme.textSecondary; font.pixelSize: 12 }
            DarkComboBox {
                id: newProjExecMode
                Layout.fillWidth: true
                model: ["Herdar padrão global", "Chat Puro", "Modo Plano", "Modo Agente"]
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                UiTextField { id: newProjWorkDir; Layout.fillWidth: true; placeholderText: "Pasta raiz no PC (opcional)" }
                UiButton { text: "Pasta..."; compact: true; onClicked: newWorkDirDialog.open() }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: newProjPopup.close() }
                UiButton {
                    text: "Criar Projeto"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        var memKeys = ["project_only", "global_only", "global_and_project", "off"];
                        var execKeys = ["", "chat", "plan", "agent"];
                        var newId = app.createProject(
                            newProjName.text,
                            newProjDesc.text,
                            newProjWorkDir.text,
                            "",
                            memKeys[newProjMemMode.currentIndex],
                            "read_free",
                            "",
                            execKeys[newProjExecMode.currentIndex]
                        );
                        if (newId > 0) root.selectedProjectId = newId;
                        newProjPopup.close();
                    }
                }
            }
        }
    }

    // Project Memory Editor Popup
    Popup {
        id: projMemPopup
        anchors.centerIn: parent
        width: Math.min(460, root.width - 40)
        modal: true
        padding: 16
        background: GlassSurface { variant: "popup"; radius: Theme.radiusMd; focused: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Text { id: projMemIdField; visible: false; text: "0" }

            Label {
                text: projMemIdField.text === "0" ? "Nova Memória do Projeto" : "Editar Memória do Projeto"
                color: Theme.textPrimary
                font.bold: true
                font.pixelSize: 15
            }

            UiTextField { id: projMemTitle; Layout.fillWidth: true; placeholderText: "Título curto" }

            TextArea {
                id: projMemContent
                Layout.fillWidth: true
                Layout.preferredHeight: 120
                placeholderText: "Fato, decisão ou detalhe exclusivo deste projeto..."
                placeholderTextColor: Theme.textMuted
                color: Theme.textPrimary
                font.pixelSize: 12
                wrapMode: TextEdit.Wrap
                padding: 10
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.bgSurface
                    border.color: projMemContent.activeFocus ? Theme.accent : Theme.borderSubtle
                }
            }

            UiCheckBox { id: projMemPinned; text: "Fixar no topo (sempre incluída no contexto do projeto)" }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: projMemPopup.close() }
                UiButton {
                    text: "Salvar"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        var mid = Number(projMemIdField.text);
                        if (mid === 0) {
                            memoryManager.addMemory("project", root.selectedProjectId, projMemTitle.text, projMemContent.text, projMemPinned.checked, "user");
                        } else {
                            memoryManager.editMemory(mid, projMemTitle.text, projMemContent.text, projMemPinned.checked);
                        }
                        projMemPopup.close();
                        root.reloadProjectMemories();
                    }
                }
            }
        }
    }
}
