// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: win
    visible: true
    width: 1280
    height: 820
    minimumWidth: 940
    minimumHeight: 620
    title: "DFDX047 — IA Local"
    color: win.windowBlurActive ? "transparent" : Theme.bgBase

    // 0: Chat | 1: Projetos | 2: Atualizações | 3: Servidor & Modelos | 4: Configurações | 5: Estúdio
    property int currentTab: 0
    // 0: Geral | 1: Temas | 2: Memória | 3: Benchmarks | 4: Backup & Ideias
    property int settingsSubTab: 0
    // Toggled by C++ main.cpp when real KWin Wayland blur-behind is active (GPU mode only)
    property bool windowBlurActive: false
    // Adaptive sidebar width & auto-collapse tracking
    property int sidebarExpandedWidth: 268
    property bool sidebarAutoCollapsed: false

    function syncResponsiveSidebar() {
        if (!sidebar || !mainChatView) return;
        var needCompact = mainChatView.inspectorOpen && win.width < 1180;
        if (needCompact && !sidebar.collapsed) {
            sidebar.collapsed = true;
            win.sidebarAutoCollapsed = true;
        } else if (!needCompact && win.sidebarAutoCollapsed && sidebar.collapsed && win.width >= 1220) {
            sidebar.collapsed = false;
            win.sidebarAutoCollapsed = false;
        }
    }

    onWidthChanged: syncResponsiveSidebar()

    function syncThemeFromSettings() {
        Theme.mode = settings.themeMode || "liquid_glass";
        Theme.accentBase = settings.accentColor || "#D97757";
        Theme.glassOpacity = settings.glassOpacity;
        Theme.windowBlurActive = win.windowBlurActive;
    }

    Component.onCompleted: syncThemeFromSettings()
    onWindowBlurActiveChanged: syncThemeFromSettings()

    Connections {
        target: settings
        function onSettingsChanged() { win.syncThemeFromSettings(); }
    }

    // Pause 2s server/nvidia-smi telemetry polling when minimized/hidden
    onVisibilityChanged: function(vis) {
        const active = (vis !== Window.Minimized && vis !== Window.Hidden);
        serverManager.setWindowActive(active);
        hubClient.setWindowActive(active);
    }

    // Ultraleve atmospheric Liquid Glass / Solid base canvas (zero MultiEffect/FastBlur)
    Rectangle {
        anchors.fill: parent
        z: -10
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.bgCanvasTop }
            GradientStop { position: 0.45; color: Theme.bgCanvasMid }
            GradientStop { position: 1.0; color: Theme.bgCanvasBottom }
        }

        // Discreet top atmospheric specular ambient tint (Liquid Glass only)
        Rectangle {
            visible: Theme.isGlass
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Math.round(parent.height * 0.42)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.withAlpha(Theme.accent, 0.065) }
                GradientStop { position: 0.55; color: Theme.withAlpha(Theme.accent, 0.018) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            objectName: "mainSidebar"
            Layout.fillHeight: true
            property real targetWidth: collapsed
                ? 64
                : Math.max(210, Math.min(win.sidebarExpandedWidth, Math.round(win.width * 0.28)))
            property real animWidth: targetWidth
            Behavior on animWidth {
                enabled: !sidebarResizeMouse.pressed
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
            Layout.preferredWidth: Math.round(animWidth)
            Layout.minimumWidth: Math.round(animWidth)
            Layout.maximumWidth: Math.round(animWidth)
            activeTab: win.currentTab
            updateBadge: updateManager.hasUpdates
            onTabSelected: function(idx) { win.currentTab = idx }
            onToggleCollapse: {
                win.sidebarAutoCollapsed = false;
                collapsed = !collapsed;
            }
        }

        // Subtle draggable resize handle for the left sidebar when expanded
        Item {
            visible: !sidebar.collapsed
            Layout.fillHeight: true
            Layout.preferredWidth: 4
            Layout.minimumWidth: 4
            Layout.maximumWidth: 4
            z: 12

            Rectangle {
                anchors.centerIn: parent
                width: sidebarResizeMouse.containsMouse || sidebarResizeMouse.pressed ? 2 : 0
                height: parent.height
                color: Theme.accent
            }

            MouseArea {
                id: sidebarResizeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SizeHorCursor
                property real startX: 0
                property int startW: 268
                onPressed: function(mouse) {
                    startX = mapToItem(win.contentItem, mouse.x, 0).x;
                    startW = win.sidebarExpandedWidth;
                }
                onPositionChanged: function(mouse) {
                    if (pressed) {
                        var curX = mapToItem(win.contentItem, mouse.x, 0).x;
                        var maxW = Math.min(360, Math.round(win.width * 0.30));
                        win.sidebarExpandedWidth = Math.max(210, Math.min(maxW, Math.round(startW + (curX - startX))));
                    }
                }
            }
        }

        StackLayout {
            id: tabStack
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            currentIndex: win.currentTab
            clip: true

            ChatView {
                id: mainChatView
                objectName: "tabChatView"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                onOpenServerRequested: win.currentTab = 3
                onInspectorOpenChanged: win.syncResponsiveSidebar()
            }

            Loader {
                objectName: "tabProjectsLoader"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                active: win.currentTab === 1
                source: "qrc:/qt/qml/DFDX047/src/qml/ProjectsMemoriesView.qml"
                onLoaded: {
                    if (item && item.openChatRequested) {
                        item.openChatRequested.connect(function() { win.currentTab = 0; });
                    }
                    if (item && item.openGlobalMemoryRequested) {
                        item.openGlobalMemoryRequested.connect(function() {
                            win.settingsSubTab = 2;
                            win.currentTab = 4;
                        });
                    }
                }
            }

            Loader {
                objectName: "tabUpdatesLoader"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                active: win.currentTab === 2
                source: "qrc:/qt/qml/DFDX047/src/qml/UpdatesView.qml"
            }

            Loader {
                objectName: "tabServerLoader"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                active: win.currentTab === 3
                source: "qrc:/qt/qml/DFDX047/src/qml/ServerView.qml"
            }

            Loader {
                id: settingsLoader
                objectName: "tabSettingsLoader"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                active: win.currentTab === 4
                source: "qrc:/qt/qml/DFDX047/src/qml/SettingsView.qml"
                onLoaded: {
                    if (item) {
                        item.activeSubTab = win.settingsSubTab;
                    }
                }
            }

            Loader {
                id: studioLoader
                objectName: "tabStudioLoader"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                active: win.currentTab === 5
                source: "qrc:/qt/qml/DFDX047/src/qml/StudioView.qml"
            }
        }
    }

    onSettingsSubTabChanged: {
        if (settingsLoader.item) {
            settingsLoader.item.activeSubTab = win.settingsSubTab;
        }
    }

    // Floating in-app Update Notification Banner (always visible when app is open and updates are detected)
    GlassSurface {
        id: updateNotifBanner
        objectName: "updateNotificationBanner"
        visible: updateManager.notificationVisible && win.currentTab !== 2
        z: 100
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 60
        anchors.rightMargin: 16
        width: Math.min(410, Math.max(280, win.width - 96))
        implicitHeight: updateNotifCol.implicitHeight + 22
        variant: "popup"
        radius: Theme.radiusMd
        focused: true

        ColumnLayout {
            id: updateNotifCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 11
            spacing: 7

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    radius: 13
                    color: Theme.accentMuted
                    border.color: Theme.accentBorder
                    border.width: 1
                    AppIcon {
                        anchors.centerIn: parent
                        name: "download"
                        size: Theme.iconXs
                        color: Theme.accentText
                    }
                }

                Label {
                    objectName: "updateNotificationTitle"
                    text: updateManager.notificationTitle || "Atualização disponível"
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                ToolButton {
                    objectName: "dismissUpdateNotifBtn"
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    hoverEnabled: true
                    onClicked: updateManager.dismissNotification()
                    contentItem: Item {
                        AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textMuted }
                    }
                    background: Rectangle {
                        radius: 4
                        color: parent.hovered ? Theme.bgHover : "transparent"
                    }
                }
            }

            Label {
                objectName: "updateNotificationBody"
                text: updateManager.notificationBody
                color: Theme.textSecondary
                font.pixelSize: 11
                font.family: Theme.fontMono
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton {
                    text: "Depois"
                    variant: "ghost"
                    compact: true
                    onClicked: updateManager.dismissNotification()
                }
                UiButton {
                    objectName: "openUpdatesFromNotifBtn"
                    text: "Ver Atualizações"
                    iconName: "refresh"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        updateManager.dismissNotification();
                        win.currentTab = 2;
                    }
                }
            }
        }
    }
}
