// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "activityTabView"
    clip: true

    property int fileInspectMode: 0 // 0: Diff | 1: Conteúdo Atual
    property string cachedFileContent: ""

    function refreshFileContent() {
        if (activityTracker.selectedFilePath.length > 0 && root.fileInspectMode === 1) {
            root.cachedFileContent = activityTracker.readCurrentFileContent(activityTracker.selectedFilePath);
        }
    }

    onFileInspectModeChanged: refreshFileContent()

    Connections {
        target: activityTracker
        function onSelectedFileChanged() {
            if (root.fileInspectMode === 1) root.refreshFileContent();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 1. Top Live Status Bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: activityTracker.isRunning ? Theme.accentMuted : Theme.bgSurface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10
                spacing: 8

                // Minimalist thin spinner / status indicator
                Item {
                    Layout.preferredWidth: 14
                    Layout.preferredHeight: 14
                    Layout.alignment: Qt.AlignVCenter

                    Rectangle {
                        visible: activityTracker.isRunning
                        anchors.fill: parent
                        radius: 7
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.withAlpha(Theme.accentText, 0.25)

                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
                            color: Theme.accentText
                            anchors.top: parent.top
                            anchors.horizontalCenter: parent.horizontalCenter
                        }

                        RotationAnimator on rotation {
                            from: 0
                            to: 360
                            duration: 900
                            loops: Animation.Infinite
                            running: activityTracker.isRunning && root.visible
                        }
                    }

                    Rectangle {
                        visible: !activityTracker.isRunning
                        width: 8
                        height: 8
                        radius: 4
                        anchors.centerIn: parent
                        color: activityTracker.modifiedFileCount > 0 ? Theme.success : Theme.textMuted
                    }
                }

                Label {
                    text: activityTracker.isRunning && activityTracker.liveStatusText.length > 0
                          ? activityTracker.liveStatusText
                          : activityTracker.summaryText
                    color: activityTracker.isRunning ? Theme.accentText : Theme.textPrimary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                UiButton {
                    visible: activityTracker.timelineCount > 0 && !activityTracker.isRunning
                    compact: true
                    variant: "ghost"
                    iconName: "trash"
                    text: "Limpar"
                    onClicked: activityTracker.clearCurrentChat()
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.borderSubtle
            }
        }

        // Scrollable Body
        Flickable {
            id: actScroll
            objectName: "activityScrollView"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: actCol.implicitHeight + 24
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: StyledScrollBar {}
            SmoothWheelHandler { flickable: actScroll; stepPx: 135 }

            ColumnLayout {
                id: actCol
                width: Math.max(0, actScroll.width - 20)
                x: 10
                y: 10
                spacing: 12

                // Pending Approval Banner (Plan mode or destructive shell)
                GlassSurface {
                    visible: activityTracker.hasPendingApproval
                    variant: "elevated"
                    Layout.fillWidth: true
                    implicitHeight: apprCol.implicitHeight + 20
                    radius: Theme.radiusSm
                    border.color: Theme.warning

                    ColumnLayout {
                        id: apprCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            AppIcon { name: "alert"; size: Theme.iconXs; color: Theme.warning }
                            Label {
                                text: "Aprovação necessária · " + (activityTracker.pendingApproval.toolName || "")
                                color: Theme.warning
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }

                        Label {
                            visible: (activityTracker.pendingApproval.target || "").length > 0
                            text: activityTracker.pendingApproval.target || ""
                            color: Theme.textPrimary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            wrapMode: Text.WrapAnywhere
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            visible: (activityTracker.pendingApproval.proposedCommand || "").length > 0
                            Layout.fillWidth: true
                            implicitHeight: cmdLbl.implicitHeight + 12
                            radius: Theme.radiusXs
                            color: Theme.bgCode
                            border.color: Theme.borderSubtle
                            Label {
                                id: cmdLbl
                                anchors.fill: parent
                                anchors.margins: 6
                                text: "$ " + (activityTracker.pendingApproval.proposedCommand || "")
                                color: "#E6EDF6"
                                font.pixelSize: 11
                                font.family: Theme.fontMono
                                wrapMode: Text.WrapAnywhere
                            }
                        }

                        DiffViewer {
                            visible: (activityTracker.pendingApproval.diffLines || []).length > 0
                            Layout.fillWidth: true
                            diffLines: activityTracker.pendingApproval.diffLines || []
                            maxVisibleHeight: 210
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Item { Layout.fillWidth: true }
                            UiButton {
                                compact: true
                                variant: "danger"
                                iconName: "close"
                                text: "Recusar"
                                onClicked: agentRunner.denyPending(activityTracker.pendingApproval.toolCallId || "")
                            }
                            UiButton {
                                compact: true
                                variant: "primary"
                                iconName: "check"
                                text: "Aprovar"
                                onClicked: agentRunner.approvePending(activityTracker.pendingApproval.toolCallId || "")
                            }
                        }
                    }
                }

                // Empty State
                ColumnLayout {
                    visible: activityTracker.touchedFileCount === 0 && activityTracker.timelineCount === 0
                    Layout.fillWidth: true
                    Layout.topMargin: 36
                    spacing: 8

                    AppIcon {
                        name: "activity"
                        size: 26
                        color: Theme.textMuted
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Label {
                        text: "Atividade ao Vivo"
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Label {
                        text: "Leituras, edições com diff em tempo real e comandos do agente aparecerão aqui automaticamente."
                        color: Theme.textMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                // 2. Touched Files Section
                ColumnLayout {
                    visible: activityTracker.touchedFileCount > 0
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "ARQUIVOS TOCADOS (" + activityTracker.touchedFileCount + ")"
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.7
                            Layout.fillWidth: true
                        }
                        Label {
                            visible: activityTracker.totalAdded > 0 || activityTracker.totalRemoved > 0
                            text: "+" + activityTracker.totalAdded + " / -" + activityTracker.totalRemoved
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                        }
                    }

                    Repeater {
                        model: activityTracker.files
                        delegate: Rectangle {
                            id: fileRow
                            required property var modelData
                            readonly property bool isSel: activityTracker.selectedFilePath === (modelData.path || "")
                            readonly property string st: modelData.status || "read"

                            Layout.fillWidth: true
                            implicitHeight: 36
                            radius: Theme.radiusXs
                            color: isSel ? Theme.accentMuted : (fileMouse.containsMouse ? Theme.bgHover : Theme.bgSurface)
                            border.color: isSel ? Theme.accentBorder : Theme.borderSubtle
                            border.width: 1

                            MouseArea {
                                id: fileMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    activityTracker.selectFile(modelData.path || "");
                                    if (st === "read") root.fileInspectMode = 1;
                                    else root.fileInspectMode = 0;
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 7

                                Rectangle {
                                    Layout.preferredHeight: 18
                                    Layout.preferredWidth: stLbl.implicitWidth + 10
                                    radius: 4
                                    color: st === "created" ? Theme.successMuted
                                           : (st === "modified" ? Theme.warningMuted : Theme.bgElevated)
                                    Label {
                                        id: stLbl
                                        anchors.centerIn: parent
                                        text: st === "created" ? "Criado" : (st === "modified" ? "Modificado" : "Lido")
                                        color: st === "created" ? Theme.success
                                               : (st === "modified" ? Theme.warning : Theme.textSecondary)
                                        font.pixelSize: 10
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Label {
                                    text: modelData.displayPath || modelData.path || ""
                                    color: Theme.textPrimary
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                }

                                Label {
                                    visible: (modelData.added || 0) > 0
                                    text: "+" + (modelData.added || 0)
                                    color: Theme.success
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                    font.bold: true
                                }

                                Label {
                                    visible: (modelData.removed || 0) > 0
                                    text: "-" + (modelData.removed || 0)
                                    color: Theme.danger
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                    font.bold: true
                                }
                            }
                        }
                    }
                }

                // Selected File Live Diff / Current Content Inspector
                GlassSurface {
                    visible: activityTracker.selectedFilePath.length > 0 && !!activityTracker.selectedFile.path
                    variant: "card"
                    Layout.fillWidth: true
                    implicitHeight: diffCardCol.implicitHeight + 20
                    radius: Theme.radiusSm

                    ColumnLayout {
                        id: diffCardCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            AppIcon { name: "diff"; size: Theme.iconXs; color: Theme.accentText }
                            Label {
                                text: activityTracker.selectedFile.displayPath || ""
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: Theme.fontMono
                                font.weight: Font.DemiBold
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            UiButton {
                                visible: /\.(md|markdown|mdx)$/i.test(activityTracker.selectedFilePath || "")
                                compact: true
                                variant: "accentOutline"
                                iconName: "file-text"
                                text: "Ver .md"
                                ToolTip.visible: hovered
                                ToolTip.text: "Abrir no visualizador/editor Markdown ao lado"
                                onClicked: artifactManager.openMarkdownFile(activityTracker.selectedFilePath)
                            }
                            UiButton {
                                compact: true
                                variant: "ghost"
                                iconName: "external-link"
                                ToolTip.visible: hovered
                                ToolTip.text: "Abrir arquivo no sistema"
                                onClicked: activityTracker.openFileExternal(activityTracker.selectedFilePath)
                            }
                            UiButton {
                                compact: true
                                variant: "ghost"
                                iconName: "folder"
                                ToolTip.visible: hovered
                                ToolTip.text: "Abrir pasta no sistema"
                                onClicked: activityTracker.openFolderExternal(activityTracker.selectedFilePath)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            UiButton {
                                compact: true
                                variant: root.fileInspectMode === 0 ? "accentOutline" : "ghost"
                                iconName: "diff"
                                text: "Diff ao Vivo"
                                onClicked: root.fileInspectMode = 0
                            }
                            UiButton {
                                compact: true
                                variant: root.fileInspectMode === 1 ? "accentOutline" : "ghost"
                                iconName: "file-text"
                                text: "Conteúdo Atual"
                                onClicked: {
                                    root.fileInspectMode = 1;
                                    root.refreshFileContent();
                                }
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                visible: (activityTracker.selectedFile.added || 0) > 0 || (activityTracker.selectedFile.removed || 0) > 0
                                text: "+" + (activityTracker.selectedFile.added || 0) + " / -" + (activityTracker.selectedFile.removed || 0)
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                font.family: Theme.fontMono
                            }
                        }

                        DiffViewer {
                            visible: root.fileInspectMode === 0
                            Layout.fillWidth: true
                            diffLines: activityTracker.selectedFile.diffLines || []
                            emptyText: "Arquivo apenas lido (sem edições ainda)."
                            maxVisibleHeight: 280
                        }

                        Rectangle {
                            visible: root.fileInspectMode === 1
                            Layout.fillWidth: true
                            Layout.preferredHeight: 240
                            radius: Theme.radiusXs
                            color: Theme.bgCode
                            border.color: Theme.borderSubtle
                            clip: true

                            Flickable {
                                id: rawFileFlick
                                anchors.fill: parent
                                anchors.margins: 8
                                clip: true
                                contentWidth: Math.max(width, rawFileEdit.implicitWidth)
                                contentHeight: rawFileEdit.implicitHeight
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: StyledScrollBar {}
                                SmoothWheelHandler { flickable: rawFileFlick; stepPx: 110 }

                                TextEdit {
                                    id: rawFileEdit
                                    text: root.cachedFileContent
                                    color: "#E2E8F0"
                                    font.pixelSize: 11
                                    font.family: Theme.fontMono
                                    wrapMode: TextEdit.NoWrap
                                    readOnly: true
                                    selectByMouse: true
                                }
                            }
                        }
                    }
                }

                // 3. Real-Time Timeline of Actions & Commands
                ColumnLayout {
                    visible: activityTracker.timelineCount > 0
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: "TIMELINE DE AÇÕES (" + activityTracker.timelineCount + ")"
                        color: Theme.textMuted
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.7
                    }

                    Repeater {
                        model: activityTracker.timeline
                        delegate: Rectangle {
                            id: tlCard
                            required property var modelData
                            property bool expanded: false
                            readonly property string st: modelData.status || "done"
                            readonly property string durText: {
                                var ms = modelData.durationMs || 0;
                                if (ms <= 0) return "";
                                return ms >= 1000 ? ((ms / 1000.0).toFixed(1) + "s") : (ms + "ms");
                            }

                            Layout.fillWidth: true
                            implicitHeight: tlCol.implicitHeight + 14
                            radius: Theme.radiusXs
                            color: Theme.bgSurface
                            border.color: st === "awaiting_approval" ? Theme.warning
                                          : (st === "error" ? Theme.danger : Theme.borderSubtle)
                            border.width: 1

                            ColumnLayout {
                                id: tlCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 7
                                spacing: 6

                                MouseArea {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 22
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: tlCard.expanded = !tlCard.expanded

                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 6

                                        Rectangle {
                                            Layout.preferredWidth: 6
                                            Layout.preferredHeight: 6
                                            radius: 3
                                            color: st === "done" ? Theme.success
                                                   : (st === "running" ? Theme.accent
                                                      : (st === "awaiting_approval" ? Theme.warning : Theme.danger))
                                        }

                                        Label {
                                            text: modelData.toolName || ""
                                            color: Theme.textPrimary
                                            font.pixelSize: 11
                                            font.family: Theme.fontMono
                                            font.bold: true
                                        }

                                        Label {
                                            text: modelData.target || modelData.summary || ""
                                            color: Theme.textSecondary
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                        }

                                        Label {
                                            visible: tlCard.durText.length > 0
                                            text: tlCard.durText
                                            color: Theme.textMuted
                                            font.pixelSize: 10
                                            font.family: Theme.fontMono
                                        }

                                        Label {
                                            text: st === "done" ? "OK"
                                                  : (st === "running" ? "Rodando"
                                                     : (st === "awaiting_approval" ? "Aprovar"
                                                        : (st === "denied" ? "Recusado" : "Erro")))
                                            color: st === "done" ? Theme.success
                                                   : (st === "running" ? Theme.accentText
                                                      : (st === "awaiting_approval" ? Theme.warning : Theme.danger))
                                            font.pixelSize: 10
                                            font.bold: true
                                        }

                                        AppIcon {
                                            name: tlCard.expanded ? "chevron-down" : "chevron-right"
                                            size: 12
                                            color: Theme.textMuted
                                        }
                                    }
                                }

                                Loader {
                                    active: tlCard.expanded && (modelData.output || "").length > 0
                                    visible: active
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: item ? item.implicitHeight : 0

                                    sourceComponent: Rectangle {
                                        width: parent ? parent.width : 360
                                        implicitHeight: Math.min(180, Math.max(38, tlOutEdit.implicitHeight + 12))
                                        radius: 4
                                        color: Theme.bgCode
                                        clip: true

                                        Flickable {
                                            id: tlOutFlick
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            clip: true
                                            contentWidth: width
                                            contentHeight: tlOutEdit.implicitHeight
                                            boundsBehavior: Flickable.StopAtBounds
                                            ScrollBar.vertical: StyledScrollBar {}
                                            SmoothWheelHandler { flickable: tlOutFlick; stepPx: 90 }

                                            TextEdit {
                                                id: tlOutEdit
                                                width: tlOutFlick.width > 0 ? tlOutFlick.width : 340
                                                text: modelData.output || ""
                                                textFormat: TextEdit.PlainText
                                                color: Theme.textSecondary
                                                font.pixelSize: 11
                                                font.family: Theme.fontMono
                                                wrapMode: TextEdit.WrapAnywhere
                                                readOnly: true
                                                selectByMouse: true
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
