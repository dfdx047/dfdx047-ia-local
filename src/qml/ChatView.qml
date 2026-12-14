import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "chatView"
    clip: true

    signal openServerRequested()

    // Smart auto-scroll: follows streaming only when user stays at bottom
    property bool autoFollow: true
    readonly property bool nearBottom: {
        var maxY = chatWheel.maxContentY(msgList);
        return (maxY <= chatWheel.minContentY(msgList) + 2) || (msgList.contentY >= maxY - 56);
    }
    onNearBottomChanged: {
        if (nearBottom) {
            autoFollow = true;
        }
    }

    function scrollToBottomSmooth(immediate) {
        if (msgList.count === 0) return;
        root.autoFollow = true;
        chatWheel.stopScroll();
        if (immediate) {
            msgList.positionViewAtEnd();
        } else {
            var target = chatWheel.maxContentY(msgList);
            jumpAnim.stop();
            jumpAnim.from = msgList.contentY;
            jumpAnim.to = target;
            jumpAnim.start();
        }
    }

    NumberAnimation {
        id: jumpAnim
        target: msgList
        property: "contentY"
        duration: 180
        easing.type: Easing.OutCubic
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Refined Top Header Bar (52px)
        GlassSurface {
            variant: "panel"
            Layout.fillWidth: true
            Layout.preferredHeight: 52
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
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 10

                // Project badge (when inside a project)
                Rectangle {
                    visible: app.currentProjectId > 0
                    Layout.preferredHeight: 24
                    Layout.preferredWidth: Math.min(180, projBadgeRow.implicitWidth + 16)
                    radius: Theme.radiusXs
                    color: Theme.accentMuted
                    border.color: Theme.accentBorder
                    clip: true

                    RowLayout {
                        id: projBadgeRow
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 12)
                        spacing: 5
                        AppIcon { name: "folder"; size: 12; color: Theme.accentHover }
                        Label {
                            text: app.currentProjectName
                            color: Theme.accentHover
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                Label {
                    text: app.currentChatTitle
                    color: Theme.textPrimary
                    font.pixelSize: 14
                    font.family: Theme.fontSans
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 80
                }

                // Memory scope selector (per-chat override)
                DarkComboBox {
                    id: memModeCombo
                    Layout.preferredHeight: 30
                    Layout.preferredWidth: 164
                    readonly property var modeKeys: ["project_only", "global_and_project", "global_only", "off"]
                    model: ["Memória: Projeto", "Memória: Global+Proj", "Memória: Global", "Memória: Off"]
                    currentIndex: Math.max(0, modeKeys.indexOf(app.currentMemoryMode))
                    onActivated: function(idx) {
                        app.currentMemoryMode = modeKeys[idx];
                    }
                }

                // Context & Sampling Popover Button
                Button {
                    id: ctxBtn
                    Layout.preferredHeight: 30
                    hoverEnabled: true
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: ctxPopup.open()

                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: ctxPopup.opened ? Theme.bgActive : (ctxBtn.hovered ? Theme.bgHover : Theme.bgSurface)
                        border.color: ctxPopup.opened ? Theme.borderFocus : Theme.borderSubtle
                        border.width: 1
                    }

                    contentItem: RowLayout {
                        spacing: 8
                        AppIcon {
                            name: "sliders"
                            size: Theme.iconXs
                            color: Theme.textSecondary
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Label {
                            text: Math.round(app.estimatedContextTokens / 1000) + "k / " + Math.round(app.currentContextLimit / 1024) + "k"
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            font.family: Theme.fontMono
                            verticalAlignment: Text.AlignVCenter
                        }
                        Rectangle {
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 5
                            radius: 2.5
                            color: Theme.bgElevated
                            Layout.alignment: Qt.AlignVCenter
                            Rectangle {
                                width: Math.min(parent.width, parent.width * (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)))
                                height: parent.height
                                radius: 2.5
                                color: (app.estimatedContextTokens / Math.max(1, app.currentContextLimit)) > 0.85 ? Theme.warning : Theme.accent
                            }
                        }
                    }

                    Popup {
                        id: ctxPopup
                        x: Math.max(-ctxBtn.x + 12, ctxBtn.width - width)
                        y: ctxBtn.height + 6
                        width: 304
                        padding: 16
                        background: GlassSurface {
                            variant: "popup"
                            radius: Theme.radiusMd
                            focused: true
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 10

                            Label {
                                text: "Contexto & Amostragem"
                                color: Theme.textPrimary
                                font.bold: true
                                font.pixelSize: 13
                            }
                            Label {
                                text: "Janela efetiva: " + Math.round(app.currentContextLimit / 1024) + "k (máx " + Math.round(serverManager.serverMaxContext / 1024) + "k)"
                                color: Theme.textSecondary
                                font.pixelSize: 11
                            }
                            Slider {
                                Layout.fillWidth: true
                                from: 8192
                                to: Math.max(8192, serverManager.serverMaxContext)
                                stepSize: 8192
                                value: app.currentContextLimit
                                onMoved: app.currentContextLimit = Math.round(value)
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Temp:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                Slider { Layout.fillWidth: true; from: 0.0; to: 1.5; stepSize: 0.05; value: settings.temperature; onMoved: settings.temperature = Number(value.toFixed(2)) }
                                Label { text: settings.temperature.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11; Layout.preferredWidth: 34; horizontalAlignment: Text.AlignRight }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Top-P:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                Slider { Layout.fillWidth: true; from: 0.1; to: 1.0; stepSize: 0.05; value: settings.topP; onMoved: settings.topP = Number(value.toFixed(2)) }
                                Label { text: settings.topP.toFixed(2); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 11; Layout.preferredWidth: 34; horizontalAlignment: Text.AlignRight }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Top-K:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                DarkSpinBox { Layout.fillWidth: true; from: 0; to: 200; editable: true; value: settings.topK; onValueModified: settings.topK = value }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Max Tok:"; color: Theme.textSecondary; font.pixelSize: 11; Layout.preferredWidth: 58 }
                                DarkSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 262144
                                    stepSize: 1024
                                    editable: true
                                    value: settings.maxTokens
                                    textFromValue: function(value, locale) { return value <= 0 ? "Ilimitado" : String(value); }
                                    valueFromText: function(text, locale) {
                                        var t = text.trim().toLowerCase();
                                        if (t === "ilimitado" || t === "0" || t === "") return 0;
                                        var n = parseInt(t, 10);
                                        return isNaN(n) ? 0 : n;
                                    }
                                    onValueModified: settings.maxTokens = value
                                }
                            }
                            Label {
                                text: "0 = Ilimitado (usa 100% da janela restante para pensamento xhigh + resposta)."
                                color: Theme.textMuted
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                            }
                            UiButton {
                                Layout.fillWidth: true
                                text: "Liberar KV / Trim VRAM"
                                iconName: "zap"
                                variant: "secondary"
                                compact: true
                                onClicked: serverManager.trimVram()
                            }
                        }
                    }
                }
            }
        }

        // Memory Saved Banner
        Rectangle {
            visible: memoryManager.lastSavedNotice.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Theme.accentMuted

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                AppIcon { name: "sparkles"; size: Theme.iconXs; color: Theme.accentHover }
                Label {
                    text: memoryManager.lastSavedNotice
                    color: Theme.accentHover
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    onClicked: memoryManager.clearNotice()
                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.accentHover } }
                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                }
            }
        }

        // Error Banner
        Rectangle {
            visible: app.lastError.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: Theme.dangerMuted

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 8

                AppIcon { name: "alert"; size: Theme.iconXs; color: Theme.danger }
                Label {
                    text: app.lastError
                    color: Theme.danger
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                ToolButton {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    onClicked: app.clearError()
                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.danger } }
                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                }
            }
        }

        // Messages Area (ListView + Floating Scroll-to-Bottom Button)
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: msgList
                objectName: "chatListView"
                anchors.fill: parent
                clip: true
                topMargin: 20
                bottomMargin: 24
                spacing: 8
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 4500
                flickDeceleration: 2400
                model: messageModel

                SmoothWheelHandler {
                    id: chatWheel
                    flickable: msgList
                    stepPx: 135
                    onUserScrolled: function(dy) {
                        jumpAnim.stop();
                        if (dy > 0) {
                            // User actively scrolled up: stop auto-follow immediately
                            root.autoFollow = false;
                        } else if (root.nearBottom) {
                            root.autoFollow = true;
                        }
                    }
                }

                ScrollBar.vertical: StyledScrollBar {
                    id: chatScrollBar
                    onPressedChanged: {
                        if (pressed) {
                            jumpAnim.stop();
                            chatWheel.stopScroll();
                            root.autoFollow = false;
                        } else if (root.nearBottom) {
                            root.autoFollow = true;
                        }
                    }
                }

                onDraggingChanged: {
                    if (dragging) {
                        jumpAnim.stop();
                        chatWheel.stopScroll();
                        root.autoFollow = false;
                    }
                }

                onMovementEnded: {
                    if (root.nearBottom) {
                        root.autoFollow = true;
                    }
                }

                onContentHeightChanged: {
                    if (root.autoFollow && !chatWheel.tracking && !dragging && !flicking && !chatScrollBar.pressed && count > 0) {
                        Qt.callLater(function() {
                            if (root.autoFollow && !chatWheel.tracking && !msgList.dragging && !msgList.flicking && !chatScrollBar.pressed && msgList.count > 0) {
                                msgList.positionViewAtEnd();
                            }
                        });
                    }
                }

                Component.onCompleted: {
                    Qt.callLater(function() {
                        if (root.autoFollow && msgList.count > 0) {
                            msgList.positionViewAtEnd();
                        }
                    });
                }

                delegate: MessageBubble {
                    msgId: model.msgId
                    role: model.role
                    content: model.content
                    reasoningContent: model.reasoningContent
                    attachmentsJson: model.attachmentsJson
                    toolCallsJson: model.toolCallsJson
                    sourcesJson: model.sourcesJson
                    promptTokens: model.promptTokens
                    completionTokens: model.completionTokens
                    tokPerSec: model.tokPerSec
                    elapsedMs: model.elapsedMs
                    isStreaming: model.isStreaming
                }

                // Clean Claude-style Empty State
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 520)
                    visible: msgList.count === 0
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 56
                        radius: Theme.radiusLg
                        color: Theme.bgSurface
                        border.color: Theme.borderSubtle
                        Layout.alignment: Qt.AlignHCenter

                        Image {
                            anchors.centerIn: parent
                            source: "qrc:/dfdx047/icons/dfdx047.svg"
                            width: 34
                            height: 34
                            sourceSize.width: 68
                            sourceSize.height: 68
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }
                    }

                    Label {
                        text: "Como posso ajudar hoje?"
                        color: Theme.textPrimary
                        font.pixelSize: 22
                        font.family: Theme.fontSans
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Label {
                        text: serverManager.serverLoaded
                              ? ("Conectado a " + (serverManager.activeModelName || "Basalt-Ada") + " · " + settings.serverBaseUrl)
                              : "Servidor Basalt-Ada offline ou carregando. Use a aba Servidor ou inicie via ia-qwen4."
                        color: Theme.textMuted
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }

                Connections {
                    target: app
                    function onScrollToBottomRequested() {
                        if (root.autoFollow && msgList.count > 0) {
                            msgList.positionViewAtEnd();
                        }
                    }
                    function onCurrentContextChanged() {
                        root.autoFollow = true;
                        Qt.callLater(function() {
                            if (msgList.count > 0) msgList.positionViewAtEnd();
                        });
                    }
                }
            }

            // Discreet Floating "Ir para o final" Pill Button
            Button {
                id: jumpBottomBtn
                objectName: "scrollToBottomBtn"
                visible: !root.autoFollow && !root.nearBottom && msgList.count > 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                height: 32
                leftPadding: 12
                rightPadding: 14
                hoverEnabled: true
                z: 10
                onClicked: root.scrollToBottomSmooth(false)

                background: GlassSurface {
                    variant: "elevated"
                    radius: 16
                    hovered: jumpBottomBtn.hovered
                    focused: true
                }

                contentItem: RowLayout {
                    spacing: 6
                    AppIcon { name: "arrow-down"; size: Theme.iconXs; color: Theme.textPrimary }
                    Label {
                        text: "Ir para o final"
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        // Composer Container
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: composer.implicitHeight + 24

            ComposerBar {
                id: composer
                width: Math.min(parent.width - 36, 840)
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                onSendRequested: function(text, attachments) {
                    root.autoFollow = true;
                    app.sendUserMessage(text, attachments);
                }
            }
        }
    }
}
