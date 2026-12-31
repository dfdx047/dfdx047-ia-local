// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property var diffLines: []
    property string emptyText: "Nenhuma alteração detectada."
    property int maxVisibleHeight: 360

    radius: Theme.radiusSm
    color: Theme.bgCode
    border.color: Theme.borderSubtle
    border.width: 1
    clip: true
    implicitHeight: diffLines && diffLines.length > 0
                    ? Math.min(maxVisibleHeight, Math.max(84, contentFlick.contentHeight + 12))
                    : 52

    Label {
        visible: !root.diffLines || root.diffLines.length === 0
        anchors.centerIn: parent
        text: root.emptyText
        color: Theme.textMuted
        font.pixelSize: 12
        font.family: Theme.fontSans
    }

    Flickable {
        id: contentFlick
        visible: root.diffLines && root.diffLines.length > 0
        anchors.fill: parent
        anchors.margins: 4
        clip: true
        contentWidth: Math.max(width, diffCol.implicitWidth)
        contentHeight: diffCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: StyledScrollBar {}
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
            height: 6
            contentItem: Rectangle {
                radius: 3
                color: Theme.borderStrong
            }
            background: Item {}
        }
        SmoothWheelHandler { flickable: contentFlick; stepPx: 110 }

        Column {
            id: diffCol
            width: Math.max(contentFlick.width, implicitWidth)
            spacing: 0

            Repeater {
                model: root.diffLines || []
                delegate: Rectangle {
                    required property var modelData
                    readonly property string lineType: modelData.type || "ctx"
                    width: Math.max(contentFlick.width, lineRow.implicitWidth + 16)
                    height: Math.max(20, lineText.implicitHeight + 4)
                    color: {
                        if (lineType === "add") return Qt.rgba(0.14, 0.42, 0.24, 0.28);
                        if (lineType === "del") return Qt.rgba(0.55, 0.16, 0.19, 0.28);
                        if (lineType === "hunk") return Qt.rgba(0.24, 0.34, 0.56, 0.22);
                        return "transparent";
                    }

                    Row {
                        id: lineRow
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 6
                        spacing: 8

                        Label {
                            visible: lineType !== "hunk"
                            width: 34
                            text: (modelData.oldLine && modelData.oldLine > 0) ? String(modelData.oldLine) : ""
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            horizontalAlignment: Text.AlignRight
                        }

                        Label {
                            visible: lineType !== "hunk"
                            width: 34
                            text: (modelData.newLine && modelData.newLine > 0) ? String(modelData.newLine) : ""
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            horizontalAlignment: Text.AlignRight
                        }

                        Label {
                            visible: lineType !== "hunk"
                            width: 12
                            text: lineType === "add" ? "+" : (lineType === "del" ? "-" : " ")
                            color: lineType === "add" ? Theme.success : (lineType === "del" ? Theme.danger : Theme.textMuted)
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            font.bold: lineType !== "ctx"
                        }

                        Text {
                            id: lineText
                            text: modelData.text !== undefined ? String(modelData.text) : ""
                            color: {
                                if (lineType === "add") return "#C6F6D5";
                                if (lineType === "del") return "#FECACA";
                                if (lineType === "hunk") return Theme.info;
                                return "#CBD5E1";
                            }
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            font.bold: lineType === "hunk"
                            textFormat: Text.PlainText
                        }
                    }
                }
            }
        }
    }
}
