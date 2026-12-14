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
            updateBadge: updateManager.hasUpdates
            onTabSelected: function(idx) { win.currentTab = idx }
            onToggleCollapse: collapsed = !collapsed
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.currentTab

            ChatView {}

            ProjectsMemoriesView {}

            ServerView {}

            BenchmarksView {}

            UpdatesView {}

            BackupIdeasView {}

            SettingsView {}
        }
    }
}
