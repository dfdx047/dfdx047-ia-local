// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    objectName: "qmlSandboxPreview"
    property string qmlCode: ""
    property string viewportMode: "free" // "free" | "desktop" | "compact" | "mobile"
    property string sandboxError: ""
    property bool sandboxOk: false

    spacing: 8

    function reloadSandbox() {
        if (!visible) return;
        if (!root.qmlCode || root.qmlCode.trim().length === 0) {
            qmlSandbox.clear();
            root.sandboxOk = false;
            root.sandboxError = "Código QML vazio.";
            return;
        }
        var res = qmlSandbox.loadInto(sandboxHost, root.qmlCode);
        root.sandboxOk = !!(res && res.ok);
        root.sandboxError = (res && res.error) ? String(res.error) : "";
    }

    onQmlCodeChanged: Qt.callLater(reloadSandbox)
    onVisibleChanged: {
        if (visible) Qt.callLater(reloadSandbox);
        else qmlSandbox.clear();
    }
    Component.onCompleted: Qt.callLater(reloadSandbox)
    Component.onDestruction: qmlSandbox.clear()

    // Viewport selector toolbar
    RowLayout {
        Layout.fillWidth: true
        spacing: 5

        Label {
            text: "Viewport:"
            color: Theme.textMuted
            font.pixelSize: 11
        }

        Repeater {
            model: [
                { key: "free",    label: "Livre" },
                { key: "desktop", label: "Desktop" },
                { key: "compact", label: "Compacto" },
                { key: "mobile",  label: "Mobile" }
            ]
            delegate: Button {
                required property var modelData
                readonly property bool isSelected: root.viewportMode === modelData.key
                height: 24
                leftPadding: 8
                rightPadding: 8
                hoverEnabled: true
                onClicked: root.viewportMode = modelData.key
                background: Rectangle {
                    radius: 12
                    color: parent.isSelected ? Theme.accentMuted : (parent.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.color: parent.isSelected ? Theme.accentBorder : Theme.borderSubtle
                    border.width: 1
                }
                contentItem: Label {
                    text: modelData.label
                    color: parent.isSelected ? Theme.accentText : Theme.textSecondary
                    font.pixelSize: 11
                    font.weight: parent.isSelected ? Font.DemiBold : Font.Normal
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }

        Item { Layout.fillWidth: true }

        UiButton {
            compact: true
            variant: "ghost"
            iconName: "refresh"
            text: "Recarregar"
            onClicked: root.reloadSandbox()
        }
    }

    // Error Banner (if invalid QML or blocked API)
    Rectangle {
        visible: root.sandboxError.length > 0
        Layout.fillWidth: true
        implicitHeight: errCol.implicitHeight + 16
        radius: Theme.radiusSm
        color: Theme.dangerMuted
        border.color: Theme.danger
        border.width: 1

        ColumnLayout {
            id: errCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            spacing: 4

            RowLayout {
                spacing: 6
                AppIcon { name: "alert"; size: Theme.iconXs; color: Theme.danger }
                Label {
                    text: "Erro de sintaxe ou sandbox QML (isolado com segurança)"
                    color: Theme.danger
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
            }
            Label {
                text: root.sandboxError
                color: Theme.textPrimary
                font.pixelSize: 11
                font.family: Theme.fontMono
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
    }

    // Isolated Sandbox Viewport Frame
    Rectangle {
        id: stageOuter
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 240
        radius: Theme.radiusSm
        color: Theme.bgCode
        border.color: Theme.borderSubtle
        border.width: 1
        clip: true

        Flickable {
            id: stageScroll
            anchors.fill: parent
            anchors.margins: 8
            clip: true
            contentWidth: Math.max(width, frameBox.width)
            contentHeight: Math.max(height, frameBox.height)
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: StyledScrollBar {}
            SmoothWheelHandler { flickable: stageScroll; stepPx: 110 }

            Rectangle {
                id: frameBox
                x: Math.max(0, (stageScroll.width - width) / 2)
                y: Math.max(0, (stageScroll.height - height) / 2)
                width: {
                    if (root.viewportMode === "mobile") return 340;
                    if (root.viewportMode === "compact") return Math.min(480, Math.max(320, stageScroll.width));
                    if (root.viewportMode === "desktop") return Math.max(720, stageScroll.width);
                    return Math.max(200, stageScroll.width);
                }
                height: {
                    if (root.viewportMode === "mobile") return 540;
                    if (root.viewportMode === "compact") return Math.max(320, stageScroll.height);
                    return Math.max(240, stageScroll.height);
                }
                radius: root.viewportMode === "free" ? 4 : Theme.radiusMd
                color: "#14161D"
                border.color: root.viewportMode === "free" ? "transparent" : Theme.borderStrong
                border.width: root.viewportMode === "free" ? 0 : 1
                clip: true

                Item {
                    id: sandboxHost
                    anchors.fill: parent
                    clip: true
                }
            }
        }
    }
}
