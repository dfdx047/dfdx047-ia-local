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
    objectName: "settingsRoot"
    clip: true

    // 0: Geral | 1: Temas | 2: Memória | 3: Benchmarks | 4: Backup & Ideias
    property int activeSubTab: 0
    property string memoryScopeFilter: "" // "" | "global" | "project"
    property var memoryProjectFilterId: 0
    property string memorySearch: ""

    function reloadMemories() {
        memoryManager.refresh(memoryScopeFilter,
                              memoryScopeFilter === "project" ? memoryProjectFilterId : 0,
                              memorySearch);
    }

    onActiveSubTabChanged: {
        if (activeSubTab === 2) {
            reloadMemories();
        }
    }

    ColorDialog {
        id: accentColorDialog
        title: "Escolher Cor Predominante"
        selectedColor: settings.accentColor
        onAccepted: {
            var hex = selectedColor.toString();
            if (hex.length === 9 && hex.startsWith("#")) {
                hex = "#" + hex.slice(3);
            }
            settings.accentColor = hex.toUpperCase();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Unified Top Sub-Tab Navigation Bar
        GlassSurface {
            variant: "panel"
            Layout.fillWidth: true
            implicitHeight: topHeaderCol.implicitHeight + 18
            z: 5

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }

            ColumnLayout {
                id: topHeaderCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    AppIcon { name: "settings"; size: Theme.iconMd; color: Theme.accent }
                    Label {
                        text: "Configurações"
                        color: Theme.textPrimary
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                    Label {
                        text: "·  DFDX047"
                        color: Theme.textMuted
                        font.pixelSize: 13
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                }

                // Responsive Clean Sub-Tabs Pill Bar
                Flow {
                    objectName: "settingsSubTabBar"
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { idx: 0, icon: "sliders",  label: "Geral" },
                            { idx: 1, icon: "sparkles", label: "Temas" },
                            { idx: 2, icon: "box",      label: "Memória" },
                            { idx: 3, icon: "chart",    label: "Benchmarks" },
                            { idx: 4, icon: "archive",  label: "Backup & Ideias" }
                        ]

                        delegate: Button {
                            id: subTabBtn
                            objectName: "settingsSubTabBtn_" + modelData.idx
                            height: 32
                            leftPadding: 12
                            rightPadding: 13
                            hoverEnabled: true
                            readonly property bool isActive: root.activeSubTab === modelData.idx
                            onClicked: root.activeSubTab = modelData.idx

                            background: Rectangle {
                                radius: 16
                                color: subTabBtn.isActive ? Theme.accentMuted
                                       : (subTabBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                                border.width: 1
                                border.color: subTabBtn.isActive ? Theme.accentBorder
                                              : (subTabBtn.hovered ? Theme.borderFocus : Theme.borderSubtle)
                                Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                                Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                            }

                            contentItem: RowLayout {
                                spacing: 6
                                AppIcon {
                                    name: modelData.icon
                                    size: Theme.iconXs
                                    color: subTabBtn.isActive ? Theme.accentText : (subTabBtn.hovered ? Theme.textPrimary : Theme.textSecondary)
                                }
                                Label {
                                    text: modelData.label
                                    color: subTabBtn.isActive ? Theme.accentText : (subTabBtn.hovered ? Theme.textPrimary : Theme.textSecondary)
                                    font.pixelSize: 12
                                    font.weight: subTabBtn.isActive ? Font.DemiBold : Font.Medium
                                }
                            }
                        }
                    }
                }
            }
        }

        // Sub-Tab Stack
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.activeSubTab
            clip: true

            // =================================================================
            // SUB-TAB 0: GERAL
            // =================================================================
            Flickable {
                id: geralScroll
                objectName: "settingsScrollView"
                clip: true
                contentWidth: width
                contentHeight: settingsCol.implicitHeight + 48
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: StyledScrollBar {}
                SmoothWheelHandler { flickable: geralScroll; stepPx: 145 }

                ColumnLayout {
                    id: settingsCol
                    width: Math.min(Math.max(0, geralScroll.width - 40), 1180)
                    x: Math.max(20, (geralScroll.width - width) / 2)
                    y: 20
                    spacing: 14

                    // Global Chat Defaults (Execution Mode, Web Search, Effort)
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: defaultsCol.implicitHeight + 28

                        ColumnLayout {
                            id: defaultsCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "compass"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Padrões Globais de Novos Chats"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Modo de execução padrão:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    readonly property var execKeys: ["chat", "plan", "agent"]
                                    model: ["Chat Puro", "Modo Plano (analisa e pergunta)", "Modo Agente (executa automático)"]
                                    currentIndex: Math.max(0, execKeys.indexOf(settings.defaultExecutionMode))
                                    onActivated: function(idx) { settings.defaultExecutionMode = execKeys[idx] }
                                }

                                Label { text: "Motor LLM padrão do Chat:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    objectName: "defaultChatEngineCombo"
                                    Layout.fillWidth: true
                                    readonly property var engineKeys: ["ask", "qwen4", "glimmer", "last"]
                                    model: ["Perguntar ao enviar", "Qwen4-35B-A3B", "Muse Glimmer 1.5", "Último LLM usado"]
                                    currentIndex: Math.max(0, engineKeys.indexOf(settings.defaultChatEngine))
                                    onActivated: function(idx) { settings.defaultChatEngine = engineKeys[idx] }
                                }

                                Label { text: "Esforço de pensamento padrão:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    objectName: "defaultEffortCombo"
                                    Layout.fillWidth: true
                                    model: ["off", "low", "medium", "high", "xhigh"]
                                    currentIndex: Math.max(0, model.indexOf(settings.defaultEffort))
                                    onActivated: function(idx) { settings.defaultEffort = model[idx] }
                                }

                                Label { text: "Limite de passos do Agente por turno:"; color: Theme.textSecondary; font.pixelSize: 12; Layout.alignment: Qt.AlignTop; topPadding: 6 }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        UiSwitch {
                                            id: stepLimitSwitch
                                            objectName: "agentStepLimitSwitch"
                                            text: "Limitar passos por turno"
                                            checked: settings.agentStepLimitEnabled
                                            onToggled: {
                                                if (checked && settings.agentMaxSteps <= 0) {
                                                    settings.agentMaxSteps = 25;
                                                }
                                                settings.agentStepLimitEnabled = checked;
                                            }
                                        }

                                        Rectangle {
                                            objectName: "agentStepLimitUnlimitedBadge"
                                            visible: !settings.agentStepLimitEnabled
                                            Layout.preferredHeight: 20
                                            Layout.preferredWidth: unlimitedBadgeLbl.implicitWidth + 14
                                            radius: 10
                                            color: Theme.accentMuted
                                            border.color: Theme.accentBorder
                                            border.width: 1

                                            Label {
                                                id: unlimitedBadgeLbl
                                                anchors.centerIn: parent
                                                text: "Ilimitado"
                                                color: Theme.accentText
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                            }
                                        }

                                        Item { Layout.fillWidth: true }
                                    }

                                    DarkSpinBox {
                                        id: agentMaxStepsSpin
                                        objectName: "agentMaxStepsSpinBox"
                                        Layout.fillWidth: true
                                        enabled: settings.agentStepLimitEnabled
                                        opacity: enabled ? 1.0 : 0.45
                                        from: 0
                                        to: 500
                                        stepSize: 5
                                        editable: true
                                        value: settings.agentMaxSteps
                                        textFromValue: function(value, locale) { return value <= 0 ? "Ilimitado" : (value + " passos"); }
                                        valueFromText: function(text, locale) {
                                            var t = text.trim().toLowerCase();
                                            if (t === "ilimitado" || t === "0" || t === "") return 0;
                                            var n = parseInt(t, 10);
                                            return isNaN(n) ? 25 : n;
                                        }
                                        onValueModified: settings.agentMaxSteps = value
                                    }
                                }

                                Label { text: "Timeout padrão de comando shell:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 3600
                                    stepSize: 15
                                    editable: true
                                    value: settings.agentShellTimeoutSec
                                    textFromValue: function(value, locale) { return value <= 0 ? "Ilimitado" : (value + " s"); }
                                    valueFromText: function(text, locale) {
                                        var t = text.trim().toLowerCase();
                                        if (t === "ilimitado" || t === "0" || t === "") return 0;
                                        var n = parseInt(t, 10);
                                        return isNaN(n) ? 60 : n;
                                    }
                                    onValueModified: settings.agentShellTimeoutSec = value
                                }

                                Label { text: "Limite para anexar texto como Conteúdo:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    objectName: "inlineFileMaxKbSpinBox"
                                    Layout.fillWidth: true
                                    from: 4
                                    to: 2048
                                    stepSize: 16
                                    editable: true
                                    value: settings.inlineFileMaxKb
                                    textFromValue: function(value, locale) { return value + " KiB"; }
                                    valueFromText: function(text, locale) {
                                        var t = text.trim().toLowerCase();
                                        var n = parseInt(t, 10);
                                        return isNaN(n) ? 64 : n;
                                    }
                                    onValueModified: settings.inlineFileMaxKb = value
                                }
                            }

                            UiCheckBox {
                                text: "Manter Pesquisa Web Nativa ativada por padrão em novos chats"
                                checked: settings.defaultWebSearch
                                onToggled: settings.defaultWebSearch = checked
                            }

                            UiCheckBox {
                                text: "Estilo direto e sem emojis (tom técnico e objetivo no system prompt)"
                                checked: settings.directStyleNoEmoji
                                onToggled: settings.directStyleNoEmoji = checked
                            }

                            UiCheckBox {
                                text: "Abrir painel lateral automaticamente durante ações de código e artefatos"
                                checked: settings.autoOpenInspector
                                onToggled: settings.autoOpenInspector = checked
                            }

                            UiCheckBox {
                                text: "Habilitar ferramentas de Artefatos versionados e Exportação de arquivos"
                                checked: settings.artifactsEnabled
                                onToggled: settings.artifactsEnabled = checked
                            }

                            UiCheckBox {
                                text: "Ativar Resumo .md de sessão (RESUMO_SESSAO.md) por padrão em novos chats"
                                checked: settings.defaultMarkdownSummary
                                onToggled: settings.defaultMarkdownSummary = checked
                            }
                        }
                    }

                    // Auto-Compact & Hard Context Ceiling Card
                    GlassSurface {
                        objectName: "autoCompactSettingsCard"
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: autoCompactCol.implicitHeight + 28

                        ColumnLayout {
                            id: autoCompactCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "layers"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Auto-Compact & Limite de Contexto"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            UiSwitch {
                                id: autoCompactSwitch
                                objectName: "autoCompactEnabledSwitch"
                                text: "Compactar contexto automaticamente antes de atingir o limite"
                                checked: settings.autoCompactEnabled
                                onToggled: settings.autoCompactEnabled = checked
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8
                                enabled: settings.autoCompactEnabled
                                opacity: enabled ? 1.0 : 0.5

                                Label { text: "Limiar percentual de compactação:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    objectName: "autoCompactThresholdPercentSpinBox"
                                    Layout.fillWidth: true
                                    from: 50
                                    to: 95
                                    stepSize: 2
                                    editable: true
                                    value: settings.autoCompactThresholdPercent
                                    textFromValue: function(value, locale) { return value + "%"; }
                                    valueFromText: function(text, locale) {
                                        var n = parseInt(text.trim(), 10);
                                        return isNaN(n) ? 88 : n;
                                    }
                                    onValueModified: settings.autoCompactThresholdPercent = value
                                }

                                Label { text: "Teto fixo em tokens (0 = usar %):"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    objectName: "autoCompactFixedTokensSpinBox"
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 245760
                                    stepSize: 8192
                                    editable: true
                                    value: settings.autoCompactFixedTokens
                                    textFromValue: function(value, locale) { return value <= 0 ? "Automático (%)" : (value + " tok"); }
                                    valueFromText: function(text, locale) {
                                        var t = text.trim().toLowerCase();
                                        if (t === "" || t === "0" || t.indexOf("auto") === 0) return 0;
                                        var n = parseInt(t, 10);
                                        return isNaN(n) ? 0 : n;
                                    }
                                    onValueModified: settings.autoCompactFixedTokens = value
                                }

                                Label { text: "Mensagens recentes preservadas:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    objectName: "autoCompactKeepRecentSpinBox"
                                    Layout.fillWidth: true
                                    from: 1
                                    to: 20
                                    stepSize: 1
                                    editable: true
                                    value: settings.autoCompactKeepRecentMessages
                                    textFromValue: function(value, locale) { return value + (value === 1 ? " mensagem" : " mensagens"); }
                                    valueFromText: function(text, locale) {
                                        var n = parseInt(text.trim(), 10);
                                        return isNaN(n) ? 4 : n;
                                    }
                                    onValueModified: settings.autoCompactKeepRecentMessages = value
                                }
                            }

                            UiCheckBox {
                                objectName: "autoCompactSaveToMemoryCheckBox"
                                text: "Salvar resumo/checkpoint na memória ativa antes de compactar"
                                checked: settings.autoCompactSaveToMemory
                                onToggled: settings.autoCompactSaveToMemory = checked
                            }

                            Label {
                                text: "Gera resumo estruturado ao atingir o gatilho (padrão 88% ≈ 231k de 256k), libera KV cache via /v1/trim e mantém todo o histórico antigo visível na tela. Trava rígida impede sempre requisições acima do limite efetivo."
                                color: Theme.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Connection Group
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: connCol.implicitHeight + 28

                        ColumnLayout {
                            id: connCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "server"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Conexão ao Servidor (Basalt-Ada / Remoto)"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            UiCheckBox {
                                text: "Usar servidor remoto (ex.: túnel SSH ou LAN no macOS)"
                                checked: settings.isRemote
                                onToggled: settings.isRemote = checked
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Host / URL:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.serverHost
                                    onEditingFinished: settings.serverHost = text
                                }

                                Label { text: "Porta:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkSpinBox {
                                    from: 1; to: 65535; editable: true
                                    value: settings.serverPort
                                    onValueModified: settings.serverPort = value
                                }

                                Label { text: "Alias do Modelo:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.modelAlias
                                    onEditingFinished: settings.modelAlias = text
                                }

                                Label { text: "API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.apiKey
                                    echoMode: TextInput.PasswordEchoOnEdit
                                    onEditingFinished: settings.apiKey = text
                                }

                                Label { text: "URL do Hub (PC/Mac):"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    placeholderText: "http://127.0.0.1:8079 (Mac: http://192.168.1.76:8079)"
                                    text: settings.hubUrl
                                    onEditingFinished: settings.hubUrl = text
                                }

                                Label { text: "Token do Hub:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    placeholderText: "Auto (local) ou cole de configs/hub_token"
                                    text: settings.hubToken
                                    echoMode: TextInput.PasswordEchoOnEdit
                                    onEditingFinished: settings.hubToken = text
                                }
                            }
                        }
                    }

                    // Qwen3-TTS Voice Engine (Local 8003 + LAN Remote Mac mini M4)
                    GlassSurface {
                        objectName: "settingsVoiceCard"
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: voiceCfgCol.implicitHeight + 28

                        ColumnLayout {
                            id: voiceCfgCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                AppIcon { name: "volume-2"; size: Theme.iconSm; color: Theme.accent }
                                Label {
                                    text: "Motor de Voz (Qwen3-TTS · Porta 8003)"
                                    color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14
                                    Layout.fillWidth: true
                                }
                                UiButton {
                                    objectName: "settingsVoiceTestBtn"
                                    compact: true; variant: "accentOutline"; iconName: "refresh"
                                    text: "Testar /health"
                                    onClicked: studio.testVoiceConnection()
                                }
                            }

                            Label {
                                text: "URL efetiva: " + hubClient.endpointForEngine("voz")
                                      + "  ·  Deixe o campo abaixo vazio para derivar automaticamente (Local 127.0.0.1:8003 ou Remoto <host>:8003). O botão \"Ouvir em voz alta\" do Chat continua usando Piper TTS em CPU (0 MiB VRAM)."
                                color: Theme.textMuted; font.pixelSize: 11; wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "URL do Motor de Voz:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    objectName: "settingsVoiceUrlField"
                                    Layout.fillWidth: true
                                    placeholderText: "Auto (Local: http://127.0.0.1:8003 · Remoto: http://192.168.1.76:8003)"
                                    text: settings.voiceApiUrl
                                    onEditingFinished: settings.voiceApiUrl = text
                                }

                                Label { text: "Idioma padrão:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    objectName: "settingsVoiceLangCombo"
                                    Layout.fillWidth: true
                                    model: studio.voiceLanguages()
                                    currentIndex: Math.max(0, model.indexOf(settings.voiceDefaultLanguage))
                                    onActivated: settings.voiceDefaultLanguage = currentText
                                }

                                Label { text: "Sample Rate padrão:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    UiButton {
                                        objectName: "settingsVoiceSr48Btn"
                                        Layout.fillWidth: true; compact: true
                                        text: "48 kHz (DaVinci Resolve)"
                                        variant: settings.voiceDefaultSampleRate >= 44100 ? "accentOutline" : "secondary"
                                        onClicked: settings.voiceDefaultSampleRate = 48000
                                    }
                                    UiButton {
                                        objectName: "settingsVoiceSr24Btn"
                                        Layout.fillWidth: true; compact: true
                                        text: "24 kHz (Nativo)"
                                        variant: settings.voiceDefaultSampleRate < 44100 ? "accentOutline" : "secondary"
                                        onClicked: settings.voiceDefaultSampleRate = 24000
                                    }
                                }

                                Label { text: "Pasta de exportação:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    UiTextField {
                                        objectName: "settingsVoiceOutDirField"
                                        Layout.fillWidth: true
                                        text: settings.studioVoiceOutDir
                                        onEditingFinished: settings.studioVoiceOutDir = text
                                    }
                                    UiButton {
                                        compact: true; variant: "secondary"; text: "Pasta..."
                                        onClicked: {
                                            var d = nativeDialog.selectFolder("Escolher pasta de exportação de Voz", settings.studioVoiceOutDir);
                                            if (d.length > 0) settings.studioVoiceOutDir = d;
                                        }
                                    }
                                    UiButton {
                                        compact: true; variant: "ghost"; iconName: "rotate-ccw"
                                        onClicked: settings.resetStudioOutDir("voz")
                                    }
                                }
                            }

                            Label {
                                objectName: "settingsVoiceHealthLabel"
                                visible: studio.voiceHealthStatus.length > 0
                                text: studio.voiceHealthStatus
                                color: studio.voiceHealthOk ? Theme.success : Theme.warning
                                font.pixelSize: 11; font.family: Theme.fontMono
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Rendering & Zero VRAM
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: renCol.implicitHeight + 28

                        ColumnLayout {
                            id: renCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 8

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "zap"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Orçamento de VRAM & Renderização"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            UiCheckBox {
                                text: "Modo Zero VRAM (QSG_RHI_BACKEND=software — requer reiniciar o app)"
                                checked: settings.softwareRender
                                onToggled: settings.softwareRender = checked
                            }

                            UiCheckBox {
                                text: "Blur real da janela no compositor KDE Plasma Wayland (KWin, apenas modo GPU)"
                                checked: settings.kwinBlurEnabled
                                onToggled: settings.kwinBlurEnabled = checked
                            }

                            Label {
                                text: "Plataforma: " + app.platformName
                                      + "  ·  Renderização atual: " + (settings.softwareRenderActive ? "Software (0 MiB VRAM)" : "GPU")
                                      + "  ·  KWin Blur: " + (settings.kwinBlurSupported ? "Suportado" : "Fallback leve")
                                color: Theme.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Voice STT (whisper.cpp CPU)
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: sttCol.implicitHeight + 28

                        ColumnLayout {
                            id: sttCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                AppIcon { name: "mic"; size: Theme.iconSm; color: Theme.accent }
                                Label {
                                    text: "Digitação por Voz (whisper.cpp CPU · 0 MiB VRAM)"
                                    color: Theme.textPrimary
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                UiButton {
                                    text: whisperWorker.binaryAvailable && whisperWorker.modelAvailable ? "Reinstalar / Atualizar" : "Instalar whisper.cpp"
                                    iconName: "download"
                                    variant: "primary"
                                    compact: true
                                    enabled: whisperWorker.state !== "installing"
                                    onClicked: whisperWorker.installWhisperCpu()
                                }
                            }

                            Label {
                                text: "Binário: " + (whisperWorker.binaryAvailable ? "OK" : "Não instalado")
                                      + "  ·  Modelo: " + (whisperWorker.modelAvailable ? "OK (" + settings.sttModel + ")" : "Ausente")
                                color: (whisperWorker.binaryAvailable && whisperWorker.modelAvailable) ? Theme.success : Theme.warning
                                font.pixelSize: 12
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Microfone:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    textRole: "description"
                                    model: whisperWorker.inputDevices
                                    currentIndex: {
                                        var devs = whisperWorker.inputDevices;
                                        if (!devs || devs.length === 0) return -1;
                                        for (var i = 0; i < devs.length; ++i) {
                                            if (devs[i].id === settings.sttDeviceId) return i;
                                        }
                                        return 0;
                                    }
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
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.sttShortcut
                                    onEditingFinished: settings.sttShortcut = text
                                }
                            }

                            UiCheckBox {
                                text: "Enviar mensagem automaticamente ao terminar de ditar"
                                checked: settings.sttAutoSend
                                onToggled: settings.sttAutoSend = checked
                            }
                            UiCheckBox {
                                text: "Modo Segurar para Falar (Push-to-Talk no botão de microfone)"
                                checked: settings.sttPushToTalk
                                onToggled: settings.sttPushToTalk = checked
                            }
                            Label {
                                visible: whisperWorker.statusMessage.length > 0
                                text: whisperWorker.statusMessage
                                color: Theme.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // Web Search Provider (No Browser)
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: webCol.implicitHeight + 28

                        ColumnLayout {
                            id: webCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "globe"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Pesquisa Web Nativa (Zero Chromium)"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Provedor:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    model: ["ddg", "searxng", "brave", "tavily"]
                                    currentIndex: Math.max(0, model.indexOf(settings.webProvider))
                                    onActivated: function(idx) { settings.webProvider = model[idx] }
                                }

                                Label { text: "SearXNG URL:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.searxngUrl
                                    onEditingFinished: settings.searxngUrl = text
                                }

                                Label { text: "Brave API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.braveApiKey
                                    echoMode: TextInput.PasswordEchoOnEdit
                                    placeholderText: "Opcional"
                                    onEditingFinished: settings.braveApiKey = text
                                }

                                Label { text: "Tavily API Key:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.tavilyApiKey
                                    echoMode: TextInput.PasswordEchoOnEdit
                                    placeholderText: "Opcional"
                                    onEditingFinished: settings.tavilyApiKey = text
                                }
                            }
                        }
                    }

                    // Centralized Paths
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: pathCol.implicitHeight + 28

                        ColumnLayout {
                            id: pathCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                spacing: 8
                                AppIcon { name: "folder"; size: Theme.iconSm; color: Theme.accent }
                                Label { text: "Caminhos Centralizados"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 14
                                rowSpacing: 8

                                Label { text: "Pasta IA Local:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.baseDir
                                    onEditingFinished: settings.baseDir = text
                                }

                                Label { text: "Repositório DFDX047:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.repoDir
                                    onEditingFinished: settings.repoDir = text
                                }

                                Label { text: "Espelho Backup/Nuvem:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.backupMirrorDir
                                    placeholderText: "Opcional: pasta sincronizada (Google Drive / rclone)"
                                    onEditingFinished: settings.backupMirrorDir = text
                                }

                                Label { text: "Pasta de Exportações:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                UiTextField {
                                    Layout.fillWidth: true
                                    text: settings.exportsDir
                                    placeholderText: "/mnt/jogos/IA Local/exports"
                                    onEditingFinished: settings.exportsDir = text
                                }
                            }
                        }
                    }
                }
            }

            // =================================================================
            // SUB-TAB 1: TEMAS (Liquid Glass + Sólido + Cor Predominante)
            // =================================================================
            Flickable {
                id: themesScroll
                objectName: "themesScrollView"
                clip: true
                contentWidth: width
                contentHeight: themesCol.implicitHeight + 48
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: StyledScrollBar {}
                SmoothWheelHandler { flickable: themesScroll; stepPx: 145 }

                ColumnLayout {
                    id: themesCol
                    width: Math.min(Math.max(0, themesScroll.width - 40), 1180)
                    x: Math.max(20, (themesScroll.width - width) / 2)
                    y: 20
                    spacing: 14

                    // Live Theme Preview Banner
                    GlassSurface {
                        variant: "card"
                        accentBordered: true
                        Layout.fillWidth: true
                        implicitHeight: previewCol.implicitHeight + 28

                        ColumnLayout {
                            id: previewCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                AppIcon { name: "sparkles"; size: Theme.iconSm; color: Theme.accent }
                                Label {
                                    text: "Prévia ao Vivo — " + (Theme.isGlass ? "Liquid Glass" : "Sólido") + " · " + settings.accentColor
                                    color: Theme.textPrimary
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 14
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                UiButton {
                                    text: "Restaurar Padrão"
                                    iconName: "rotate-ccw"
                                    variant: "secondary"
                                    compact: true
                                    onClicked: settings.resetThemeDefaults()
                                }
                            }

                            // Mini interactive UI sample showing surfaces, pills, bubble, and primary CTA
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 112
                                radius: Theme.radiusMd
                                clip: true
                                border.width: 1
                                border.color: Theme.borderSubtle
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: Theme.bgCanvasTop }
                                    GradientStop { position: 1.0; color: Theme.bgCanvasBottom }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 12

                                    // Mini Sidebar preview
                                    GlassSurface {
                                        variant: "sidebar"
                                        radius: Theme.radiusSm
                                        border.width: 1
                                        border.color: Theme.borderSubtle
                                        Layout.preferredWidth: 132
                                        Layout.fillHeight: true

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 6
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 22; radius: 6
                                                color: Theme.accent
                                                Label { anchors.centerIn: parent; text: "+ Novo Chat"; color: Theme.textOnAccent; font.pixelSize: 10; font.bold: true }
                                            }
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 20; radius: 5
                                                color: Theme.bgElevated
                                                RowLayout {
                                                    anchors.fill: parent; anchors.leftMargin: 6; spacing: 5
                                                    Rectangle { width: 3; height: 10; radius: 1.5; color: Theme.accent }
                                                    Label { text: "Chat Ativo"; color: Theme.textPrimary; font.pixelSize: 10 }
                                                }
                                            }
                                            Item { Layout.fillHeight: true }
                                        }
                                    }

                                    // Mini Chat & Composer preview
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        spacing: 8

                                        GlassSurface {
                                            variant: "elevated"
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 36
                                            radius: Theme.radiusSm
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 8
                                                Rectangle { width: 18; height: 18; radius: 5; color: Theme.accentMuted; border.color: Theme.accentBorder; AppIcon { anchors.centerIn: parent; name: "sparkles"; size: 11; color: Theme.accentText } }
                                                Label { text: "Leitura nítida em superfícies translúcidas com borda especular."; color: Theme.textPrimary; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                                            }
                                        }

                                        GlassSurface {
                                            variant: "composer"
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 40
                                            radius: Theme.radiusMd
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8; spacing: 6
                                                Rectangle {
                                                    height: 24; width: 72; radius: 12; color: Theme.accentMuted; border.color: Theme.accentBorder
                                                    Row { anchors.centerIn: parent; spacing: 4; AppIcon { name: "terminal"; size: 11; color: Theme.accentText } Label { text: "Agente"; color: Theme.accentText; font.pixelSize: 10; font.weight: Font.Medium } }
                                                }
                                                Rectangle {
                                                    height: 24; width: 64; radius: 12; color: Theme.bgElevated; border.color: Theme.borderSubtle
                                                    Row { anchors.centerIn: parent; spacing: 4; AppIcon { name: "sparkles"; size: 11; color: Theme.accentText } Label { text: "xhigh"; color: Theme.textPrimary; font.pixelSize: 10; font.weight: Font.Medium } }
                                                }
                                                Item { Layout.fillWidth: true }
                                                Rectangle {
                                                    height: 24; width: 64; radius: 7; color: Theme.accent
                                                    Label { anchors.centerIn: parent; text: "Enviar"; color: Theme.textOnAccent; font.pixelSize: 10; font.bold: true }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Theme Mode Selector: Liquid Glass (Default) vs Solid
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: modeSelCol.implicitHeight + 28

                        ColumnLayout {
                            id: modeSelCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 10

                            Label { text: "Estilo Visual"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: themesCol.width < 560 ? 1 : 2
                                columnSpacing: 12
                                rowSpacing: 12

                                // Card 1: Liquid Glass
                                GlassSurface {
                                    id: glassModeCard
                                    objectName: "themeCardLiquidGlass"
                                    variant: "elevated"
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 180
                                    Layout.minimumWidth: 0
                                    implicitHeight: gmCol.implicitHeight + 24
                                    accentBordered: settings.themeMode === "liquid_glass"
                                    hovered: gmMouse.containsMouse

                                    MouseArea {
                                        id: gmMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: settings.themeMode = "liquid_glass"
                                    }

                                    ColumnLayout {
                                        id: gmCol
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                        anchors.margins: 12
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Label { text: "Liquid Glass (Padrão)"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 13; Layout.fillWidth: true }
                                            Rectangle {
                                                visible: settings.themeMode === "liquid_glass"
                                                Layout.preferredHeight: 20; Layout.preferredWidth: 54; radius: 10
                                                color: Theme.accentMuted; border.color: Theme.accentBorder
                                                Label { anchors.centerIn: parent; text: "Ativo"; color: Theme.accentText; font.pixelSize: 10; font.bold: true }
                                            }
                                        }
                                        Label {
                                            text: "Vidro escuro fumê em camadas com borda especular de 1px, brilho atmosférico sutil e blur KWin opcional. Ultraleve em GPU e CPU."
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            wrapMode: Text.Wrap
                                            Layout.fillWidth: true
                                        }
                                    }
                                }

                                // Card 2: Sólido
                                GlassSurface {
                                    id: solidModeCard
                                    objectName: "themeCardSolid"
                                    variant: "elevated"
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 180
                                    Layout.minimumWidth: 0
                                    implicitHeight: smCol.implicitHeight + 24
                                    accentBordered: settings.themeMode === "solid"
                                    hovered: smMouse.containsMouse

                                    MouseArea {
                                        id: smMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: settings.themeMode = "solid"
                                    }

                                    ColumnLayout {
                                        id: smCol
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                        anchors.margins: 12
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Label { text: "Sólido"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 13; Layout.fillWidth: true }
                                            Rectangle {
                                                visible: settings.themeMode === "solid"
                                                Layout.preferredHeight: 20; Layout.preferredWidth: 54; radius: 10
                                                color: Theme.accentMuted; border.color: Theme.accentBorder
                                                Label { anchors.centerIn: parent; text: "Ativo"; color: Theme.accentText; font.pixelSize: 10; font.bold: true }
                                            }
                                        }
                                        Label {
                                            text: "Tema escuro grafite sólido clássico, sem translucidez, mantendo nitidez máxima e a mesma personalização de cor predominante."
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            wrapMode: Text.Wrap
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }

                            // Glass translucency + KWin blur controls
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                enabled: settings.themeMode === "liquid_glass"
                                opacity: enabled ? 1.0 : 0.48

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10
                                    Label { text: "Intensidade / Opacidade do Vidro:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                    Slider {
                                        id: opacitySlider
                                        Layout.fillWidth: true
                                        implicitHeight: 24
                                        from: 0.45
                                        to: 0.95
                                        stepSize: 0.02
                                        value: settings.glassOpacity
                                        onMoved: settings.glassOpacity = Number(value.toFixed(2))

                                        background: Rectangle {
                                            x: opacitySlider.leftPadding
                                            y: opacitySlider.topPadding + opacitySlider.availableHeight / 2 - height / 2
                                            width: opacitySlider.availableWidth
                                            height: 5
                                            radius: 2.5
                                            color: Theme.bgElevated
                                            border.color: Theme.borderSubtle
                                            border.width: 1

                                            Rectangle {
                                                width: opacitySlider.visualPosition * parent.width
                                                height: parent.height
                                                radius: 2.5
                                                color: Theme.accent
                                            }
                                        }

                                        handle: Rectangle {
                                            x: opacitySlider.leftPadding + opacitySlider.visualPosition * (opacitySlider.availableWidth - width)
                                            y: opacitySlider.topPadding + opacitySlider.availableHeight / 2 - height / 2
                                            width: 16
                                            height: 16
                                            radius: 8
                                            color: opacitySlider.pressed ? Theme.accentHover : Theme.textPrimary
                                            border.color: Theme.accent
                                            border.width: 2
                                        }
                                    }
                                    Label {
                                        text: Math.round(settings.glassOpacity * 100) + "%"
                                        color: Theme.textPrimary
                                        font.family: Theme.fontMono
                                        font.pixelSize: 12
                                        Layout.preferredWidth: 40
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }

                                UiCheckBox {
                                    Layout.fillWidth: true
                                    text: "Ativar blur real atrás da janela no KDE Plasma Wayland (KWin · desligado automaticamente em --software-render)"
                                    checked: settings.kwinBlurEnabled
                                    onToggled: settings.kwinBlurEnabled = checked
                                }
                            }
                        }
                    }

                    // Predominant Accent Color Picker (applies to BOTH Liquid Glass & Solid)
                    GlassSurface {
                        variant: "card"
                        Layout.fillWidth: true
                        implicitHeight: accentCol.implicitHeight + 28

                        ColumnLayout {
                            id: accentCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 14
                            spacing: 12

                            ColumnLayout {
                                spacing: 2
                                Label { text: "Cor Predominante (Liquid Glass e Sólido)"; color: Theme.textPrimary; font.weight: Font.DemiBold; font.pixelSize: 14 }
                                Label {
                                    text: "Adapta automaticamente destaque, hover, tint de vidro, bordas especulares, ícones e contraste do texto."
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }
                            }

                            // Curated Swatch Grid
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8

                                Repeater {
                                    model: Theme.accentPresets

                                    delegate: Button {
                                        id: swatchBtn
                                        objectName: "accentPreset_" + index
                                        height: 44
                                        leftPadding: 10
                                        rightPadding: 12
                                        hoverEnabled: true
                                        readonly property bool isSelected: settings.accentColor.toUpperCase() === modelData.hex.toUpperCase()
                                        onClicked: settings.accentColor = modelData.hex

                                        background: Rectangle {
                                            radius: Theme.radiusSm
                                            color: swatchBtn.isSelected ? Theme.accentMuted : (swatchBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                                            border.width: swatchBtn.isSelected ? 1.5 : 1
                                            border.color: swatchBtn.isSelected ? Theme.accent : (swatchBtn.hovered ? Theme.borderFocus : Theme.borderSubtle)
                                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                                        }

                                        contentItem: RowLayout {
                                            spacing: 8
                                            Rectangle {
                                                Layout.preferredWidth: 20
                                                Layout.preferredHeight: 20
                                                radius: 10
                                                color: modelData.hex
                                                border.width: 1
                                                border.color: Qt.rgba(1, 1, 1, 0.28)
                                                AppIcon {
                                                    visible: swatchBtn.isSelected
                                                    anchors.centerIn: parent
                                                    name: "check"
                                                    size: 11
                                                    color: Theme.relativeLuminance(modelData.hex) > 0.46 ? "#111216" : "#FFFFFF"
                                                }
                                            }
                                            ColumnLayout {
                                                spacing: 0
                                                Label { text: modelData.name; color: Theme.textPrimary; font.pixelSize: 12; font.weight: Font.Medium }
                                                Label { text: modelData.subtitle; color: Theme.textMuted; font.pixelSize: 10 }
                                            }
                                        }
                                    }
                                }
                            }

                            // Custom Hex + ColorDialog Row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    radius: Theme.radiusSm
                                    color: settings.accentColor
                                    border.width: 1
                                    border.color: Theme.borderFocus
                                }

                                UiTextField {
                                    id: customHexField
                                    objectName: "customAccentHexField"
                                    Layout.preferredWidth: 140
                                    text: settings.accentColor
                                    placeholderText: "#D97757"
                                    font.family: Theme.fontMono
                                    onEditingFinished: settings.accentColor = text
                                    onAccepted: settings.accentColor = text
                                }

                                UiButton {
                                    text: "Aplicar Hex"
                                    variant: "secondary"
                                    compact: true
                                    onClicked: settings.accentColor = customHexField.text
                                }

                                UiButton {
                                    text: "Seletor de Cor..."
                                    iconName: "sliders"
                                    variant: "accentOutline"
                                    compact: true
                                    onClicked: {
                                        accentColorDialog.selectedColor = settings.accentColor;
                                        accentColorDialog.open();
                                    }
                                }

                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }

            // =================================================================
            // SUB-TAB 2: MEMÓRIA (Global & Visão Consolidada)
            // =================================================================
            Item {
                id: memoryTabRoot
                objectName: "settingsMemoryTab"
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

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

                                AppIcon { name: "sparkles"; size: Theme.iconMd; color: Theme.accent }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        text: "Memória Global & Visão Consolidada"
                                        color: Theme.textPrimary
                                        font.pixelSize: 16
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: "Espelho Markdown: " + settings.dataDir + "/memories_export/"
                                        color: Theme.textMuted
                                        font.pixelSize: 10
                                        font.family: Theme.fontMono
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                    }
                                }

                                UiButton {
                                    text: "Exportar .md"
                                    iconName: "download"
                                    variant: "secondary"
                                    compact: true
                                    onClicked: memoryManager.syncMarkdownExports()
                                }

                                UiButton {
                                    text: "Nova Memória"
                                    iconName: "plus"
                                    variant: "primary"
                                    compact: true
                                    onClicked: {
                                        memIdField.text = "0";
                                        memTitle.text = "";
                                        memContent.text = "";
                                        memPinned.checked = false;
                                        memScopeBox.currentIndex = 0;
                                        memEditorPopup.open();
                                        memTitle.forceActiveFocus();
                                    }
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                columns: memoryTabRoot.width < 700 ? 1 : 2
                                columnSpacing: 8
                                rowSpacing: 8

                                Flow {
                                    Layout.fillWidth: memoryTabRoot.width < 700
                                    Layout.minimumWidth: 0
                                    spacing: 8

                                    UiButton {
                                        text: "Todas"
                                        compact: true
                                        variant: root.memoryScopeFilter === "" ? "accentOutline" : "secondary"
                                        onClicked: { root.memoryScopeFilter = ""; root.reloadMemories() }
                                    }
                                    UiButton {
                                        text: "Global"
                                        compact: true
                                        variant: root.memoryScopeFilter === "global" ? "accentOutline" : "secondary"
                                        onClicked: { root.memoryScopeFilter = "global"; root.reloadMemories() }
                                    }
                                    DarkComboBox {
                                        id: memProjFilterCombo
                                        width: Math.min(196, Math.max(140, memoryTabRoot.width - 220))
                                        height: 28
                                        textRole: "label"
                                        model: {
                                            var arr = [{ id: 0, label: "Filtrar por Projeto..." }];
                                            for (var i = 0; i < app.projects.length; ++i) {
                                                arr.push({ id: app.projects[i].id, label: app.projects[i].name });
                                            }
                                            return arr;
                                        }
                                        onActivated: function(idx) {
                                            var item = model[idx];
                                            if (!item || item.id <= 0) {
                                                root.memoryScopeFilter = "";
                                                root.memoryProjectFilterId = 0;
                                            } else {
                                                root.memoryScopeFilter = "project";
                                                root.memoryProjectFilterId = item.id;
                                            }
                                            root.reloadMemories();
                                        }
                                    }
                                }

                                UiTextField {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredHeight: 30
                                    placeholderText: "Buscar memórias por título ou conteúdo..."
                                    onTextChanged: { root.memorySearch = text; root.reloadMemories() }
                                }
                            }

                            ListView {
                                id: memoriesList
                                objectName: "memoriesListView"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 8
                                boundsBehavior: Flickable.StopAtBounds
                                model: memoryManager.memories

                                SmoothWheelHandler { flickable: memoriesList; stepPx: 135 }
                                ScrollBar.vertical: StyledScrollBar {}

                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width - 32
                                    visible: memoriesList.count === 0
                                    text: "Nenhuma memória encontrada para este filtro."
                                    color: Theme.textMuted
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                }

                                delegate: GlassSurface {
                                    variant: "elevated"
                                    width: ListView.view ? (ListView.view.width - 10) : 400
                                    implicitHeight: mCol.implicitHeight + 18
                                    radius: Theme.radiusSm
                                    accentBordered: modelData.pinned
                                    clip: true

                                    ColumnLayout {
                                        id: mCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 10
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Rectangle {
                                                Layout.preferredHeight: 20
                                                Layout.preferredWidth: scopeLbl.implicitWidth + 12
                                                radius: 10
                                                color: modelData.scope === "project" ? Theme.accentMuted : Theme.infoMuted
                                                Label {
                                                    id: scopeLbl
                                                    anchors.centerIn: parent
                                                    text: modelData.scope === "project" ? ("Proj #" + modelData.projectId) : "Global"
                                                    color: modelData.scope === "project" ? Theme.accentText : Theme.info
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                }
                                            }

                                            Label {
                                                text: modelData.title
                                                color: Theme.textPrimary
                                                font.weight: Font.DemiBold
                                                font.pixelSize: 13
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                            }

                                            ToolButton {
                                                Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                                ToolTip.visible: hovered; ToolTip.text: modelData.pinned ? "Desafixar" : "Fixar no topo"
                                                onClicked: memoryManager.togglePin(modelData.id)
                                                background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                                contentItem: Item { AppIcon { anchors.centerIn: parent; name: "pin"; size: 12; color: modelData.pinned ? Theme.accent : Theme.textMuted } }
                                            }
                                            ToolButton {
                                                Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                                ToolTip.visible: hovered; ToolTip.text: "Editar memória"
                                                onClicked: {
                                                    memIdField.text = String(modelData.id);
                                                    memTitle.text = modelData.title;
                                                    memContent.text = modelData.content;
                                                    memPinned.checked = modelData.pinned;
                                                    memEditorPopup.open();
                                                }
                                                background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                                contentItem: Item { AppIcon { anchors.centerIn: parent; name: "edit"; size: 12; color: Theme.textSecondary } }
                                            }
                                            ToolButton {
                                                Layout.preferredHeight: 24; Layout.preferredWidth: 24; hoverEnabled: true
                                                ToolTip.visible: hovered; ToolTip.text: "Remover memória"
                                                onClicked: memoryManager.removeMemory(modelData.id)
                                                background: Rectangle { radius: 4; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                                contentItem: Item { AppIcon { anchors.centerIn: parent; name: "trash"; size: 12; color: parent.hovered ? Theme.danger : Theme.textMuted } }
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
            }

            // =================================================================
            // SUB-TAB 3: BENCHMARKS (full BenchmarksView embedded)
            // =================================================================
            Loader {
                objectName: "settingsBenchLoader"
                active: root.activeSubTab === 3
                source: "qrc:/qt/qml/DFDX047/src/qml/BenchmarksView.qml"
            }

            // =================================================================
            // SUB-TAB 4: BACKUP & IDEIAS (full BackupIdeasView embedded)
            // =================================================================
            Loader {
                objectName: "settingsBackupLoader"
                active: root.activeSubTab === 4
                source: "qrc:/qt/qml/DFDX047/src/qml/BackupIdeasView.qml"
            }
        }
    }

    // Memory Editor Popup (Global / Project)
    Popup {
        id: memEditorPopup
        anchors.centerIn: parent
        width: Math.min(460, root.width - 40)
        modal: true
        padding: 16
        background: GlassSurface { variant: "popup"; radius: Theme.radiusMd; focused: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Text { id: memIdField; visible: false; text: "0" }

            Label {
                text: memIdField.text === "0" ? "Nova Memória" : "Editar Memória"
                color: Theme.textPrimary
                font.bold: true
                font.pixelSize: 15
            }

            DarkComboBox {
                id: memScopeBox
                visible: memIdField.text === "0"
                Layout.fillWidth: true
                model: root.memoryProjectFilterId > 0 ? ["global", "project"] : ["global"]
            }

            UiTextField { id: memTitle; Layout.fillWidth: true; placeholderText: "Título curto" }

            TextArea {
                id: memContent
                Layout.fillWidth: true
                Layout.preferredHeight: 120
                placeholderText: "Fato ou preferência persistente..."
                placeholderTextColor: Theme.textMuted
                color: Theme.textPrimary
                font.pixelSize: 12
                wrapMode: TextEdit.Wrap
                padding: 10
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.bgSurface
                    border.color: memContent.activeFocus ? Theme.accent : Theme.borderSubtle
                }
            }

            UiCheckBox { id: memPinned; text: "Fixar no topo (sempre incluída no contexto)" }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: memEditorPopup.close() }
                UiButton {
                    text: "Salvar"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        var mid = Number(memIdField.text);
                        if (mid === 0) {
                            var sc = memScopeBox.currentText;
                            memoryManager.addMemory(sc, sc === "project" ? root.memoryProjectFilterId : 0, memTitle.text, memContent.text, memPinned.checked, "user");
                        } else {
                            memoryManager.editMemory(mid, memTitle.text, memContent.text, memPinned.checked);
                        }
                        memEditorPopup.close();
                        root.reloadMemories();
                    }
                }
            }
        }
    }
}
