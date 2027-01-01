// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: pop
    objectName: "moveChatPopover"
    width: 288
    padding: 10
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property var targetChatId: 0
    property var currentProjectId: 0
    property string targetChatTitle: ""

    readonly property var destinations: {
        var arr = [{
            id: 0,
            label: "Chats Avulsos (Geral)",
            subtitle: "Fora de projetos",
            icon: "chat"
        }];
        for (var i = 0; i < app.projects.length; ++i) {
            var p = app.projects[i];
            var cnt = Number(p.chatCount || 0);
            arr.push({
                id: p.id,
                label: p.name,
                subtitle: cnt === 1 ? "1 conversa" : (cnt + " conversas"),
                icon: "folder"
            });
        }
        return arr;
    }

    background: GlassSurface {
        variant: "popup"
        radius: Theme.radiusMd
        focused: true
    }

    contentItem: ColumnLayout {
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            AppIcon { name: "folder"; size: Theme.iconXs; color: Theme.accentText }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label {
                    text: "Mover para projeto..."
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    visible: pop.targetChatTitle.length > 0
                    text: pop.targetChatTitle
                    color: Theme.textMuted
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        ListView {
            id: destList
            objectName: "moveChatDestList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(248, Math.max(44, contentHeight))
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: pop.destinations

            SmoothWheelHandler { flickable: destList; stepPx: 96 }
            ScrollBar.vertical: StyledScrollBar {}

            delegate: Button {
                id: destRow
                objectName: "moveChatDest_" + modelData.id
                width: destList.width - (destList.contentHeight > destList.height ? 8 : 0)
                height: 42
                hoverEnabled: true
                readonly property bool isCurrent: Number(modelData.id) === Number(pop.currentProjectId)
                enabled: !isCurrent

                onClicked: {
                    var chatIdStr = String(pop.targetChatId);
                    var targetStr = Number(modelData.id) > 0 ? String(modelData.id) : "";
                    pop.close();
                    app.moveChatToProject(chatIdStr, targetStr);
                }

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: destRow.isCurrent
                           ? Theme.accentMuted
                           : (destRow.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.width: 1
                    border.color: destRow.isCurrent
                                  ? Theme.accentBorder
                                  : (destRow.hovered ? Theme.borderFocus : Theme.borderSubtle)
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                }

                contentItem: RowLayout {
                    spacing: 8
                    AppIcon {
                        name: modelData.icon
                        size: Theme.iconXs
                        color: destRow.isCurrent ? Theme.accentText : Theme.textSecondary
                        Layout.alignment: Qt.AlignVCenter
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: modelData.label
                            color: destRow.isCurrent ? Theme.accentText : Theme.textPrimary
                            font.pixelSize: 12
                            font.weight: destRow.isCurrent ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: destRow.isCurrent ? "Local atual" : modelData.subtitle
                            color: Theme.textMuted
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    AppIcon {
                        visible: destRow.isCurrent
                        name: "check"
                        size: 13
                        color: Theme.accentText
                        Layout.alignment: Qt.AlignVCenter
                    }
                }
            }
        }

        Label {
            objectName: "moveChatEmptyHint"
            visible: app.projects.length === 0
            text: "Nenhum projeto criado ainda. Crie um projeto na aba Projetos para organizar suas conversas."
            color: Theme.textMuted
            font.pixelSize: 10
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            topPadding: 2
        }
    }
}
