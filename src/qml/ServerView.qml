import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    clip: true
    FastScroll { flickable: root.contentItem; stepPx: 155 }

    ColumnLayout {
        width: Math.max(700, root.width - 40)
        x: 20
        y: 20
        spacing: 16

        // Header + Server Action Buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                spacing: 2
                Layout.fillWidth: true
                Label {
                    text: "Servidor Basalt-Ada, Modelos & Telemetria"
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: settings.isRemote
                          ? ("Conexão Remota: " + settings.serverBaseUrl)
                          : ("Local Gerenciado: " + settings.serverBaseUrl)
                    color: Theme.textSecondary
                    font.pixelSize: 12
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
                anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                text: serverManager.statusBanner
                color: Theme.textSecondary; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
            }
        }

        // Telemetry Cards
        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 12
            rowSpacing: 12

            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 84; radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle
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
                Layout.fillWidth: true; Layout.preferredHeight: 84; radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle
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
                Layout.fillWidth: true; Layout.preferredHeight: 84; radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle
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
                Layout.fillWidth: true; Layout.preferredHeight: 84; radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle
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

        // Profiles & Models Section
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: profCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                id: profCol
                anchors.fill: parent; anchors.margins: 12; spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Perfis de Servidor & Presets Visuais"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15; Layout.fillWidth: true }
                    Button {
                        text: "Reescanear Modelos"
                        onClicked: modelScanner.rescan()
                        background: Rectangle { radius: 6; color: Theme.bgElevated; border.color: Theme.borderSubtle }
                        contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                    }
                    Button {
                        text: "+ Novo Perfil"
                        onClicked: {
                            profEditor.openFor({
                                id: 0, name: "Novo Preset", isRemote: false, host: "127.0.0.1", port: 8080,
                                apiKey: "sk-local", modelAlias: "local",
                                modelPath: modelScanner.basaltModels.length > 0 ? modelScanner.basaltModels[0].path : "",
                                profPath: modelScanner.expertProfiles.length > 0 ? modelScanner.expertProfiles[0].path : "",
                                maxContext: 262144, kvCache: "int8", ramReserveMiB: 3072, vramReserveMiB: 0,
                                pleIo: "direct", residentExperts: true, drafter: "dflash2", specTokens: 8,
                                visionMode: "dynamic", defaultEffort: "high", extraArgs: ""
                            })
                        }
                        background: Rectangle { radius: 6; color: Theme.accent }
                        contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                    }
                }

                // Scanned files chips
                Flow {
                    Layout.fillWidth: true; spacing: 8
                    Repeater {
                        model: modelScanner.basaltModels
                        delegate: Rectangle {
                            height: 24; width: modRow.implicitWidth + 14; radius: 12
                            color: Theme.bgElevated; border.color: Theme.borderSubtle
                            RowLayout {
                                id: modRow; anchors.centerIn: parent; spacing: 5
                                OutlineIcon { name: "box"; size: 12; opacity: 0.75 }
                                Label {
                                    text: modelData.name + " (" + modelData.sizeGiB.toFixed(1) + " GiB)"
                                    color: Theme.textSecondary; font.pixelSize: 10; font.family: Theme.fontMono
                                }
                            }
                        }
                    }
                    Repeater {
                        model: modelScanner.expertProfiles
                        delegate: Rectangle {
                            height: 24; width: profRow.implicitWidth + 14; radius: 12
                            color: Theme.bgElevated; border.color: Theme.borderSubtle
                            RowLayout {
                                id: profRow; anchors.centerIn: parent; spacing: 5
                                OutlineIcon { name: "compass"; size: 12; opacity: 0.7 }
                                Label {
                                    text: modelData.name
                                    color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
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
                        implicitHeight: cardRow.implicitHeight + 16
                        radius: Theme.radiusSm
                        color: modelData.isActive ? Theme.bgElevated : Theme.bgBase
                        border.color: modelData.isActive ? Theme.accent : Theme.borderSubtle

                        ColumnLayout {
                            id: cardRow
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 8
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    text: (modelData.isActive ? "● " : "") + modelData.name
                                    color: modelData.isActive ? Theme.accentHover : Theme.textPrimary
                                    font.bold: true; font.pixelSize: 13; Layout.fillWidth: true
                                }
                                Button {
                                    visible: !modelData.isActive
                                    Layout.preferredHeight: 24
                                    onClicked: modelScanner.activateProfile(modelData.id)
                                    background: Rectangle { radius: 5; color: Theme.accent }
                                    contentItem: Label { text: "Ativar (1 clique)"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 11; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                                }
                                Button {
                                    Layout.preferredHeight: 24
                                    onClicked: profEditor.openFor(modelData)
                                    background: Rectangle { radius: 5; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                                    contentItem: Label { text: "Configurar"; color: Theme.textSecondary; font.pixelSize: 11; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                                }
                                Button {
                                    visible: !modelData.isActive
                                    Layout.preferredHeight: 24
                                    Layout.preferredWidth: 26
                                    onClicked: modelScanner.deleteProfile(modelData.id)
                                    background: Rectangle { radius: 5; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                                    contentItem: Item { OutlineIcon { anchors.centerIn: parent; name: "close"; size: 11 } }
                                }
                            }

                            Label {
                                text: modelData.isRemote
                                      ? ("Remoto: " + modelData.host + ":" + modelData.port + " · alias=" + modelData.modelAlias)
                                      : ("ctx=" + Math.round(modelData.maxContext / 1024) + "k · kv=" + modelData.kvCache
                                         + " · ram-res=" + modelData.ramReserveMiB + "M · ple-io=" + modelData.pleIo
                                         + " · drafter=" + modelData.drafter + " (spec=" + modelData.specTokens + ")"
                                         + (modelData.residentExperts ? " · resident-experts" : ""))
                                color: Theme.textSecondary; font.pixelSize: 11; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true
                            }

                            RowLayout {
                                visible: modelData.warning.length > 0
                                Layout.fillWidth: true; spacing: 6
                                OutlineIcon { name: "alert"; size: 13 }
                                Label {
                                    text: modelData.warning
                                    color: Theme.warning; font.pixelSize: 11; wrapMode: Text.Wrap; Layout.fillWidth: true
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

            ColumnLayout {
                anchors.fill: parent; anchors.margins: 10; spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Log ao vivo: " + settings.logFilePath; color: Theme.textSecondary; font.pixelSize: 12; font.family: Theme.fontMono; Layout.fillWidth: true; elide: Text.ElideMiddle }
                    Button {
                        text: "Limpar"
                        onClicked: serverManager.clearLogView()
                        background: Rectangle { radius: 4; color: Theme.bgElevated }
                        contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 11; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
                    }
                }
                ScrollView {
                    id: logScroll
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    FastScroll { flickable: logScroll.contentItem; stepPx: 145 }
                    TextEdit {
                        width: parent.width
                        text: serverManager.logText
                        color: "#CBD5E1"; font.pixelSize: 12; font.family: Theme.fontMono
                        readOnly: true; selectByMouse: true; wrapMode: TextEdit.WrapAnywhere
                    }
                }
            }
        }
    }

    // Visual Profile Flag Editor Popup
    Popup {
        id: profEditor
        anchors.centerIn: parent
        width: 560
        modal: true
        padding: 16
        background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus }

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
            var ramVals = [3072, 4096, 5120, 6144];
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
            anchors.fill: parent; spacing: 8
            Label { text: "Configurar Perfil & Flags Basalt-Ada"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }

            TextField { id: edName; Layout.fillWidth: true; placeholderText: "Nome do perfil"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            CheckBox { id: edRemote; text: "Perfil Remoto (OpenAI/Anthropic-compatible)"; contentItem: Label { text: parent.text; color: Theme.textSecondary; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter } }

            GridLayout {
                Layout.fillWidth: true; columns: 2; columnSpacing: 10; rowSpacing: 6
                Label { text: "Host:"; color: Theme.textSecondary; font.pixelSize: 12 }
                TextField { id: edHost; Layout.fillWidth: true; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }

                Label { text: "Porta:"; color: Theme.textSecondary; font.pixelSize: 12 }
                DarkSpinBox { id: edPort; from: 1; to: 65535; editable: true }

                Label { text: "Modelo .basalt:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                TextField { id: edModelPath; Layout.fillWidth: true; visible: !edRemote.checked; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }

                Label { text: "Perfil .prof:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                TextField { id: edProfPath; Layout.fillWidth: true; visible: !edRemote.checked; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }

                Label { text: "Contexto:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                DarkComboBox { id: edCtx; Layout.fillWidth: true; visible: !edRemote.checked; model: ["32k (32768)", "64k (65536)", "128k (131072)", "256k (262144)"] }

                Label { text: "KV Cache:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                DarkComboBox { id: edKv; Layout.fillWidth: true; visible: !edRemote.checked; model: ["int8", "k8v4", "k8v5", "fp16"] }

                Label { text: "--ram-reserve-mib:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                DarkComboBox { id: edRamRes; Layout.fillWidth: true; visible: !edRemote.checked; model: ["3072", "4096", "5120", "6144"] }

                Label { text: "--vram-reserve-mib:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                DarkSpinBox { id: edVramRes; visible: !edRemote.checked; from: 0; to: 4096; stepSize: 256; editable: true }

                Label { text: "--ple-io:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                DarkComboBox { id: edPle; Layout.fillWidth: true; visible: !edRemote.checked; model: ["direct", "ram"] }

                Label { text: "Drafter / Spec:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                RowLayout {
                    visible: !edRemote.checked
                    DarkComboBox { id: edDrafter; model: ["dflash2", "mtp", "auto", "none"] }
                    DarkSpinBox { id: edSpec; from: 1; to: 16; editable: true }
                }

                Label { text: "Visão / Esforço:"; color: Theme.textSecondary; font.pixelSize: 12; visible: !edRemote.checked }
                RowLayout {
                    visible: !edRemote.checked
                    DarkComboBox { id: edVision; model: ["dynamic", "off"] }
                    DarkComboBox { id: edEffort; model: ["off", "low", "high", "xhigh"] }
                }
            }

            CheckBox { id: edResExp; visible: !edRemote.checked; text: "--resident-experts"; contentItem: Label { text: parent.text; color: Theme.textSecondary; leftPadding: parent.indicator.width + 6; verticalAlignment: Text.AlignVCenter } }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: "Cancelar"
                    onClicked: profEditor.close()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    text: "Salvar Perfil"
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        var ctxVals = [32768, 65536, 131072, 262144];
                        var ramVals = [3072, 4096, 5120, 6144];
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
