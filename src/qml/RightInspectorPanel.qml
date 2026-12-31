// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GlassSurface {
    id: root
    objectName: "rightInspectorPanel"
    variant: "panel"
    clip: true

    // 0: Atividade | 1: Artefatos
    property int activeTab: 0
    signal closeRequested()

    // Left 1px separator border
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.borderSubtle
        z: 10
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 1
        spacing: 0

        // Top Sub-Tab Header (52px aligned with ChatView header)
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
                anchors.leftMargin: root.width < 340 ? 8 : 12
                anchors.rightMargin: root.width < 340 ? 6 : 10
                spacing: root.width < 340 ? 4 : 6

                // Tab 0: Atividade
                Button {
                    id: tabActBtn
                    objectName: "inspectorTabActivityBtn"
                    Layout.preferredHeight: 32
                    leftPadding: root.width < 340 ? 8 : 11
                    rightPadding: root.width < 340 ? 8 : 11
                    hoverEnabled: true
                    readonly property bool isActive: root.activeTab === 0
                    onClicked: root.activeTab = 0

                    background: Rectangle {
                        radius: 16
                        color: tabActBtn.isActive ? Theme.accentMuted : (tabActBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                        border.color: tabActBtn.isActive ? Theme.accentBorder : Theme.borderSubtle
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                    }

                    contentItem: RowLayout {
                        spacing: 6
                        AppIcon {
                            name: "activity"
                            size: Theme.iconXs
                            color: tabActBtn.isActive ? Theme.accentText : Theme.textSecondary
                        }
                        Label {
                            text: "Atividade"
                            color: tabActBtn.isActive ? Theme.accentText : Theme.textSecondary
                            font.pixelSize: 12
                            font.weight: tabActBtn.isActive ? Font.DemiBold : Font.Medium
                        }
                        Rectangle {
                            visible: activityTracker.isRunning || activityTracker.touchedFileCount > 0
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: activityTracker.isRunning ? 8 : Math.max(16, actCountLbl.implicitWidth + 8)
                            radius: 8
                            color: activityTracker.isRunning ? Theme.accent : Theme.bgSurface
                            Label {
                                id: actCountLbl
                                visible: !activityTracker.isRunning
                                anchors.centerIn: parent
                                text: String(activityTracker.touchedFileCount)
                                color: Theme.textSecondary
                                font.pixelSize: 10
                                font.family: Theme.fontMono
                            }
                        }
                    }
                }

                // Tab 1: Artefatos
                Button {
                    id: tabArtBtn
                    objectName: "inspectorTabArtifactsBtn"
                    Layout.preferredHeight: 32
                    leftPadding: root.width < 340 ? 8 : 11
                    rightPadding: root.width < 340 ? 8 : 11
                    hoverEnabled: true
                    readonly property bool isActive: root.activeTab === 1
                    onClicked: root.activeTab = 1

                    background: Rectangle {
                        radius: 16
                        color: tabArtBtn.isActive ? Theme.accentMuted : (tabArtBtn.hovered ? Theme.bgHover : Theme.bgElevated)
                        border.color: tabArtBtn.isActive ? Theme.accentBorder : Theme.borderSubtle
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                    }

                    contentItem: RowLayout {
                        spacing: 6
                        AppIcon {
                            name: "layers"
                            size: Theme.iconXs
                            color: tabArtBtn.isActive ? Theme.accentText : Theme.textSecondary
                        }
                        Label {
                            text: "Artefatos"
                            color: tabArtBtn.isActive ? Theme.accentText : Theme.textSecondary
                            font.pixelSize: 12
                            font.weight: tabArtBtn.isActive ? Font.DemiBold : Font.Medium
                        }
                        Rectangle {
                            visible: artifactManager.artifactCount > 0
                            Layout.preferredHeight: 16
                            Layout.preferredWidth: Math.max(16, artCountLbl.implicitWidth + 8)
                            radius: 8
                            color: Theme.bgSurface
                            Label {
                                id: artCountLbl
                                anchors.centerIn: parent
                                text: String(artifactManager.artifactCount)
                                color: Theme.textSecondary
                                font.pixelSize: 10
                                font.family: Theme.fontMono
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                UiButton {
                    compact: true
                    variant: "ghost"
                    iconName: "close"
                    ToolTip.visible: hovered
                    ToolTip.text: "Recolher painel lateral (Ctrl+\\)"
                    onClicked: root.closeRequested()
                }
            }
        }

        // Sub-Tab Views
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.minimumHeight: 0
            currentIndex: root.activeTab
            clip: true

            ActivityTabView {
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            ArtifactsTabView {
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
    }
}
