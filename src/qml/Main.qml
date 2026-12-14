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
    color: Theme.bgBase

    property int currentTab: 0

    // Pause 2s server/nvidia-smi telemetry polling when minimized/hidden
    onVisibilityChanged: function(vis) {
        serverManager.setWindowActive(vis !== Window.Minimized && vis !== Window.Hidden);
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar
            Layout.fillHeight: true
            implicitWidth: collapsed ? 58 : 264
            activeTab: win.currentTab
            onTabSelected: function(idx) { win.currentTab = idx }
            onToggleCollapse: collapsed = !collapsed
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.currentTab

            ChatView {}

            // Tab 1: Projects & Memory (Phase 2)
            Rectangle {
                color: Theme.bgBase
                Label {
                    anchors.centerIn: parent
                    text: "Projetos & Memória (Fase 2)"
                    color: Theme.textMuted
                }
            }

            ServerView {}

            // Tab 3: Benchmarks (Phase 3)
            Rectangle {
                color: Theme.bgBase
                Label {
                    anchors.centerIn: parent
                    text: "Benchmarks basalt-bench (Fase 3)"
                    color: Theme.textMuted
                }
            }

            // Tab 4: Updates (Phase 3)
            Rectangle {
                color: Theme.bgBase
                Label {
                    anchors.centerIn: parent
                    text: "Atualizações Basalt-Ada & DFDX047 (Fase 3)"
                    color: Theme.textMuted
                }
            }

            // Tab 5: Backup & Ideas (Phase 3)
            Rectangle {
                color: Theme.bgBase
                Label {
                    anchors.centerIn: parent
                    text: "Backup & Ideias (Fase 3)"
                    color: Theme.textMuted
                }
            }

            SettingsView {}
        }
    }
}
