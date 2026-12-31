// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GlassSurface {
    id: root
    variant: "sidebar"
    radius: 0
    showTopHighlight: false
    clip: true

    property bool collapsed: false
    property int activeTab: 0
    property bool updateBadge: false

    property var renameTargetId: 0
    property string renameTargetTitle: ""

    property var menuTargetId: 0
    property string menuTargetTitle: ""
    property bool menuTargetPinned: false
    property var menuTargetProjectId: 0

    readonly property bool qwenOnline: serverManager.serverLoaded
                                       || (hubClient.reachable
                                           && (hubClient.activeEngine === "qwen4" || hubClient.activeEngine === "glimmer")
                                           && hubClient.activeHealthy)

    signal tabSelected(int idx)
    signal toggleCollapse()

    function openChatActionsMenu(chatId, chatTitle, pinned, projectId, anchorItem) {
        root.menuTargetId = chatId;
        root.menuTargetTitle = chatTitle;
        root.menuTargetPinned = !!pinned;
        root.menuTargetProjectId = projectId || 0;

        var ov = Overlay.overlay;
        if (ov && anchorItem) {
            var p = anchorItem.mapToItem(ov, anchorItem.width, 0);
            var targetX = Math.min(p.x + 6, ov.width - chatActionsMenu.width - 12);
            var targetY = Math.max(12, Math.min(p.y, ov.height - 230));
            chatActionsMenu.x = Math.max(12, targetX);
            chatActionsMenu.y = targetY;
        } else if (ov) {
            chatActionsMenu.x = Math.min(root.width + 8, ov.width - chatActionsMenu.width - 12);
            chatActionsMenu.y = 140;
        }
        chatActionsMenu.open();
    }

    function openMovePopoverFor(chatId, chatTitle, projectId, anchorItem) {
        sidebarMovePopover.targetChatId = chatId;
        sidebarMovePopover.targetChatTitle = chatTitle;
        sidebarMovePopover.currentProjectId = projectId || 0;

        var ov = Overlay.overlay;
        if (ov && anchorItem) {
            var p = anchorItem.mapToItem(ov, anchorItem.width, 0);
            var targetX = Math.min(p.x + 6, ov.width - sidebarMovePopover.width - 12);
            var estH = Math.min(320, 96 + (app.projects.length + 1) * 46);
            var targetY = Math.max(12, Math.min(p.y, ov.height - estH - 12));
            sidebarMovePopover.x = Math.max(12, targetX);
            sidebarMovePopover.y = targetY;
        } else if (ov) {
            sidebarMovePopover.x = Math.min(root.width + 8, ov.width - sidebarMovePopover.width - 12);
            sidebarMovePopover.y = 140;
        }
        sidebarMovePopover.open();
    }

    // Build sectioned model with "FIXADOS" and "CHATS RECENTES"
    readonly property var sectionedChats: {
        var raw = app.currentProjectId > 0 ? app.projectChats : app.standaloneChats;
        var out = [];
        for (var i = 0; i < raw.length; ++i) {
            var item = raw[i];
            out.push({
                id: item.id,
                projectId: item.projectId || 0,
                title: item.title,
                pinned: !!item.pinned,
                updatedAt: item.updatedAt || "",
                group: item.pinned ? "FIXADOS" : "CHATS RECENTES"
            });
        }
        return out;
    }

    // Subtle right divider
    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.borderSubtle
        z: 2
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: root.collapsed ? 8 : 12
        anchors.rightMargin: root.collapsed ? 9 : 13
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        spacing: 10

        // Brand Header
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            spacing: 8

            GlassSurface {
                visible: !root.collapsed
                variant: "elevated"
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                radius: Theme.radiusSm
                Image {
                    anchors.centerIn: parent
                    source: "qrc:/dfdx047/icons/dfdx047.svg"
                    width: 22
                    height: 22
                    sourceSize.width: 44
                    sourceSize.height: 44
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }
            }

            ColumnLayout {
                visible: !root.collapsed
                spacing: 1
                Layout.fillWidth: true
                clip: true

                Label {
                    text: "DFDX047"
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.family: Theme.fontSans
                    font.bold: true
                    font.letterSpacing: 0.4
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    text: (hubClient.reachable && hubClient.activeEngine === "glimmer")
                          ? "Muse Glimmer 1.5 · Basalt-Ada"
                          : (serverManager.activeModelName && serverManager.activeModelName.length > 0
                             ? serverManager.activeModelName
                             : "Qwen4-35B · Basalt-Ada")
                    color: Theme.textMuted
                    font.pixelSize: 10
                    font.family: Theme.fontSans
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Item { visible: root.collapsed; Layout.fillWidth: true }

            ToolButton {
                id: collapseBtn
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.text: root.collapsed ? "Expandir barra lateral" : "Recolher barra lateral"
                onClicked: root.toggleCollapse()
                contentItem: Item {
                    AppIcon {
                        anchors.centerIn: parent
                        name: "panel-left"
                        size: Theme.iconSm
                        color: collapseBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                    }
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: collapseBtn.hovered ? Theme.bgHover : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                }
            }

            Item { visible: root.collapsed; Layout.fillWidth: true }
        }

        // Primary Action: New Chat
        UiButton {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            variant: "primary"
            iconName: "plus"
            iconSize: Theme.iconSm
            text: root.collapsed ? "" : "Novo Chat"
            ToolTip.visible: root.collapsed && hovered
            ToolTip.text: "Novo Chat"
            onClicked: {
                app.newChat(app.currentProjectId);
                root.tabSelected(0);
            }
        }

        // Ultra-Clean Main Navigation — Chat, Projetos, Estúdio, Atualizações
        ColumnLayout {
            objectName: "sidebarMainNav"
            Layout.fillWidth: true
            spacing: 3

            Repeater {
                model: [
                    { idx: 0, icon: "chat",    label: "Chat" },
                    { idx: 1, icon: "folder",  label: "Projetos" },
                    { idx: 5, icon: "sparkles",label: "Estúdio" },
                    { idx: 2, icon: "refresh", label: "Atualizações" }
                ]

                delegate: Button {
                    id: navBtn
                    objectName: "sidebarNavBtn_" + modelData.idx
                    Layout.fillWidth: true
                    Layout.preferredHeight: 35
                    hoverEnabled: true
                    ToolTip.visible: root.collapsed && hovered
                    ToolTip.text: modelData.label
                    onClicked: root.tabSelected(modelData.idx)

                    readonly property bool isActive: root.activeTab === modelData.idx

                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: navBtn.isActive
                               ? Theme.bgElevated
                               : (navBtn.hovered ? Theme.bgHover : "transparent")
                        border.width: (navBtn.isActive && Theme.isGlass) ? 1 : 0
                        border.color: navBtn.isActive ? Theme.borderStrong : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

                        // Subtle active left pill
                        Rectangle {
                            visible: navBtn.isActive && !root.collapsed
                            anchors.left: parent.left
                            anchors.leftMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            width: 3
                            height: 16
                            radius: 1.5
                            color: Theme.accent
                        }
                    }

                    contentItem: RowLayout {
                        spacing: 10
                        Item { visible: root.collapsed; Layout.fillWidth: true }
                        AppIcon {
                            name: modelData.icon
                            size: Theme.iconSm
                            color: navBtn.isActive ? Theme.accentText : (navBtn.hovered ? Theme.textPrimary : Theme.textSecondary)
                            Layout.leftMargin: root.collapsed ? 0 : 6
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Label {
                            visible: !root.collapsed
                            text: modelData.label
                            color: navBtn.isActive ? Theme.textPrimary : Theme.textSecondary
                            font.pixelSize: 13
                            font.family: Theme.fontSans
                            font.weight: navBtn.isActive ? Font.DemiBold : Font.Normal
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                        Rectangle {
                            visible: modelData.idx === 2 && root.updateBadge
                            Layout.preferredWidth: 7
                            Layout.preferredHeight: 7
                            radius: 3.5
                            color: Theme.accent
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Item { visible: root.collapsed; Layout.fillWidth: true }
                    }
                }
            }
        }

        // Divider
        Rectangle {
            visible: !root.collapsed
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        // Context Switcher: Standalone vs Project
        ColumnLayout {
            visible: !root.collapsed
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: "PROJETOS"
                color: Theme.textMuted
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                leftPadding: 4
            }

            DarkComboBox {
                id: projectFilter
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                textRole: "label"
                valueRole: "id"
                model: {
                    var arr = [{ id: 0, label: "Chats Avulsos (Geral)" }];
                    for (var i = 0; i < app.projects.length; ++i) {
                        arr.push({ id: app.projects[i].id, label: app.projects[i].name });
                    }
                    return arr;
                }
                currentIndex: {
                    if (app.currentProjectId <= 0) return 0;
                    for (var i = 0; i < app.projects.length; ++i) {
                        if (app.projects[i].id === app.currentProjectId) return i + 1;
                    }
                    return 0;
                }
                onActivated: function(index) {
                    var item = model[index];
                    if (item) app.selectProject(item.id);
                }
            }
        }

        // Chat History List (FIXADOS + CHATS RECENTES) with SmoothWheelHandler + ScrollBar
        ListView {
            id: chatHistoryList
            objectName: "sidebarChatList"
            visible: !root.collapsed
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            topMargin: 2
            bottomMargin: 6
            boundsBehavior: Flickable.StopAtBounds
            model: root.sectionedChats

            SmoothWheelHandler { flickable: chatHistoryList; stepPx: 110 }
            ScrollBar.vertical: StyledScrollBar {}

            section.property: "group"
            section.criteria: ViewSection.FullString
            section.delegate: Item {
                width: ListView.view ? ListView.view.width : 220
                height: 24
                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: 4
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    text: section
                    color: section === "FIXADOS" ? Theme.accentText : Theme.textMuted
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                }
            }

            delegate: Rectangle {
                id: chatRow
                width: ListView.view ? (ListView.view.width - 8) : 220
                height: 32
                radius: Theme.radiusSm
                clip: true
                color: modelData.id === app.currentChatId
                       ? Theme.bgElevated
                       : (rowHover.hovered ? Theme.bgHover : "transparent")
                border.width: (modelData.id === app.currentChatId && Theme.isGlass) ? 1 : 0
                border.color: Theme.borderSubtle
                Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

                HoverHandler { id: rowHover }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.RightButton) {
                            root.openChatActionsMenu(modelData.id, modelData.title, modelData.pinned, modelData.projectId, chatRow);
                        } else {
                            app.selectChat(modelData.id);
                            root.tabSelected(0);
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 4

                    AppIcon {
                        visible: modelData.pinned
                        name: "pin"
                        size: 12
                        color: Theme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Label {
                        objectName: "sidebarChatTitle_" + modelData.id
                        text: app.titleGeneratingChatId === modelData.id
                              ? (modelData.title + " ···")
                              : modelData.title
                        color: modelData.id === app.currentChatId ? Theme.textPrimary : Theme.textSecondary
                        font.pixelSize: 12
                        font.family: Theme.fontSans
                        font.weight: modelData.id === app.currentChatId ? Font.Medium : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        verticalAlignment: Text.AlignVCenter
                    }

                    // Compact hover actions (Quick Move + Context Menu)
                    RowLayout {
                        visible: rowHover.hovered || moveRowBtn.hovered || menuRowBtn.hovered
                                 || (chatActionsMenu.opened && root.menuTargetId === modelData.id)
                                 || (sidebarMovePopover.opened && sidebarMovePopover.targetChatId === modelData.id)
                        spacing: 2

                        ToolButton {
                            id: moveRowBtn
                            objectName: "sidebarMoveChatBtn_" + modelData.id
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            hoverEnabled: true
                            ToolTip.visible: hovered
                            ToolTip.text: "Mover para projeto..."
                            onClicked: root.openMovePopoverFor(modelData.id, modelData.title, modelData.projectId, chatRow)
                            contentItem: Item {
                                AppIcon {
                                    anchors.centerIn: parent
                                    name: "folder"
                                    size: 12
                                    color: moveRowBtn.hovered ? Theme.accentText : Theme.textMuted
                                }
                            }
                            background: Rectangle { radius: 4; color: moveRowBtn.hovered ? Theme.bgSurface : "transparent" }
                        }

                        ToolButton {
                            id: menuRowBtn
                            objectName: "sidebarChatMenuBtn_" + modelData.id
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            hoverEnabled: true
                            ToolTip.visible: hovered
                            ToolTip.text: "Ações do chat"
                            onClicked: root.openChatActionsMenu(modelData.id, modelData.title, modelData.pinned, modelData.projectId, chatRow)
                            contentItem: Row {
                                anchors.centerIn: parent
                                spacing: 2.5
                                Repeater {
                                    model: 3
                                    Rectangle {
                                        width: 3
                                        height: 3
                                        radius: 1.5
                                        color: menuRowBtn.hovered ? Theme.textPrimary : Theme.textMuted
                                    }
                                }
                            }
                            background: Rectangle { radius: 4; color: menuRowBtn.hovered ? Theme.bgSurface : "transparent" }
                        }
                    }
                }
            }
        }

        Item {
            visible: root.collapsed
            Layout.fillHeight: true
        }

        // Refined Footer: Status Card (exact same height & closed look) + Floating Engine Switcher Popover
        GlassSurface {
            id: footerCard
            variant: "card"
            Layout.fillWidth: true
            Layout.preferredHeight: root.collapsed ? 104 : 102
            radius: Theme.radiusMd
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: root.collapsed ? 6 : 9
                spacing: root.collapsed ? 5 : 7

                // Status & Telemetry Row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Item { visible: root.collapsed; Layout.fillWidth: true }

                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: hubClient.reachable
                               ? (hubClient.activeHealthy ? Theme.success
                                  : ((hubClient.activeLoading || hubClient.switching) ? Theme.warning : Theme.danger))
                               : (serverManager.serverLoaded ? Theme.success
                                  : (serverManager.serverLoading ? Theme.warning : Theme.danger))
                        Layout.alignment: Qt.AlignVCenter
                    }

                    ColumnLayout {
                        visible: !root.collapsed
                        Layout.fillWidth: true
                        spacing: 1
                        clip: true

                        Label {
                            text: hubClient.reachable
                                  ? (hubClient.switching ? "Alternando..."
                                     : (hubClient.activeLoading ? (hubClient.activeLabel + " carregando")
                                     : (hubClient.activeHealthy ? (hubClient.activeLabel + " Online")
                                     : "Motores Offline")))
                                  : (serverManager.serverLoaded ? "Basalt Online"
                                     : (serverManager.serverLoading ? ("Carregando " + serverManager.loadPercent + "%") : "Basalt Offline"))
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: "VRAM " + (((hubClient.reachable ? hubClient.gpuUsedMiB : serverManager.vramUsedMiB)) / 1024.0).toFixed(1) + "/" + (((hubClient.reachable ? hubClient.gpuTotalMiB : serverManager.vramTotalMiB)) / 1024.0).toFixed(1) + "G · " + serverManager.appRssMiB.toFixed(0) + "M"
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontMono
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    // Discreet floating Engine Switcher button
                    ToolButton {
                        id: engineSwitchBtn
                        objectName: "footerEngineSwitchBtn"
                        visible: !root.collapsed
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 26
                        hoverEnabled: true
                        ToolTip.visible: hovered
                        ToolTip.text: "Trocar motor (Qwen4 / Muse Glimmer 1.5 / Imagem / Vídeo / Música / SFX)"
                        onClicked: {
                            hubClient.refreshCatalog();
                            if (enginePopover.opened) enginePopover.close();
                            else enginePopover.open();
                        }
                        contentItem: Item {
                            AppIcon {
                                anchors.centerIn: parent
                                name: "chevron-down"
                                rotation: 180
                                size: 12
                                color: engineSwitchBtn.hovered || enginePopover.opened ? Theme.accentText : Theme.textMuted
                            }
                        }
                        background: Rectangle {
                            radius: Theme.radiusXs
                            color: engineSwitchBtn.hovered ? Theme.bgHover : "transparent"
                        }
                    }

                    // Discreet quick power toggle
                    ToolButton {
                        id: quickPowerBtn
                        visible: !root.collapsed && (!settings.isRemote || hubClient.reachable)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 26
                        hoverEnabled: true
                        enabled: hubClient.reachable ? !hubClient.busy : !serverManager.operationInProgress
                        ToolTip.visible: hovered
                        ToolTip.text: (hubClient.reachable ? (hubClient.activeEngine !== "offline") : (serverManager.serverLoaded || serverManager.serverLoading))
                                      ? "Parar motor ativo e liberar VRAM"
                                      : ((settings.defaultChatEngine === "glimmer" || (settings.defaultChatEngine === "last" && settings.lastActiveLlmEngine === "glimmer"))
                                         ? "Iniciar motor Muse Glimmer 1.5 (Basalt-Ada)"
                                         : "Iniciar motor Qwen4 (Basalt-Ada)")
                        onClicked: {
                            if (hubClient.reachable) {
                                if (hubClient.activeEngine !== "offline") {
                                    hubClient.stopAllEngines();
                                } else {
                                    var targetEng = (settings.defaultChatEngine === "glimmer"
                                                     || (settings.defaultChatEngine === "last" && settings.lastActiveLlmEngine === "glimmer"))
                                                    ? "glimmer" : "qwen4";
                                    app.startChatEngine(targetEng);
                                }
                            } else {
                                if (serverManager.serverLoaded || serverManager.serverLoading) serverManager.stopServer();
                                else serverManager.startServer();
                            }
                        }
                        contentItem: Item {
                            AppIcon {
                                anchors.centerIn: parent
                                name: (hubClient.reachable ? (hubClient.activeEngine !== "offline") : (serverManager.serverLoaded || serverManager.serverLoading)) ? "stop" : "play"
                                size: 12
                                color: (hubClient.reachable ? (hubClient.activeEngine !== "offline") : (serverManager.serverLoaded || serverManager.serverLoading))
                                       ? (quickPowerBtn.hovered ? Theme.danger : Theme.textSecondary)
                                       : (quickPowerBtn.hovered ? Theme.success : Theme.accentText)
                            }
                        }
                        background: Rectangle {
                            radius: Theme.radiusXs
                            color: quickPowerBtn.hovered ? Theme.bgHover : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                        }
                    }

                    Item { visible: root.collapsed; Layout.fillWidth: true }
                }

                // Divider
                Rectangle {
                    visible: !root.collapsed
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.borderSubtle
                }

                // 2 Highlighted Primary Footer Actions: Servidor & Modelos + Configurações
                GridLayout {
                    Layout.fillWidth: true
                    columns: root.collapsed ? 1 : 2
                    columnSpacing: 6
                    rowSpacing: 4

                    Button {
                        id: footSrvBtn
                        objectName: "footerServerBtn"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        hoverEnabled: true
                        ToolTip.visible: hovered
                        ToolTip.text: "Servidor & Modelos (ligar/desligar, logs e presets)"
                        onClicked: root.tabSelected(3)

                        readonly property bool isActive: root.activeTab === 3

                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: footSrvBtn.isActive ? Theme.accentMuted : (footSrvBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                            border.width: 1
                            border.color: footSrvBtn.isActive ? Theme.accentBorder : (footSrvBtn.hovered ? Theme.borderFocus : Theme.borderSubtle)
                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                            Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                        }

                        contentItem: RowLayout {
                            spacing: 5
                            Item { Layout.fillWidth: true }
                            AppIcon {
                                name: "server"
                                size: Theme.iconXs
                                color: footSrvBtn.isActive ? Theme.accentText : (footSrvBtn.hovered ? Theme.textPrimary : Theme.textSecondary)
                            }
                            Label {
                                visible: !root.collapsed
                                text: "Servidor"
                                color: footSrvBtn.isActive ? Theme.accentText : Theme.textPrimary
                                font.pixelSize: 11
                                font.weight: footSrvBtn.isActive ? Font.DemiBold : Font.Medium
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }

                    Button {
                        id: footCfgBtn
                        objectName: "footerSettingsBtn"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        hoverEnabled: true
                        ToolTip.visible: hovered
                        ToolTip.text: "Configurações (Geral, Temas, Memória, Benchmarks e Backup)"
                        onClicked: root.tabSelected(4)

                        readonly property bool isActive: root.activeTab === 4

                        background: Rectangle {
                            radius: Theme.radiusSm
                            color: footCfgBtn.isActive ? Theme.accentMuted : (footCfgBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                            border.width: 1
                            border.color: footCfgBtn.isActive ? Theme.accentBorder : (footCfgBtn.hovered ? Theme.borderFocus : Theme.borderSubtle)
                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                            Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                        }

                        contentItem: RowLayout {
                            spacing: 5
                            Item { Layout.fillWidth: true }
                            AppIcon {
                                name: "settings"
                                size: Theme.iconXs
                                color: footCfgBtn.isActive ? Theme.accentText : (footCfgBtn.hovered ? Theme.textPrimary : Theme.textSecondary)
                            }
                            Label {
                                visible: !root.collapsed
                                text: "Ajustes"
                                color: footCfgBtn.isActive ? Theme.accentText : Theme.textPrimary
                                font.pixelSize: 11
                                font.weight: footCfgBtn.isActive ? Font.DemiBold : Font.Medium
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }
            }
        }
    }

    EngineSwitcherPopover {
        id: enginePopover
        parent: root
        x: 12
        y: Math.max(12, footerCard.y - height - 8)
    }

    // Floating GlassSurface Chat Actions Menu
    Popup {
        id: chatActionsMenu
        objectName: "sidebarChatActionsMenu"
        parent: Overlay.overlay
        width: 228
        padding: 6
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        contentItem: ColumnLayout {
            spacing: 2

            Button {
                id: actPinBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    app.toggleChatPin(root.menuTargetId);
                    chatActionsMenu.close();
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: actPinBtn.hovered ? Theme.bgHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "pin"; size: 13; color: root.menuTargetPinned ? Theme.accent : Theme.textSecondary }
                    Label {
                        text: root.menuTargetPinned ? "Desafixar" : "Fixar no topo"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                }
            }

            Button {
                id: actRenameBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    chatActionsMenu.close();
                    root.renameTargetId = root.menuTargetId;
                    root.renameTargetTitle = root.menuTargetTitle;
                    renameField.text = root.menuTargetTitle;
                    renamePopup.open();
                    renameField.forceActiveFocus();
                    renameField.selectAll();
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: actRenameBtn.hovered ? Theme.bgHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "edit"; size: 13; color: Theme.textSecondary }
                    Label {
                        text: "Renomear"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                }
            }

            Button {
                id: actGenTitleBtn
                objectName: "chatActionGenTitleBtn"
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                enabled: root.qwenOnline && app.titleGeneratingChatId !== root.menuTargetId
                ToolTip.visible: hovered && !root.qwenOnline
                ToolTip.text: "Conecte ou ative um motor LLM (Qwen4 ou Glimmer) para gerar título com IA"
                onClicked: {
                    var cid = root.menuTargetId;
                    chatActionsMenu.close();
                    app.regenerateChatTitleWithAi(cid);
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: actGenTitleBtn.hovered && actGenTitleBtn.enabled ? Theme.bgHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon {
                        name: "sparkles"
                        size: 13
                        color: actGenTitleBtn.enabled ? Theme.accentText : Theme.textMuted
                    }
                    Label {
                        text: app.titleGeneratingChatId === root.menuTargetId
                              ? "Gerando título..."
                              : "Gerar título com IA"
                        color: actGenTitleBtn.enabled ? Theme.textPrimary : Theme.textMuted
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                }
            }

            Button {
                id: actMoveBtn
                objectName: "chatActionMoveBtn"
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    var cid = root.menuTargetId;
                    var title = root.menuTargetTitle;
                    var pid = root.menuTargetProjectId;
                    var curX = chatActionsMenu.x;
                    var curY = chatActionsMenu.y;
                    chatActionsMenu.close();
                    sidebarMovePopover.targetChatId = cid;
                    sidebarMovePopover.targetChatTitle = title;
                    sidebarMovePopover.currentProjectId = pid;
                    var ov = root.Overlay.overlay;
                    if (ov) {
                        sidebarMovePopover.x = Math.max(12, Math.min(curX, ov.width - sidebarMovePopover.width - 12));
                        sidebarMovePopover.y = Math.max(12, Math.min(curY, ov.height - 280));
                    } else {
                        sidebarMovePopover.x = Math.max(12, curX);
                        sidebarMovePopover.y = Math.max(12, curY);
                    }
                    sidebarMovePopover.open();
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: actMoveBtn.hovered ? Theme.bgHover : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "folder"; size: 13; color: Theme.textSecondary }
                    Label {
                        text: "Mover para projeto..."
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                color: Theme.borderSubtle
            }

            Button {
                id: actDelBtn
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                hoverEnabled: true
                onClicked: {
                    var cid = root.menuTargetId;
                    chatActionsMenu.close();
                    app.deleteChat(cid);
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: actDelBtn.hovered ? Theme.dangerMuted : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    AppIcon { name: "trash"; size: 13; color: Theme.danger }
                    Label {
                        text: "Excluir chat"
                        color: Theme.danger
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    MoveChatPopover {
        id: sidebarMovePopover
        objectName: "sidebarMoveChatPopover"
        parent: Overlay.overlay
    }

    // Rename Chat Dialog
    Popup {
        id: renamePopup
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        modal: true
        padding: 16
        background: GlassSurface {
            variant: "popup"
            radius: Theme.radiusMd
            focused: true
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 12

            Label {
                text: "Renomear conversa"
                color: Theme.textPrimary
                font.pixelSize: 14
                font.bold: true
            }

            UiTextField {
                id: renameField
                Layout.fillWidth: true
                placeholderText: "Novo título..."
                onAccepted: {
                    app.renameChat(root.renameTargetId, text);
                    renamePopup.close();
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton {
                    text: "Cancelar"
                    variant: "secondary"
                    compact: true
                    onClicked: renamePopup.close()
                }
                UiButton {
                    text: "Salvar"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        app.renameChat(root.renameTargetId, renameField.text);
                        renamePopup.close();
                    }
                }
            }
        }
    }
}
