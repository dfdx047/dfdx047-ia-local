import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtMultimedia

Item {
    id: root
    objectName: "studioViewRoot"
    clip: true

    // 0: Imagem & Thumbnail | 1: Vídeo | 2: Música
    property int subTab: 0
    readonly property bool narrow: root.width < 820

    // Collapsible Advanced sections (closed by default for ultra-clean UI)
    property bool imgAdvOpen: false
    property bool vidAdvOpen: false
    property bool musAdvOpen: false

    // Image & Thumbnail state
    property string imgMode: "generate" // generate | edit
    property string imgProfile: "z-image-turbo"
    property string imgQuality: "balanced"
    property string imgPrompt: ""
    property string imgNegPrompt: ""
    property int imgWidth: 1280
    property int imgHeight: 720
    property int imgSteps: 9
    property double imgCfg: 1.0
    property string imgSampler: "euler"
    property string imgScheduler: "discrete"
    property int imgBatch: 1
    property double imgStrength: 0.75
    property int imgSeed: -1
    property string imgFormat: "png"
    property bool imgVaeTiling: true
    property string imgSourcePath: ""

    // Video state (Wan 2.2 TI2V-5B)
    property string vidMode: "t2v" // t2v | i2v
    property string vidQuality: "balanced"
    property string vidPrompt: ""
    property string vidNegPrompt: ""
    property string vidInitPath: ""
    property int vidWidth: 832
    property int vidHeight: 480
    property int vidFrames: 33
    property int vidFps: 16
    property int vidSteps: 16
    property double vidCfg: 5.0
    property double vidFlowShift: 5.0
    property int vidSeed: -1
    property string vidFormat: "mp4"

    // Music state (ACE-Step 1.5)
    property bool musInstrumental: true
    property string musProfile: "acestep-turbo"
    property string musPrompt: ""
    property string musLyrics: "[verse]\n\n[chorus]\n"
    property int musDuration: 30
    property int musBpm: 118
    property string musKeyScale: "Auto"
    property int musBatch: 1
    property int musSteps: 8
    property double musGuidance: 7.0
    property double musTemp: 0.85
    property int musSeed: -1
    property string musFormat: "wav"
    property string musExportStatus: ""

    function loadPrefs() {
        try {
            var p = JSON.parse(studio.prefsJson);
            if (p.image) {
                imgMode = p.image.mode || imgMode;
                imgProfile = p.image.profile || imgProfile;
                imgQuality = p.image.qualityPreset || imgQuality;
                imgWidth = p.image.width || imgWidth;
                imgHeight = p.image.height || imgHeight;
                imgSteps = p.image.steps || imgSteps;
                imgCfg = (p.image.cfgScale !== undefined) ? p.image.cfgScale : imgCfg;
                imgSampler = p.image.sampler || imgSampler;
                imgScheduler = p.image.scheduler || imgScheduler;
                imgBatch = p.image.batchCount || imgBatch;
                imgStrength = (p.image.strength !== undefined) ? p.image.strength : imgStrength;
                imgSeed = (p.image.seed !== undefined) ? p.image.seed : -1;
                imgFormat = p.image.outputFormat || imgFormat;
                imgVaeTiling = (p.image.vaeTiling !== undefined) ? p.image.vaeTiling : true;
                imgNegPrompt = p.image.negativePrompt || "";
            }
            if (p.video) {
                vidMode = p.video.mode || vidMode;
                vidQuality = p.video.qualityPreset || vidQuality;
                vidWidth = p.video.width || vidWidth;
                vidHeight = p.video.height || vidHeight;
                vidFrames = p.video.frames || vidFrames;
                vidFps = p.video.fps || vidFps;
                vidSteps = p.video.steps || vidSteps;
                vidCfg = (p.video.cfgScale !== undefined) ? p.video.cfgScale : vidCfg;
                vidFlowShift = (p.video.flowShift !== undefined) ? p.video.flowShift : vidFlowShift;
                vidSeed = (p.video.seed !== undefined) ? p.video.seed : -1;
                vidFormat = p.video.outputFormat || vidFormat;
                vidNegPrompt = p.video.negativePrompt || "";
            }
            if (p.music) {
                musInstrumental = (p.music.instrumental !== undefined) ? p.music.instrumental : true;
                musProfile = p.music.profile || musProfile;
                musDuration = p.music.duration || musDuration;
                musBpm = (p.music.bpm !== undefined) ? p.music.bpm : 118;
                musKeyScale = p.music.keyScale || "Auto";
                musBatch = p.music.batchSize || 1;
                musSteps = p.music.steps || 8;
                musGuidance = (p.music.guidanceScale !== undefined) ? p.music.guidanceScale : 7.0;
                musTemp = (p.music.temperature !== undefined) ? p.music.temperature : 0.85;
                musSeed = (p.music.seed !== undefined) ? p.music.seed : -1;
                musFormat = p.music.audioFormat || "wav";
            }
        } catch (e) {}
    }

    function persistPrefs() {
        var obj = {
            image: {
                mode: imgMode, profile: imgProfile, qualityPreset: imgQuality,
                width: imgWidth, height: imgHeight, steps: imgSteps, cfgScale: imgCfg,
                sampler: imgSampler, scheduler: imgScheduler, batchCount: imgBatch,
                strength: imgStrength, seed: imgSeed, outputFormat: imgFormat,
                vaeTiling: imgVaeTiling, negativePrompt: imgNegPrompt
            },
            video: {
                mode: vidMode, qualityPreset: vidQuality, width: vidWidth, height: vidHeight,
                frames: vidFrames, fps: vidFps, steps: vidSteps, cfgScale: vidCfg,
                flowShift: vidFlowShift, seed: vidSeed, outputFormat: vidFormat,
                negativePrompt: vidNegPrompt
            },
            music: {
                instrumental: musInstrumental, profile: musProfile, duration: musDuration,
                bpm: musBpm, keyScale: musKeyScale, batchSize: musBatch, steps: musSteps,
                guidanceScale: musGuidance, temperature: musTemp, seed: musSeed,
                audioFormat: musFormat
            }
        };
        studio.savePrefsJson(JSON.stringify(obj));
    }

    function applyImgQuality(preset) {
        imgQuality = preset;
        var isFlux = (imgProfile === "flux-klein");
        if (preset === "fast") {
            imgSteps = isFlux ? 4 : 6;
            imgCfg = 1.0;
        } else if (preset === "balanced") {
            imgSteps = isFlux ? 4 : 9;
            imgCfg = 1.0;
        } else {
            imgSteps = isFlux ? 6 : 12;
            imgCfg = 1.0;
        }
        persistPrefs();
    }

    function applyVidQuality(preset) {
        vidQuality = preset;
        if (preset === "fast") {
            vidSteps = 10; vidFrames = 17; vidCfg = 4.5;
        } else if (preset === "balanced") {
            vidSteps = 16; vidFrames = 33; vidCfg = 5.0;
        } else {
            vidSteps = 22; vidFrames = 49; vidCfg = 5.0;
        }
        persistPrefs();
    }

    function resetCurrentTab() {
        var defs = JSON.parse(studio.defaultPrefsJson());
        if (subTab === 0 && defs.image) {
            imgMode = defs.image.mode; imgProfile = defs.image.profile; imgQuality = defs.image.qualityPreset;
            imgWidth = defs.image.width; imgHeight = defs.image.height; imgSteps = defs.image.steps;
            imgCfg = defs.image.cfgScale; imgSampler = defs.image.sampler; imgScheduler = defs.image.scheduler;
            imgBatch = defs.image.batchCount; imgStrength = defs.image.strength; imgSeed = defs.image.seed;
            imgFormat = defs.image.outputFormat; imgVaeTiling = defs.image.vaeTiling; imgNegPrompt = "";
        } else if (subTab === 1 && defs.video) {
            vidMode = defs.video.mode; vidQuality = defs.video.qualityPreset; vidWidth = defs.video.width;
            vidHeight = defs.video.height; vidFrames = defs.video.frames; vidFps = defs.video.fps;
            vidSteps = defs.video.steps; vidCfg = defs.video.cfgScale; vidFlowShift = defs.video.flowShift;
            vidSeed = defs.video.seed; vidFormat = defs.video.outputFormat; vidNegPrompt = "";
        } else if (subTab === 2 && defs.music) {
            musInstrumental = defs.music.instrumental; musProfile = defs.music.profile;
            musDuration = defs.music.duration; musBpm = defs.music.bpm; musKeyScale = defs.music.keyScale;
            musBatch = defs.music.batchSize; musSteps = defs.music.steps; musGuidance = defs.music.guidanceScale;
            musTemp = defs.music.temperature; musSeed = defs.music.seed; musFormat = defs.music.audioFormat;
        }
        persistPrefs();
    }

    readonly property string neededEngine: subTab === 0 ? "image" : (subTab === 1 ? "video" : "music")
    readonly property string neededProfile: subTab === 0 ? imgProfile : (subTab === 1 ? "wan22" : musProfile)
    readonly property bool engineReady: hubClient.activeEngine === neededEngine
                                        && (subTab !== 0 || hubClient.activeProfile === imgProfile)
                                        && hubClient.activeHealthy

    Component.onCompleted: {
        loadPrefs();
        studio.refreshHistory();
        if (hubClient.activeEngine === "image" || hubClient.activeEngine === "video") {
            studio.refreshCapabilities();
        }
    }

    Connections {
        target: hubClient
        function onStatusChanged() {
            if (hubClient.activeHealthy && (hubClient.activeEngine === "image" || hubClient.activeEngine === "video")) {
                studio.refreshCapabilities();
            }
        }
    }

    // Audio player for Music preview (only active when a music file is selected)
    MediaPlayer {
        id: musicPlayer
        audioOutput: AudioOutput { id: musicAudioOut; volume: volSlider.value }
        source: studio.lastMusicPath.length > 0 ? ("file://" + studio.lastMusicPath) : ""
    }

    FileDialog {
        id: imgFilePicker
        title: "Escolher imagem base"
        nameFilters: ["Imagens (*.png *.jpg *.jpeg *.webp)"]
        onAccepted: {
            var p = selectedFile.toString().replace(/^file:\/\//, "");
            if (root.subTab === 0) root.imgSourcePath = p;
            else root.vidInitPath = p;
        }
    }

    function fmtMs(ms) {
        var s = Math.max(0, ms / 1000.0);
        return s < 60 ? (s.toFixed(1) + "s") : (Math.floor(s / 60) + "m" + Math.floor(s % 60) + "s");
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        // Top Header + 3 Clean Sub-Tabs
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                spacing: 1
                Layout.fillWidth: true
                Label {
                    text: "Estúdio Multimídia"
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    text: "Imagem, Vídeo e Música locais · Uso comercial liberado (RTX 4080 SUPER)"
                    color: Theme.textMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            GlassSurface {
                variant: "card"
                radius: Theme.radiusSm
                implicitHeight: 36
                implicitWidth: subTabRow.implicitWidth + 8

                RowLayout {
                    id: subTabRow
                    anchors.centerIn: parent
                    spacing: 4

                    Repeater {
                        model: [
                            { idx: 0, icon: "image", label: "Imagem" },
                            { idx: 1, icon: "video", label: "Vídeo" },
                            { idx: 2, icon: "mic",   label: "Música" }
                        ]
                        delegate: UiButton {
                            objectName: "studioSubTab_" + modelData.idx
                            compact: true
                            iconName: modelData.icon
                            text: modelData.label
                            variant: root.subTab === modelData.idx ? "primary" : "ghost"
                            onClicked: root.subTab = modelData.idx
                        }
                    }
                }
            }
        }

        // Assisted Engine Switch Banner (shown only when required engine isn't active & healthy)
        GlassSurface {
            objectName: "studioEngineBanner"
            visible: !root.engineReady
            variant: "card"
            Layout.fillWidth: true
            implicitHeight: bannerRow.implicitHeight + 16
            radius: Theme.radiusSm

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4
                    color: hubClient.activeLoading || hubClient.switching ? Theme.warning : Theme.textMuted
                }
                Label {
                    Layout.fillWidth: true
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    text: !hubClient.reachable
                          ? "Hub offline (" + settings.hubUrl + "). Inicie dfdx047-hub.service."
                          : (hubClient.activeLoading || hubClient.switching
                             ? "Carregando motor (" + hubClient.activeLabel + ")..."
                             : "Motor atual: " + hubClient.activeLabel + " · Para esta aba é necessário " + (root.subTab === 0 ? root.imgProfile : (root.subTab === 1 ? "Wan 2.2 TI2V-5B" : root.musProfile)))
                }
                UiButton {
                    compact: true
                    variant: "accentOutline"
                    iconName: "zap"
                    enabled: hubClient.reachable && !hubClient.busy
                    text: root.subTab === 0 ? "Ativar Motor de Imagem"
                          : (root.subTab === 1 ? "Ativar Motor de Vídeo" : "Ativar Motor de Música")
                    onClicked: hubClient.switchEngine(root.neededEngine, root.neededProfile)
                }
            }
        }

        // Main 2-Column Responsive Workspace (explicit 46% / 54% side-by-side on desktop)
        Item {
            id: workspaceArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            readonly property int gap: 14
            readonly property bool sideBySide: !root.narrow

            // LEFT COLUMN: Controls
            GlassSurface {
                id: leftCard
                variant: "card"
                x: 0
                y: 0
                width: workspaceArea.sideBySide
                       ? Math.round((workspaceArea.width - workspaceArea.gap) * 0.47)
                       : workspaceArea.width
                height: workspaceArea.sideBySide
                        ? workspaceArea.height
                        : Math.round((workspaceArea.height - workspaceArea.gap) * 0.54)
                clip: true

                Flickable {
                    id: ctrlScroll
                    objectName: "studioControlsScroll"
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    contentWidth: width
                    contentHeight: ctrlCol.implicitHeight + 12
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: StyledScrollBar {}
                    SmoothWheelHandler { flickable: ctrlScroll; stepPx: 120 }

                    ColumnLayout {
                        id: ctrlCol
                        width: Math.max(0, ctrlScroll.width - 8)
                        spacing: 10

                        // ===================== TAB 0: IMAGEM & THUMBNAIL =====================
                        ColumnLayout {
                            visible: root.subTab === 0
                            Layout.fillWidth: true
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                UiButton {
                                    Layout.fillWidth: true; compact: true; text: "Gerar"
                                    variant: root.imgMode === "generate" ? "primary" : "secondary"
                                    onClicked: { root.imgMode = "generate"; root.persistPrefs(); }
                                }
                                UiButton {
                                    Layout.fillWidth: true; compact: true; text: "Editar Thumbnail"
                                    variant: root.imgMode === "edit" ? "primary" : "secondary"
                                    onClicked: {
                                        root.imgMode = "edit";
                                        root.imgProfile = "flux-klein";
                                        root.applyImgQuality(root.imgQuality);
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Perfil:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    model: ["z-image-turbo", "flux-klein"]
                                    currentIndex: root.imgProfile === "flux-klein" ? 1 : 0
                                    onActivated: function(idx) {
                                        root.imgProfile = idx === 1 ? "flux-klein" : "z-image-turbo";
                                        root.applyImgQuality(root.imgQuality);
                                    }
                                }
                            }

                            // Edit base image picker
                            ColumnLayout {
                                visible: root.imgMode === "edit"
                                Layout.fillWidth: true
                                spacing: 6
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    UiTextField {
                                        Layout.fillWidth: true
                                        placeholderText: "Imagem base para edição..."
                                        text: root.imgSourcePath
                                        onEditingFinished: root.imgSourcePath = text
                                    }
                                    UiButton { compact: true; text: "Arquivo"; onClicked: imgFilePicker.open() }
                                    UiButton {
                                        compact: true; text: "Última"
                                        enabled: studio.lastImagePath.length > 0
                                        onClicked: root.imgSourcePath = studio.lastImagePath
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: "Força da edição: " + root.imgStrength.toFixed(2); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider {
                                        Layout.fillWidth: true; from: 0.10; to: 1.00; stepSize: 0.05
                                        value: root.imgStrength
                                        onMoved: { root.imgStrength = value; root.persistPrefs(); }
                                    }
                                }
                            }

                            Label { text: "Prompt:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            TextArea {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 84
                                placeholderText: "Ex.: cinematic YouTube thumbnail, glowing neon RTX GPU on desk, dramatic rim lighting, sharp 8k"
                                placeholderTextColor: Theme.textMuted
                                text: root.imgPrompt
                                onTextChanged: root.imgPrompt = text
                                color: Theme.textPrimary
                                wrapMode: TextEdit.Wrap
                                font.pixelSize: 12
                                background: Rectangle {
                                    radius: Theme.radiusSm; color: Theme.bgCode
                                    border.color: parent.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                }
                            }

                            Label { text: "Preset de Qualidade:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { Layout.fillWidth: true; compact: true; text: "Rápido"; variant: root.imgQuality === "fast" ? "accentOutline" : "secondary"; onClicked: root.applyImgQuality("fast") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Equilibrado"; variant: root.imgQuality === "balanced" ? "accentOutline" : "secondary"; onClicked: root.applyImgQuality("balanced") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Alta Qualidade"; variant: root.imgQuality === "high" ? "accentOutline" : "secondary"; onClicked: root.applyImgQuality("high") }
                            }

                            Label { text: "Proporção & Resolução:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Flow {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { compact: true; text: "YT 16:9 · 1280×720"; variant: (root.imgWidth===1280 && root.imgHeight===720) ? "accentOutline" : "secondary"; onClicked: { root.imgWidth=1280; root.imgHeight=720; root.persistPrefs(); } }
                                UiButton { compact: true; text: "FHD · 1920×1080"; variant: (root.imgWidth===1920 && root.imgHeight===1080) ? "accentOutline" : "secondary"; onClicked: { root.imgWidth=1920; root.imgHeight=1080; root.persistPrefs(); } }
                                UiButton { compact: true; text: "1:1 · 1024×1024"; variant: (root.imgWidth===1024 && root.imgHeight===1024) ? "accentOutline" : "secondary"; onClicked: { root.imgWidth=1024; root.imgHeight=1024; root.persistPrefs(); } }
                                UiButton { compact: true; text: "Shorts 9:16 · 768×1344"; variant: (root.imgWidth===768 && root.imgHeight===1344) ? "accentOutline" : "secondary"; onClicked: { root.imgWidth=768; root.imgHeight=1344; root.persistPrefs(); } }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "L×A:"; color: Theme.textMuted; font.pixelSize: 11 }
                                DarkSpinBox { Layout.preferredWidth: 118; from: 256; to: 2048; stepSize: 64; value: root.imgWidth; onValueModified: { root.imgWidth = value; root.persistPrefs(); } }
                                Label { text: "×"; color: Theme.textMuted }
                                DarkSpinBox { Layout.preferredWidth: 118; from: 256; to: 2048; stepSize: 64; value: root.imgHeight; onValueModified: { root.imgHeight = value; root.persistPrefs(); } }
                                Item { Layout.fillWidth: true }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Variações (Batch):"; color: Theme.textMuted; font.pixelSize: 11 }
                                DarkSpinBox { Layout.preferredWidth: 110; from: 1; to: 4; value: root.imgBatch; onValueModified: { root.imgBatch = value; root.persistPrefs(); } }
                                Item { Layout.fillWidth: true }
                            }

                            // Collapsible Advanced
                            UiButton {
                                objectName: "imgAdvancedToggle"
                                Layout.fillWidth: true; compact: true; variant: "ghost"
                                iconName: root.imgAdvOpen ? "chevron-down" : "chevron-right"
                                text: "Ajustes Avançados"
                                onClicked: root.imgAdvOpen = !root.imgAdvOpen
                            }
                            ColumnLayout {
                                visible: root.imgAdvOpen
                                Layout.fillWidth: true; spacing: 8
                                UiTextField {
                                    Layout.fillWidth: true; placeholderText: "Prompt negativo (opcional)"
                                    text: root.imgNegPrompt; onEditingFinished: { root.imgNegPrompt = text; root.persistPrefs(); }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 1; to: 60; value: root.imgSteps; onValueModified: { root.imgSteps = value; root.persistPrefs(); } }
                                    Label { text: "CFG: " + root.imgCfg.toFixed(1); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider { Layout.fillWidth: true; from: 1.0; to: 12.0; stepSize: 0.5; value: root.imgCfg; onMoved: { root.imgCfg = value; root.persistPrefs(); } }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSamplers
                                        currentIndex: Math.max(0, studio.availableSamplers.indexOf(root.imgSampler))
                                        onActivated: function(i) { root.imgSampler = studio.availableSamplers[i]; root.persistPrefs(); }
                                    }
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSchedulers
                                        currentIndex: Math.max(0, studio.availableSchedulers.indexOf(root.imgScheduler))
                                        onActivated: function(i) { root.imgScheduler = studio.availableSchedulers[i]; root.persistPrefs(); }
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Seed (-1 aleat.):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    UiTextField {
                                        Layout.preferredWidth: 100; text: String(root.imgSeed)
                                        onEditingFinished: { root.imgSeed = parseInt(text) || -1; root.persistPrefs(); }
                                    }
                                    DarkComboBox {
                                        Layout.preferredWidth: 80; model: ["png", "jpg", "webp"]
                                        currentIndex: Math.max(0, ["png", "jpg", "webp"].indexOf(root.imgFormat))
                                        onActivated: function(i) { root.imgFormat = ["png", "jpg", "webp"][i]; root.persistPrefs(); }
                                    }
                                }
                                UiCheckBox {
                                    text: "VAE Tiling (protege VRAM em altas resoluções)"
                                    checked: root.imgVaeTiling
                                    onToggled: { root.imgVaeTiling = checked; root.persistPrefs(); }
                                }
                            }
                        }

                        // ===================== TAB 1: VÍDEO (Wan 2.2 TI2V-5B) =====================
                        ColumnLayout {
                            visible: root.subTab === 1
                            Layout.fillWidth: true
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { Layout.fillWidth: true; compact: true; text: "Texto → Vídeo"; variant: root.vidMode === "t2v" ? "primary" : "secondary"; onClicked: { root.vidMode = "t2v"; root.persistPrefs(); } }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Imagem → Vídeo (I2V)"; variant: root.vidMode === "i2v" ? "primary" : "secondary"; onClicked: { root.vidMode = "i2v"; root.persistPrefs(); } }
                            }

                            RowLayout {
                                visible: root.vidMode === "i2v"
                                Layout.fillWidth: true; spacing: 6
                                UiTextField {
                                    Layout.fillWidth: true; placeholderText: "Imagem inicial..."
                                    text: root.vidInitPath; onEditingFinished: root.vidInitPath = text
                                }
                                UiButton { compact: true; text: "Arquivo"; onClicked: imgFilePicker.open() }
                                UiButton { compact: true; text: "Última img"; enabled: studio.lastImagePath.length > 0; onClicked: root.vidInitPath = studio.lastImagePath }
                            }

                            Label { text: "Prompt do Vídeo:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            TextArea {
                                Layout.fillWidth: true; Layout.preferredHeight: 84
                                placeholderText: "Ex.: slow camera push toward a glowing futuristic PC workstation, volumetric neon light, smooth motion"
                                placeholderTextColor: Theme.textMuted
                                text: root.vidPrompt; onTextChanged: root.vidPrompt = text
                                color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                background: Rectangle {
                                    radius: Theme.radiusSm; color: Theme.bgCode
                                    border.color: parent.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                }
                            }

                            Label { text: "Preset (seguro em 16 GB VRAM):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { Layout.fillWidth: true; compact: true; text: "Rascunho Rápido"; variant: root.vidQuality === "fast" ? "accentOutline" : "secondary"; onClicked: root.applyVidQuality("fast") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Equilibrado 16G"; variant: root.vidQuality === "balanced" ? "accentOutline" : "secondary"; onClicked: root.applyVidQuality("balanced") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Alta Qualidade"; variant: root.vidQuality === "high" ? "accentOutline" : "secondary"; onClicked: root.applyVidQuality("high") }
                            }

                            Label { text: "Proporção (alinhado 32px):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Flow {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { compact: true; text: "16:9 · 832×480"; variant: (root.vidWidth===832 && root.vidHeight===480) ? "accentOutline" : "secondary"; onClicked: { root.vidWidth=832; root.vidHeight=480; root.persistPrefs(); } }
                                UiButton { compact: true; text: "16:9 · 960×544"; variant: (root.vidWidth===960 && root.vidHeight===544) ? "accentOutline" : "secondary"; onClicked: { root.vidWidth=960; root.vidHeight=544; root.persistPrefs(); } }
                                UiButton { compact: true; text: "9:16 · 480×832"; variant: (root.vidWidth===480 && root.vidHeight===832) ? "accentOutline" : "secondary"; onClicked: { root.vidWidth=480; root.vidHeight=832; root.persistPrefs(); } }
                                UiButton { compact: true; text: "1:1 · 640×640"; variant: (root.vidWidth===640 && root.vidHeight===640) ? "accentOutline" : "secondary"; onClicked: { root.vidWidth=640; root.vidHeight=640; root.persistPrefs(); } }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Frames (4n+1): " + root.vidFrames + " (~" + (root.vidFrames / root.vidFps).toFixed(1) + "s)"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Slider { Layout.fillWidth: true; from: 9; to: 81; stepSize: 4; value: root.vidFrames; onMoved: { root.vidFrames = Math.round(value); root.persistPrefs(); } }
                                DarkSpinBox { from: 8; to: 24; value: root.vidFps; onValueModified: { root.vidFps = value; root.persistPrefs(); } }
                            }

                            UiButton {
                                objectName: "vidAdvancedToggle"
                                Layout.fillWidth: true; compact: true; variant: "ghost"
                                iconName: root.vidAdvOpen ? "chevron-down" : "chevron-right"
                                text: "Ajustes Avançados"
                                onClicked: root.vidAdvOpen = !root.vidAdvOpen
                            }
                            ColumnLayout {
                                visible: root.vidAdvOpen
                                Layout.fillWidth: true; spacing: 8
                                UiTextField {
                                    Layout.fillWidth: true; placeholderText: "Prompt negativo (opcional)"
                                    text: root.vidNegPrompt; onEditingFinished: { root.vidNegPrompt = text; root.persistPrefs(); }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 6; to: 40; value: root.vidSteps; onValueModified: { root.vidSteps = value; root.persistPrefs(); } }
                                    Label { text: "CFG:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 1; to: 12; value: Math.round(root.vidCfg); onValueModified: { root.vidCfg = value; root.persistPrefs(); } }
                                    Label { text: "Flow:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 1; to: 12; value: Math.round(root.vidFlowShift); onValueModified: { root.vidFlowShift = value; root.persistPrefs(); } }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Seed:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    UiTextField { Layout.preferredWidth: 100; text: String(root.vidSeed); onEditingFinished: { root.vidSeed = parseInt(text) || -1; root.persistPrefs(); } }
                                    DarkComboBox {
                                        Layout.preferredWidth: 90; model: ["mp4", "webm", "webp"]
                                        currentIndex: Math.max(0, ["mp4", "webm", "webp"].indexOf(root.vidFormat))
                                        onActivated: function(i) { root.vidFormat = ["mp4", "webm", "webp"][i]; root.persistPrefs(); }
                                    }
                                }
                            }
                        }

                        // ===================== TAB 2: MÚSICA (ACE-Step 1.5) =====================
                        ColumnLayout {
                            visible: root.subTab === 2
                            Layout.fillWidth: true
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { Layout.fillWidth: true; compact: true; text: "Instrumental (YouTube)"; variant: root.musInstrumental ? "primary" : "secondary"; onClicked: { root.musInstrumental = true; root.persistPrefs(); } }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Com Vocal / Letra"; variant: !root.musInstrumental ? "primary" : "secondary"; onClicked: { root.musInstrumental = false; root.persistPrefs(); } }
                            }

                            Label { text: "Estilos rápidos:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Flow {
                                Layout.fillWidth: true; spacing: 5
                                Repeater {
                                    model: ["Synthwave", "Lo-Fi", "Rock/Gamer", "Épico/Cinemático", "Suspense", "Eletrônica", "Acústico"]
                                    delegate: UiButton {
                                        compact: true; variant: "secondary"; text: modelData
                                        onClicked: {
                                            root.musPrompt = root.musPrompt.trim().length > 0
                                                             ? (root.musPrompt + ", " + modelData)
                                                             : modelData;
                                        }
                                    }
                                }
                            }

                            Label { text: "Descrição / Clima Musical:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            TextArea {
                                Layout.fillWidth: true; Layout.preferredHeight: 70
                                placeholderText: "Ex.: energetic synthwave gaming background music, punchy analog bass, nostalgic leads"
                                placeholderTextColor: Theme.textMuted
                                text: root.musPrompt; onTextChanged: root.musPrompt = text
                                color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                background: Rectangle {
                                    radius: Theme.radiusSm; color: Theme.bgCode
                                    border.color: parent.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                }
                            }

                            ColumnLayout {
                                visible: !root.musInstrumental
                                Layout.fillWidth: true; spacing: 4
                                Label { text: "Letra & Estrutura ([verse], [chorus]):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                TextArea {
                                    Layout.fillWidth: true; Layout.preferredHeight: 72
                                    text: root.musLyrics; onTextChanged: root.musLyrics = text
                                    color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                    background: Rectangle {
                                        radius: Theme.radiusSm; color: Theme.bgCode
                                        border.color: Theme.borderSubtle; border.width: 1
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Perfil:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkComboBox {
                                    Layout.fillWidth: true; model: ["acestep-turbo", "acestep-xl"]
                                    currentIndex: root.musProfile === "acestep-xl" ? 1 : 0
                                    onActivated: function(i) { root.musProfile = i === 1 ? "acestep-xl" : "acestep-turbo"; root.persistPrefs(); }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                Label { text: "Duração: " + root.musDuration + "s"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Slider { Layout.fillWidth: true; from: 15; to: 240; stepSize: 5; value: root.musDuration; onMoved: { root.musDuration = Math.round(value); root.persistPrefs(); } }
                            }
                            Flow {
                                Layout.fillWidth: true; spacing: 6
                                Repeater {
                                    model: [30, 60, 120, 180]
                                    delegate: UiButton {
                                        compact: true; text: modelData + "s"
                                        variant: root.musDuration === modelData ? "accentOutline" : "secondary"
                                        onClicked: { root.musDuration = modelData; root.persistPrefs(); }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "BPM:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkSpinBox { from: 0; to: 180; value: root.musBpm; onValueModified: { root.musBpm = value; root.persistPrefs(); } }
                                Label { text: "Tom:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    model: ["Auto", "C Major", "A Minor", "D Minor", "E Minor", "G Major", "F# Minor"]
                                    currentIndex: Math.max(0, model.indexOf(root.musKeyScale))
                                    onActivated: function(i) { root.musKeyScale = model[i]; root.persistPrefs(); }
                                }
                            }

                            UiButton {
                                objectName: "musAdvancedToggle"
                                Layout.fillWidth: true; compact: true; variant: "ghost"
                                iconName: root.musAdvOpen ? "chevron-down" : "chevron-right"
                                text: "Ajustes Avançados"
                                onClicked: root.musAdvOpen = !root.musAdvOpen
                            }
                            ColumnLayout {
                                visible: root.musAdvOpen
                                Layout.fillWidth: true; spacing: 8
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 4; to: 64; value: root.musSteps; onValueModified: { root.musSteps = value; root.persistPrefs(); } }
                                    Label { text: "Batch:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { from: 1; to: 2; value: root.musBatch; onValueModified: { root.musBatch = value; root.persistPrefs(); } }
                                    DarkComboBox {
                                        Layout.preferredWidth: 80; model: ["wav", "mp3", "flac"]
                                        currentIndex: Math.max(0, ["wav", "mp3", "flac"].indexOf(root.musFormat))
                                        onActivated: function(i) { root.musFormat = ["wav", "mp3", "flac"][i]; root.persistPrefs(); }
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Temp: " + root.musTemp.toFixed(2); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider { Layout.fillWidth: true; from: 0.2; to: 1.4; stepSize: 0.05; value: root.musTemp; onMoved: { root.musTemp = value; root.persistPrefs(); } }
                                    Label { text: "Seed:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    UiTextField { Layout.preferredWidth: 80; text: String(root.musSeed); onEditingFinished: { root.musSeed = parseInt(text) || -1; root.persistPrefs(); } }
                                }
                            }
                        }

                        // Action Footer Row
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8; Layout.topMargin: 4
                            UiButton {
                                compact: true; variant: "ghost"; iconName: "rotate-ccw"
                                text: "Restaurar Padrão"
                                onClicked: root.resetCurrentTab()
                            }
                            Item { Layout.fillWidth: true }
                            UiButton {
                                visible: studio.busy
                                variant: "danger"; iconName: "stop"; text: "Cancelar"
                                onClicked: studio.cancelActiveJob()
                            }
                            UiButton {
                                objectName: "studioGenerateBtn"
                                variant: "primary"
                                iconName: "sparkles"
                                enabled: !studio.busy
                                text: root.subTab === 0 ? (root.imgMode === "edit" ? "Editar Imagem" : "Gerar Imagem")
                                      : (root.subTab === 1 ? "Gerar Vídeo" : "Gerar Música")
                                onClicked: {
                                    root.persistPrefs();
                                    if (root.subTab === 0) {
                                        studio.generateImage({
                                            mode: root.imgMode, prompt: root.imgPrompt, negativePrompt: root.imgNegPrompt,
                                            width: root.imgWidth, height: root.imgHeight, steps: root.imgSteps,
                                            cfgScale: root.imgCfg, sampler: root.imgSampler, scheduler: root.imgScheduler,
                                            batchCount: root.imgBatch, strength: root.imgStrength, seed: root.imgSeed,
                                            outputFormat: root.imgFormat, vaeTiling: root.imgVaeTiling,
                                            sourceImagePath: root.imgSourcePath
                                        });
                                    } else if (root.subTab === 1) {
                                        studio.generateVideo({
                                            mode: root.vidMode, prompt: root.vidPrompt, negativePrompt: root.vidNegPrompt,
                                            width: root.vidWidth, height: root.vidHeight, frames: root.vidFrames,
                                            fps: root.vidFps, steps: root.vidSteps, cfgScale: root.vidCfg,
                                            flowShift: root.vidFlowShift, seed: root.vidSeed, outputFormat: root.vidFormat,
                                            initImagePath: root.vidInitPath
                                        });
                                    } else {
                                        studio.generateMusic({
                                            prompt: root.musPrompt, lyrics: root.musLyrics,
                                            instrumental: root.musInstrumental, duration: root.musDuration,
                                            bpm: root.musBpm, keyScale: root.musKeyScale, batchSize: root.musBatch,
                                            steps: root.musSteps, guidanceScale: root.musGuidance,
                                            temperature: root.musTemp, seed: root.musSeed, audioFormat: root.musFormat
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // RIGHT COLUMN: Preview / Player + Progress + History
            GlassSurface {
                id: rightCard
                variant: "card"
                x: workspaceArea.sideBySide ? (leftCard.width + workspaceArea.gap) : 0
                y: workspaceArea.sideBySide ? 0 : (leftCard.height + workspaceArea.gap)
                width: workspaceArea.sideBySide
                       ? (workspaceArea.width - leftCard.width - workspaceArea.gap)
                       : workspaceArea.width
                height: workspaceArea.sideBySide
                        ? workspaceArea.height
                        : (workspaceArea.height - leftCard.height - workspaceArea.gap)
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    // Progress & Telemetry Strip
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: studio.jobStatusText.length > 0 ? studio.jobStatusText : "Pronto para gerar"
                                color: studio.lastError.length > 0 ? Theme.danger : Theme.textPrimary
                                font.pixelSize: 12; font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Label {
                                text: (studio.elapsedMs > 0 ? root.fmtMs(studio.elapsedMs) + " · " : "") + studio.lastMetaText
                                color: Theme.textMuted; font.pixelSize: 11; font.family: Theme.fontMono
                            }
                        }
                        ProgressBar {
                            Layout.fillWidth: true
                            from: 0; to: 1; value: studio.jobProgress
                            background: Rectangle { implicitHeight: 5; radius: 2.5; color: Theme.bgCode }
                            contentItem: Item {
                                Rectangle {
                                    width: parent.width * studio.jobProgress
                                    height: parent.height; radius: 2.5; color: Theme.accent
                                }
                            }
                        }
                        Label {
                            visible: studio.lastError.length > 0
                            text: studio.lastError
                            color: Theme.danger; font.pixelSize: 11; wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }

                    // Preview Canvas
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 200
                        radius: Theme.radiusMd
                        color: Theme.bgCode
                        border.color: Theme.borderSubtle
                        border.width: 1
                        clip: true

                        // Image Preview
                        Image {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            anchors.fill: parent; anchors.margins: 8
                            fillMode: Image.PreserveAspectFit
                            source: studio.lastImagePath.length > 0 ? ("file://" + studio.lastImagePath) : ""
                            cache: false
                        }
                        Label {
                            visible: root.subTab === 0 && studio.lastImagePath.length === 0
                            anchors.centerIn: parent
                            text: "Suas imagens e thumbnails aparecerão aqui"
                            color: Theme.textMuted; font.pixelSize: 12
                        }

                        // Video Preview placeholder / info card
                        ColumnLayout {
                            visible: root.subTab === 1
                            anchors.centerIn: parent; spacing: 8
                            AppIcon { Layout.alignment: Qt.AlignHCenter; name: "video"; size: 36; color: studio.lastVideoPath.length > 0 ? Theme.accentText : Theme.textMuted }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: studio.lastVideoPath.length > 0
                                      ? studio.lastVideoPath.split("/").pop()
                                      : "Seus clipes Wan 2.2 TI2V-5B aparecerão aqui"
                                color: Theme.textSecondary; font.pixelSize: 12
                            }
                            UiButton {
                                visible: studio.lastVideoPath.length > 0
                                Layout.alignment: Qt.AlignHCenter
                                compact: true; variant: "accentOutline"; iconName: "external-link"
                                text: "Abrir Vídeo"
                                onClicked: Qt.openUrlExternally("file://" + studio.lastVideoPath)
                            }
                        }

                        // Music Player
                        ColumnLayout {
                            visible: root.subTab === 2
                            anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 24; spacing: 12

                            AppIcon { Layout.alignment: Qt.AlignHCenter; name: "sparkles"; size: 32; color: studio.lastMusicPath.length > 0 ? Theme.accentText : Theme.textMuted }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: studio.lastMusicPath.length > 0
                                      ? studio.lastMusicPath.split("/").pop()
                                      : "Suas trilhas ACE-Step 1.5 aparecerão aqui"
                                color: Theme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold
                            }
                            RowLayout {
                                visible: studio.lastMusicPath.length > 0
                                Layout.fillWidth: true; spacing: 10
                                UiButton {
                                    compact: true; variant: "primary"
                                    iconName: musicPlayer.playbackState === MediaPlayer.PlayingState ? "stop" : "play"
                                    text: musicPlayer.playbackState === MediaPlayer.PlayingState ? "Pausar" : "Play"
                                    onClicked: {
                                        if (musicPlayer.playbackState === MediaPlayer.PlayingState) musicPlayer.pause();
                                        else musicPlayer.play();
                                    }
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    from: 0; to: Math.max(1, musicPlayer.duration)
                                    value: musicPlayer.position
                                    onMoved: musicPlayer.position = value
                                }
                                Label { text: "Vol"; color: Theme.textMuted; font.pixelSize: 10 }
                                Slider { id: volSlider; Layout.preferredWidth: 72; from: 0; to: 1; value: 0.85 }
                            }
                            Label {
                                visible: root.musExportStatus.length > 0
                                Layout.alignment: Qt.AlignHCenter
                                text: root.musExportStatus
                                color: Theme.success; font.pixelSize: 11
                            }
                        }
                    }

                    // Quick Action Buttons
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        UiButton {
                            compact: true; iconName: "folder"; text: "Abrir Pasta"
                            onClicked: studio.openExportsFolder(root.subTab === 0 ? "imagens" : (root.subTab === 1 ? "videos" : "musicas"))
                        }
                        UiButton {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            compact: true; iconName: "edit"; text: "Usar p/ Edição"
                            onClicked: { root.imgMode = "edit"; root.imgSourcePath = studio.lastImagePath; root.imgProfile = "flux-klein"; }
                        }
                        UiButton {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            compact: true; iconName: "video"; text: "Enviar p/ Vídeo"
                            onClicked: { root.subTab = 1; root.vidMode = "i2v"; root.vidInitPath = studio.lastImagePath; }
                        }
                        UiButton {
                            visible: root.subTab === 2 && studio.lastMusicPath.length > 0
                            compact: true; variant: "accentOutline"; iconName: "download"; text: "Exportar p/ DaVinci (48k/24b)"
                            onClicked: {
                                var out = studio.exportMusicForDaVinci(studio.lastMusicPath);
                                root.musExportStatus = "Exportado: " + out.split("/").pop();
                            }
                        }
                    }

                    // Recent History Strip
                    Label {
                        text: "Recentes (" + (root.subTab === 0 ? studio.imageHistory.length : (root.subTab === 1 ? studio.videoHistory.length : studio.musicHistory.length)) + ")"
                        color: Theme.textMuted; font.pixelSize: 11; font.bold: true
                    }
                    ListView {
                        Layout.fillWidth: true; Layout.preferredHeight: 62
                        orientation: ListView.Horizontal; spacing: 8; clip: true
                        model: root.subTab === 0 ? studio.imageHistory : (root.subTab === 1 ? studio.videoHistory : studio.musicHistory)
                        delegate: Rectangle {
                            width: 124; height: 56; radius: Theme.radiusSm
                            color: Theme.bgElevated; border.color: Theme.borderSubtle; border.width: 1
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: Qt.openUrlExternally(modelData.url)
                            }
                            ColumnLayout {
                                anchors.fill: parent; anchors.margins: 6; spacing: 2
                                Label { text: modelData.name; color: Theme.textPrimary; font.pixelSize: 10; elide: Text.ElideMiddle; Layout.fillWidth: true }
                                Label { text: modelData.sizeKb + " KB · " + modelData.modified; color: Theme.textMuted; font.pixelSize: 9; font.family: Theme.fontMono; elide: Text.ElideRight; Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }
        }
    }
}
