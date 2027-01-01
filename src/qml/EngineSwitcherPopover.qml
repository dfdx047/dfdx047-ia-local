// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: pop
    objectName: "engineSwitcherPopover"
    width: 300
    padding: 10
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: GlassSurface {
        variant: "popup"
        radius: Theme.radiusMd
        focused: true
    }

    contentItem: ColumnLayout {
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            AppIcon { name: "layers"; size: Theme.iconXs; color: Theme.accentText }
            Label {
                text: "Motores Locais (1 por vez · 16 GB)"
                color: Theme.textPrimary
                font.pixelSize: 12
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Rectangle {
                Layout.preferredWidth: 7
                Layout.preferredHeight: 7
                radius: 3.5
                color: hubClient.reachable ? Theme.success : Theme.danger
            }
        }

        Label {
            visible: !hubClient.reachable
            text: "Hub offline (" + settings.hubUrl + "). Inicie dfdx047-hub.service."
            color: Theme.warning
            font.pixelSize: 10
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Repeater {
            model: hubClient.catalog

            delegate: Button {
                id: engRow
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                hoverEnabled: true
                enabled: hubClient.reachable && !hubClient.busy && !!modelData.installed
                readonly property bool isCurrent: hubClient.activeEngine === modelData.engine
                                                  && (modelData.profile === "" || hubClient.activeProfile === modelData.profile
                                                      || (modelData.engine === "qwen4" && hubClient.activeEngine === "qwen4")
                                                      || (modelData.engine === "glimmer" && hubClient.activeEngine === "glimmer"))

                onClicked: {
                    hubClient.switchEngine(modelData.engine, modelData.profile);
                    pop.close();
                }

                background: Rectangle {
                    radius: Theme.radiusSm
                    color: engRow.isCurrent
                           ? Theme.accentMuted
                           : (engRow.hovered ? Theme.bgHover : Theme.bgElevated)
                    border.width: 1
                    border.color: engRow.isCurrent
                                  ? Theme.accentBorder
                                  : (engRow.hovered ? Theme.borderFocus : Theme.borderSubtle)
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                }

                contentItem: RowLayout {
                    spacing: 8
                    AppIcon {
                        name: modelData.engine === "qwen4" ? "chat"
                              : (modelData.engine === "glimmer" ? "sparkles"
                              : (modelData.engine === "image" ? "image"
                              : (modelData.engine === "video" ? "video"
                              : (modelData.engine === "sfx" ? "waveform"
                              : (modelData.engine === "voz" ? "volume-2" : "mic")))))
                        size: Theme.iconSm
                        color: engRow.isCurrent ? Theme.accentText : Theme.textSecondary
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: modelData.name
                            color: engRow.enabled ? Theme.textPrimary : Theme.textMuted
                            font.pixelSize: 12
                            font.weight: engRow.isCurrent ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: modelData.category + " · ~" + Number(modelData.vram_est_gb).toFixed(1) + "G VRAM"
                            color: Theme.textMuted
                            font.pixelSize: 10
                            font.family: Theme.fontMono
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    Rectangle {
                        visible: engRow.isCurrent
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: hubClient.activeHealthy ? Theme.success : Theme.warning
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        UiButton {
            Layout.fillWidth: true
            compact: true
            variant: "danger"
            iconName: "stop"
            text: "Desligar motor e liberar VRAM"
            enabled: hubClient.reachable && !hubClient.busy && hubClient.activeEngine !== "offline"
            onClicked: {
                hubClient.stopAllEngines();
                pop.close();
            }
        }
    }
}
