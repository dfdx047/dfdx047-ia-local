// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "chatView"
    clip: true

    signal openServerRequested()

    // Unified collapsible right inspector panel state
    property bool inspectorOpen: false
    property int inspectorTab: 0 // 0: Atividade | 1: Artefatos
    property bool userDismissedInspector: false
    property int inspectorPreferredWidth: 440
    property real inspectorWidthRatio: 0.38
    property bool inspectorCustomSized: false

    // Adaptive width bounds so both chat and inspector scale smoothly with window size
    readonly property int minChatPaneWidth: root.width >= 760 ? 440 : Math.max(300, Math.round(root.width * 0.52))
    readonly property int maxInspectorWidth: Math.max(280, Math.min(Math.round(root.width * 0.62), root.width - minChatPaneWidth - 5))
    readonly property int targetInspectorWidth: {
        if (!root.inspectorOpen || root.width <= 0) return 0;
        var desired = root.inspectorCustomSized
            ? Math.round(root.width * root.inspectorWidthRatio)
            : Math.max(340, Math.min(Math.round(root.width * root.inspectorWidthRatio), 760));
        var minW = Math.min(280, root.maxInspectorWidth);
        return Math.max(minW, Math.min(desired, root.maxInspectorWidth));
    }
    readonly property real contentMaxWidth: {
        var avail = chatMainPane.width;
        var margin = avail < 560 ? 20 : 36;
        var usable = Math.max(260, avail - margin);
        var fluidCap = Math.max(820, Math.min(1260, Math.round(avail * 0.92)));
        return Math.min(usable, fluidCap);
    }

    function toggleInspectorManual() {
        if (root.inspectorOpen) {
            root.inspectorOpen = false;
            root.userDismissedInspector = true;
        } else {
            root.userDismissedInspector = false;
            root.inspectorOpen = true;
        }
    }

    function openInspectorToTab(tabIdx, forceUserOpen) {
        if (forceUserOpen) {
            root.userDismissedInspector = false;
            root.inspectorTab = tabIdx;
            root.inspectorOpen = true;
            return;
        }
        if (settings.autoOpenInspector) {
            if (!root.userDismissedInspector) {
                root.inspectorTab = tabIdx;
                root.inspectorOpen = true;
            } else if (root.inspectorOpen) {
                root.inspectorTab = tabIdx;
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+\\"
        onActivated: root.toggleInspectorManual()
    }
    Shortcut {
        sequence: "Ctrl+Shift+B"
        onActivated: root.toggleInspectorManual()
    }
    Shortcut {
        sequence: "Escape"
        enabled: (app.isGenerating || app.isCompacting) && !ctxPopup.opened
        onActivated: app.stopGeneration()
    }

    function formatContextTokens(n) {
        var v = Math.max(0, Math.round(n || 0));
        if (v === 0) return "0";
        if (v < 1000) return String(v);
        if (v < 100000) return (v / 1000.0).toFixed(1) + "k";
        return Math.round(v / 1000.0) + "k";
    }

    Connections {
        target: activityTracker
        function onLiveCodeActivityOccurred() {
            root.openInspectorToTab(0, false);
        }
    }

    Connections {
        target: artifactManager
        function onArtifactActivityOccurred() {
            root.openInspectorToTab(1, false);
        }
    }

    // Smart auto-scroll: follows streaming ONLY when autoFollow is true.
    // Never auto-re-enables on contentHeight changes or upward scrolling.
    property bool autoFollow: true
    readonly property bool nearBottom: {
        var maxY = chatWheel.maxContentY(msgList);
        return (maxY <= chatWheel.minContentY(msgList) + 2) || (msgList.contentY >= maxY - 36);
    }

    function scrollToBottomSmooth(immediate) {
        if (msgList.count === 0) return;
        root.autoFollow = true;
        chatWheel.stopScroll();
        if (immediate) {
            msgList.positionViewAtEnd();
        } else {
            var target = chatWheel.maxContentY(msgList);
            jumpAnim.stop();
            jumpAnim.from = msgList.contentY;
            jumpAnim.to = target;
            jumpAnim.start();
        }
    }

    NumberAnimation {
        id: jumpAnim
        target: msgList
        property: "contentY"
        duration: 180
        easing.type: Easing.OutCubic
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

    Item {
        id: chatMainPane
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        clip: true

    ColumnLayout {
        id: chatMainCol
        anchors.fill: parent
        spacing: 0

        // Refined Top Header Bar (52px)
        GlassSurface {
            variant: "panel"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: 52
            clip: true
            z: 5

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: chatMainCol.width < 520 ? 12 : 20
                anchors.rightMargin: chatMainCol.width < 520 ? 12 : 20
                spacing: chatMainCol.width < 520 ? 6 : 10

                // Project badge (when inside a project — click to move to another project)
                Rectangle {
                    id: projBadge
                    visible: app.currentProjectId > 0
                    Layout.preferredHeight: 24
                    Layout.minimumWidth: 0
                    Layout.maximumWidth: chatMainCol.width < 520 ? 104 : 180
                    Layout.preferredWidth: Math.min(Layout.maximumWidth, projBadgeRow.implicitWidth + 16)
                    radius: Theme.radiusXs
                    color: projBadgeMa.containsMouse ? Theme.bgHover : Theme.accentMuted
                    border.color: Theme.accentBorder
                    clip: true

                    RowLayout {
                        id: projBadgeRow
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 12)
                        spacing: 5
                        AppIcon { name: "folder"; size: 12; color: Theme.accentHover }
                        Label {
                            text: app.currentProjectName
                            color: Theme.accentHover
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                        }
                    }

                    MouseArea {
                        id: projBadgeMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: chatHeaderMoveBtn.openMovePopover()
                    }
                }

                Label {
                    objectName: "chatHeaderTitleLabel"
                    text: app.currentChatTitle
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.family: Theme.fontSans
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 36
                }

                // Discreet Move Chat to Project button in active chat header
                ToolButton {
                    id: chatHeaderMoveBtn
                    objectName: "chatHeaderMoveBtn"
                    visible: app.currentChatId > 0
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    hoverEnabled: true
                    ToolTip.visible: hovered
                    ToolTip.text: "Mover conversa para projeto..."

                    function openMovePopover() {
                        chatHeaderMovePopover.targetChatId = app.currentChatId;
                        chatHeaderMovePopover.currentProjectId = app.currentProjectId;
                        chatHeaderMovePopover.targetChatTitle = app.currentChatTitle;
                        var ov = Overlay.overlay;
                        if (ov) {
                            var p = chatHeaderMoveBtn.mapToItem(ov, chatHeaderMoveBtn.width - chatHeaderMovePopover.width, chatHeaderMoveBtn.height + 6);
                            chatHeaderMovePopover.x = Math.max(12, Math.min(p.x, ov.width - chatHeaderMovePopover.width - 12));
                            chatHeaderMovePopover.y = Math.max(12, Math.min(p.y, ov.height - 280));
                        }
                        chatHeaderMovePopover.open();
                    }

                    onClicked: openMovePopover()

                    contentItem: Item {
                        AppIcon {
                            anchors.centerIn: parent
                            name: "folder"
                            size: Theme.iconXs
                            color: chatHeaderMovePopover.opened || chatHeaderMoveBtn.hovered ? Theme.accentText : Theme.textSecondary
                        }
                    }
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: chatHeaderMovePopover.opened ? Theme.accentMuted : (chatHeaderMoveBtn.hovered ? Theme.bgHover : Theme.bgSurface)
                        border.color: chatHeaderMovePopover.opened ? Theme.accentBorder : Theme.borderSubtle
                        border.width: 1
                    }

                    MoveChatPopover {
                        id: chatHeaderMovePopover
                        objectName: "chatHeaderMovePopover"
                        parent: Overlay.overlay
                    }
                }

                // Memory scope selector (per-chat override)
                DarkComboBox {
                    id: memModeCombo
                    Layout.preferredHeight: 30
                    Layout.minimumWidth: 92
                    Layout.preferredWidth: chatMainCol.width < 480 ? 104 : (chatMainCol.width < 620 ? 128 : 164)
                    Layout.maximumWidth: 164
                    readonly property var modeKeys: ["project_only", "global_and_project", "global_only", "off"]
                    model: ["Memória: Projeto", "Memória: Global+Proj", "Memória: Global", "Memória: Off"]
                    currentIndex: Math.max(0, modeKeys.indexOf(app.currentMemoryMode))
                    onActivated: function(idx) {
                        app.currentMemoryMode = modeKeys[idx];
                    }
                }

                // Context & Sampling Popover Button
                Button {
                    id: ctxBtn
                    objectName: "contextUsageBtn"
                    Layout.preferredHeight: 30
                    hoverEnabled: true
                    leftPadding: chatMainCol.width < 520 ? 7 : 10
                    rightPadding: chatMainCol.width < 520 ? 7 : 10
                    onClicked: ctxPopup.open()

                    readonly property real fillRatio: app.contextFillRatio
                    readonly property color barColor: fillRatio >= 0.90 ? Theme.danger
                                                    : (fillRatio >= 0.70 ? Theme.warning : Theme.accent)

                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: ctxPopup.opened ? Theme.bgActive : (ctxBtn.hovered ? Theme.bgHover : Theme.bgSurface)
                        border.color: ctxPopup.opened ? Theme.borderFocus
                                      : (ctxBtn.fillRatio >= 0.90 ? Theme.danger : Theme.borderSubtle)
                        border.width: 1
                    }

                    contentItem: RowLayout {
                        spacing: chatMainCol.width < 520 ? 5 : 8
                        AppIcon {
                            name: "sliders"
                            size: Theme.iconXs
                            color: ctxBtn.fillRatio >= 0.70 ? ctxBtn.barColor : Theme.textSecondary
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Label {
                            id: ctxUsageLabel
                            objectName: "contextUsageLabel"
                            text: root.formatContextTokens(app.usedContextTokens)
                                  + (chatMainCol.width < 480 ? "/" : " / ")
                                  + Math.round(app.currentContextLimit / 1024) + "k"
                            color: ctxBtn.fillRatio >= 0.90 ? Theme.danger : Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            verticalAlignment: Text.AlignVCenter
                        }
                        Rectangle {
                            id: ctxBarTrack
                            visible: chatMainCol.width >= 580
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 6
                            radius: 3
                            color: Theme.bgElevated
                            clip: true
                            Layout.alignment: Qt.AlignVCenter
                            Rectangle {
                                id: ctxBarFill
                                objectName: "contextUsageBarFill"
                                property real fillRatio: app.contextFillRatio
                                width: app.usedContextTokens > 0
                                       ? Math.max(3, Math.min(parent.width, Math.round(parent.width * fillRatio)))
                                       : 0
                                height: parent.height
                                radius: 3
                                color: ctxBtn.barColor
                                Behavior on width { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                                Behavior on color { ColorAnimation { duration: 160 } }
                            }
                        }
                    }

                    Popup {
                        id: ctxPopup
                        objectName: "contextSamplingPopup"
                        width: Math.min(328, Math.max(260, chatMainCol.width - 24))
                        x: Math.max(-ctxBtn.x + 12, Math.min(ctxBtn.width - width, chatMainCol.width - ctxBtn.x - width - 12))
                        y: ctxBtn.height + 6
                        padding: 16
                        background: GlassSurface {
                            variant: "popup"
                            radius: Theme.radiusMd
                            focused: true
                        }

                        // Keep controls visually synced even after manual drags/edits when Reset or external updates occur
                        Connections {
                            target: settings
                            function onSettingsChanged() {
                                if (!tempSlider.pressed) tempSlider.value = settings.temperature;
                                if (!topPSlider.pressed) topPSlider.value = settings.topP;
                                topKSpin.value = settings.topK;
                                maxTokSpin.value = settings.maxTokens;
                            }
                        }
                        Connections {
                            target: app
                            function onChatSettingsChanged() {
                                var maxCtx = Math.max(8192, serverManager.serverMaxContext);
                                if (!ctxLimitSlider.pressed) {
                                    ctxLimitSlider.value = Math.min(app.currentContextLimit, maxCtx);
                                }
                            }
                        }
                        Connections {
                            target: serverManager
                            function onTelemetryChanged() {
                                var maxCtx = Math.max(8192, serverManager.serverMaxContext);
                                if (app.currentContextLimit > maxCtx) {
                                    app.currentContextLimit = maxCtx;
                                }
                                if (!ctxLimitSlider.pressed) {
                                    ctxLimitSlider.value = Math.min(app.currentContextLimit, maxCtx);
                                }
                            }
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 10

                            Label {
                                text: "Contexto & Amostragem"
                                color: Theme.textPrimary
                                font.bold: true
                                font.pixelSize: 13
                            }

                            // Detailed Context Usage Breakdown Card
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: ctxStatCol.implicitHeight + 16
                                radius: Theme.radiusSm
                                color: Theme.bgSurface
                                border.color: Theme.borderSubtle

                                ColumnLayout {
                                    id: ctxStatCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 8
                                    spacing: 6

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 6
                                        radius: 3
                                        color: Theme.bgElevated
                                        clip: true
                                        Rectangle {
                                            width: app.usedContextTokens > 0
                                                   ? Math.max(4, Math.min(parent.width, Math.round(parent.width * app.contextFillRatio)))
                                                   : 0
                                            height: parent.height
                                            radius: 3
                                            color: ctxBtn.barColor
                                            Behavior on width { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                                            Behavior on color { ColorAnimation { duration: 160 } }
                                        }
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        rowSpacing: 3
                                        columnSpacing: 8

                                        Label { text: "Usado:"; color: Theme.textMuted; font.pixelSize: 11 }
                                        Label {
                                            objectName: "popupUsedTokensLabel"
                                            text: app.usedContextTokens + " tok (" + (app.contextUsageIsExact ? "real" : "estimado") + ")"
                                            color: Theme.textPrimary
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillWidth: true
                                        }

                                        Label { text: "Limite efetivo:"; color: Theme.textMuted; font.pixelSize: 11 }
                                        Label {
                                            objectName: "popupEffectiveLimitLabel"
                                            text: app.currentContextLimit + " tok (" + Math.round(app.currentContextLimit / 1024) + "k)"
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillWidth: true
                                        }

                                        Label { text: "Ocupação:"; color: Theme.textMuted; font.pixelSize: 11 }
                                        Label {
                                            objectName: "popupOccupationLabel"
                                            text: (app.contextFillRatio * 100.0).toFixed(1) + "%"
                                            color: ctxBtn.fillRatio >= 0.70 ? ctxBtn.barColor : Theme.textPrimary
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            font.bold: true
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillWidth: true
                                        }

                                        Label { text: "Restante:"; color: Theme.textMuted; font.pixelSize: 11 }
                                        Label {
                                            objectName: "popupRemainingTokensLabel"
                                            text: Math.max(0, app.currentContextLimit - app.usedContextTokens) + " tok"
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillWidth: true
                                        }

                                        Label { text: "Auto-compact:"; color: Theme.textMuted; font.pixelSize: 11 }
                                        Label {
                                            id: autoCompactTriggerLbl
                                            objectName: "autoCompactStatusLabel"
                                            text: settings.autoCompactEnabled
                                                  ? ("em " + root.formatContextTokens(app.compactTriggerTokens)
                                                     + " (" + (settings.autoCompactFixedTokens > 0
                                                               ? "fixo"
                                                               : (settings.autoCompactThresholdPercent + "%")) + ")")
                                                  : ("Off · trava " + root.formatContextTokens(app.hardContextLimit))
                                            color: settings.autoCompactEnabled ? Theme.accentHover : Theme.textMuted
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    UiButton {
                                        id: compactNowBtn
                                        objectName: "compactContextNowBtn"
                                        Layout.fillWidth: true
                                        Layout.topMargin: 2
                                        text: app.isCompacting ? "Compactando..." : "Compactar agora"
                                        iconName: "layers"
                                        variant: "accentOutline"
                                        compact: true
                                        enabled: !app.isCompacting && !app.isGenerating && msgList.count > 0
                                        onClicked: {
                                            ctxPopup.close();
                                            app.compactContextNow();
                                        }
                                    }
                                }
                            }

                            Label {
                                objectName: "popupContextWindowLabel"
                                text: "Janela efetiva: " + Math.round(app.currentContextLimit / 1024) + "k (máx " + Math.round(serverManager.serverMaxContext / 1024) + "k)"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                            }
                            Slider {
                                id: ctxLimitSlider
                                objectName: "contextLimitSlider"
                                Layout.fillWidth: true
                                implicitHeight: 22
                                from: 8192
                                to: Math.max(8192, serverManager.serverMaxContext)
                                stepSize: 8192
                                value: Math.min(app.currentContextLimit, Math.max(8192, serverManager.serverMaxContext))
                                onMoved: app.currentContextLimit = Math.round(value)
                                background: Rectangle {
                                    x: ctxLimitSlider.leftPadding
                                    y: ctxLimitSlider.topPadding + ctxLimitSlider.availableHeight / 2 - height / 2
                                    width: ctxLimitSlider.availableWidth
                                    height: 5
                                    radius: 2.5
                                    color: Theme.bgElevated
                                    border.color: Theme.borderSubtle
                                    border.width: 1
                                    Rectangle {
                                        width: ctxLimitSlider.visualPosition * parent.width
                                        height: parent.height
                                        radius: 2.5
                                        color: Theme.accent
                                    }
                                }
                                handle: Rectangle {
                                    x: ctxLimitSlider.leftPadding + ctxLimitSlider.visualPosition * (ctxLimitSlider.availableWidth - width)
                                    y: ctxLimitSlider.topPadding + ctxLimitSlider.availableHeight / 2 - height / 2
                                    width: 15
                                    height: 15
                                    radius: 8
                                    color: ctxLimitSlider.pressed ? Theme.accentHover : Theme.textPrimary
                                    border.color: Theme.accent
                                    border.width: 2
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Temp:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                Slider {
                                    id: tempSlider
                                    objectName: "samplingTempSlider"
                                    Layout.fillWidth: true
                                    implicitHeight: 22
                                    from: 0.0
                                    to: 1.5
                                    stepSize: 0.05
                                    value: settings.temperature
                                    onMoved: settings.temperature = Number(value.toFixed(2))
                                    background: Rectangle {
                                        x: tempSlider.leftPadding
                                        y: tempSlider.topPadding + tempSlider.availableHeight / 2 - height / 2
                                        width: tempSlider.availableWidth
                                        height: 5
                                        radius: 2.5
                                        color: Theme.bgElevated
                                        border.color: Theme.borderSubtle
                                        border.width: 1
                                        Rectangle {
                                            width: tempSlider.visualPosition * parent.width
                                            height: parent.height
                                            radius: 2.5
                                            color: Theme.accent
                                        }
                                    }
                                    handle: Rectangle {
                                        x: tempSlider.leftPadding + tempSlider.visualPosition * (tempSlider.availableWidth - width)
                                        y: tempSlider.topPadding + tempSlider.availableHeight / 2 - height / 2
                                        width: 15
                                        height: 15
                                        radius: 8
                                        color: tempSlider.pressed ? Theme.accentHover : Theme.textPrimary
                                        border.color: Theme.accent
                                        border.width: 2
                                    }
                                }
                                Label {
                                    objectName: "samplingTempLabel"
                                    text: settings.temperature.toFixed(2)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                    Layout.preferredWidth: 34
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Top-P:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                Slider {
                                    id: topPSlider
                                    objectName: "samplingTopPSlider"
                                    Layout.fillWidth: true
                                    implicitHeight: 22
                                    from: 0.1
                                    to: 1.0
                                    stepSize: 0.05
                                    value: settings.topP
                                    onMoved: settings.topP = Number(value.toFixed(2))
                                    background: Rectangle {
                                        x: topPSlider.leftPadding
                                        y: topPSlider.topPadding + topPSlider.availableHeight / 2 - height / 2
                                        width: topPSlider.availableWidth
                                        height: 5
                                        radius: 2.5
                                        color: Theme.bgElevated
                                        border.color: Theme.borderSubtle
                                        border.width: 1
                                        Rectangle {
                                            width: topPSlider.visualPosition * parent.width
                                            height: parent.height
                                            radius: 2.5
                                            color: Theme.accent
                                        }
                                    }
                                    handle: Rectangle {
                                        x: topPSlider.leftPadding + topPSlider.visualPosition * (topPSlider.availableWidth - width)
                                        y: topPSlider.topPadding + topPSlider.availableHeight / 2 - height / 2
                                        width: 15
                                        height: 15
                                        radius: 8
                                        color: topPSlider.pressed ? Theme.accentHover : Theme.textPrimary
                                        border.color: Theme.accent
                                        border.width: 2
                                    }
                                }
                                Label {
                                    objectName: "samplingTopPLabel"
                                    text: settings.topP.toFixed(2)
                                    color: Theme.textPrimary
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                    Layout.preferredWidth: 34
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Top-K:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                DarkSpinBox {
                                    id: topKSpin
                                    objectName: "samplingTopKSpinBox"
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 200
                                    editable: true
                                    value: settings.topK
                                    onValueModified: settings.topK = value
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Max Tok:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                DarkSpinBox {
                                    id: maxTokSpin
                                    objectName: "samplingMaxTokensSpinBox"
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 262144
                                    stepSize: 1024
                                    editable: true
                                    value: settings.maxTokens
                                    validator: RegularExpressionValidator { regularExpression: /^\s*([0-9]{0,6}|[Ii]limitado)\s*$/ }
                                    textFromValue: function(value, locale) { return value <= 0 ? "Ilimitado" : String(value); }
                                    valueFromText: function(text, locale) {
                                        var t = text.trim().toLowerCase();
                                        if (t === "ilimitado" || t === "0" || t === "") return 0;
                                        var n = parseInt(t, 10);
                                        return isNaN(n) ? 0 : n;
                                    }
                                    onValueModified: settings.maxTokens = value
                                }
                            }
                            Label {
                                objectName: "glimmerLowMaxTokensWarning"
                                visible: app.isGlimmerActive && settings.maxTokens > 0 && settings.maxTokens < 1024
                                text: "No Muse Glimmer 1.5, o pensamento consome parte de Max Tok mesmo em low. Recomendado: 0 (Ilimitado) ou >= 1024."
                                color: Theme.warning
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            Label {
                                text: app.isGlimmerActive
                                      ? "Padrão Muse Glimmer 1.5: Temp 1.00 · Top-P 0.95 · Top-K 64 · 0 = Ilimitado."
                                      : (app.activeLlmEngine === "qwen4"
                                         ? (app.currentEffort === "off"
                                            ? "Padrão Qwen4 (off): Temp 0.70 · Top-P 0.80 · Top-K 20 · 0 = Ilimitado."
                                            : "Padrão Qwen4: Temp 1.00 · Top-P 0.95 · Top-K 20 · 0 = Ilimitado.")
                                         : "0 = Ilimitado (usa 100% da janela restante; limites fixos reservam margem automática para a resposta).")
                                color: Theme.textMuted
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                UiButton {
                                    id: resetSamplingBtn
                                    objectName: "resetSamplingDefaultsBtn"
                                    Layout.fillWidth: true
                                    text: "Restaurar Padrão"
                                    iconName: "rotate-ccw"
                                    variant: "secondary"
                                    compact: true
                                    onClicked: settings.resetSamplingDefaultsForEngine(app.activeLlmEngine, app.currentEffort)
                                }
                                UiButton {
                                    id: popupTrimBtn
                                    objectName: "popupTrimVramBtn"
                                    Layout.fillWidth: true
                                    text: "Trim VRAM"
                                    iconName: "zap"
                                    variant: "secondary"
                                    compact: true
                                    onClicked: serverManager.trimVram()
                                }
                            }
                            Label {
                                objectName: "popupTrimStatusLabel"
                                visible: serverManager.lastTrimStatus.length > 0
                                text: serverManager.lastTrimStatus
                                color: serverManager.lastTrimOk ? Theme.success : Theme.warning
                                font.pixelSize: 10
                                font.family: Theme.fontMono
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                // Right Inspector Panel Toggle Button + Discreet Activity/Artifact Badge
                Button {
                    id: inspectorBtn
                    objectName: "inspectorToggleBtn"
                    Layout.preferredHeight: 30
                    Layout.minimumWidth: 34
                    hoverEnabled: true
                    leftPadding: chatMainCol.width < 520 ? 7 : 9
                    rightPadding: chatMainCol.width < 520 ? 7 : 9
                    ToolTip.visible: hovered
                    ToolTip.text: (root.inspectorOpen ? "Esconder painel lateral" : "Mostrar painel lateral") + " (Ctrl+\\)"
                    onClicked: root.toggleInspectorManual()

                    readonly property int badgeCount: activityTracker.touchedFileCount + artifactManager.artifactCount

                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: root.inspectorOpen ? Theme.accentMuted : (inspectorBtn.hovered ? Theme.bgHover : Theme.bgSurface)
                        border.color: root.inspectorOpen ? Theme.accentBorder : Theme.borderSubtle
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                    }

                    contentItem: RowLayout {
                        spacing: 6
                        AppIcon {
                            name: "panel-right"
                            size: Theme.iconXs
                            color: root.inspectorOpen ? Theme.accentText : Theme.textSecondary
                        }
                        Rectangle {
                            visible: activityTracker.isRunning || inspectorBtn.badgeCount > 0
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: activityTracker.isRunning ? 8 : Math.max(16, badgeCountTxt.implicitWidth + 8)
                            radius: 8
                            color: activityTracker.isRunning ? Theme.accent : (root.inspectorOpen ? Theme.bgSurface : Theme.accentMuted)
                            Label {
                                id: badgeCountTxt
                                visible: !activityTracker.isRunning
                                anchors.centerIn: parent
                                text: String(inspectorBtn.badgeCount)
                                color: Theme.accentText
                                font.pixelSize: 10
                                font.family: Theme.fontMono
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        // Discreet Engine Status / Auto-Switch Banner (never switches just by clicking Chat tab)
        Rectangle {
            id: chatEngineBanner
            objectName: "chatEngineBanner"
            readonly property bool hasHubErr: !app.switchingToQwen && hubClient.reachable && hubClient.lastError.length > 0 && hubClient.activeEngine === "offline"
            visible: app.switchingToQwen || (hubClient.reachable && hubClient.activeEngine !== "qwen4" && hubClient.activeEngine !== "glimmer")
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: app.switchingToQwen ? Theme.accentMuted : (chatEngineBanner.hasHubErr ? Theme.dangerMuted : Theme.bgSurface)

            Rectangle {
                anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                height: 1; color: app.switchingToQwen ? Theme.accentBorder : (chatEngineBanner.hasHubErr ? Theme.danger : Theme.borderSubtle)
            }

            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 20; anchors.rightMargin: 16; spacing: 8
                Rectangle {
                    Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4
                    color: app.switchingToQwen ? Theme.warning : (chatEngineBanner.hasHubErr ? Theme.danger : Theme.textMuted)
                }
                Label {
                    objectName: "chatEngineBannerLabel"
                    Layout.fillWidth: true; elide: Text.ElideRight; font.pixelSize: 12
                    color: app.switchingToQwen ? Theme.accentText : (chatEngineBanner.hasHubErr ? Theme.danger : Theme.textSecondary)
                    text: app.switchingToQwen
                          ? (app.engineSwitchStatus || "Iniciando motor LLM (Basalt-Ada)...")
                          : (chatEngineBanner.hasHubErr
                             ? ("Erro no motor: " + hubClient.lastError)
                             : (hubClient.activeEngine === "offline" || !hubClient.activeEngine
                                ? "Nenhum motor LLM ativo"
                                : ("Motor ativo: " + hubClient.activeLabel)))
                }
                UiButton {
                    objectName: "chatBannerStartQwenBtn"
                    visible: !app.switchingToQwen
                    compact: true; variant: "ghost"; iconName: "zap"; text: "Iniciar Qwen4"
                    enabled: !hubClient.busy
                    onClicked: app.startChatEngine("qwen4")
                }
                UiButton {
                    objectName: "chatBannerStartGlimmerBtn"
                    visible: !app.switchingToQwen
                    compact: true; variant: "ghost"; iconName: "sparkles"; text: "Iniciar Glimmer"
                    enabled: !hubClient.busy
                    onClicked: app.startChatEngine("glimmer")
                }
            }
        }

        // Discreet Async Compaction Status Banner
        Rectangle {
            objectName: "compactingStatusBanner"
            visible: app.isCompacting
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Theme.accentMuted

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.accentBorder
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: Theme.accentHover
                    SequentialAnimation on opacity {
                        running: app.isCompacting
                        loops: Animation.Infinite
                        NumberAnimation { from: 1.0; to: 0.3; duration: 650; easing.type: Easing.InOutQuad }
                        NumberAnimation { from: 0.3; to: 1.0; duration: 650; easing.type: Easing.InOutQuad }
                    }
                }

                AppIcon { name: "layers"; size: Theme.iconXs; color: Theme.accentHover }
                Label {
                    objectName: "compactingStatusLabel"
                    text: app.compactionStatusText.length > 0
                          ? app.compactionStatusText
                          : "Compactando contexto e salvando na memória..."
                    color: Theme.accentHover
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Label {
                    text: "Esc para parar"
                    color: Theme.textMuted
                    font.pixelSize: 11
                    visible: chatMainCol.width >= 520
                }
            }
        }

        // Memory Saved Banner
        Rectangle {
            visible: memoryManager.lastSavedNotice.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Theme.accentMuted

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                AppIcon { name: "sparkles"; size: Theme.iconXs; color: Theme.accentHover }
                Label {
                    text: memoryManager.lastSavedNotice
                    color: Theme.accentHover
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    onClicked: memoryManager.clearNotice()
                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.accentHover } }
                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                }
            }
        }

        // Status Notice Banner (e.g., Chat moved to project / Title regenerated)
        Rectangle {
            objectName: "chatStatusNoticeBanner"
            visible: app.statusNotice.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Theme.accentMuted

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.accentBorder
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                AppIcon { name: "check"; size: Theme.iconXs; color: Theme.accentHover }
                Label {
                    objectName: "chatStatusNoticeLabel"
                    text: app.statusNotice
                    color: Theme.accentHover
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                UiButton {
                    objectName: "statusOpenExportedFileBtn"
                    visible: app.lastExportedFilePath.length > 0
                    compact: true
                    variant: "accentOutline"
                    iconName: "external-link"
                    text: "Abrir arquivo"
                    onClicked: app.openLastExportedFile()
                }
                UiButton {
                    objectName: "statusOpenExportedFolderBtn"
                    visible: app.lastExportedFilePath.length > 0
                    compact: true
                    variant: "ghost"
                    iconName: "folder"
                    text: "Abrir pasta"
                    onClicked: app.openLastExportedFolder()
                }
                ToolButton {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    onClicked: {
                        app.clearStatusNotice();
                        app.clearLastExportedFile();
                    }
                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.accentHover } }
                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                }
            }
        }

        // Error Banner
        Rectangle {
            visible: app.lastError.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: Theme.dangerMuted

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                AppIcon { name: "alert"; size: Theme.iconXs; color: Theme.danger }
                Label {
                    text: app.lastError
                    color: Theme.danger
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    onClicked: app.clearError()
                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.danger } }
                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                }
            }
        }

        // Messages Area (ListView + Floating Scroll-to-Bottom Button)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: msgList
                objectName: "chatListView"
                anchors.fill: parent
                clip: true
                topMargin: 20
                bottomMargin: 24
                spacing: 8
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 4500
                flickDeceleration: 2400
                model: messageModel

                SmoothWheelHandler {
                    id: chatWheel
                    flickable: msgList
                    stepPx: 135
                    onUserScrolled: function(dy) {
                        jumpAnim.stop();
                        if (dy > 0) {
                            // User actively scrolled up: stop auto-follow immediately
                            root.autoFollow = false;
                        } else if (root.nearBottom) {
                            root.autoFollow = true;
                        }
                    }
                }

                ScrollBar.vertical: StyledScrollBar {
                    id: chatScrollBar
                    onPressedChanged: {
                        if (pressed) {
                            jumpAnim.stop();
                            chatWheel.stopScroll();
                            root.autoFollow = false;
                        } else if (root.nearBottom) {
                            root.autoFollow = true;
                        }
                    }
                }

                onDraggingChanged: {
                    if (dragging) {
                        jumpAnim.stop();
                        chatWheel.stopScroll();
                        root.autoFollow = false;
                    }
                }

                onMovementEnded: {
                    if (root.nearBottom && !chatWheel.tracking) {
                        root.autoFollow = true;
                    }
                }

                Component.onCompleted: {
                    Qt.callLater(function() {
                        if (root.autoFollow && msgList.count > 0) {
                            msgList.positionViewAtEnd();
                        }
                    });
                }

                delegate: MessageBubble {
                    msgId: model.msgId
                    role: model.role
                    isLastMessage: index === (msgList.count - 1)
                    content: model.content
                    reasoningContent: model.reasoningContent
                    attachmentsJson: model.attachmentsJson
                    toolCallsJson: model.toolCallsJson
                    sourcesJson: model.sourcesJson
                    segmentsJson: model.segmentsJson || "[]"
                    promptTokens: model.promptTokens
                    completionTokens: model.completionTokens
                    tokPerSec: model.tokPerSec
                    elapsedMs: model.elapsedMs
                    isStreaming: model.isStreaming
                    msgStatus: model.msgStatus || "done"
                    onOpenArtifactRequested: function(artId) {
                        root.openInspectorToTab(1, true);
                    }
                }

                // Clean Claude-style Empty State
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 520)
                    visible: msgList.count === 0
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 56
                        radius: Theme.radiusLg
                        color: Theme.bgSurface
                        border.color: Theme.borderSubtle
                        Layout.alignment: Qt.AlignHCenter

                        Image {
                            anchors.centerIn: parent
                            source: "qrc:/dfdx047/icons/dfdx047.svg"
                            width: 34
                            height: 34
                            sourceSize.width: 68
                            sourceSize.height: 68
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }
                    }

                    Label {
                        text: "Como posso ajudar hoje?"
                        color: Theme.textPrimary
                        font.pixelSize: 22
                        font.family: Theme.fontSans
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Label {
                        text: serverManager.serverLoaded
                              ? ("Conectado a " + (serverManager.activeModelName || "Basalt-Ada") + " · " + settings.serverBaseUrl)
                              : "Servidor Basalt-Ada offline ou carregando. Use os botões acima, a aba Servidor ou inicie via ia-qwen4 / ia-glimmer."
                        color: Theme.textMuted
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                Connections {
                    target: app
                    function onScrollToBottomRequested() {
                        if (root.autoFollow
                            && !chatWheel.tracking
                            && !msgList.dragging
                            && !msgList.flicking
                            && !chatScrollBar.pressed
                            && !jumpAnim.running
                            && msgList.count > 0) {
                            var maxY = chatWheel.maxContentY(msgList);
                            if (msgList.contentY >= maxY - 240) {
                                msgList.contentY = maxY;
                            } else {
                                msgList.positionViewAtEnd();
                            }
                        }
                    }
                    function onCurrentContextChanged() {
                        root.autoFollow = true;
                        Qt.callLater(function() {
                            if (root.autoFollow && msgList.count > 0) msgList.positionViewAtEnd();
                        });
                    }
                }
            }

            // Discreet Floating "Ir para o final" Pill Button
            Button {
                id: jumpBottomBtn
                objectName: "scrollToBottomBtn"
                visible: !root.autoFollow && !root.nearBottom && msgList.count > 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                height: 32
                leftPadding: 12
                rightPadding: 14
                hoverEnabled: true
                z: 10
                onClicked: root.scrollToBottomSmooth(false)

                background: GlassSurface {
                    variant: "elevated"
                    radius: 16
                    hovered: jumpBottomBtn.hovered
                    focused: true
                }

                contentItem: RowLayout {
                    spacing: 6
                    AppIcon { name: "arrow-down"; size: Theme.iconXs; color: Theme.textPrimary }
                    Label {
                        text: "Ir para o final"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        // Agent Circuit Breaker Inline Pause Banner ("Continuar (+15 passos)")
        Item {
            visible: app.agentPaused
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: visible ? (pauseCard.implicitHeight + 8) : 0
            clip: true

            GlassSurface {
                id: pauseCard
                objectName: "agentPauseBanner"
                variant: "elevated"
                width: root.contentMaxWidth
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 4
                implicitHeight: pauseRow.implicitHeight + 18
                radius: Theme.radiusSm
                border.color: Theme.warning

                RowLayout {
                    id: pauseRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 10

                    AppIcon {
                        name: "alert"
                        size: Theme.iconSm
                        color: Theme.warning
                    }

                    Label {
                        text: app.agentPauseReason
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    UiButton {
                        objectName: "continueAgentBtn"
                        visible: app.agentPauseCanContinue && !app.isGenerating
                        text: settings.agentStepLimitEnabled ? "Continuar (+15 passos)" : "Continuar"
                        iconName: "play"
                        variant: "primary"
                        compact: true
                        onClicked: app.continueAgentSteps(15)
                    }

                    ToolButton {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        onClicked: app.dismissAgentPause()
                        contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textMuted } }
                        background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                    }
                }
            }
        }

        // Queued Messages Panel ("Mensagens em espera")
        Item {
            visible: app.queuedMessageCount > 0
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: visible ? (queueCard.implicitHeight + 8) : 0
            clip: true

            GlassSurface {
                id: queueCard
                objectName: "queuedMessagesPanel"
                variant: "elevated"
                accentBordered: true
                width: root.contentMaxWidth
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 4
                implicitHeight: queueOuterCol.implicitHeight + 16
                radius: Theme.radiusSm

                ColumnLayout {
                    id: queueOuterCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7

                        AppIcon {
                            name: "layers"
                            size: Theme.iconXs
                            color: Theme.accentText
                        }

                        Label {
                            objectName: "queuedMessagesHeader"
                            text: "Mensagens em espera (" + app.queuedMessageCount + ")"
                            color: Theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        Label {
                            text: (app.isGenerating || app.isCompacting)
                                  ? "· Enviadas ao concluir (ou clique Forçar)"
                                  : "· Prontas para envio"
                            color: Theme.textMuted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        UiButton {
                            objectName: "clearQueueBtn"
                            visible: app.queuedMessageCount > 1
                            compact: true
                            variant: "ghost"
                            iconName: "trash"
                            text: "Limpar"
                            onClicked: app.clearQueuedMessages()
                        }
                    }

                    Flickable {
                        id: queueFlick
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(168, queueItemsCol.implicitHeight)
                        clip: true
                        contentWidth: width
                        contentHeight: queueItemsCol.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: queueFlick; stepPx: 80 }

                        ColumnLayout {
                            id: queueItemsCol
                            width: queueFlick.width
                            spacing: 5

                            Repeater {
                                model: app.queuedMessages
                                delegate: Rectangle {
                                    id: queuedRow
                                    required property var modelData
                                    required property int index
                                    objectName: "queuedMessageRow_" + index
                                    property bool editingItem: false

                                    Layout.fillWidth: true
                                    implicitHeight: queuedRowContent.implicitHeight + 10
                                    radius: Theme.radiusXs
                                    color: Theme.bgSurface
                                    border.color: editingItem ? Theme.accentBorder : Theme.borderSubtle
                                    border.width: 1

                                    RowLayout {
                                        id: queuedRowContent
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 6
                                        spacing: 7

                                        Rectangle {
                                            Layout.preferredHeight: 18
                                            Layout.preferredWidth: Math.max(22, idxLbl.implicitWidth + 8)
                                            radius: 9
                                            color: Theme.accentMuted
                                            border.color: Theme.accentBorder
                                            Label {
                                                id: idxLbl
                                                anchors.centerIn: parent
                                                text: "#" + (queuedRow.index + 1)
                                                color: Theme.accentText
                                                font.pixelSize: 10
                                                font.family: Theme.fontMono
                                                font.bold: true
                                            }
                                        }

                                        // Preview mode
                                        Label {
                                            visible: !queuedRow.editingItem
                                            text: queuedRow.modelData.preview || ""
                                            color: Theme.textPrimary
                                            font.pixelSize: 12
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            visible: !queuedRow.editingItem && (queuedRow.modelData.attachmentCount || 0) > 0
                                            Layout.preferredHeight: 20
                                            Layout.preferredWidth: attCntRow.implicitWidth + 10
                                            radius: 10
                                            color: Theme.bgElevated
                                            border.color: Theme.borderSubtle
                                            RowLayout {
                                                id: attCntRow
                                                anchors.centerIn: parent
                                                spacing: 3
                                                AppIcon { name: "paperclip"; size: 11; color: Theme.textSecondary }
                                                Label {
                                                    text: String(queuedRow.modelData.attachmentCount || 0)
                                                    color: Theme.textSecondary
                                                    font.pixelSize: 10
                                                    font.family: Theme.fontMono
                                                }
                                            }
                                        }

                                        // Inline Edit mode
                                        UiTextField {
                                            id: queueEditField
                                            visible: queuedRow.editingItem
                                            Layout.fillWidth: true
                                            implicitHeight: 28
                                            font.pixelSize: 12
                                            onAccepted: {
                                                app.updateQueuedMessage(queuedRow.modelData.id, text);
                                                queuedRow.editingItem = false;
                                            }
                                            Keys.onEscapePressed: queuedRow.editingItem = false
                                        }

                                        UiButton {
                                            visible: queuedRow.editingItem
                                            compact: true
                                            variant: "primary"
                                            iconName: "check"
                                            text: "Salvar"
                                            onClicked: {
                                                app.updateQueuedMessage(queuedRow.modelData.id, queueEditField.text);
                                                queuedRow.editingItem = false;
                                            }
                                        }

                                        UiButton {
                                            visible: queuedRow.editingItem
                                            compact: true
                                            variant: "ghost"
                                            iconName: "close"
                                            onClicked: queuedRow.editingItem = false
                                        }

                                        // Normal row actions: Force Send / Edit / Remove
                                        UiButton {
                                            objectName: "forceQueuedBtn_" + queuedRow.index
                                            visible: !queuedRow.editingItem
                                            compact: true
                                            variant: "accentOutline"
                                            iconName: (app.isGenerating || app.isCompacting) ? "zap" : "send"
                                            text: (app.isGenerating || app.isCompacting) ? "Forçar" : "Enviar"
                                            ToolTip.visible: hovered
                                            ToolTip.text: (app.isGenerating || app.isCompacting)
                                                          ? "Interromper resposta atual e enviar agora"
                                                          : "Enviar esta mensagem agora"
                                            onClicked: {
                                                root.autoFollow = true;
                                                app.forceSendQueuedMessage(queuedRow.modelData.id);
                                            }
                                        }

                                        ToolButton {
                                            objectName: "editQueuedBtn_" + queuedRow.index
                                            visible: !queuedRow.editingItem
                                            Layout.preferredWidth: 24
                                            Layout.preferredHeight: 24
                                            hoverEnabled: true
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Editar mensagem em espera"
                                            onClicked: {
                                                queueEditField.text = queuedRow.modelData.text || "";
                                                queuedRow.editingItem = true;
                                                queueEditField.forceActiveFocus();
                                            }
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "edit"; size: 12; color: Theme.textSecondary } }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                        }

                                        ToolButton {
                                            objectName: "removeQueuedBtn_" + queuedRow.index
                                            visible: !queuedRow.editingItem
                                            Layout.preferredWidth: 24
                                            Layout.preferredHeight: 24
                                            hoverEnabled: true
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Remover da fila"
                                            onClicked: app.removeQueuedMessage(queuedRow.modelData.id)
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textMuted } }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Composer Container
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: composer.implicitHeight + 24
            clip: true

            ComposerBar {
                id: composer
                width: root.contentMaxWidth
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                externalDragActive: chatDropArea.containsDrag
                onSendRequested: function(text, attachments) {
                    root.autoFollow = true;
                    app.sendUserMessage(text, attachments);
                }
                onEnqueueRequested: function(text, attachments) {
                    app.enqueueMessage(text, attachments);
                }
                onForceSendRequested: function(text, attachments) {
                    root.autoFollow = true;
                    app.forceSendMessage(text, attachments);
                }
            }

            Connections {
                target: app
                function onRestoreComposerDraftRequested(text, attachments) {
                    composer.restoreDraft(text, attachments);
                }
            }
        }
    }
    }

    // Resizable drag handle for the right inspector panel
    Item {
        visible: root.inspectorOpen
        Layout.fillHeight: true
        Layout.preferredWidth: 5
        Layout.minimumWidth: 5
        Layout.maximumWidth: 5
        z: 12

        Rectangle {
            anchors.centerIn: parent
            width: resizeMouse.containsMouse || resizeMouse.pressed ? 3 : 1
            height: parent.height
            color: resizeMouse.containsMouse || resizeMouse.pressed ? Theme.accent : "transparent"
        }

        MouseArea {
            id: resizeMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.SizeHorCursor
            property real startX: 0
            property int startW: 440
            onPressed: function(mouse) {
                startX = mapToItem(root, mouse.x, 0).x;
                startW = Math.round(rightPanel.width);
            }
            onPositionChanged: function(mouse) {
                if (pressed) {
                    var curX = mapToItem(root, mouse.x, 0).x;
                    var minW = Math.min(280, root.maxInspectorWidth);
                    var nextW = Math.max(minW, Math.min(root.maxInspectorWidth, Math.round(startW - (curX - startX))));
                    root.inspectorPreferredWidth = nextW;
                    root.inspectorWidthRatio = nextW / Math.max(1, root.width);
                    root.inspectorCustomSized = true;
                }
            }
        }
    }

    // Unified Collapsible Right Inspector Panel (Atividade + Artefatos)
    RightInspectorPanel {
        id: rightPanel
        Layout.fillHeight: true
        property real animWidth: root.targetInspectorWidth
        Behavior on animWidth {
            enabled: !resizeMouse.pressed
            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
        }
        Layout.preferredWidth: Math.round(animWidth)
        Layout.minimumWidth: Math.round(animWidth)
        Layout.maximumWidth: Math.round(animWidth)
        visible: root.inspectorOpen || animWidth > 1
        opacity: animWidth > 4 ? Math.min(1.0, animWidth / 120.0) : 0.0
        activeTab: root.inspectorTab
        onActiveTabChanged: root.inspectorTab = activeTab
        onCloseRequested: {
            root.inspectorOpen = false;
            root.userDismissedInspector = true;
        }
    }
    }

    // Universal Drag & Drop Zone covering the active chat + composer area
    DropArea {
        id: chatDropArea
        objectName: "chatUniversalDropArea"
        x: chatMainPane.x
        y: chatMainPane.y
        width: chatMainPane.width
        height: chatMainPane.height
        z: 40

        onEntered: function(drag) {
            if (drag.hasUrls) {
                drag.accept(Qt.CopyAction);
            } else {
                drag.accepted = false;
            }
        }

        onDropped: function(drop) {
            if (drop.hasUrls) {
                composer.addAttachmentUrls(drop.urls);
                drop.acceptProposedAction();
            }
        }
    }

    // Lightweight Visual Drop Overlay (GlassSurface, 0 extra VRAM)
    Item {
        id: chatDropOverlay
        objectName: "chatDropOverlay"
        visible: chatDropArea.containsDrag
        x: chatMainPane.x
        y: chatMainPane.y
        width: chatMainPane.width
        height: chatMainPane.height
        z: 45

        Rectangle {
            anchors.fill: parent
            color: Theme.withAlpha(Theme.bgBase, 0.58)
        }

        GlassSurface {
            variant: "popup"
            accentBordered: true
            focused: true
            radius: Theme.radiusLg
            width: Math.min(parent.width - 48, 380)
            implicitHeight: dropOverlayCol.implicitHeight + 36
            anchors.centerIn: parent

            ColumnLayout {
                id: dropOverlayCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 20
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 48
                    Layout.preferredHeight: 48
                    radius: Theme.radiusMd
                    color: Theme.accentMuted
                    border.color: Theme.accentBorder
                    Layout.alignment: Qt.AlignHCenter

                    AppIcon {
                        anchors.centerIn: parent
                        name: "upload"
                        size: Theme.iconLg
                        color: Theme.accentText
                    }
                }

                Label {
                    text: "Solte para anexar ao chat"
                    color: Theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                }

                Label {
                    text: "Imagens, vídeos, código, texto, PDFs, binários ou pastas"
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
        }
    }

    // Compact GlassSurface Engine Choice Card (shown when defaultChatEngine === "ask" and no LLM is active)
    Item {
        id: chatEngineChoiceOverlay
        objectName: "chatEngineChoiceOverlay"
        visible: app.engineChoicePending
        x: chatMainPane.x
        y: chatMainPane.y
        width: chatMainPane.width
        height: chatMainPane.height
        z: 50

        onVisibleChanged: {
            if (visible) rememberEngineCheck.checked = false;
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.withAlpha(Theme.bgBase, 0.56)
            MouseArea {
                anchors.fill: parent
                onClicked: {} // Swallow clicks behind dialog
            }
        }

        GlassSurface {
            variant: "popup"
            accentBordered: true
            focused: true
            radius: Theme.radiusLg
            width: Math.min(parent.width - 36, 440)
            implicitHeight: engineChoiceCol.implicitHeight + 36
            anchors.centerIn: parent

            ColumnLayout {
                id: engineChoiceCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 18
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    AppIcon { name: "sparkles"; size: Theme.iconMd; color: Theme.accent }
                    Label {
                        text: "Qual motor iniciar para esta conversa?"
                        color: Theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                Label {
                    text: (hubClient.activeEngine === "offline" || !hubClient.activeEngine)
                          ? "Nenhum motor LLM está ativo. Escolha qual modelo subir para enviar sua mensagem:"
                          : ("Motor ativo: " + hubClient.activeLabel + ". Escolha qual motor LLM iniciar para enviar sua mensagem:")
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }

                Button {
                    id: chooseQwen4Btn
                    objectName: "chooseQwen4Btn"
                    Layout.fillWidth: true
                    implicitHeight: qwenChoiceRow.implicitHeight + 18
                    hoverEnabled: true
                    onClicked: app.confirmChatEngineChoice("qwen4", rememberEngineCheck.checked)
                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: chooseQwen4Btn.hovered ? Theme.accentMuted : Theme.bgElevated
                        border.color: chooseQwen4Btn.hovered ? Theme.accent : Theme.accentBorder
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: Theme.animFast } }
                    }
                    contentItem: RowLayout {
                        id: qwenChoiceRow
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: Theme.radiusSm
                            color: Theme.accentMuted; border.color: Theme.accentBorder
                            AppIcon { anchors.centerIn: parent; name: "chat"; size: Theme.iconSm; color: Theme.accentText }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: "Qwen4-35B-A3B"
                                color: Theme.textPrimary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Label {
                                text: "rápido · 256K · ideal para escrita, visão e tarefas longas"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                Button {
                    id: chooseGlimmerBtn
                    objectName: "chooseGlimmerBtn"
                    Layout.fillWidth: true
                    implicitHeight: glimmerChoiceRow.implicitHeight + 18
                    hoverEnabled: true
                    onClicked: app.confirmChatEngineChoice("glimmer", rememberEngineCheck.checked)
                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: chooseGlimmerBtn.hovered ? Theme.accentMuted : Theme.bgElevated
                        border.color: chooseGlimmerBtn.hovered ? Theme.accent : Theme.borderSubtle
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: Theme.animFast } }
                    }
                    contentItem: RowLayout {
                        id: glimmerChoiceRow
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: Theme.radiusSm
                            color: Theme.bgSurface; border.color: Theme.borderSubtle
                            AppIcon { anchors.centerIn: parent; name: "sparkles"; size: Theme.iconSm; color: Theme.accentText }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: "Muse Glimmer 1.5"
                                color: Theme.textPrimary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Label {
                                text: "30B denso · menos RAM · ideal para código e lógica"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    UiCheckBox {
                        id: rememberEngineCheck
                        objectName: "rememberEngineCheckBox"
                        text: "Lembrar como padrão do Chat"
                        Layout.fillWidth: true
                    }
                    UiButton {
                        objectName: "cancelEngineChoiceBtn"
                        text: "Cancelar"
                        variant: "ghost"
                        compact: true
                        onClicked: app.cancelChatEngineChoice()
                    }
                }
            }
        }
    }
}
