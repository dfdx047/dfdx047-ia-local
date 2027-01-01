// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    clip: true

    Component.onCompleted: benchRunner.reloadRuns()

    property int beforeIdx: Math.max(0, benchRunner.runs.length - 2)
    property int afterIdx: Math.max(0, benchRunner.runs.length - 1)
    readonly property bool compactCols: root.width < 820
    readonly property var beforeRunObj: (beforeIdx >= 0 && beforeIdx < benchRunner.runs.length) ? benchRunner.runs[beforeIdx] : null
    readonly property var afterRunObj: (afterIdx >= 0 && afterIdx < benchRunner.runs.length) ? benchRunner.runs[afterIdx] : null

    function deltaPct(beforeVal, afterVal) {
        if (!beforeVal || beforeVal <= 0) return 0;
        return ((afterVal - beforeVal) / beforeVal) * 100.0;
    }

    function formatDelta(pct) {
        return (pct >= 0 ? "+" : "") + pct.toFixed(1) + "%";
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: "Benchmarks (basalt-bench)"
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    text: "Resultados em " + settings.benchmarksDir
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
            }

            UiButton {
                text: "Recarregar"
                iconName: "refresh"
                variant: "secondary"
                compact: true
                onClicked: benchRunner.reloadRuns()
            }

            UiButton {
                visible: benchRunner.running
                text: "Abortar"
                iconName: "stop"
                variant: "danger"
                compact: true
                onClicked: benchRunner.abortBenchmark()
            }

            UiButton {
                text: benchRunner.running ? "Rodando..." : "Novo Benchmark"
                iconName: "play"
                variant: "primary"
                compact: true
                enabled: !benchRunner.running
                onClicked: confirmBenchPopup.open()
            }
        }

        // Offer Restart Server Banner after Benchmark finishes
        Rectangle {
            visible: benchRunner.offerRestartServer
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            radius: Theme.radiusSm
            color: Theme.accentMuted
            border.color: Theme.accentBorder
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                spacing: 8

                AppIcon { name: "check"; size: Theme.iconXs; color: Theme.accentHover }
                Label {
                    text: "Benchmark concluído! Deseja religar o servidor Basalt-Ada agora?"
                    color: Theme.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                UiButton {
                    text: "Religar Servidor"
                    variant: "primary"
                    compact: true
                    onClicked: { benchRunner.dismissRestartPrompt(); serverManager.startServer(); }
                }
                UiButton {
                    text: "Depois"
                    variant: "secondary"
                    compact: true
                    onClicked: benchRunner.dismissRestartPrompt()
                }
            }
        }

        // KPI Delta Bar (Antes x Depois com variação verde/vermelha)
        GridLayout {
            visible: root.afterRunObj !== null
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            columns: root.width < 680 ? 2 : 4
            columnSpacing: 10
            rowSpacing: 10

            Repeater {
                model: {
                    var b = root.beforeRunObj;
                    var a = root.afterRunObj;
                    if (!a) return [];
                    return [
                        { title: "Prefill (pp)", val: Math.round(a.ppTps) + " t/s", pct: b ? root.deltaPct(b.ppTps, a.ppTps) : 0, lowerIsBetter: false },
                        { title: "Conversa (conv)", val: a.tgConv.toFixed(1) + " t/s", pct: b ? root.deltaPct(b.tgConv, a.tgConv) : 0, lowerIsBetter: false },
                        { title: "Estruturado", val: a.tgStruct.toFixed(1) + " t/s", pct: b ? root.deltaPct(b.tgStruct, a.tgStruct) : 0, lowerIsBetter: false },
                        { title: "Prosa", val: a.tgProse.toFixed(1) + " t/s", pct: b ? root.deltaPct(b.tgProse, a.tgProse) : 0, lowerIsBetter: false }
                    ];
                }

                delegate: GlassSurface {
                    variant: "card"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.preferredHeight: 58
                    radius: Theme.radiusSm
                    clip: true

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 2
                        Label { text: modelData.title; color: Theme.textMuted; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Label { text: modelData.val; color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 14; font.bold: true }
                            Label {
                                visible: root.beforeRunObj !== null && Math.abs(modelData.pct) >= 0.05
                                text: root.formatDelta(modelData.pct)
                                color: (modelData.lowerIsBetter ? (modelData.pct <= 0) : (modelData.pct >= 0)) ? Theme.success : Theme.danger
                                font.family: Theme.fontMono
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        // Before x After Comparison Chart Card
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            Layout.preferredHeight: 220

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 3; color: Theme.info }
                    Label { text: "Antes:"; color: Theme.textSecondary; font.weight: Font.Medium; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 120
                        Layout.minimumWidth: 90
                        textRole: "label"
                        model: benchRunner.runs
                        currentIndex: root.beforeIdx
                        onActivated: function(idx) { root.beforeIdx = idx }
                    }

                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 3; color: Theme.accent }
                    Label { text: "Depois:"; color: Theme.textSecondary; font.weight: Font.Medium; font.pixelSize: 12 }
                    DarkComboBox {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 120
                        Layout.minimumWidth: 90
                        textRole: "label"
                        model: benchRunner.runs
                        currentIndex: root.afterIdx
                        onActivated: function(idx) { root.afterIdx = idx }
                    }
                }

                BenchChart {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    beforeRun: (root.beforeIdx >= 0 && root.beforeIdx < benchRunner.runs.length) ? benchRunner.runs[root.beforeIdx] : null
                    afterRun: (root.afterIdx >= 0 && root.afterIdx < benchRunner.runs.length) ? benchRunner.runs[root.afterIdx] : null
                }
            }
        }

        // Comparative Table Card
        GlassSurface {
            variant: "card"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6

                // Table Header
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 14
                    spacing: 6
                    Label { text: "Execução / Rótulo"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { text: "pp"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 56; horizontalAlignment: Text.AlignRight }
                    Label { text: "conv"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                    Label { text: "struct"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                    Label { text: "prose"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                    Label { visible: !root.compactCols; text: "acc%"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 46; horizontalAlignment: Text.AlignRight }
                    Label { text: "VRAM"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 58; horizontalAlignment: Text.AlignRight }
                    Label { visible: !root.compactCols; text: "RAM"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 58; horizontalAlignment: Text.AlignRight }
                    Label { text: "SSD"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                ListView {
                    id: benchList
                    objectName: "benchListView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 3
                    boundsBehavior: Flickable.StopAtBounds
                    model: benchRunner.runs

                    SmoothWheelHandler { flickable: benchList; stepPx: 130 }
                    ScrollBar.vertical: StyledScrollBar {}

                    delegate: Rectangle {
                        width: ListView.view ? (ListView.view.width - 10) : 600
                        height: 32
                        radius: Theme.radiusXs
                        color: (index === root.beforeIdx || index === root.afterIdx)
                               ? Theme.bgElevated
                               : (rowHover.hovered ? Theme.bgHover : "transparent")
                        border.color: index === root.afterIdx ? Theme.accentBorder
                                      : (index === root.beforeIdx ? Theme.infoMuted : "transparent")

                        HoverHandler { id: rowHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.afterIdx = index
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 6

                            Label { text: modelData.label; color: Theme.textPrimary; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label { text: Math.round(modelData.ppTps); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 56; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.tgConv.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.tgStruct.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.tgProse.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 48; horizontalAlignment: Text.AlignRight }
                            Label { visible: !root.compactCols; text: modelData.accConv.toFixed(1); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 46; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.peakVramMiB > 0 ? (modelData.peakVramMiB + "M") : "-"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 58; horizontalAlignment: Text.AlignRight }
                            Label { visible: !root.compactCols; text: modelData.peakRamMiB > 0 ? (modelData.peakRamMiB + "M") : "-"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 58; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.ssdSpillGiB > 0 ? (modelData.ssdSpillGiB.toFixed(1) + "G") : "0"; color: modelData.ssdSpillGiB > 0 ? Theme.warning : Theme.success; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight }
                        }
                    }
                }

                // Live runner output when running
                Rectangle {
                    visible: benchRunner.running || benchRunner.liveOutput.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: 116
                    radius: Theme.radiusSm
                    color: Theme.bgCode
                    border.color: Theme.borderSubtle

                    Flickable {
                        id: benchOutScroll
                        anchors.fill: parent
                        anchors.margins: 8
                        clip: true
                        contentWidth: width
                        contentHeight: benchOutEdit.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: StyledScrollBar {}
                        SmoothWheelHandler { flickable: benchOutScroll; stepPx: 120 }

                        TextEdit {
                            id: benchOutEdit
                            width: Math.max(0, benchOutScroll.width - 10)
                            text: benchRunner.liveOutput
                            color: "#CBD5E1"
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.WrapAnywhere
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: confirmBenchPopup
        anchors.centerIn: parent
        width: Math.min(440, root.width - 40)
        modal: true
        padding: 16
        background: GlassSurface { variant: "popup"; radius: Theme.radiusMd; focused: true }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Label { text: "Executar basalt-bench"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }
            Label {
                text: "O servidor Basalt-Ada ativo será pausado (ia-stop) para liberar os 16 GiB de VRAM antes do benchmark."
                color: Theme.warning
                font.pixelSize: 12
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            UiTextField { id: benchLblInput; Layout.fillWidth: true; placeholderText: "Rótulo (ex.: glimmer_v0120)" }
            DarkComboBox {
                id: benchModelPresetCombo
                Layout.fillWidth: true
                model: ["Qwen4-35B-A3B (MoE · Engram Q8)", "Muse Glimmer 1.5 (Dense STQ · 3.00bpw)"]
                currentIndex: (hubClient.reachable && hubClient.activeEngine === "glimmer") ? 1 : 0
            }
            UiTextField { id: benchPpInput; Layout.fillWidth: true; text: "16384"; placeholderText: "Prefill depth (ex.: 16384)" }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiButton { text: "Cancelar"; variant: "secondary"; compact: true; onClicked: confirmBenchPopup.close() }
                UiButton {
                    text: "Iniciar Benchmark"
                    iconName: "play"
                    variant: "primary"
                    compact: true
                    onClicked: {
                        confirmBenchPopup.close();
                        var preset = benchModelPresetCombo.currentIndex === 1 ? "glimmer" : "qwen4";
                        benchRunner.startBenchmark(benchLblInput.text, benchPpInput.text, preset);
                    }
                }
            }
        }
    }
}
