import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    clip: true
    FastScroll { flickable: root.contentItem; stepPx: 155 }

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
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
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
                    DarkSpinBox {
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
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                }
                Label {
                    text: "Plataforma atual: " + app.platformName
                    color: Theme.textMuted; font.pixelSize: 12
                }
            }
        }

        // Voice STT (whisper.cpp CPU)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: sttCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: sttCol
                anchors.fill: parent; anchors.margins: 12; spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Digitação por Voz (whisper.cpp CPU · 0 MiB VRAM)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 14; Layout.fillWidth: true }
                    Button {
                        text: whisperWorker.binaryAvailable && whisperWorker.modelAvailable ? "Reinstalar / Atualizar" : "Instalar whisper.cpp (CPU)"
                        enabled: whisperWorker.state !== "installing"
                        onClicked: whisperWorker.installWhisperCpu()
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }

                Label {
                    text: "Binário: " + (whisperWorker.binaryAvailable ? "OK" : "Não instalado")
                          + "  |  Modelo: " + (whisperWorker.modelAvailable ? "OK (" + settings.sttModel + ")" : "Ausente")
                    color: (whisperWorker.binaryAvailable && whisperWorker.modelAvailable) ? Theme.success : Theme.warning
                    font.pixelSize: 12
                }

                GridLayout {
                    Layout.fillWidth: true; columns: 2; columnSpacing: 12; rowSpacing: 8

                    Label { text: "Microfone:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        textRole: "description"
                        model: whisperWorker.inputDevices
                        onActivated: function(idx) {
                            if (model[idx]) settings.sttDeviceId = model[idx].id;
                        }
                    }

                    Label { text: "Modelo CPU:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        model: ["small-q5_1", "base-q5_1", "medium-q5_0"]
                        currentIndex: Math.max(0, model.indexOf(settings.sttModel))
                        onActivated: function(idx) { settings.sttModel = model[idx] }
                    }

                    Label { text: "Idioma:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        model: ["pt", "auto", "en"]
                        currentIndex: Math.max(0, model.indexOf(settings.sttLanguage))
                        onActivated: function(idx) { settings.sttLanguage = model[idx] }
                    }

                    Label { text: "Atalho de Voz:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.sttShortcut
                        onEditingFinished: settings.sttShortcut = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }
                }

                CheckBox {
                    text: "Enviar mensagem automaticamente ao terminar de ditar"
                    checked: settings.sttAutoSend
                    onToggled: settings.sttAutoSend = checked
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                }
                CheckBox {
                    text: "Modo Segurar para Falar (Push-to-Talk no botão de microfone)"
                    checked: settings.sttPushToTalk
                    onToggled: settings.sttPushToTalk = checked
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                }
                Label {
                    visible: whisperWorker.statusMessage.length > 0
                    text: whisperWorker.statusMessage
                    color: Theme.textMuted; font.pixelSize: 11
                }
            }
        }

        // Web Search Provider (No Browser)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: webCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: webCol
                anchors.fill: parent; anchors.margins: 12; spacing: 8
                Label { text: "Pesquisa Web Nativa (Zero Chromium)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 14 }

                GridLayout {
                    Layout.fillWidth: true; columns: 2; columnSpacing: 12; rowSpacing: 8

                    Label { text: "Provedor:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        model: ["ddg", "searxng", "brave", "tavily"]
                        currentIndex: Math.max(0, model.indexOf(settings.webProvider))
                        onActivated: function(idx) { settings.webProvider = model[idx] }
                    }

                    Label { text: "SearXNG URL:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.searxngUrl
                        onEditingFinished: settings.searxngUrl = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "Brave API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.braveApiKey; echoMode: TextInput.PasswordEchoOnEdit
                        placeholderText: "Opcional"
                        placeholderTextColor: Theme.textMuted
                        onEditingFinished: settings.braveApiKey = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }

                    Label { text: "Tavily API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                    TextField {
                        Layout.fillWidth: true; text: settings.tavilyApiKey; echoMode: TextInput.PasswordEchoOnEdit
                        placeholderText: "Opcional"
                        placeholderTextColor: Theme.textMuted
                        onEditingFinished: settings.tavilyApiKey = text
                        color: Theme.textPrimary
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                    }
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
