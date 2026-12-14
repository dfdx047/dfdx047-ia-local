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

    // 0: Chat | 1: Projetos | 2: Atualizações | 3: Servidor & Modelos | 4: Configurações
    property int currentTab: 0
    // 0: Geral | 1: Temas | 2: Memória | 3: Benchmarks | 4: Backup & Ideias
    property int settingsSubTab: 0
    // Toggled by C++ main.cpp when real KWin Wayland blur-behind is active (GPU mode only)
    property bool windowBlurActive: false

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
        serverManager.setWindowActive(vis !== Window.Minimized && vis !== Window.Hidden);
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
            Layout.preferredWidth: collapsed ? 64 : 268
            Layout.minimumWidth: collapsed ? 64 : 268
            Layout.maximumWidth: collapsed ? 64 : 268
            activeTab: win.currentTab
            updateBadge: updateManager.hasUpdates
            onTabSelected: function(idx) { win.currentTab = idx }
            onToggleCollapse: collapsed = !collapsed
        }

        StackLayout {
            id: tabStack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.currentTab
            clip: true

            ChatView {
                objectName: "tabChatView"
                onOpenServerRequested: win.currentTab = 3
            }

            Loader {
                objectName: "tabProjectsLoader"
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
                active: win.currentTab === 2
                source: "qrc:/qt/qml/DFDX047/src/qml/UpdatesView.qml"
            }

            Loader {
                objectName: "tabServerLoader"
                active: win.currentTab === 3
                source: "qrc:/qt/qml/DFDX047/src/qml/ServerView.qml"
            }

            Loader {
                id: settingsLoader
                objectName: "tabSettingsLoader"
                active: win.currentTab === 4
                source: "qrc:/qt/qml/DFDX047/src/qml/SettingsView.qml"
                onLoaded: {
                    if (item) {
                        item.activeSubTab = win.settingsSubTab;
                    }
                }
            }
        }
    }

    onSettingsSubTabChanged: {
        if (settingsLoader.item) {
            settingsLoader.item.activeSubTab = win.settingsSubTab;
        }
    }
}
