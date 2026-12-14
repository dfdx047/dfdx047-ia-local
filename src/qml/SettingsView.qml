import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    clip: true

    ColumnLayout {
        width: Math.min(root.width - 40, 820)
        x: 20
        y: 20
        spacing: 18

        Label {
            text: "Configurações — DFDX047"
            color: Theme.textPrimary
            font.pixelSize: 20
            font.bold: true
        }

        // Connection Group
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: connCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: connCol
                anchors.fill: parent; anchors.margins: 12; spacing: 10
                Label { text: "Conexão ao Servidor (Basalt-Ada / Remoto)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 14 }

                CheckBox {
                    text: "Usar servidor remoto (ex.: túnel SSH ou LAN no macOS)"
                    checked: settings.isRemote
                    onToggled: settings.isRemote = checked
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12.5; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 8

                    Label { text: "Host / URL:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true
                        text: settings.serverHost
                        onEditingFinished: settings.serverHost = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "Porta:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    SpinBox {
                        from: 1; to: 65535; editable: true
                        value: settings.serverPort
                        onValueModified: settings.serverPort = value
                    }

                    Label { text: "Alias do Modelo:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true
                        text: settings.modelAlias
                        onEditingFinished: settings.modelAlias = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true
                        text: settings.apiKey
                        echoMode: TextInput.PasswordEchoOnEdit
                        onEditingFinished: settings.apiKey = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }
                }
            }
        }

        // Rendering & Zero VRAM
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: renCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: renCol
                anchors.fill: parent; anchors.margins: 12; spacing: 8
                Label { text: "Orçamento de VRAM & Renderização"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 14 }
                CheckBox {
                    text: "Modo Zero VRAM (QSG_RHI_BACKEND=software — requer reiniciar o app)"
                    checked: settings.softwareRender
                    onToggled: settings.softwareRender = checked
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12.5; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                }
                Label {
                    text: "Plataforma atual: " + app.platformName
                    color: Theme.textMuted; font.pixelSize: 11.5
                }
            }
        }

        // Paths
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: pathCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: pathCol
                anchors.fill: parent; anchors.margins: 12; spacing: 8
                Label { text: "Caminhos Centralizados"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 14 }
                GridLayout {
                    Layout.fillWidth: true; columns: 2; columnSpacing: 12; rowSpacing: 8

                    Label { text: "Pasta IA Local:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.baseDir
                        onEditingFinished: settings.baseDir = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "Repositório DFDX047:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.repoDir
                        onEditingFinished: settings.repoDir = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "Espelho Backup/Nuvem:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.backupMirrorDir
                        placeholderText: "Opcional: pasta sincronizada (Google Drive / rclone)"
                        placeholderTextColor: Theme.textMuted
                        onEditingFinished: settings.backupMirrorDir = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }
                }
            }
        }

        Item { height: 24 }
    }
}
