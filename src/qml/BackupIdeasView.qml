import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: root
    spacing: 16

    FolderDialog {
        id: mirrorDialog
        onAccepted: settings.backupMirrorDir = selectedFolder.toString().replace("file://", "")
    }

    // LEFT: Backups & Safety Mirror
    Rectangle {
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.leftMargin: 20; Layout.topMargin: 20; Layout.bottomMargin: 20
        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 14; spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Label { text: "Backup & Restauração (.tar.zst + SHA-256)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 16; Layout.fillWidth: true }
                Button {
                    text: backupManager.busy ? "Processando..." : "Criar Backup Agora"
                    enabled: !backupManager.busy
                    onClicked: backupManager.backupNow()
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
            }

            Label {
                text: "Destino principal: " + settings.backupsDir
                color: Theme.textMuted; font.pixelSize: 11; font.family: Theme.fontMono; elide: Text.ElideMiddle; Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true; spacing: 6
                TextField {
                    Layout.fillWidth: true; text: settings.backupMirrorDir
                    placeholderText: "Pasta espelho/nuvem opcional (Google Drive / rclone)"
                    placeholderTextColor: Theme.textMuted
                    onEditingFinished: settings.backupMirrorDir = text
                    color: Theme.textPrimary
                    background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                }
                Button {
                    text: "Escolher..."; onClicked: mirrorDialog.open()
                    background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
            }

            Label {
                visible: backupManager.statusMessage.length > 0
                text: backupManager.statusMessage
                color: Theme.accentHover; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true
            }

            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
                maximumFlickVelocity: 5000; flickDeceleration: 2500
                model: backupManager.backups
                FastScroll { flickable: parent; stepPx: 135 }
                delegate: Rectangle {
                    width: ListView.view.width; height: 48; radius: 6; color: Theme.bgBase; border.color: Theme.borderSubtle
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 1
                            Label { text: modelData.name; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true }
                            Label {
                                text: modelData.date + " · " + modelData.sizeKiB.toFixed(1) + " KiB" + (modelData.hasSha256 ? " · SHA-256 OK" : "")
                                color: Theme.textMuted; font.pixelSize: 10
                            }
                        }
                        Button {
                            text: "Restaurar"
                            enabled: !backupManager.busy
                            onClicked: backupManager.restoreBackup(modelData.path)
                            background: Rectangle { radius: 5; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                            contentItem: Label { text: parent.text; color: Theme.warning; font.bold: true; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                        }
                    }
                }
            }
        }
    }

    // RIGHT: Roadmap & Living Ideas Notes (docs/ROADMAP_IDEAS.md)
    Rectangle {
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.rightMargin: 20; Layout.topMargin: 20; Layout.bottomMargin: 20
        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 14; spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Label { text: "Notas & Ideias Futuras (ROADMAP_IDEAS.md)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 16; Layout.fillWidth: true }
                Button {
                    text: "Salvar Markdown"
                    onClicked: backupManager.saveRoadmap(roadmapEdit.text)
                    background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
            }

            // Quick Add Idea Bar
            RowLayout {
                Layout.fillWidth: true; spacing: 6
                TextField { id: ideaTitle; Layout.preferredWidth: 180; placeholderText: "Nova ideia..."; placeholderTextColor: Theme.textMuted; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle } }
                TextField { id: ideaDetails; Layout.fillWidth: true; placeholderText: "Detalhes opcionais..."; placeholderTextColor: Theme.textMuted; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle } }
                Button {
                    text: "+ Adicionar"
                    onClicked: {
                        backupManager.appendIdea(ideaTitle.text, ideaDetails.text);
                        ideaTitle.clear();
                        ideaDetails.clear();
                    }
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
            }

            ScrollView {
                id: roadScroll
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                FastScroll { flickable: roadScroll.contentItem; stepPx: 145 }
                TextArea {
                    id: roadmapEdit
                    width: parent.width
                    text: backupManager.roadmapText
                    color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12
                    wrapMode: TextEdit.Wrap
                    background: Rectangle { radius: 6; color: Theme.bgCode; border.color: Theme.borderSubtle }
                }
            }
        }
    }
}
