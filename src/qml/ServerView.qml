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

    Flickable {
        id: pageScroll
        objectName: "serverScrollView"
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: contentCol.implicitHeight + 40
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: StyledScrollBar {}
        SmoothWheelHandler { flickable: pageScroll; stepPx: 140 }

        ColumnLayout {
            id: contentCol
            x: 20
            y: 20
            width: Math.max(0, pageScroll.width - 40)
            spacing: 16

                // Responsive Header + Action Buttons
                GridLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    columns: root.width < 740 ? 1 : 2
                    columnSpacing: 12
                    rowSpacing: 10

                    ColumnLayout {
                        spacing: 2
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Label {
                            text: "Servidor Basalt-Ada & Modelos"
                            color: Theme.textPrimary
                            font.pixelSize: 20
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                        Label {
                            text: settings.isRemote
                                  ? ("Conexão Remota: " + settings.serverBaseUrl)
                                  : ("Local Gerenciado: " + settings.serverBaseUrl)
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                    }

                    Flow {
                        Layout.fillWidth: root.width < 740
                        Layout.alignment: root.width < 740 ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                        spacing: 8

                        UiButton {
                            text: "Iniciar"
                            iconName: "play"
                            variant: "primary"
                            compact: true
                            enabled: !serverManager.operationInProgress && !settings.isRemote
                            onClicked: serverManager.startServer()
                        }
                        UiButton {
                            text: "Reiniciar"
                            iconName: "refresh"
                            variant: "secondary"
                            compact: true
                            enabled: !serverManager.operationInProgress && !settings.isRemote
                            onClicked: serverManager.restartServer()
                        }
                        UiButton {
                            text: "Parar"
                            iconName: "stop"
                            variant: "danger"
                            compact: true
                            enabled: !serverManager.operationInProgress && !settings.isRemote
                            onClicked: serverManager.stopServer()
                        }
                        UiButton {
                            text: "Trim VRAM"
                            iconName: "zap"
                            variant: "secondary"
                            compact: true
                            onClicked: serverManager.trimVram()
                        }
                    }
                }

                // Status Banner
                Rectangle {
                    visible: serverManager.statusBanner.length > 0
                    Layout.fillWidth: true
                    implicitHeight: bannerLbl.implicitHeight + 16
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Label {
                        id: bannerLbl
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        text: serverManager.statusBanner
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }

                // Responsive Telemetry Cards (4 columns wide, 2 columns compact)
                GridLayout {
                    Layout.fillWidth: true
                    columns: root.width >= 900 ? 4 : 2
                    columnSpacing: 12
                    rowSpacing: 12

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 88
                        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle; border.width: 1
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 12; spacing: 4
                            Label { text: "Status / Engine"; color: Theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: serverManager.serverLoaded ? "Online (Pronto)"
                                      : (serverManager.serverLoading ? ("Carregando " + serverManager.loadPercent + "%") : "Offline")
                                color: serverManager.serverLoaded ? Theme.success : (serverManager.serverLoading ? Theme.warning : Theme.danger)
                                font.pixelSize: 15; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Label {
                                text: "Ctx: " + Math.round(serverManager.serverMaxContext / 1024) + "k · " + (serverManager.serverImagesEnabled ? "Multimodal" : "Texto")
                                color: Theme.textSecondary; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 88
                        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle; border.width: 1
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 12; spacing: 5
                            Label { text: serverManager.gpuName || "VRAM GPU"; color: Theme.textMuted; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label {
                                text: (serverManager.vramUsedMiB / 1024.0).toFixed(2) + " / " + (serverManager.vramTotalMiB / 1024.0).toFixed(1) + " GiB"
                                color: Theme.textPrimary; font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 5; radius: 2.5; color: Theme.bgElevated
                                Rectangle {
                                    width: parent.width * Math.min(1.0, serverManager.vramUsedMiB / Math.max(1, serverManager.vramTotalMiB))
                                    height: parent.height; radius: 2.5
                                    color: (serverManager.vramUsedMiB / Math.max(1, serverManager.vramTotalMiB)) > 0.94 ? Theme.warning : Theme.accent
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 88
                        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle; border.width: 1
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 12; spacing: 5
                            Label { text: "RAM Sistema"; color: Theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: (serverManager.ramUsedMiB / 1024.0).toFixed(1) + " / " + (serverManager.ramTotalMiB / 1024.0).toFixed(1) + " GiB"
                                color: Theme.textPrimary; font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 5; radius: 2.5; color: Theme.bgElevated
                                Rectangle {
                                    width: parent.width * Math.min(1.0, serverManager.ramUsedMiB / Math.max(1, serverManager.ramTotalMiB))
                                    height: parent.height; radius: 2.5
                                    color: (serverManager.ramUsedMiB / Math.max(1, serverManager.ramTotalMiB)) > 0.88 ? Theme.warning : Theme.info
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 88
                        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle; border.width: 1
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 12; spacing: 4
                            Label { text: "App DFDX047 & Speed"; color: Theme.textMuted; font.pixelSize: 11 }
                            Label {
                                text: serverManager.appRssMiB.toFixed(1) + " MiB RSS"
                                color: serverManager.appRssMiB < 120 ? Theme.success : Theme.warning
                                font.pixelSize: 15; font.bold: true; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                            Label {
                                text: serverManager.currentTokPerSec > 0 ? (serverManager.currentTokPerSec.toFixed(1) + " tok/s ativo") : (settings.softwareRender ? "Modo Zero VRAM" : "Modo GPU Leve")
                                color: Theme.textSecondary; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true
                            }
                        }
                    }
                }

                // Profiles & Models Section
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: profCol.implicitHeight + 28
                    radius: Theme.radiusMd
                    color: Theme.bgSurface
                    border.color: Theme.borderSubtle
                    border.width: 1

                    ColumnLayout {
                        id: profCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                text: "Perfis de Servidor & Modelos"
                                color: Theme.textPrimary
                                font.weight: Font.DemiBold
                                font.pixelSize: 15
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            UiButton {
                                text: "Reescanear"
                                iconName: "refresh"
                                variant: "secondary"
                                compact: true
                                onClicked: modelScanner.rescan()
                            }
                            UiButton {
                                text: "Novo Perfil"
                                iconName: "plus"
                                variant: "primary"
                                compact: true
                                onClicked: {
                                    profEditor.openFor({
                                        id: 0, name: "Novo Preset", isRemote: false, host: "127.0.0.1", port: 8080,
                                        apiKey: "sk-local", modelAlias: "local",
                                        modelPath: modelScanner.basaltModels.length > 0 ? modelScanner.basaltModels[0].path : "",
                                        profPath: modelScanner.expertProfiles.length > 0 ? modelScanner.expertProfiles[0].path : "",
                                        maxContext: 262144, kvCache: "int8", ramReserveMiB: 3072, vramReserveMiB: 0,
                                        pleIo: "direct", residentExperts: true, drafter: "dflash2", specTokens: 8,
                                        visionMode: "dynamic", defaultEffort: "high", extraArgs: ""
                                    });
                                }
                            }
                        }

                        // Scanned files chips
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            Repeater {
                                model: modelScanner.basaltModels
                                delegate: Rectangle {
                                    height: 26
                                    width: Math.min(profCol.width, modRow.implicitWidth + 16)
                                    radius: 13
                                    color: Theme.bgElevated
                                    border.color: Theme.borderSubtle
                                    clip: true
                                    RowLayout {
                                        id: modRow
                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, parent.width - 12)
                                        spacing: 6
                                        AppIcon { name: "box"; size: 12; color: Theme.accentHover }
                                        Label {
                                            text: modelData.name + " (" + modelData.sizeGiB.toFixed(1) + " GiB)"
                                            color: Theme.textSecondary
                                            font.pixelSize: 10
                                            font.family: Theme.fontMono
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                            Repeater {
                                model: modelScanner.expertProfiles
                                delegate: Rectangle {
                                    height: 26
                                    width: Math.min(profCol.width, profRow.implicitWidth + 16)
                                    radius: 13
                                    color: Theme.bgElevated
                                    border.color: Theme.borderSubtle
                                    clip: true
                                    RowLayout {
                                        id: profRow
                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, parent.width - 12)
                                        spacing: 6
                                        AppIcon { name: "compass"; size: 12; color: Theme.textMuted }
                                        Label {
                                            text: modelData.name
                                            color: Theme.textMuted
                                            font.pixelSize: 10
                                            font.family: Theme.fontMono
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }

                        // Saved Profiles
                        Repeater {
                            model: modelScanner.serverProfiles
                            delegate: Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: cardRow.implicitHeight + 20
                                radius: Theme.radiusSm
                                color: modelData.isActive ? Theme.bgElevated : Theme.bgBase
                                border.color: modelData.isActive ? Theme.accentBorder : Theme.borderSubtle
                                border.width: 1
                                clip: true

                                ColumnLayout {
                                    id: cardRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 10
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            visible: modelData.isActive
                                            Layout.preferredWidth: 8
                                            Layout.preferredHeight: 8
                                            radius: 4
                                            color: Theme.accent
                                            Layout.alignment: Qt.AlignVCenter
                                        }

                                        Label {
                                            text: modelData.name
                                            color: modelData.isActive ? Theme.textPrimary : Theme.textSecondary
                                            font.weight: Font.DemiBold
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        UiButton {
                                            visible: !modelData.isActive
                                            text: "Ativar"
                                            variant: "primary"
                                            compact: true
                                            onClicked: modelScanner.activateProfile(modelData.id)
                                        }

                                        UiButton {
                                            text: "Configurar"
                                            iconName: "sliders"
                                            variant: "secondary"
                                            compact: true
                                            onClicked: profEditor.openFor(modelData)
                                        }

                                        ToolButton {
                                            visible: !modelData.isActive
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: 28
                                            hoverEnabled: true
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Excluir perfil"
                                            onClicked: modelScanner.deleteProfile(modelData.id)
                                            background: Rectangle { radius: Theme.radiusSm; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "trash"; size: 13; color: parent.hovered ? Theme.danger : Theme.textMuted } }
                                        }
                                    }

                                    Label {
                                        text: modelData.isRemote
                                              ? ("Remoto: " + modelData.host + ":" + modelData.port + " · alias=" + modelData.modelAlias)
                                              : ("ctx=" + Math.round(modelData.maxContext / 1024) + "k · kv=" + modelData.kvCache
                                                 + " · ram-res=" + modelData.ramReserveMiB + "M · ple-io=" + modelData.pleIo
                                                 + " · drafter=" + modelData.drafter + " (spec=" + modelData.specTokens + ")"
                                                 + (modelData.residentExperts ? " · resident-experts" : ""))
                                        color: Theme.textSecondary
                                        font.pixelSize: 11
                                        font.family: Theme.fontMono
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    RowLayout {
                                        visible: modelData.warning.length > 0
                                        Layout.fillWidth: true
                                        spacing: 6
                                        AppIcon { name: "alert"; size: Theme.iconXs; color: Theme.warning }
                                        Label {
                                            text: modelData.warning
                                            color: Theme.warning
                                            font.pixelSize: 11
                                            wrapMode: Text.Wrap
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Live Log Viewer
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 260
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
                                text: "Log ao vivo: " + (serverManager.currentLogPath || settings.logFilePath)
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.family: Theme.fontMono
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                            UiButton {
                                text: "Limpar"
                                variant: "ghost"
                                compact: true
                                onClicked: serverManager.clearLogView()
                            }
                        }

                        Flickable {
                            id: logScroll
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: width
                            contentHeight: logEdit.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: StyledScrollBar {}
                            SmoothWheelHandler { flickable: logScroll; stepPx: 130 }

                            TextEdit {
                                id: logEdit
                                width: Math.max(0, logScroll.width - 10)
                                text: serverManager.logText
                                color: "#CBD5E1"
                                font.pixelSize: 12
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

    // Visual Profile Flag Editor Popup (scrollable internally so it fits inside 620px windows)
    Popup {
        id: profEditor
        anchors.centerIn: parent
        width: Math.min(580, root.width - 40)
        height: Math.min(560, root.height - 40)
        modal: true
        padding: 16
        background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus; border.width: 1 }

        property var draft: ({})

        function openFor(data) {
            draft = Object.assign({}, data);
            edName.text = draft.name || "";
            edRemote.checked = !!draft.isRemote;
            edHost.text = draft.host || "127.0.0.1";
            edPort.value = draft.port || 8080;
            edModelPath.text = draft.modelPath || "";
            edProfPath.text = draft.profPath || "";
            var ctxVals = [32768, 65536, 131072, 262144];
            edCtx.currentIndex = Math.max(0, ctxVals.indexOf(draft.maxContext));
            var kvVals = ["int8", "k8v4", "k8v5", "fp16"];
            edKv.currentIndex = Math.max(0, kvVals.indexOf(draft.kvCache));
            var ramVals = [2048, 3072, 4096, 5120, 6144];
            edRamRes.currentIndex = Math.max(0, ramVals.indexOf(draft.ramReserveMiB));
            edVramRes.value = draft.vramReserveMiB || 0;
            edPle.currentIndex = (draft.pleIo === "ram") ? 1 : 0;
            edResExp.checked = draft.residentExperts !== false;
            var drVals = ["dflash2", "mtp", "auto", "none"];
            edDrafter.currentIndex = Math.max(0, drVals.indexOf(draft.drafter));
            edSpec.value = draft.specTokens || 8;
            edVision.currentIndex = (draft.visionMode === "off") ? 1 : 0;
            var effVals = ["off", "low", "high", "xhigh"];
            edEffort.currentIndex = Math.max(0, effVals.indexOf(draft.defaultEffort));
            open();
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Label {
                text: "Configurar Perfil & Flags Basalt-Ada"
                color: Theme.textPrimary
                font.bold: true
                font.pixelSize: 15
            }

            Flickable {
                id: profEdScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: profEdCol.implicitHeight + 8
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: StyledScrollBar {}
                SmoothWheelHandler { flickable: profEdScroll; stepPx: 110 }

                ColumnLayout {
                    id: profEdCol
                    width: Math.max(0, profEdScroll.width - 12)
                    spacing: 10

                    UiTextField { id: edName; Layout.fillWidth: true; placeholderText: "Nome do perfil" }
                    UiCheckBox { id: edRemote; text: "Perfil Remoto (OpenAI/Anthropic-compatible)" }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 8

                        Label { text: "Host:"; color: Theme.textSecondary; font.pixelSize: 12 }
                        UiTextField { id: edHost; Layout.fillWidth: true }

                        Label { text: "Porta:"; color: Theme.textSecondary; font.pixelSize: 12 }
                        DarkSpinBox { id: edPort; from: 1; to: 65535; editable: true }

                        Label { text: "Modelo .basalt:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        UiTextField { id: edModelPath; Layout.fillWidth: true; visible: !edRemote.checked }

                        Label { text: "Perfil .prof:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        UiTextField { id: edProfPath; Layout.fillWidth: true; visible: !edRemote.checked }

                        Label { text: "Contexto:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        DarkComboBox { id: edCtx; Layout.fillWidth: true; visible: !edRemote.checked; model: ["32k (32768)", "64k (65536)", "128k (131072)", "256k (262144)"] }

                        Label { text: "KV Cache:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        DarkComboBox { id: edKv; Layout.fillWidth: true; visible: !edRemote.checked; model: ["int8", "k8v4", "k8v5", "fp16"] }

                        Label { text: "--ram-reserve-mib:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        DarkComboBox { id: edRamRes; Layout.fillWidth: true; visible: !edRemote.checked; model: ["2048", "3072", "4096", "5120", "6144"] }

                        Label { text: "--vram-reserve-mib:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        DarkSpinBox { id: edVramRes; visible: !edRemote.checked; from: 0; to: 4096; stepSize: 256; editable: true }

                        Label { text: "--ple-io:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        DarkComboBox { id: edPle; Layout.fillWidth: true; visible: !edRemote.checked; model: ["direct", "ram"] }

                        Label { text: "Drafter / Spec:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        RowLayout {
                            visible: !edRemote.checked
                            spacing: 8
                            DarkComboBox { id: edDrafter; Layout.fillWidth: true; model: ["dflash2", "mtp", "auto", "none"] }
                            DarkSpinBox { id: edSpec; from: 1; to: 16; editable: true }
                        }

                        Label { text: "Visão / Esforço:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                        RowLayout {
                            visible: !edRemote.checked
                            spacing: 8
                            DarkComboBox { id: edVision; Layout.fillWidth: true; model: ["dynamic", "off"] }
                            DarkComboBox { id: edEffort; Layout.fillWidth: true; model: ["off", "low", "high", "xhigh"] }
                        }
                    }

                    UiCheckBox { id: edResExp; visible: !edRemote.checked; text: "--resident-experts (manter especialistas quentes na VRAM)" }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: profEditor.close() }
                UiButton {
                    text: "Salvar Perfil"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        var ctxVals = [32768, 65536, 131072, 262144];
                        var ramVals = [2048, 3072, 4096, 5120, 6144];
                        modelScanner.saveProfile({
                            id: profEditor.draft.id || 0,
                            name: edName.text,
                            isRemote: edRemote.checked,
                            host: edHost.text,
                            port: edPort.value,
                            apiKey: profEditor.draft.apiKey || "sk-local",
                            modelAlias: profEditor.draft.modelAlias || "local",
                            modelPath: edModelPath.text,
                            profPath: edProfPath.text,
                            maxContext: ctxVals[edCtx.currentIndex],
                            kvCache: edKv.currentText,
                            ramReserveMiB: Number(ramVals[edRamRes.currentIndex]),
                            vramReserveMiB: edVramRes.value,
                            pleIo: edPle.currentText,
                            residentExperts: edResExp.checked,
                            drafter: edDrafter.currentText,
                            specTokens: edSpec.value,
                            visionMode: edVision.currentText,
                            defaultEffort: edEffort.currentText,
                            isActive: !!profEditor.draft.isActive
                        });
                        profEditor.close();
                    }
                }
            }
        }
    }
}
