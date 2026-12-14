import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 14

    Component.onCompleted: benchRunner.reloadRuns()

    property int beforeIdx: Math.max(0, benchRunner.runs.length - 2)
    property int afterIdx: Math.max(0, benchRunner.runs.length - 1)

    Item { Layout.preferredHeight: 4 }

    RowLayout {
        Layout.fillWidth: true; Layout.leftMargin: 20; Layout.rightMargin: 20; spacing: 10
        ColumnLayout {
            Layout.fillWidth: true; spacing: 2
            Label { text: "Benchmarks (basalt-bench)"; color: Theme.textPrimary; font.pixelSize: 20; font.bold: true }
            Label { text: "Resultados em " + settings.benchmarksDir; color: Theme.textSecondary; font.pixelSize: 12 }
        }
        Button {
            text: "Recarregar"
            onClicked: benchRunner.reloadRuns()
            background: Rectangle { radius: Theme.radiusSm; color: Theme.bgElevated; border.color: Theme.borderSubtle }
            contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
        }
        Button {
            text: benchRunner.running ? "Rodando..." : "Executar Novo Benchmark"
            enabled: !benchRunner.running
            onClicked: confirmBenchPopup.open()
            background: Rectangle { radius: Theme.radiusSm; color: Theme.accent }
            contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
        }
    }

    // Offer Restart Server Banner after Benchmark finishes
    Rectangle {
        visible: benchRunner.offerRestartServer
        Layout.fillWidth: true; Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.preferredHeight: 40
        radius: Theme.radiusSm; color: Theme.accentMuted; border.color: Theme.accent
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
            Label { text: "Benchmark concluído! Deseja religar o servidor Basalt-Ada agora?"; color: Theme.textPrimary; font.pixelSize: 12; Layout.fillWidth: true }
            Button {
                text: "Religar Servidor"
                onClicked: { benchRunner.dismissRestartPrompt(); serverManager.startServer(); }
                background: Rectangle { radius: 5; color: Theme.accent }
                contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
            }
            Button {
                text: "Depois"
                onClicked: benchRunner.dismissRestartPrompt()
                background: Rectangle { radius: 5; color: Theme.bgElevated }
                contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 8; rightPadding: 8; verticalAlignment: Text.AlignVCenter }
            }
        }
    }

    // Before x After Comparison Chart Card
    Rectangle {
        Layout.fillWidth: true; Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.preferredHeight: 245
        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 12; spacing: 8
            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Label { text: "Antes:"; color: Theme.info; font.bold: true; font.pixelSize: 12 }
                DarkComboBox {
                    Layout.fillWidth: true; textRole: "label"
                    model: benchRunner.runs
                    currentIndex: root.beforeIdx
                    onActivated: function(idx) { root.beforeIdx = idx }
                }
                Label { text: "Depois:"; color: Theme.accent; font.bold: true; font.pixelSize: 12 }
                DarkComboBox {
                    Layout.fillWidth: true; textRole: "label"
                    model: benchRunner.runs
                    currentIndex: root.afterIdx
                    onActivated: function(idx) { root.afterIdx = idx }
                }
            }

            BenchChart {
                Layout.fillWidth: true; Layout.fillHeight: true
                beforeRun: (root.beforeIdx >= 0 && root.beforeIdx < benchRunner.runs.length) ? benchRunner.runs[root.beforeIdx] : null
                afterRun: (root.afterIdx >= 0 && root.afterIdx < benchRunner.runs.length) ? benchRunner.runs[root.afterIdx] : null
            }
        }
    }

    // Comparative Table
    Rectangle {
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 16
        radius: Theme.radiusMd; color: Theme.bgSurface; border.color: Theme.borderSubtle

        ColumnLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 6

            // Header
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Label { text: "Execução / Rótulo"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.fillWidth: true }
                Label { text: "pp (t/s)"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 70 }
                Label { text: "conv"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 65 }
                Label { text: "struct"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 65 }
                Label { text: "prose"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 65 }
                Label { text: "acc%"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 55 }
                Label { text: "VRAM"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 70 }
                Label { text: "RAM"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 70 }
                Label { text: "SSD"; color: Theme.textMuted; font.bold: true; font.pixelSize: 11; Layout.preferredWidth: 55 }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
                maximumFlickVelocity: 5000; flickDeceleration: 2500
                model: benchRunner.runs
                FastScroll { flickable: parent; stepPx: 145 }
                delegate: Rectangle {
                    width: ListView.view.width; height: 30; radius: 4
                    color: (index === root.beforeIdx || index === root.afterIdx) ? Theme.bgElevated : "transparent"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 8
                        Label { text: modelData.label; color: Theme.textPrimary; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                        Label { text: Math.round(modelData.ppTps); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 70 }
                        Label { text: modelData.tgConv.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 65 }
                        Label { text: modelData.tgStruct.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 65 }
                        Label { text: modelData.tgProse.toFixed(0); color: Theme.textPrimary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 65 }
                        Label { text: modelData.accConv.toFixed(1); color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 55 }
                        Label { text: modelData.peakVramMiB > 0 ? (modelData.peakVramMiB + "M") : "-"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 70 }
                        Label { text: modelData.peakRamMiB > 0 ? (modelData.peakRamMiB + "M") : "-"; color: Theme.textSecondary; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 70 }
                        Label { text: modelData.ssdSpillGiB > 0 ? (modelData.ssdSpillGiB.toFixed(1) + "G") : "0"; color: modelData.ssdSpillGiB > 0 ? Theme.warning : Theme.success; font.family: Theme.fontMono; font.pixelSize: 12; Layout.preferredWidth: 55 }
                    }
                }
            }

            // Live runner output when running
            Rectangle {
                visible: benchRunner.running || benchRunner.liveOutput.length > 0
                Layout.fillWidth: true; Layout.preferredHeight: 120; radius: 6; color: Theme.bgCode; border.color: Theme.borderSubtle
                ScrollView {
                    id: benchOutScroll
                    anchors.fill: parent; anchors.margins: 6; clip: true
                    FastScroll { flickable: benchOutScroll.contentItem; stepPx: 145 }
                    TextEdit { width: parent.width; text: benchRunner.liveOutput; color: "#CBD5E1"; font.family: Theme.fontMono; font.pixelSize: 11; readOnly: true; wrapMode: TextEdit.WrapAnywhere }
                }
            }
        }
    }

    Popup {
        id: confirmBenchPopup
        anchors.centerIn: parent; width: 420; modal: true; padding: 16
        background: Rectangle { radius: Theme.radiusMd; color: Theme.bgElevated; border.color: Theme.borderFocus }
        ColumnLayout {
            anchors.fill: parent; spacing: 10
            Label { text: "Executar basalt-bench"; color: Theme.textPrimary; font.bold: true; font.pixelSize: 15 }
            Label {
                text: "O servidor Basalt-Ada ativo será pausado (ia-stop) para liberar os 16 GiB de VRAM antes do benchmark."
                color: Theme.warning; font.pixelSize: 12; wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            TextField { id: benchLblInput; Layout.fillWidth: true; placeholderText: "Rótulo (ex.: teste_engramQ8)"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            TextField { id: benchPpInput; Layout.fillWidth: true; text: "16384"; placeholderText: "Prefill depth (ex.: 16384)"; color: Theme.textPrimary; background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle } }
            RowLayout {
                Layout.fillWidth: true; Item { Layout.fillWidth: true }
                Button {
                    text: "Cancelar"; onClicked: confirmBenchPopup.close()
                    background: Rectangle { radius: 6; color: Theme.bgSurface; border.color: Theme.borderSubtle }
                    contentItem: Label { text: parent.text; color: Theme.textSecondary; font.pixelSize: 12; leftPadding: 10; rightPadding: 10; verticalAlignment: Text.AlignVCenter }
                }
                Button {
                    text: "Iniciar Benchmark"
                    background: Rectangle { radius: 6; color: Theme.accent }
                    contentItem: Label { text: parent.text; color: Theme.textPrimary; font.bold: true; font.pixelSize: 12; leftPadding: 12; rightPadding: 12; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        confirmBenchPopup.close();
                        benchRunner.startBenchmark(benchLblInput.text, benchPpInput.text);
                    }
                }
            }
        }
    }
}
