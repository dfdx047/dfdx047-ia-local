import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 16

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                spacing: 2
                Layout.fillWidth: true
                Label {
                    text: "Servidor Basalt-Ada & Telemetria"
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: settings.isRemote
                          ? ("Conexão Remota: " + settings.serverBaseUrl)
                          : ("Local Gerenciado: " + settings.serverBaseUrl)
                    color: Theme.textSecondary
                    font.pixelSize: 12.5
                }
            }

            Button {
                text: "Iniciar"
                enabled: !serverManager.operationInProgress && !settings.isRemote
                onClicked: serverManager.startServer()
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.accentHover : Theme.accent }
                contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
            }
            Button {
                text: "Reiniciar"
                enabled: !serverManager.operationInProgress && !settings.isRemote
                onClicked: serverManager.restartServer()
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.bgHover : Theme.bgElevated; border.color: Theme.borderSubtle }
                contentItem: Label { text: parent.text; color: Theme.textPrimary; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }
            Button {
                text: "Parar"
                enabled: !serverManager.operationInProgress && !settings.isRemote
                onClicked: serverManager.stopServer()
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? "#4A2020" : Theme.bgElevated; border.color: Theme.borderSubtle }
                contentItem: Label { text: parent.text; color: Theme.danger; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }
            Button {
                text: "Trim VRAM"
                onClicked: serverManager.trimVram()
                background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.bgHover : Theme.bgElevated; border.color: Theme.borderSubtle }
                contentItem: Label { text: parent.text; color: Theme.textPrimary; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }
        }

        // Status Banner
        Rectangle {
            visible: serverManager.statusBanner.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: Theme.radiusSm
            color: Theme.bgElevated
            border.color: Theme.borderSubtle
            Label {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                text: serverManager.statusBanner
                color: Theme.textSecondary
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        // Telemetry Cards
        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 12
            rowSpacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 86
                radius: Theme.radiusMd
                color: Theme.bgSurface
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 4
                    Label { text: "Status / Engine"; color: Theme.textMuted; font.pixelSize: 11 }
                    Label {
                        text: serverManager.serverLoaded ? "Online (Pronto)"
                              : (serverManager.serverLoading ? ("Carregando " + serverManager.loadPercent + "%") : "Offline")
                        color: serverManager.serverLoaded ? Theme.success : (serverManager.serverLoading ? Theme.warning : Theme.danger)
                        font.pixelSize: 15; font.bold: true
                    }
                    Label {
                        text: "Ctx: " + Math.round(serverManager.serverMaxContext / 1024) + "k · " + (serverManager.serverImagesEnabled ? "Multimodal" : "Texto")
                        color: Theme.textSecondary; font.pixelSize: 11
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 86
                radius: Theme.radiusMd
                color: Theme.bgSurface
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 4
                    Label { text: serverManager.gpuName || "VRAM GPU"; color: Theme.textMuted; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label {
                        text: (serverManager.vramUsedMiB / 1024.0).toFixed(2) + " / " + (serverManager.vramTotalMiB / 1024.0).toFixed(1) + " GiB"
                        color: Theme.textPrimary; font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono
                    }
                    Rectangle {
                        Layout.fillWidth: true; height: 5; radius: 2.5; color: Theme.bgElevated
                        Rectangle {
                            width: parent.width * Math.min(1.0, serverManager.vramUsedMiB / Math.max(1, serverManager.vramTotalMiB))
                            height: parent.height; radius: 2.5
                            color: (serverManager.vramUsedMiB / Math.max(1, serverManager.vramTotalMiB)) > 0.94 ? Theme.warning : Theme.accent
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 86
                radius: Theme.radiusMd
                color: Theme.bgSurface
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 4
                    Label { text: "RAM Sistema"; color: Theme.textMuted; font.pixelSize: 11 }
                    Label {
                        text: (serverManager.ramUsedMiB / 1024.0).toFixed(1) + " / " + (serverManager.ramTotalMiB / 1024.0).toFixed(1) + " GiB"
                        color: Theme.textPrimary; font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono
                    }
                    Rectangle {
                        Layout.fillWidth: true; height: 5; radius: 2.5; color: Theme.bgElevated
                        Rectangle {
                            width: parent.width * Math.min(1.0, serverManager.ramUsedMiB / Math.max(1, serverManager.ramTotalMiB))
                            height: parent.height; radius: 2.5
                            color: (serverManager.ramUsedMiB / Math.max(1, serverManager.ramTotalMiB)) > 0.88 ? Theme.warning : Theme.info
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 86
                radius: Theme.radiusMd
                color: Theme.bgSurface
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 4
                    Label { text: "App DFDX047 & Speed"; color: Theme.textMuted; font.pixelSize: 11 }
                    Label {
                        text: serverManager.appRssMiB.toFixed(1) + " MiB RSS"
                        color: serverManager.appRssMiB < 120 ? Theme.success : Theme.warning
                        font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono
                    }
                    Label {
                        text: serverManager.currentTokPerSec > 0 ? (serverManager.currentTokPerSec.toFixed(1) + " tok/s ativo") : (settings.softwareRender ? "Modo Zero VRAM" : "Modo GPU Leve")
                        color: Theme.textSecondary; font.pixelSize: 11
                    }
                }
            }
        }

        // Live Log Viewer
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusMd
            color: Theme.bgCode
            border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "Log ao vivo: " + settings.logFilePath
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontMono
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                    }
                    Button {
                        text: "Limpar"
                        onClicked: serverManager.clearLogView()
                        background: Rectangle { radius: 4; color: Theme.bgElevated }
                        contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 11; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    TextEdit {
                        width: parent.width
                        text: serverManager.logText
                        color: "#CBD5E1"
                        font.pixelSize: 11.5
                        font.family: Theme.fontMono
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                    }
                }
            }
        }
    }
}
