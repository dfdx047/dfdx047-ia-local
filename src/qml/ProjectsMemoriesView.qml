import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: root

    property var selectedProjectId: app.currentProjectId
    property string memoryScopeFilter: "" // "" | "global" | "project"
    property string memorySearch: ""

    function reloadMemories() {
        memoryManager.refresh(memoryScopeFilter,
                              memoryScopeFilter === "project" ? selectedProjectId : 0,
                              memorySearch);
    }

    Component.onCompleted: reloadMemories()

    FolderDialog {
        id: workDirDialog
        onAccepted: projWorkDir.text = selectedFolder.toString().replace("file://", "")
    }

    FileDialog {
        id: rulesFileDialog
        currentFolder: "file://" + settings.configsDir
        nameFilters: ["Markdown (*.md)", "All files (*)"]
        onAccepted: projRulesFile.text = selectedFile.toString().replace("file://", "")
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 16

        // LEFT COLUMN: Projects Manager
        Rectangle {
            Layout.preferredWidth: 380
            Layout.fillHeight: true
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "Projetos"
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Button {
                        text: "+ Novo Projeto"
                        onClicked: {
                            projIdField.text = "0"
                            projName.text = ""
                            projDesc.text = ""
                            projWorkDir.text = ""
                            projRulesFile.text = settings.configsDir + "/OPENCODE_CORE_RULES.md"
                            projMemMode.currentIndex = 0
                            projPermMode.currentIndex = 1
                            projEditorPopup.open()
                        }
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    maximumFlickVelocity: 5000
                    flickDeceleration: 2500
                    model: app.projects
                    FastScroll { flickable: parent; stepPx: 140 }

                    delegate: Rectangle {
                        width: ListView.view.width
                        implicitHeight: pCol.implicitHeight + 14
                        radius: Theme.radiusSm
                        color: modelData.id === root.selectedProjectId ? Theme.bgElevated : Theme.bgBase
                        border.color: modelData.id === root.selectedProjectId ? Theme.accent : Theme.borderSubtle

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                root.selectedProjectId = modelData.id
                                app.selectProject(modelData.id)
                                root.reloadMemories()
                            }
                        }

                        ColumnLayout {
                            id: pCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 8
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: modelData.name
                                    color: Theme.textPrimary
                                    font.bold: true
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Button {
                                    Layout.preferredHeight: 22
                                    onClicked: {
                                        projIdField.text = String(modelData.id)
                                        projName.text = modelData.name
                                        projDesc.text = modelData.description
                                        projWorkDir.text = modelData.workingDir
                                        projRulesFile.text = modelData.rulesFile
                                        var memList = ["project_only", "global_and_project", "global_only", "off"];
                                        projMemMode.currentIndex = Math.max(0, memList.indexOf(modelData.memoryMode));
                                        var permList = ["ask_all", "read_free", "autonomous"];
                                        projPermMode.currentIndex = Math.max(0, permList.indexOf(modelData.permissionMode));
                                        projEditorPopup.open();
                                    }
                                    background: Rectangle { radius: 4; color: Theme.bgHover }
                                    contentItem: Label { text: "Editar"; color: Theme.textSecondary; font.pixelSize: 10; leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter }
                                }
                                Button {
                                    Layout.preferredHeight: 22
                                    Layout.preferredWidth: 24
                                    onClicked: app.deleteProject(modelData.id)
                                    background: Rectangle { radius: 4; color: Theme.bgHover }
                                    contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 11 } }
                                }
                            }

                            Label {
                                visible: modelData.workingDir.length > 0
                                text: modelData.workingDir
                                color: Theme.textMuted
                                font.pixelSize: 10
                                font.family: Theme.fontMono
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }

                            Label {
                                text: "Memória: " + modelData.memoryMode + " · Permissão: " + modelData.permissionMode
                                color: Theme.textSecondary
                                font.pixelSize: 10
                            }
                        }
                    }
                }
            }
        }

        // RIGHT COLUMN: 2-Layer Memory Manager
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: "Memória Persistente (Global & Por Projeto)"
                        color: Theme.textPrimary
                        font.pixelSize: 16
                        font.bold: true
                        Layout.fillWidth: true
                    }

                    Button {
                        text: "Exportar .md"
                        onClicked: memoryManager.syncMarkdownExports()
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                    }

                    Button {
                        text: "+ Nova Memória"
                        onClicked: {
                            memIdField.text = "0"
                            memTitle.text = ""
                            memContent.text = ""
                            memPinned.checked = false
                            memScopeBox.currentIndex = (root.selectedProjectId > 0) ? 1 : 0
                            memEditorPopup.open()
                        }
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }

                // Filters Row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Button {
                        text: "Todas"
                        onClicked: { root.memoryScopeFilter = ""; root.reloadMemories() }
                        background: Rectangle { radius: 6; color: root.memoryScopeFilter === "" ? Theme.accentMuted : Theme.bgElevated; border.color: root.memoryScopeFilter === "" ? Theme.accent : Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        text: "Global"
                        onClicked: { root.memoryScopeFilter = "global"; root.reloadMemories() }
                        background: Rectangle { radius: 6; color: root.memoryScopeFilter === "global" ? Theme.accentMuted : Theme.bgElevated; border.color: root.memoryScopeFilter === "global" ? Theme.accent : Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        text: root.selectedProjectId > 0 ? ("Projeto #" + root.selectedProjectId) : "Projeto Atual"
                        enabled: root.selectedProjectId > 0
                        onClicked: { root.memoryScopeFilter = "project"; root.reloadMemories() }
                        background: Rectangle { radius: 6; color: root.memoryScopeFilter === "project" ? Theme.accentMuted : Theme.bgElevated; border.color: root.memoryScopeFilter === "project" ? Theme.accent : Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }

                    TextField {
                        Layout.fillWidth: true
                        placeholderText: "Buscar memórias..."
                        placeholderTextColor: Theme.textMuted
                        color: Theme.textPrimary
                        onTextChanged: { root.memorySearch = text; root.reloadMemories() }
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }
                }

                Label {
                    text: "Espelho Markdown: " + settings.dataDir + "/memories_export/"
                    color: Theme.textMuted
                    font.pixelSize: 10
                    font.family: Theme.fontMono
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    maximumFlickVelocity: 5000
                    flickDeceleration: 2500
                    model: memoryManager.memories
                    FastScroll { flickable: parent; stepPx: 145 }

                    delegate: Rectangle {
                        width: ListView.view.width
                        implicitHeight: mCol.implicitHeight + 16
                        radius: Theme.radiusSm
                        color: Theme.bgBase
                        border.color: modelData.pinned ? Theme.accent : Theme.borderSubtle

                        ColumnLayout {
                            id: mCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 8
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    height: 20
                                    width: scopeLbl.implicitWidth + 12
                                    radius: 10
                                    color: modelData.scope === "project" ? Theme.accentMuted : Theme.bgElevated
                                    Label {
                                        id: scopeLbl
                                        anchors.centerIn: parent
                                        text: modelData.scope === "project" ? ("Projeto #" + modelData.projectId) : "Global"
                                        color: modelData.scope === "project" ? Theme.accent : Theme.info
                                        font.pixelSize: 10
                                        font.bold: true
                                    }
                                }

                                Label {
                                    text: modelData.title
                                    color: Theme.textPrimary
                                    font.bold: true
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Button {
                                    Layout.preferredHeight: 22
                                    onClicked: memoryManager.togglePin(modelData.id)
                                    background: Rectangle { radius: 4; color: Theme.bgElevated }
                                    contentItem: RowLayout {
                                        spacing: 4
                                        OutlineIcon { name: "pin"; size: 11; opacity: modelData.pinned ? 1.0 : 0.45 }
                                        Label { text: modelData.pinned ? "Fixada" : "Fixar"; color: modelData.pinned ? Theme.warning : Theme.textMuted; font.pixelSize: 10; rightPadding: 4 }
                                    }
                                }
                                Button {
                                    Layout.preferredHeight: 22
                                    onClicked: {
                                        memIdField.text = String(modelData.id)
                                        memTitle.text = modelData.title
                                        memContent.text = modelData.content
                                        memPinned.checked = modelData.pinned
                                        memEditorPopup.open()
                                    }
                                    background: Rectangle { radius: 4; color: Theme.bgElevated }
                                    contentItem: Label { text: "Editar"; color: Theme.textSecondary; font.pixelSize: 10; leftPadding: 6; rightPadding: 6; verticalAlignment: Text.AlignVCenter }
                                }
                                Button {
                                    Layout.preferredHeight: 22
                                    Layout.preferredWidth: 24
                                    onClicked: memoryManager.removeMemory(modelData.id)
                                    background: Rectangle { radius: 4; color: Theme.bgElevated }
                                    contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 11 } }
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
        }
    }

    // Project Editor Popup
    Popup {
        id: projEditorPopup
        anchors.centerIn: parent
        width: 480
        modal: true
        padding: 16
        background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus }

        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            Text { id: projIdField; visible: false; text: "0" }

            Label { text: projIdField.text === "0" ? "Novo Projeto" : "Editar Projeto"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }

            TextField { id: projName; Layout.fillWidth: true; placeholderText: "Nome do Projeto"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            TextField { id: projDesc; Layout.fillWidth: true; placeholderText: "Descrição opcional"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }

            RowLayout {
                Layout.fillWidth: true
                TextField { id: projWorkDir; Layout.fillWidth: true; placeholderText: "Pasta raiz no PC (working_dir)"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
                Button {
                    text: "Pasta..."; onClicked: workDirDialog.open()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                TextField { id: projRulesFile; Layout.fillWidth: true; placeholderText: "Arquivo de regras .md (opcional)"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
                Button {
                    text: "Arquivo..."; onClicked: rulesFileDialog.open()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                }
            }

            Label { text: "Isolamento de Memória:"; color: Theme.textSecondary; font.pixelSize: 12 }
            DarkComboBox {
                id: projMemMode
                Layout.fillWidth: true
                model: ["project_only (Isolado do Projeto)", "global_and_project (Global + Projeto)", "global_only (Somente Global)", "off (Sem Memória)"]
            }

            Label { text: "Permissões do Agente Local:"; color: Theme.textSecondary; font.pixelSize: 12 }
            DarkComboBox {
                id: projPermMode
                Layout.fillWidth: true
                model: ["ask_all (Perguntar tudo)", "read_free (Leitura livre / Confirmar escrita e shell)", "autonomous (Autônomo no working_dir)"]
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: "Cancelar"; onClicked: projEditorPopup.close()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    text: "Salvar"
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        var memKeys = ["project_only", "global_and_project", "global_only", "off"];
                        var permKeys = ["ask_all", "read_free", "autonomous"];
                        var pid = Number(projIdField.text);
                        if (pid === 0) {
                            app.createProject(projName.text, projDesc.text, projWorkDir.text, projRulesFile.text, memKeys[projMemMode.currentIndex], permKeys[projPermMode.currentIndex]);
                        } else {
                            app.updateProject(pid, projName.text, projDesc.text, projWorkDir.text, projRulesFile.text, memKeys[projMemMode.currentIndex], permKeys[projPermMode.currentIndex]);
                        }
                        projEditorPopup.close();
                    }
                }
            }
        }
    }

    // Memory Editor Popup
    Popup {
        id: memEditorPopup
        anchors.centerIn: parent
        width: 440
        modal: true
        padding: 16
        background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus }

        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            Text { id: memIdField; visible: false; text: "0" }

            Label { text: memIdField.text === "0" ? "Nova Memória" : "Editar Memória"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }

            DarkComboBox {
                id: memScopeBox
                visible: memIdField.text === "0"
                Layout.fillWidth: true
                model: root.selectedProjectId > 0 ? ["global", "project"] : ["global"]
            }

            TextField { id: memTitle; Layout.fillWidth: true; placeholderText: "Título curto"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            TextArea { id: memContent; Layout.fillWidth: true; Layout.preferredHeight: 110; placeholderText: "Fato ou preferência..."; color: Theme.textPrimary; wrapMode: TextEdit.Wrap; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            CheckBox { id: memPinned; text: "Fixar no topo (sempre incluída)"; contentItem: Label { text: parent.text; color: Theme.textSecondary; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter } }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: "Cancelar"; onClicked: memEditorPopup.close()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    text: "Salvar"
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        var mid = Number(memIdField.text);
                        if (mid === 0) {
                            var sc = memScopeBox.currentText;
                            memoryManager.addMemory(sc, sc === "project" ? root.selectedProjectId : 0, memTitle.text, memContent.text, memPinned.checked, "user");
                        } else {
                            memoryManager.editMemory(mid, memTitle.text, memContent.text, memPinned.checked);
                        }
                        memEditorPopup.close();
                    }
                }
            }
        }
    }
}
