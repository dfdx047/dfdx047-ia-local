// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    implicitHeight: cardCol.implicitHeight + 16
    radius: Theme.radiusSm
    clip: true
    color: Theme.bgSurface
    border.color: (status === "awaiting_approval" || status === "interrupted") ? Theme.warning
                  : (status === "error" ? Theme.danger : Theme.borderSubtle)
    border.width: 1

    property string toolId: ""
    property string toolName: ""
    property string argumentsJson: "{}"
    property string status: "running" // running | awaiting_approval | done | error | denied | interrupted
    property string summary: ""
    property string output: ""
    property bool expanded: status === "awaiting_approval"
    property bool showFullOutput: false

    ColumnLayout {
        id: cardCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 8

        MouseArea {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expanded = !root.expanded

            RowLayout {
                anchors.fill: parent
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 7
                    Layout.preferredHeight: 7
                    radius: 3.5
                    Layout.alignment: Qt.AlignVCenter
                    color: {
                        if (root.status === "running") return Theme.accent;
                        if (root.status === "awaiting_approval" || root.status === "interrupted") return Theme.warning;
                        if (root.status === "done") return Theme.success;
                        return Theme.danger;
                    }
                }

                Label {
                    text: root.toolName
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    font.family: Theme.fontMono
                    font.bold: true
                }

                Label {
                    text: root.summary
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }

                Label {
                    text: {
                        if (root.status === "done") return "Concluído";
                        if (root.status === "error") return "Erro";
                        if (root.status === "denied") return "Recusado";
                        if (root.status === "interrupted") return "Interrompido";
                        if (root.status === "awaiting_approval") return "Confirmar";
                        return "Executando...";
                    }
                    color: root.status === "done" ? Theme.success
                           : ((root.status === "awaiting_approval" || root.status === "interrupted") ? Theme.warning
                              : (root.status === "running" ? Theme.accent : Theme.danger))
                    font.pixelSize: 11
                    font.bold: true
                }

                AppIcon {
                    name: root.expanded ? "chevron-down" : "chevron-right"
                    size: Theme.iconXs
                    color: Theme.textMuted
                }
            }
        }

        // Inline Approval Controls
        RowLayout {
            visible: root.status === "awaiting_approval"
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: "Permitir esta ação local?"
                color: Theme.warning
                font.pixelSize: 12
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            UiButton {
                text: "Aprovar"
                iconName: "check"
                variant: "primary"
                compact: true
                onClicked: agentRunner.approvePending(root.toolId)
            }

            UiButton {
                text: "Recusar"
                iconName: "close"
                variant: "danger"
                compact: true
                onClicked: agentRunner.denyPending(root.toolId)
            }
        }

        // Lazy-loaded Details (Arguments + 20-line preview with on-demand full output toggle)
        Loader {
            active: root.expanded
            visible: active
            Layout.fillWidth: true
            Layout.preferredHeight: item ? item.implicitHeight : 0

            sourceComponent: ColumnLayout {
                width: parent ? parent.width : 600
                spacing: 6

                readonly property var previewMeta: {
                    var raw = String(root.output || "");
                    if (raw.length === 0) return { text: "", truncated: false, totalLines: 0 };
                    var lines = raw.split("\n");
                    var maxPreviewLines = 20;
                    var maxPreviewChars = 2400;
                    if (lines.length <= maxPreviewLines && raw.length <= maxPreviewChars) {
                        return { text: raw, truncated: false, totalLines: lines.length };
                    }
                    var sliced = lines.slice(0, maxPreviewLines).join("\n");
                    if (sliced.length > maxPreviewChars) {
                        sliced = sliced.slice(0, maxPreviewChars) + "…";
                    }
                    return { text: sliced, truncated: true, totalLines: lines.length };
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.min(120, argsEdit.implicitHeight + 12)
                    radius: Theme.radiusXs
                    color: Theme.bgCode
                    clip: true

                    TextEdit {
                        id: argsEdit
                        anchors.fill: parent
                        anchors.margins: 6
                        text: "Args: " + (root.argumentsJson.length > 1200 ? (root.argumentsJson.slice(0, 1200) + "…") : root.argumentsJson)
                        textFormat: TextEdit.PlainText
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.family: Theme.fontMono
                        wrapMode: TextEdit.WrapAnywhere
                        readOnly: true
                        selectByMouse: true
                    }
                }

                Rectangle {
                    visible: root.output.length > 0
                    Layout.fillWidth: true
                    implicitHeight: Math.min(260, Math.max(40, outEdit.implicitHeight + 12))
                    radius: Theme.radiusXs
                    color: Theme.bgCode
                    clip: true

                    ScrollView {
                        id: outScroll
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: outScroll.contentItem; stepPx: 110 }

                        TextEdit {
                            id: outEdit
                            width: outScroll.availableWidth
                            text: root.showFullOutput ? root.output : previewMeta.text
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

                RowLayout {
                    visible: previewMeta.truncated
                    Layout.fillWidth: true
                    Label {
                        text: root.showFullOutput
                              ? ("Exibindo saída completa (" + previewMeta.totalLines + " linhas)")
                              : ("Prévia de 20 de " + previewMeta.totalLines + " linhas")
                        color: Theme.textMuted
                        font.pixelSize: 10
                        font.family: Theme.fontMono
                        Layout.fillWidth: true
                    }
                    UiButton {
                        compact: true
                        variant: "ghost"
                        text: root.showFullOutput ? "Mostrar prévia" : "Ver saída completa"
                        onClicked: root.showFullOutput = !root.showFullOutput
                    }
                }
            }
        }
    }
}
