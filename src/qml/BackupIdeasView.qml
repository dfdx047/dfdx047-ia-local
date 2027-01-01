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
    clip: true

    property string pendingRestorePath: ""
    property string pendingRestoreName: ""
    property bool roadmapSavedToast: false
    readonly property bool narrow: root.width < 860

    Timer {
        id: saveToastTimer
        interval: 1800
        onTriggered: root.roadmapSavedToast = false
    }

    FolderDialog {
        id: mirrorDialog
        onAccepted: settings.backupMirrorDir = selectedFolder.toString().replace("file://", "")
    }

    GridLayout {
        anchors.fill: parent
        anchors.margins: 20
        columns: root.narrow ? 1 : 2
        columnSpacing: 16
        rowSpacing: 16

        // LEFT: Backups & Safety Mirror
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "archive"; size: Theme.iconMd; color: Theme.accent }
                    Label {
                        text: "Backup & Restauração"
                        color: Theme.textPrimary
                        font.weight: Font.DemiBold
                        font.pixelSize: 16
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    UiButton {
                        text: backupManager.busy ? "Processando..." : "Criar Backup"
                        iconName: "download"
                        variant: "primary"
                        compact: true
                        enabled: !backupManager.busy
                        onClicked: backupManager.backupNow()
                    }
                }

                Label {
                    text: "Destino (.tar.zst + SHA-256): " + settings.backupsDir
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.family: Theme.fontMono
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    UiTextField {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        text: settings.backupMirrorDir
                        placeholderText: "Pasta espelho/nuvem opcional (Google Drive / rclone)"
                        onEditingFinished: settings.backupMirrorDir = text
                    }
                    UiButton {
                        text: "Escolher..."
                        variant: "secondary"
                        compact: true
                        onClicked: mirrorDialog.open()
                    }
                }

                Rectangle {
                    visible: backupManager.statusMessage.length > 0
                    Layout.fillWidth: true
                    implicitHeight: bakStatLbl.implicitHeight + 12
                    radius: Theme.radiusSm
                    color: Theme.accentMuted
                    border.color: Theme.accentBorder
                    Label {
                        id: bakStatLbl
                        anchors.fill: parent
                        anchors.margins: 6
                        text: backupManager.statusMessage
                        color: Theme.accentHover
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }

                ListView {
                    id: backupsList
                    objectName: "backupsListView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 6
                    boundsBehavior: Flickable.StopAtBounds
                    model: backupManager.backups

                    SmoothWheelHandler { flickable: backupsList; stepPx: 130 }
                    ScrollBar.vertical: StyledScrollBar {}

                    Label {
                        anchors.centerIn: parent
                        width: parent.width - 24
                        visible: backupsList.count === 0
                        text: "Nenhum backup encontrado ainda. Clique em \"Criar Backup\" para gerar um snapshot."
                        color: Theme.textMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                    }

                    delegate: Rectangle {
                        width: ListView.view ? (ListView.view.width - 10) : 340
                        height: 52
                        radius: Theme.radiusSm
                        color: Theme.bgBase
                        border.color: Theme.borderSubtle
                        border.width: 1
                        clip: true

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Label {
                                    text: modelData.name
                                    color: Theme.textPrimary
                                    font.weight: Font.Medium
                                    font.pixelSize: 12
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: modelData.date + " · " + modelData.sizeKiB.toFixed(1) + " KiB" + (modelData.hasSha256 ? " · SHA-256 OK" : "")
                                    color: Theme.textMuted
                                    font.pixelSize: 10
                                    font.family: Theme.fontMono
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            UiButton {
                                text: "Restaurar"
                                iconName: "upload"
                                variant: "secondary"
                                compact: true
                                enabled: !backupManager.busy
                                onClicked: {
                                    root.pendingRestorePath = modelData.path;
                                    root.pendingRestoreName = modelData.name;
                                    restoreConfirmPopup.open();
                                }
                            }
                        }
                    }
                }
            }
        }

        // RIGHT: Roadmap & Living Ideas Notes (docs/ROADMAP_IDEAS.md)
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "plan"; size: Theme.iconMd; color: Theme.accent }
                    Label {
                        text: "Notas & Ideias Futuras"
                        color: Theme.textPrimary
                        font.weight: Font.DemiBold
                        font.pixelSize: 16
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    UiButton {
                        text: root.roadmapSavedToast ? "Salvo!" : "Salvar .md"
                        iconName: root.roadmapSavedToast ? "check" : "download"
                        variant: root.roadmapSavedToast ? "accentOutline" : "secondary"
                        compact: true
                        onClicked: {
                            backupManager.saveRoadmap(roadmapEdit.text);
                            root.roadmapSavedToast = true;
                            saveToastTimer.restart();
                        }
                    }
                }

                // Quick Add Idea Bar (clean responsive layout)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        UiTextField {
                            id: ideaTitle
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
                            placeholderText: "Nova ideia..."
                        }
                        UiButton {
                            text: "Adicionar"
                            iconName: "plus"
                            variant: "primary"
                            compact: true
                            enabled: ideaTitle.text.trim().length > 0
                            onClicked: {
                                backupManager.appendIdea(ideaTitle.text, ideaDetails.text);
                                ideaTitle.clear();
                                ideaDetails.clear();
                            }
                        }
                    }
                    UiTextField {
                        id: ideaDetails
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        placeholderText: "Detalhes opcionais..."
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    SmoothWheelHandler { flickable: roadScroll.contentItem; stepPx: 130 }

                    ScrollView {
                        id: roadScroll
                        objectName: "roadmapScrollView"
                        anchors.fill: parent
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.vertical: StyledScrollBar {}

                        TextArea {
                            id: roadmapEdit
                            width: roadScroll.availableWidth - 8
                            text: backupManager.roadmapText
                            color: Theme.textSecondary
                            font.family: Theme.fontMono
                            font.pixelSize: 12
                            wrapMode: TextEdit.Wrap
                            padding: 10
                            background: Rectangle {
                                radius: Theme.radiusSm
                                color: Theme.bgCode
                                border.color: roadmapEdit.activeFocus ? Theme.borderFocus : Theme.borderSubtle
                            }
                        }
                    }
                }
            }
        }
    }

    // Confirmation Dialog before Restoring Backup
    Popup {
        id: restoreConfirmPopup
        anchors.centerIn: parent
        width: Math.min(420, root.width - 40)
        modal: true
        padding: 16
        background: GlassSurface { variant: "popup"; radius: Theme.radiusMd; focused: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            RowLayout {
                spacing: 8
                AppIcon { name: "alert"; size: Theme.iconMd; color: Theme.warning }
                Label { text: "Restaurar Backup"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }
            }
            Label {
                text: "Deseja restaurar \"" + root.pendingRestoreName + "\"? Os dados atuais (banco SQLite e configurações) serão substituídos por este snapshot."
                color: Theme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: restoreConfirmPopup.close() }
                UiButton {
                    text: "Confirmar Restauração"
                    variant: "danger"
                    compact: true
                    onClicked: {
                        restoreConfirmPopup.close();
                        backupManager.restoreBackup(root.pendingRestorePath);
                    }
                }
            }
        }
    }
}
