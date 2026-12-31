// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    clip: true

    readonly property bool narrow: root.width < 880

    Component.onCompleted: {
        if (hubClient.reachable) {
            hubClient.refreshUnifiedUpdates();
        }
    }

    Flickable {
        id: pageScroll
        objectName: "updatesPageScroll"
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: Math.max(height, mainCol.implicitHeight + 40)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: StyledScrollBar {}
        SmoothWheelHandler { flickable: pageScroll; stepPx: 135 }

        ColumnLayout {
            id: mainCol
            x: 20
            y: 20
            width: Math.max(0, pageScroll.width - 40)
            height: Math.max(pageScroll.height - 40, implicitHeight)
            spacing: 14

        Label {
            text: "Atualizações — Basalt-Ada & DFDX047"
            color: Theme.textPrimary
            font.pixelSize: 20
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        // Top 2 Cards (2 columns wide, stacked cleanly on narrow windows)
        GridLayout {
            Layout.fillWidth: true
            columns: root.narrow ? 1 : 2
            columnSpacing: 14
            rowSpacing: 14

            // Section 1: Basalt-Ada Engine (ALL logic preserved intact)
            GlassSurface {
                variant: "card"
                Layout.fillWidth: true
                Layout.preferredHeight: root.narrow ? 215 : 265
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        AppIcon { name: "server"; size: Theme.iconSm; color: Theme.accent }
                        Label {
                            text: "Motor Basalt-Ada (sm_89)"
                            color: Theme.textPrimary
                            font.weight: Font.DemiBold
                            font.pixelSize: 15
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        UiCheckBox {
                            objectName: "autoCheckUpdatesBox"
                            text: "Auto-check (início + 6h)"
                            checked: settings.autoCheckUpdates
                            onToggled: settings.autoCheckUpdates = checked
                        }
                    }

                    Label {
                        text: "Commit atual: " + (updateManager.basaltCommit || "?") + " — " + updateManager.basaltCommitTitle
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Label {
                        text: "Última verificação: " + (updateManager.lastCheckedAt || "N/A")
                        color: Theme.textMuted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Label {
                        objectName: "updateSummaryLabel"
                        visible: updateManager.updateSummary.length > 0
                        text: updateManager.updateSummary
                        color: updateManager.checkFailed
                               ? Theme.danger
                               : (updateManager.hasUpdates ? Theme.accentHover : Theme.success)
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    ListView {
                        id: availUpdatesList
                        objectName: "updatesListView"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        boundsBehavior: Flickable.StopAtBounds
                        model: updateManager.availableUpdates

                        SmoothWheelHandler { flickable: availUpdatesList; stepPx: 115 }
                        ScrollBar.vertical: StyledScrollBar {}

                        delegate: Label {
                            width: ListView.view ? (ListView.view.width - 10) : 300
                            text: "• " + modelData.name + ": " + modelData.old_sha + " → " + modelData.new_sha + " (" + modelData.title + ")"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            elide: Text.ElideRight
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        UiButton {
                            objectName: "checkUpdatesBtn"
                            text: updateManager.busy ? "Verificando..." : "Verificar Atualizações"
                            iconName: "refresh"
                            variant: "secondary"
                            compact: true
                            enabled: !updateManager.busy
                            onClicked: updateManager.checkBasaltUpdates()
                        }
                        UiButton {
                            objectName: "applyBasaltUpdateBtn"
                            text: "Atualizar Basalt-Ada"
                            iconName: "download"
                            variant: "primary"
                            compact: true
                            enabled: !updateManager.busy
                            ToolTip.visible: hovered
                            ToolTip.text: "Executa ia-update --restart"
                            onClicked: updateManager.applyBasaltUpdate()
                        }
                    }
                }
            }

            // Section 2: DFDX047 App Self-Rebuild (ALL logic preserved intact)
            GlassSurface {
                variant: "card"
                Layout.fillWidth: true
                Layout.preferredHeight: root.narrow ? 215 : 265
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        AppIcon { name: "box"; size: Theme.iconSm; color: Theme.accent }
                        Label {
                            text: "Aplicativo DFDX047 (CachyOS Nativo)"
                            color: Theme.textPrimary
                            font.weight: Font.DemiBold
                            font.pixelSize: 15
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Label {
                        text: "Commit Git: " + updateManager.appCommit
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontMono
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Flickable {
                        id: chgScroll
                        objectName: "updatesChangelogScroll"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: chgEdit.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: chgScroll; stepPx: 125 }

                        TextEdit {
                            id: chgEdit
                            width: Math.max(0, chgScroll.width - 10)
                            text: updateManager.changelogText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontSans
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                        }
                    }

                    UiButton {
                        Layout.fillWidth: true
                        text: "Recompilar e Reinstalar Localmente"
                        iconName: "refresh"
                        variant: "accentOutline"
                        compact: true
                        enabled: !updateManager.busy
                        ToolTip.visible: hovered
                        ToolTip.text: "./scripts/install-local.sh"
                        onClicked: updateManager.rebuildAndReinstallApp()
                    }
                }
            }
        }

        // Unified Multimodal Engines Strip (stable-diffusion.cpp & ACE-Step-1.5 via dfdx047-hub)
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            implicitHeight: mmCol.implicitHeight + 24

            ColumnLayout {
                id: mmCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "layers"; size: Theme.iconSm; color: Theme.accent }
                    Label {
                        text: "Motores Multimodais (Hub Unificado)"
                        color: Theme.textPrimary
                        font.weight: Font.DemiBold
                        font.pixelSize: 14
                        Layout.fillWidth: true
                    }
                    UiButton {
                        compact: true
                        variant: "secondary"
                        iconName: "refresh"
                        text: "Verificar Todos"
                        enabled: hubClient.reachable && !hubClient.unifiedApplying
                        onClicked: hubClient.checkUnifiedUpdates()
                    }
                    UiButton {
                        compact: true
                        variant: "primary"
                        iconName: "download"
                        text: "Atualizar Todos"
                        enabled: hubClient.reachable && !hubClient.unifiedApplying
                        onClicked: hubClient.applyUnifiedUpdate("all")
                    }
                }

                Label {
                    visible: !hubClient.reachable
                    text: "dfdx047-hub offline (" + settings.hubUrl + "). Inicie dfdx047-hub.service para gerenciar atualizações de Imagem, Vídeo, Música e SFX."
                    color: Theme.textMuted
                    font.pixelSize: 11
                }

                GridLayout {
                    visible: hubClient.reachable
                    Layout.fillWidth: true
                    columns: root.narrow ? 1 : 2
                    columnSpacing: 10
                    rowSpacing: 10

                    Repeater {
                        model: hubClient.unifiedEngines
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 92
                            radius: Theme.radiusSm
                            color: Theme.bgElevated
                            border.color: modelData.has_update ? Theme.accentBorder : Theme.borderSubtle
                            border.width: 1

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label {
                                        text: modelData.name
                                        color: Theme.textPrimary
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Rectangle {
                                        width: 7; height: 7; radius: 3.5
                                        color: modelData.has_update ? Theme.warning : Theme.success
                                    }
                                }
                                Label {
                                    text: (modelData.local_short || "?") + " → " + (modelData.remote_short || "?")
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                }
                                Item { Layout.fillHeight: true }
                                UiButton {
                                    Layout.fillWidth: true
                                    compact: true
                                    variant: modelData.has_update ? "accentOutline" : "secondary"
                                    text: hubClient.unifiedApplying && hubClient.unifiedApplyTarget === modelData.id
                                          ? "Atualizando..."
                                          : (modelData.has_update ? "Atualizar" : "Recompilar")
                                    enabled: !hubClient.unifiedApplying && !!modelData.present
                                    onClicked: hubClient.applyUnifiedUpdate(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Live Update Log
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 190
            radius: Theme.radiusMd
            color: Theme.bgCode
            border.color: Theme.borderSubtle
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "terminal"; size: Theme.iconXs; color: Theme.textMuted }
                    Label {
                        text: "Log de Atualização / Compilação"
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    UiButton {
                        text: "Limpar"
                        variant: "ghost"
                        compact: true
                        onClicked: updateManager.clearLog()
                    }
                }

                Flickable {
                    id: updLogScroll
                    objectName: "updatesLogScroll"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: updLogEdit.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: StyledScrollBar {}
                    SmoothWheelHandler { flickable: updLogScroll; stepPx: 130 }

                    TextEdit {
                        id: updLogEdit
                        width: Math.max(0, updLogScroll.width - 10)
                        text: updateManager.liveLog
                        color: "#CBD5E1"
                        font.family: Theme.fontMono
                        font.pixelSize: 12
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                    }
                }
            }
        }
        }
    }
}
