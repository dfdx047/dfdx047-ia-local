import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    color: Theme.bgSidebar

    property bool collapsed: false
    property int activeTab: 0
    property bool updateBadge: false

    signal tabSelected(int idx)
    signal toggleCollapse()

    Behavior on implicitWidth {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.borderSubtle
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        // Brand Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Image {
                source: "qrc:/dfdx047/icons/dfdx047.svg"
                sourceSize.width: 28
                sourceSize.height: 28
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
            }

            ColumnLayout {
                visible: !root.collapsed
                spacing: 0
                Layout.fillWidth: true
                Label {
                    text: "DFDX047"
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.bold: true
                    font.letterSpacing: 0.6
                }
                Label {
                    text: "Qwen4-35B · Basalt-Ada"
                    color: Theme.textMuted
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            ToolButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                onClicked: root.toggleCollapse()
                contentItem: Item {
                    OutlineIcon {
                        anchors.centerIn: parent
                        name: "panel-left"
                        size: 16
                        opacity: 0.78
                    }
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: parent.hovered ? Theme.bgHover : "transparent"
                }
            }
        }

        // New Chat Button
        Button {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            onClicked: {
                app.newChat(app.currentProjectId)
                root.tabSelected(0)
            }
            contentItem: RowLayout {
                spacing: 6
                Item { Layout.fillWidth: root.collapsed }
                OutlineIcon {
                    name: "plus"
                    size: 15
                    Layout.leftMargin: root.collapsed ? 0 : 4
                }
                Label {
                    visible: !root.collapsed
                    text: "Novo Chat"
                    color: Theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    Layout.fillWidth: true
                }
                Item { Layout.fillWidth: root.collapsed }
            }
            background: Rectangle {
                radius: Theme.radiusSm
                color: parent.hovered ? Theme.accentHover : Theme.accent
            }
        }

        // Navigation Tabs (Clean Outline Icons)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Repeater {
                model: [
                    { idx: 0, icon: "chat",     label: "Chat" },
                    { idx: 1, icon: "folder",   label: "Projetos & Memória" },
                    { idx: 2, icon: "server",   label: "Servidor & Modelos" },
                    { idx: 3, icon: "chart",    label: "Benchmarks" },
                    { idx: 4, icon: "refresh",  label: "Atualizações" },
                    { idx: 5, icon: "archive",  label: "Backup & Ideias" },
                    { idx: 6, icon: "settings", label: "Configurações" }
                ]

                delegate: Button {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    onClicked: root.tabSelected(modelData.idx)

                    contentItem: RowLayout {
                        spacing: 9
                        Item { Layout.fillWidth: root.collapsed }
                        OutlineIcon {
                            name: modelData.icon
                            size: 15
                            opacity: root.activeTab === modelData.idx ? 1.0 : 0.65
                            Layout.leftMargin: root.collapsed ? 0 : 4
                        }
                        Label {
                            visible: !root.collapsed
                            text: modelData.label
                            color: root.activeTab === modelData.idx ? Theme.textPrimary : Theme.textSecondary
                            font.pixelSize: 13
                            font.weight: root.activeTab === modelData.idx ? Font.DemiBold : Font.Normal
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            visible: modelData.idx === 4 && root.updateBadge
                            width: 7; height: 7; radius: 4
                            color: Theme.accent
                        }
                        Item { Layout.fillWidth: root.collapsed }
                    }

                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: root.activeTab === modelData.idx
                               ? Theme.bgElevated
                               : (parent.hovered ? Theme.bgHover : "transparent")
                    }
                }
            }
        }

        Rectangle {
            visible: !root.collapsed
            Layout.fillWidth: true
            height: 1
            color: Theme.borderSubtle
        }

        // Context Switcher: Standalone vs Project
        RowLayout {
            visible: !root.collapsed
            Layout.fillWidth: true
            spacing: 6

            DarkComboBox {
                id: projectFilter
                Layout.fillWidth: true
                Layout.preferredHeight: 30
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

        // Chat History List with FastScroll
        ListView {
            visible: !root.collapsed
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            maximumFlickVelocity: 5000
            flickDeceleration: 2500
            model: app.currentProjectId > 0 ? app.projectChats : app.standaloneChats

            FastScroll { flickable: parent; stepPx: 110 }

            delegate: Rectangle {
                id: chatRow
                width: ListView.view.width
                height: 32
                radius: Theme.radiusSm
                color: modelData.id === app.currentChatId
                       ? Theme.bgElevated
                       : (rowMouse.containsMouse ? Theme.bgHover : "transparent")

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        app.selectChat(modelData.id)
                        root.tabSelected(0)
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 4

                    Label {
                        text: modelData.title
                        color: modelData.id === app.currentChatId ? Theme.textPrimary : Theme.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    ToolButton {
                        visible: rowMouse.containsMouse
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        onClicked: app.deleteChat(modelData.id)
                        contentItem: Item {
                            OutlineIcon { anchors.centerIn: parent; name: "close"; size: 12; opacity: 0.7 }
                        }
                        background: Rectangle {
                            radius: 4
                            color: parent.hovered ? Theme.bgSurface : "transparent"
                        }
                    }
                }
            }
        }

        Item {
            visible: root.collapsed
            Layout.fillHeight: true
        }

        // Compact Telemetry Footer
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.collapsed ? 40 : 54
            radius: Theme.radiusSm
            color: Theme.bgSurface
            border.color: Theme.borderSubtle

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 2

                RowLayout {
                    spacing: 6
                    Rectangle {
                        width: 8; height: 8; radius: 4
                        color: serverManager.serverLoaded ? Theme.success
                               : (serverManager.serverLoading ? Theme.warning : Theme.danger)
                    }
                    Label {
                        visible: !root.collapsed
                        text: serverManager.serverLoaded ? "Basalt Online"
                              : (serverManager.serverLoading ? ("Carregando " + serverManager.loadPercent + "%") : "Basalt Offline")
                        color: Theme.textPrimary
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        Layout.fillWidth: true
                    }
                }

                Label {
                    visible: !root.collapsed
                    text: "VRAM " + (serverManager.vramUsedMiB / 1024.0).toFixed(1) + "/" + (serverManager.vramTotalMiB / 1024.0).toFixed(1) + "G · App " + serverManager.appRssMiB.toFixed(0) + "M"
                    color: Theme.textMuted
                    font.pixelSize: 10
                    font.family: Theme.fontMono
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }
}
