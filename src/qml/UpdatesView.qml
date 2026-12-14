import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 14

    Item { Layout.preferredHeight: 4 }

    Label {
        Layout.leftMargin: 20
        text: "Atualizações — Basalt-Ada & DFDX047"
        color: Theme.textPrimary; font.pixelSize: 20; font.bold: true
    }

    RowLayout {
        Layout.fillWidth: true; Layout.leftMargin: 20; Layout.rightMargin: 20; spacing: 14

        // Section 1: Basalt-Ada Engine
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 260
            radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent; anchors.margins: 14; spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Motor Basalt-Ada (sm_89)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15; Layout.fillWidth: true }
                    CheckBox {
                        text: "Auto-check (6h)"
                        checked: settings.autoCheckUpdates
                        onToggled: settings.autoCheckUpdates = checked
                        contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter }
                    }
                }

                Label {
                    text: "Commit atual: " + (updateManager.basaltCommit || "?") + " — " + updateManager.basaltCommitTitle
                    color: Theme.textSecondary; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true
                }
                Label {
                    text: "Última verificação: " + (updateManager.lastCheckedAt || "N/A")
                    color: Theme.textMuted; font.pixelSize: 11
                }
                Label {
                    visible: updateManager.updateSummary.length > 0
                    text: updateManager.updateSummary
                    color: updateManager.hasUpdates ? Theme.accentHover : Theme.success
                    font.pixelSize: 12; font.bold: true
                }

                ListView {
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
                    maximumFlickVelocity: 5000; flickDeceleration: 2500
                    model: updateManager.availableUpdates
                    FastScroll { flickable: parent; stepPx: 120 }
                    delegate: Label {
                        width: ListView.view.width
                        text: "• " + modelData.name + ": " + modelData.old_sha + " → " + modelData.new_sha + " (" + modelData.title + ")"
                        color: Theme.textSecondary; font.pixelSize: 11; elide: Text.ElideRight
                    }
                }

                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    Button {
                        text: "Verificar Atualizações"
                        enabled: !updateManager.busy
                        onClicked: updateManager.checkBasaltUpdates()
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        text: "Atualizar Basalt-Ada (ia-update --restart)"
                        enabled: !updateManager.busy
                        onClicked: updateManager.applyBasaltUpdate()
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }
            }
        }

        // Section 2: DFDX047 App Self-Rebuild
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 260
            radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent; anchors.margins: 14; spacing: 8
                Label { text: "Aplicativo DFDX047 (CachyOS Nativo)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }
                Label {
                    text: "Commit Git: " + updateManager.appCommit
                    color: Theme.textSecondary; font.pixelSize: 12; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true
                }
                ScrollView {
                    id: chgScroll
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    FastScroll { flickable: chgScroll.contentItem; stepPx: 145 }
                    TextEdit {
                        width: parent.width
                        text: updateManager.changelogText
                        color: Theme.textSecondary; font.pixelSize: 12; readOnly: true; wrapMode: TextEdit.Wrap
                    }
                }
                Button {
                    text: "Recompilar e Reinstalar Localmente (./scripts/install-local.sh)"
                    enabled: !updateManager.busy
                    onClicked: updateManager.rebuildAndReinstallApp()
                    background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.accentHover; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
            }
        }
    }

    // Live Update Log
    Rectangle {
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 16
        radius: Theme.radiusMd; color: Theme.bgCode; border.color: Theme.borderSubtle

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Log de Atualização / Compilação"; color: Theme.textSecondary; font.pixelSize: 12; Layout.fillWidth: true }
                Button {
                    text: "Limpar"
                    onClicked: updateManager.clearLog()
                    background: Rectangle { radius: 4; color: Theme.bgElevated }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 11; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                }
            }
            ScrollView {
                id: updLogScroll
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                FastScroll { flickable: updLogScroll.contentItem; stepPx: 145 }
                TextEdit { width: parent.width; text: updateManager.liveLog; color: "#CBD5E1"; font.family: Theme.fontMono; font.pixelSize: 12; readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere }
            }
        }
    }
}
