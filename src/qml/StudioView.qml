// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

Item {
    id: root
    objectName: "studioViewRoot"
    clip: true

    // 0: Imagem & Thumbnail | 1: Vídeo | 2: Música | 3: Efeitos (SFX) | 4: Voz (Qwen3-TTS)
    property int subTab: 0
    readonly property bool narrow: root.width < 820

    // Collapsible Advanced sections (closed by default)
    property bool imgAdvOpen: false
    property bool vidAdvOpen: false
    property bool musAdvOpen: false
    property bool sfxAdvOpen: false
    property bool voiceAdvOpen: false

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
    property string vidSampler: "euler"
    property string vidScheduler: "discrete"
    property int vidSeed: -1
    property string vidFormat: "mp4"
    property bool vidLoop: true
    property bool vidMuted: false

    // Music state (100% Instrumental · ACE-Step 1.5 XL 4B)
    property int musDuration: 30
    property int musBpm: 118
    property string musKeyScale: "Auto"
    property string musPrompt: ""
    property int musBatch: 1
    property int musSteps: 8
    property double musGuidance: 7.0
    property double musTemp: 0.85
    property int musSeed: -1
    property string musFormat: "wav"
    property string musExportStatus: ""

    // SFX state (MOSS-SoundEffect v2.0 · 48 kHz / 24-bit WAV)
    property string sfxQuality: "balanced"
    property string sfxPrompt: ""
    property double sfxSeconds: 3.0
    property int sfxSteps: 50
    property double sfxCfg: 4.0
    property double sfxSigmaShift: 5.0
    property int sfxBatch: 1
    property bool sfxTrimSilence: true
    property int sfxSeed: -1
    property bool sfxLoop: false

    // Voice state (Qwen3-TTS 1.7B · VoiceDesign + Base Clone)
    property string voiceMode: "design" // design | clone
    property string voiceText: ""
    property string voiceInstruct: ""
    property string voiceLanguage: settings.voiceDefaultLanguage || "Portuguese"
    property int voiceSampleRate: settings.voiceDefaultSampleRate || 48000
    property int voiceSeed: -1
    property string voiceSelectedId: ""
    property string voiceRefAudioPath: ""
    property string voiceRefText: ""
    property bool voiceXVectorOnly: false
    property bool voiceLoop: false
    property string voiceSaveName: ""
    property string voiceSaveStatus: ""
    property bool voiceSaveOk: true

    // Valid profiles per mode (z-image-turbo is NEVER listed in Edit mode)
    readonly property var currentImgProfiles: studio.imageProfilesForMode(root.imgMode)

    readonly property string neededEngine: subTab === 0 ? "image" : (subTab === 1 ? "video" : (subTab === 2 ? "music" : (subTab === 3 ? "sfx" : "voz")))
    readonly property string neededProfile: subTab === 0
                                            ? studio.normalizeImageProfileForMode(root.imgMode, root.imgProfile)
                                            : (subTab === 1 ? "wan22" : (subTab === 2 ? "acestep-xl" : (subTab === 3 ? "moss-sfx-v2" : "qwen3-tts")))
    readonly property bool engineReady: hubClient.activeEngine === neededEngine
                                        && (subTab !== 0 || hubClient.activeProfile === neededProfile)
                                        && hubClient.activeHealthy

    function isValidDropImage(urlStr) {
        var s = String(urlStr || "").toLowerCase();
        return s.endsWith(".png") || s.endsWith(".jpg") || s.endsWith(".jpeg") || s.endsWith(".webp");
    }

    function urlToLocalPath(urlStr) {
        var s = String(urlStr || "");
        if (s.indexOf("file://") === 0) s = decodeURIComponent(s.slice(7));
        return s;
    }

    function setImgModeSafe(mode) {
        imgMode = mode;
        imgProfile = studio.normalizeImageProfileForMode(mode, imgProfile);
        applyImgQuality(imgQuality);
    }

    function loadPrefs() {
        try {
            var p = JSON.parse(studio.prefsJson);
            if (p.image) {
                imgMode = p.image.mode || imgMode;
                imgProfile = studio.normalizeImageProfileForMode(imgMode, p.image.profile || imgProfile);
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
                vidSampler = p.video.sampler || "euler";
                vidScheduler = p.video.scheduler || "discrete";
                vidSeed = (p.video.seed !== undefined) ? p.video.seed : -1;
                vidFormat = p.video.outputFormat || vidFormat;
                vidNegPrompt = p.video.negativePrompt || "";
            }
            if (p.music) {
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
            if (p.sfx) {
                sfxQuality = p.sfx.qualityPreset || "balanced";
                sfxSeconds = (p.sfx.seconds !== undefined) ? p.sfx.seconds : 3.0;
                sfxSteps = p.sfx.steps || 50;
                sfxCfg = (p.sfx.cfgScale !== undefined) ? p.sfx.cfgScale : 4.0;
                sfxSigmaShift = (p.sfx.sigmaShift !== undefined) ? p.sfx.sigmaShift : 5.0;
                sfxBatch = p.sfx.batchSize || 1;
                sfxTrimSilence = (p.sfx.trimSilence !== undefined) ? p.sfx.trimSilence : true;
                sfxSeed = (p.sfx.seed !== undefined) ? p.sfx.seed : -1;
            }
            if (p.voice) {
                voiceMode = p.voice.mode || "design";
                voiceLanguage = p.voice.language || settings.voiceDefaultLanguage || "Portuguese";
                voiceSampleRate = (p.voice.sampleRate !== undefined) ? p.voice.sampleRate : (settings.voiceDefaultSampleRate || 48000);
                voiceXVectorOnly = (p.voice.xVectorOnly !== undefined) ? p.voice.xVectorOnly : false;
                voiceSeed = (p.voice.seed !== undefined) ? p.voice.seed : -1;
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
                flowShift: vidFlowShift, sampler: vidSampler, scheduler: vidScheduler,
                seed: vidSeed, outputFormat: vidFormat, negativePrompt: vidNegPrompt
            },
            music: {
                duration: musDuration, bpm: musBpm, keyScale: musKeyScale,
                batchSize: musBatch, steps: musSteps, guidanceScale: musGuidance,
                temperature: musTemp, seed: musSeed, audioFormat: musFormat
            },
            sfx: {
                qualityPreset: sfxQuality, seconds: sfxSeconds, steps: sfxSteps,
                cfgScale: sfxCfg, sigmaShift: sfxSigmaShift, batchSize: sfxBatch,
                trimSilence: sfxTrimSilence, seed: sfxSeed
            },
            voice: {
                mode: voiceMode, language: voiceLanguage, sampleRate: voiceSampleRate,
                xVectorOnly: voiceXVectorOnly, seed: voiceSeed
            }
        };
        studio.savePrefsJson(JSON.stringify(obj));
    }

    function applyImgQuality(preset) {
        imgQuality = preset;
        var isFlux = (imgProfile === "flux-klein");
        if (preset === "fast") {
            imgSteps = isFlux ? 4 : 6; imgCfg = 1.0;
        } else if (preset === "balanced") {
            imgSteps = isFlux ? 4 : 9; imgCfg = 1.0;
        } else {
            imgSteps = isFlux ? 6 : 12; imgCfg = 1.0;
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

    function applySfxQuality(preset) {
        sfxQuality = preset;
        if (preset === "fast") {
            sfxSteps = 30;
        } else if (preset === "balanced") {
            sfxSteps = 50;
        } else {
            sfxSteps = 100;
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
            vidSampler = defs.video.sampler || "euler"; vidScheduler = defs.video.scheduler || "discrete";
            vidSeed = defs.video.seed; vidFormat = defs.video.outputFormat; vidNegPrompt = "";
        } else if (subTab === 2 && defs.music) {
            musDuration = defs.music.duration; musBpm = defs.music.bpm; musKeyScale = defs.music.keyScale;
            musBatch = defs.music.batchSize; musSteps = defs.music.steps; musGuidance = defs.music.guidanceScale;
            musTemp = defs.music.temperature; musSeed = defs.music.seed; musFormat = defs.music.audioFormat;
        } else if (subTab === 3 && defs.sfx) {
            sfxQuality = defs.sfx.qualityPreset; sfxSeconds = defs.sfx.seconds; sfxSteps = defs.sfx.steps;
            sfxCfg = defs.sfx.cfgScale; sfxSigmaShift = defs.sfx.sigmaShift; sfxBatch = defs.sfx.batchSize;
            sfxTrimSilence = defs.sfx.trimSilence; sfxSeed = defs.sfx.seed;
        } else if (subTab === 4 && defs.voice) {
            voiceMode = defs.voice.mode || "design";
            voiceLanguage = defs.voice.language || settings.voiceDefaultLanguage || "Portuguese";
            voiceSampleRate = defs.voice.sampleRate || settings.voiceDefaultSampleRate || 48000;
            voiceXVectorOnly = !!defs.voice.xVectorOnly;
            voiceSeed = -1;
        }
        persistPrefs();
    }

    function fmtMs(ms) {
        var s = Math.max(0, ms / 1000.0);
        return s < 60 ? (s.toFixed(1) + "s") : (Math.floor(s / 60) + "m" + Math.floor(s % 60) + "s");
    }

    function fmtClock(ms) {
        var total = Math.max(0, Math.floor((ms || 0) / 1000));
        var m = Math.floor(total / 60);
        var s = total % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    function currentOutDir() {
        if (subTab === 0) return settings.studioImageOutDir;
        if (subTab === 1) return settings.studioVideoOutDir;
        if (subTab === 2) return settings.studioMusicOutDir;
        if (subTab === 3) return settings.studioSfxOutDir;
        return settings.studioVoiceOutDir;
    }

    function selectSavedVoiceById(vid) {
        root.voiceSelectedId = vid || "";
        for (var i = 0; i < studio.savedVoices.length; ++i) {
            var v = studio.savedVoices[i];
            if (v.id === vid) {
                root.voiceRefText = v.ref_text || "";
                root.voiceRefAudioPath = "";
                if (v.language) root.voiceLanguage = v.language;
                break;
            }
        }
    }

    Component.onCompleted: {
        loadPrefs();
        studio.refreshHistory();
        if (hubClient.activeEngine === "image" || hubClient.activeEngine === "video") {
            studio.refreshCapabilities();
        }
        if (hubClient.activeEngine === "voz" && hubClient.activeHealthy) {
            studio.refreshVoices();
        }
    }

    Connections {
        target: hubClient
        function onStatusChanged() {
            if (hubClient.activeHealthy && (hubClient.activeEngine === "image" || hubClient.activeEngine === "video")) {
                studio.refreshCapabilities();
            }
            if (hubClient.activeHealthy && hubClient.activeEngine === "voz" && root.subTab === 4) {
                studio.refreshVoices();
            }
        }
    }

    Connections {
        target: studio
        function onVoiceSaved(ok, message, voiceId) {
            root.voiceSaveOk = ok;
            root.voiceSaveStatus = message;
            if (ok && voiceId.length > 0) {
                root.voiceSelectedId = voiceId;
                root.voiceSaveName = "";
                root.voiceRefText = studio.lastVoiceText || root.voiceRefText;
                root.voiceRefAudioPath = "";
            }
        }
    }

    // Embedded Video Player (safe across Wayland & software-render)
    MediaPlayer {
        id: videoPlayer
        loops: root.vidLoop ? MediaPlayer.Infinite : 1
        videoOutput: studioVideoOutput
        audioOutput: AudioOutput { id: vidAudioOut; muted: root.vidMuted; volume: vidVolSlider.value }
        source: (root.subTab === 1 && studio.lastVideoPath.length > 0) ? ("file://" + studio.lastVideoPath) : ""
    }

    // Embedded Music Player
    MediaPlayer {
        id: musicPlayer
        audioOutput: AudioOutput { id: musicAudioOut; volume: volSlider.value }
        source: (root.subTab === 2 && studio.lastMusicPath.length > 0) ? ("file://" + studio.lastMusicPath) : ""
    }

    // Embedded SFX Player
    MediaPlayer {
        id: sfxPlayer
        loops: root.sfxLoop ? MediaPlayer.Infinite : 1
        audioOutput: AudioOutput { id: sfxAudioOut; volume: sfxVolSlider.value }
        source: (root.subTab === 3 && studio.lastSfxPath.length > 0) ? ("file://" + studio.lastSfxPath) : ""
    }

    // Embedded Voice Player (Qwen3-TTS)
    MediaPlayer {
        id: voicePlayer
        loops: root.voiceLoop ? MediaPlayer.Infinite : 1
        audioOutput: AudioOutput { id: voiceAudioOut; volume: voiceVolSlider.value }
        source: (root.subTab === 4 && studio.lastVoicePath.length > 0) ? ("file://" + studio.lastVoicePath) : ""
    }

    onSubTabChanged: {
        if (subTab !== 1 && videoPlayer.playbackState === MediaPlayer.PlayingState) videoPlayer.pause();
        if (subTab !== 2 && musicPlayer.playbackState === MediaPlayer.PlayingState) musicPlayer.pause();
        if (subTab !== 3 && sfxPlayer.playbackState === MediaPlayer.PlayingState) sfxPlayer.pause();
        if (subTab !== 4 && voicePlayer.playbackState === MediaPlayer.PlayingState) voicePlayer.pause();
        if (subTab === 4 && hubClient.activeEngine === "voz" && hubClient.activeHealthy) {
            studio.refreshVoices();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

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
                    text: "Imagem, Vídeo, Música, SFX e Voz (Qwen3-TTS) · Uso comercial liberado (RTX 4080 SUPER)"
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
                            { idx: 0, icon: "image",    label: "Imagem" },
                            { idx: 1, icon: "video",    label: "Vídeo" },
                            { idx: 2, icon: "mic",      label: "Música" },
                            { idx: 3, icon: "waveform", label: "Efeitos (SFX)" },
                            { idx: 4, icon: "volume-2", label: "Voz" }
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

        // Assisted Engine Switch Banner (auto-switches on Generate too)
        GlassSurface {
            objectName: "studioEngineBanner"
            visible: !root.engineReady
            variant: "card"
            Layout.fillWidth: true
            implicitHeight: bannerRow.implicitHeight + 14
            radius: Theme.radiusSm

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 7
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4
                    color: hubClient.activeLoading || hubClient.switching ? Theme.warning : Theme.textMuted
                }
                Label {
                    objectName: "studioBannerText"
                    Layout.fillWidth: true
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    text: !hubClient.reachable
                          ? "Hub offline (" + settings.hubUrl + "). Inicie dfdx047-hub.service."
                          : (hubClient.activeLoading || hubClient.switching
                             ? "Carregando motor (" + hubClient.activeLabel + ")..."
                             : "Motor atual: " + hubClient.activeLabel + " · Ao gerar, o app ativa automaticamente "
                               + (root.subTab === 0 ? root.neededProfile : (root.subTab === 1 ? "Wan 2.2 TI2V-5B" : (root.subTab === 2 ? "ACE-Step 1.5 XL (4B)" : (root.subTab === 3 ? "MOSS-SoundEffect v2.0" : "Qwen3-TTS 1.7B")))))
                }
                UiButton {
                    objectName: "studioBannerActivateBtn"
                    compact: true
                    variant: "accentOutline"
                    iconName: "zap"
                    enabled: hubClient.reachable && !hubClient.busy
                    text: root.subTab === 0 ? "Ativar Agora"
                          : (root.subTab === 1 ? "Ativar Vídeo" : (root.subTab === 2 ? "Ativar Música XL" : (root.subTab === 3 ? "Ativar SFX" : "Ativar Voz")))
                    onClicked: hubClient.switchEngine(root.neededEngine, root.neededProfile)
                }
            }
        }

        // Main 2-Column Responsive Workspace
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
                x: 0; y: 0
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
                                    objectName: "imgModeGenerateBtn"
                                    Layout.fillWidth: true; compact: true; text: "Gerar"
                                    variant: root.imgMode === "generate" ? "primary" : "secondary"
                                    onClicked: root.setImgModeSafe("generate")
                                }
                                UiButton {
                                    objectName: "imgModeEditBtn"
                                    Layout.fillWidth: true; compact: true; text: "Editar Thumbnail"
                                    variant: root.imgMode === "edit" ? "primary" : "secondary"
                                    onClicked: root.setImgModeSafe("edit")
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label { text: "Perfil:"; color: Theme.textSecondary; font.pixelSize: 12 }
                                DarkComboBox {
                                    id: imgProfileCombo
                                    objectName: "imgProfileCombo"
                                    Layout.fillWidth: true
                                    model: root.currentImgProfiles
                                    currentIndex: Math.max(0, root.currentImgProfiles.indexOf(root.imgProfile))
                                    onActivated: function(idx) {
                                        root.imgProfile = root.currentImgProfiles[idx];
                                        root.applyImgQuality(root.imgQuality);
                                    }
                                }
                            }

                            // Edit base image DropArea + Native Dolphin/Finder Picker
                            ColumnLayout {
                                visible: root.imgMode === "edit"
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    id: imgDropZone
                                    objectName: "imgEditDropArea"
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: root.imgSourcePath.length > 0 ? 74 : 62
                                    radius: Theme.radiusSm
                                    color: imgDrop.containsDrag ? Theme.accentMuted : Theme.bgCode
                                    border.color: imgDrop.containsDrag ? Theme.accent : Theme.borderSubtle
                                    border.width: 1

                                    DropArea {
                                        id: imgDrop
                                        anchors.fill: parent
                                        onEntered: function(drag) {
                                            drag.accepted = drag.hasUrls && root.isValidDropImage(drag.urls[0]);
                                        }
                                        onDropped: function(drop) {
                                            if (drop.hasUrls && root.isValidDropImage(drop.urls[0])) {
                                                root.imgSourcePath = root.urlToLocalPath(drop.urls[0]);
                                            }
                                        }
                                    }

                                    RowLayout {
                                        anchors.fill: parent; anchors.margins: 8; spacing: 8
                                        Rectangle {
                                            visible: root.imgSourcePath.length > 0
                                            Layout.preferredWidth: 58; Layout.preferredHeight: 54
                                            radius: 6; color: Theme.bgElevated; clip: true
                                            Image {
                                                anchors.fill: parent; fillMode: Image.PreserveAspectCrop
                                                source: root.imgSourcePath.length > 0 ? ("file://" + root.imgSourcePath) : ""
                                                cache: false
                                            }
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true; spacing: 2
                                            Label {
                                                text: root.imgSourcePath.length > 0
                                                      ? nativeDialog.fileNameOf(root.imgSourcePath)
                                                      : "Arraste uma imagem aqui (.png, .jpg, .webp)"
                                                color: root.imgSourcePath.length > 0 ? Theme.textPrimary : Theme.textSecondary
                                                font.pixelSize: 11; font.weight: Font.Medium
                                                elide: Text.ElideMiddle; Layout.fillWidth: true
                                            }
                                            Label {
                                                text: root.imgSourcePath.length > 0 ? "Pronta para edição com FLUX Klein" : "ou escolha pelo seletor nativo"
                                                color: Theme.textMuted; font.pixelSize: 10
                                                elide: Text.ElideRight; Layout.fillWidth: true
                                            }
                                        }
                                        UiButton {
                                            compact: true; text: "Escolher"
                                            onClicked: {
                                                var picked = nativeDialog.openImageFile("Escolher imagem para editar", settings.studioImageOutDir);
                                                if (picked.length > 0) root.imgSourcePath = picked;
                                            }
                                        }
                                        UiButton {
                                            compact: true; text: "Última"
                                            visible: root.imgSourcePath.length === 0 && studio.lastImagePath.length > 0
                                            onClicked: root.imgSourcePath = studio.lastImagePath
                                        }
                                        ToolButton {
                                            visible: root.imgSourcePath.length > 0
                                            Layout.preferredWidth: 24; Layout.preferredHeight: 24
                                            onClicked: root.imgSourcePath = ""
                                            contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textSecondary } }
                                            background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                        }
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
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 124
                                radius: Theme.radiusSm
                                color: Theme.bgCode
                                border.color: imgPromptEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle
                                border.width: 1
                                clip: true

                                Flickable {
                                    id: imgPromptFlick
                                    anchors.fill: parent; anchors.margins: 2
                                    contentWidth: width
                                    contentHeight: Math.max(height, imgPromptEdit.implicitHeight)
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: imgPromptFlick; stepPx: 70 }

                                    TextArea {
                                        id: imgPromptEdit
                                        objectName: "imgPromptField"
                                        width: imgPromptFlick.width - 6
                                        height: Math.max(imgPromptFlick.height, implicitHeight)
                                        placeholderText: "Ex.: cinematic YouTube thumbnail, glowing neon RTX GPU on desk, dramatic rim lighting, sharp 8k..."
                                        placeholderTextColor: Theme.textMuted
                                        text: root.imgPrompt
                                        onTextChanged: root.imgPrompt = text
                                        color: Theme.textPrimary
                                        wrapMode: TextEdit.Wrap
                                        font.pixelSize: 12
                                        background: Item {}
                                    }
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
                                DarkSpinBox { Layout.preferredWidth: 114; from: 256; to: 2048; stepSize: 64; value: root.imgWidth; onValueModified: { root.imgWidth = value; root.persistPrefs(); } }
                                Label { text: "×"; color: Theme.textMuted }
                                DarkSpinBox { Layout.preferredWidth: 114; from: 256; to: 2048; stepSize: 64; value: root.imgHeight; onValueModified: { root.imgHeight = value; root.persistPrefs(); } }
                                Item { Layout.fillWidth: true }
                            }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Variações (Batch):"; color: Theme.textMuted; font.pixelSize: 11 }
                                DarkSpinBox { Layout.preferredWidth: 108; from: 1; to: 4; value: root.imgBatch; onValueModified: { root.imgBatch = value; root.persistPrefs(); } }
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

                                Label { text: "Prompt Negativo:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Flow {
                                    Layout.fillWidth: true; spacing: 5
                                    UiButton { compact: true; variant: "secondary"; text: "Padrão Qualidade"; onClicked: { root.imgNegPrompt = studio.negativePromptPreset("quality"); root.persistPrefs(); } }
                                    UiButton { compact: true; variant: "secondary"; text: "Sem cara de IA 3D"; onClicked: { root.imgNegPrompt = studio.negativePromptPreset("no3d"); root.persistPrefs(); } }
                                    UiButton { compact: true; variant: "ghost"; text: "Limpar"; onClicked: { root.imgNegPrompt = ""; root.persistPrefs(); } }
                                }
                                UiTextField {
                                    Layout.fillWidth: true; placeholderText: "O que evitar na imagem..."
                                    text: root.imgNegPrompt; onEditingFinished: { root.imgNegPrompt = text; root.persistPrefs(); }
                                }

                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 96; from: 1; to: 60; value: root.imgSteps; onValueModified: { root.imgSteps = value; root.persistPrefs(); } }
                                    Label { text: "CFG: " + root.imgCfg.toFixed(1); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider { Layout.fillWidth: true; from: 1.0; to: 12.0; stepSize: 0.5; value: root.imgCfg; onMoved: { root.imgCfg = value; root.persistPrefs(); } }
                                }

                                GridLayout {
                                    Layout.fillWidth: true; columns: 2; columnSpacing: 8; rowSpacing: 4
                                    Label { text: "Sampler (recomendado: euler)"; color: Theme.textMuted; font.pixelSize: 10 }
                                    Label { text: "Scheduler (recomendado: discrete)"; color: Theme.textMuted; font.pixelSize: 10 }
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSamplers
                                        currentIndex: Math.max(0, studio.availableSamplers.indexOf(root.imgSampler))
                                        ToolTip.visible: hovered; ToolTip.text: "Método de amostragem. Padrão recomendado: euler."
                                        onActivated: function(i) { root.imgSampler = studio.availableSamplers[i]; root.persistPrefs(); }
                                    }
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSchedulers
                                        currentIndex: Math.max(0, studio.availableSchedulers.indexOf(root.imgScheduler))
                                        ToolTip.visible: hovered; ToolTip.text: "Escala de ruído por passo. Padrão recomendado: discrete."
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

                            // I2V DropArea + Native Picker
                            Rectangle {
                                visible: root.vidMode === "i2v"
                                objectName: "vidInitDropArea"
                                Layout.fillWidth: true
                                Layout.preferredHeight: root.vidInitPath.length > 0 ? 74 : 62
                                radius: Theme.radiusSm
                                color: vidDrop.containsDrag ? Theme.accentMuted : Theme.bgCode
                                border.color: vidDrop.containsDrag ? Theme.accent : Theme.borderSubtle
                                border.width: 1

                                DropArea {
                                    id: vidDrop
                                    anchors.fill: parent
                                    onEntered: function(drag) { drag.accepted = drag.hasUrls && root.isValidDropImage(drag.urls[0]); }
                                    onDropped: function(drop) {
                                        if (drop.hasUrls && root.isValidDropImage(drop.urls[0])) {
                                            root.vidInitPath = root.urlToLocalPath(drop.urls[0]);
                                        }
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent; anchors.margins: 8; spacing: 8
                                    Rectangle {
                                        visible: root.vidInitPath.length > 0
                                        Layout.preferredWidth: 58; Layout.preferredHeight: 54
                                        radius: 6; color: Theme.bgElevated; clip: true
                                        Image {
                                            anchors.fill: parent; fillMode: Image.PreserveAspectCrop
                                            source: root.vidInitPath.length > 0 ? ("file://" + root.vidInitPath) : ""
                                            cache: false
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true; spacing: 2
                                        Label {
                                            text: root.vidInitPath.length > 0
                                                  ? nativeDialog.fileNameOf(root.vidInitPath)
                                                  : "Arraste a imagem inicial aqui (.png, .jpg, .webp)"
                                            color: root.vidInitPath.length > 0 ? Theme.textPrimary : Theme.textSecondary
                                            font.pixelSize: 11; font.weight: Font.Medium
                                            elide: Text.ElideMiddle; Layout.fillWidth: true
                                        }
                                        Label {
                                            text: "Primeiro frame do vídeo (Wan 2.2 I2V)"
                                            color: Theme.textMuted; font.pixelSize: 10
                                            elide: Text.ElideRight; Layout.fillWidth: true
                                        }
                                    }
                                    UiButton {
                                        compact: true; text: "Escolher"
                                        onClicked: {
                                            var picked = nativeDialog.openImageFile("Escolher imagem inicial (I2V)", settings.studioImageOutDir);
                                            if (picked.length > 0) root.vidInitPath = picked;
                                        }
                                    }
                                    UiButton {
                                        compact: true; text: "Última"
                                        visible: root.vidInitPath.length === 0 && studio.lastImagePath.length > 0
                                        onClicked: root.vidInitPath = studio.lastImagePath
                                    }
                                    ToolButton {
                                        visible: root.vidInitPath.length > 0
                                        Layout.preferredWidth: 24; Layout.preferredHeight: 24
                                        onClicked: root.vidInitPath = ""
                                        contentItem: Item { AppIcon { anchors.centerIn: parent; name: "close"; size: 12; color: Theme.textSecondary } }
                                        background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                    }
                                }
                            }

                            Label { text: "Prompt do Vídeo:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 124
                                radius: Theme.radiusSm; color: Theme.bgCode
                                border.color: vidPromptEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                clip: true

                                Flickable {
                                    id: vidPromptFlick
                                    anchors.fill: parent; anchors.margins: 2
                                    contentWidth: width; contentHeight: Math.max(height, vidPromptEdit.implicitHeight)
                                    clip: true; boundsBehavior: Flickable.StopAtBounds
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: vidPromptFlick; stepPx: 70 }

                                    TextArea {
                                        id: vidPromptEdit
                                        width: vidPromptFlick.width - 6
                                        height: Math.max(vidPromptFlick.height, implicitHeight)
                                        placeholderText: "Ex.: slow camera push toward a glowing futuristic PC workstation, volumetric neon light, smooth motion..."
                                        placeholderTextColor: Theme.textMuted
                                        text: root.vidPrompt; onTextChanged: root.vidPrompt = text
                                        color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                        background: Item {}
                                    }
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
                                DarkSpinBox { Layout.preferredWidth: 92; from: 8; to: 24; value: root.vidFps; onValueModified: { root.vidFps = value; root.persistPrefs(); } }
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
                                Label { text: "Prompt Negativo:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Flow {
                                    Layout.fillWidth: true; spacing: 5
                                    UiButton { compact: true; variant: "secondary"; text: "Padrão Qualidade"; onClicked: { root.vidNegPrompt = studio.negativePromptPreset("quality"); root.persistPrefs(); } }
                                    UiButton { compact: true; variant: "secondary"; text: "Sem cara de IA 3D"; onClicked: { root.vidNegPrompt = studio.negativePromptPreset("no3d"); root.persistPrefs(); } }
                                    UiButton { compact: true; variant: "ghost"; text: "Limpar"; onClicked: { root.vidNegPrompt = ""; root.persistPrefs(); } }
                                }
                                UiTextField {
                                    Layout.fillWidth: true; placeholderText: "O que evitar no vídeo..."
                                    text: root.vidNegPrompt; onEditingFinished: { root.vidNegPrompt = text; root.persistPrefs(); }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 88; from: 6; to: 40; value: root.vidSteps; onValueModified: { root.vidSteps = value; root.persistPrefs(); } }
                                    Label { text: "CFG:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 84; from: 1; to: 12; value: Math.round(root.vidCfg); onValueModified: { root.vidCfg = value; root.persistPrefs(); } }
                                    Label { text: "Flow:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 84; from: 1; to: 12; value: Math.round(root.vidFlowShift); onValueModified: { root.vidFlowShift = value; root.persistPrefs(); } }
                                }
                                GridLayout {
                                    Layout.fillWidth: true; columns: 2; columnSpacing: 8; rowSpacing: 4
                                    Label { text: "Sampler (recomendado: euler)"; color: Theme.textMuted; font.pixelSize: 10 }
                                    Label { text: "Scheduler (recomendado: discrete)"; color: Theme.textMuted; font.pixelSize: 10 }
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSamplers
                                        currentIndex: Math.max(0, studio.availableSamplers.indexOf(root.vidSampler))
                                        ToolTip.visible: hovered; ToolTip.text: "Método de amostragem. Padrão recomendado: euler."
                                        onActivated: function(i) { root.vidSampler = studio.availableSamplers[i]; root.persistPrefs(); }
                                    }
                                    DarkComboBox {
                                        Layout.fillWidth: true; model: studio.availableSchedulers
                                        currentIndex: Math.max(0, studio.availableSchedulers.indexOf(root.vidScheduler))
                                        ToolTip.visible: hovered; ToolTip.text: "Escala de ruído. Padrão recomendado: discrete."
                                        onActivated: function(i) { root.vidScheduler = studio.availableSchedulers[i]; root.persistPrefs(); }
                                    }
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

                        // ===================== TAB 2: MÚSICA (100% Instrumental · ACE-Step 1.5 XL 4B) =====================
                        ColumnLayout {
                            visible: root.subTab === 2
                            Layout.fillWidth: true
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    radius: Theme.radiusXs; color: Theme.accentMuted; border.color: Theme.accentBorder; border.width: 1
                                    implicitHeight: 24; implicitWidth: xlBadgeLbl.implicitWidth + 14
                                    Label {
                                        id: xlBadgeLbl
                                        anchors.centerIn: parent
                                        text: "ACE-Step 1.5 XL (4B) · 100% Instrumental p/ YouTube"
                                        color: Theme.accentText; font.pixelSize: 11; font.weight: Font.DemiBold
                                    }
                                }
                                Item { Layout.fillWidth: true }
                            }

                            Label { text: "Estilos rápidos:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Flow {
                                Layout.fillWidth: true; spacing: 5
                                Repeater {
                                    model: studio.musicStyleChips()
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

                            Label { text: "Descrição / Clima Instrumental:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 116
                                radius: Theme.radiusSm; color: Theme.bgCode
                                border.color: musPromptEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                clip: true

                                Flickable {
                                    id: musPromptFlick
                                    anchors.fill: parent; anchors.margins: 2
                                    contentWidth: width; contentHeight: Math.max(height, musPromptEdit.implicitHeight)
                                    clip: true; boundsBehavior: Flickable.StopAtBounds
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: musPromptFlick; stepPx: 70 }

                                    TextArea {
                                        id: musPromptEdit
                                        width: musPromptFlick.width - 6
                                        height: Math.max(musPromptFlick.height, implicitHeight)
                                        placeholderText: "Ex.: energetic synthwave & house gaming background music, punchy bassline, atmospheric pads, crisp drums..."
                                        placeholderTextColor: Theme.textMuted
                                        text: root.musPrompt; onTextChanged: root.musPrompt = text
                                        color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                        background: Item {}
                                    }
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
                                DarkSpinBox { Layout.preferredWidth: 100; from: 0; to: 180; value: root.musBpm; onValueModified: { root.musBpm = value; root.persistPrefs(); } }
                                Label { text: "Tom / Escala:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkComboBox {
                                    Layout.fillWidth: true
                                    model: ["Auto", "C Major", "A Minor", "D Minor", "E Minor", "G Major", "F# Minor"]
                                    currentIndex: Math.max(0, model.indexOf(root.musKeyScale))
                                    ToolTip.visible: hovered
                                    ToolTip.text: "Define a harmonia e o clima dos instrumentos (deixe Auto para o modelo escolher)."
                                    onActivated: function(i) { root.musKeyScale = model[i]; root.persistPrefs(); }
                                }
                            }
                            Label {
                                text: "Tom / Escala guia a harmonia e o clima dos instrumentos (Auto escolhe automaticamente)."
                                color: Theme.textMuted; font.pixelSize: 10; wrapMode: Text.Wrap; Layout.fillWidth: true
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
                                    DarkSpinBox { Layout.preferredWidth: 92; from: 4; to: 64; value: root.musSteps; onValueModified: { root.musSteps = value; root.persistPrefs(); } }
                                    Label { text: "Batch:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 84; from: 1; to: 2; value: root.musBatch; onValueModified: { root.musBatch = value; root.persistPrefs(); } }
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

                        // ===================== TAB 3: EFEITOS (SFX) · MOSS-SoundEffect v2.0 =====================
                        ColumnLayout {
                            visible: root.subTab === 3
                            Layout.fillWidth: true
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    radius: Theme.radiusXs; color: Theme.accentMuted; border.color: Theme.accentBorder; border.width: 1
                                    implicitHeight: 24; implicitWidth: sfxBadgeLbl.implicitWidth + 14
                                    Label {
                                        id: sfxBadgeLbl
                                        anchors.centerIn: parent
                                        text: "MOSS-SoundEffect v2.0 · WAV 48 kHz / 24-bit p/ DaVinci Resolve"
                                        color: Theme.accentText; font.pixelSize: 11; font.weight: Font.DemiBold
                                    }
                                }
                                Item { Layout.fillWidth: true }
                            }

                            Label { text: "Categorias rápidas (1 clique sugere base em inglês):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Flow {
                                Layout.fillWidth: true; spacing: 5
                                Repeater {
                                    model: studio.sfxCategoryChips()
                                    delegate: UiButton {
                                        compact: true; variant: "secondary"; text: modelData.label
                                        onClicked: {
                                            root.sfxPrompt = modelData.prompt;
                                            if (modelData.seconds !== undefined) {
                                                root.sfxSeconds = modelData.seconds;
                                            }
                                            root.persistPrefs();
                                        }
                                    }
                                }
                            }

                            Label { text: "Descrição do Efeito Sonoro (inglês recomendado):"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 116
                                radius: Theme.radiusSm; color: Theme.bgCode
                                border.color: sfxPromptEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                clip: true

                                Flickable {
                                    id: sfxPromptFlick
                                    anchors.fill: parent; anchors.margins: 2
                                    contentWidth: width; contentHeight: Math.max(height, sfxPromptEdit.implicitHeight)
                                    clip: true; boundsBehavior: Flickable.StopAtBounds
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: sfxPromptFlick; stepPx: 70 }

                                    TextArea {
                                        id: sfxPromptEdit
                                        objectName: "sfxPromptField"
                                        width: sfxPromptFlick.width - 6
                                        height: Math.max(sfxPromptFlick.height, implicitHeight)
                                        placeholderText: "Ex.: cinematic fast deep whoosh transition sound effect, clean studio foley..."
                                        placeholderTextColor: Theme.textMuted
                                        text: root.sfxPrompt; onTextChanged: root.sfxPrompt = text
                                        color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                        background: Item {}
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Duração: " + root.sfxSeconds.toFixed(1) + "s"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Slider {
                                    Layout.fillWidth: true; from: 1.0; to: 30.0; stepSize: 0.5
                                    value: root.sfxSeconds
                                    onMoved: { root.sfxSeconds = Math.round(value * 2) / 2.0; root.persistPrefs(); }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true; spacing: 6
                                Repeater {
                                    model: [1.5, 3.0, 5.0, 10.0, 20.0, 30.0]
                                    delegate: UiButton {
                                        compact: true
                                        text: (modelData % 1 === 0 ? String(modelData) : modelData.toFixed(1)) + "s"
                                        variant: Math.abs(root.sfxSeconds - modelData) < 0.05 ? "accentOutline" : "secondary"
                                        onClicked: { root.sfxSeconds = modelData; root.persistPrefs(); }
                                    }
                                }
                            }

                            Label { text: "Preset de Qualidade:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton { Layout.fillWidth: true; compact: true; text: "Rápido (30)"; variant: root.sfxQuality === "fast" ? "accentOutline" : "secondary"; onClicked: root.applySfxQuality("fast") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Equilibrado (50)"; variant: root.sfxQuality === "balanced" ? "accentOutline" : "secondary"; onClicked: root.applySfxQuality("balanced") }
                                UiButton { Layout.fillWidth: true; compact: true; text: "Alta Qualidade (100)"; variant: root.sfxQuality === "high" ? "accentOutline" : "secondary"; onClicked: root.applySfxQuality("high") }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 10
                                Label { text: "Variações (Batch):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkSpinBox {
                                    objectName: "sfxBatchSpin"
                                    Layout.preferredWidth: 100; from: 1; to: 4; value: root.sfxBatch
                                    onValueModified: { root.sfxBatch = value; root.persistPrefs(); }
                                }
                                UiCheckBox {
                                    objectName: "sfxTrimSilenceBox"
                                    Layout.fillWidth: true
                                    text: "Aparar silêncio nas pontas"
                                    checked: root.sfxTrimSilence
                                    onToggled: { root.sfxTrimSilence = checked; root.persistPrefs(); }
                                }
                            }

                            UiButton {
                                objectName: "sfxAdvancedToggle"
                                Layout.fillWidth: true; compact: true; variant: "ghost"
                                iconName: root.sfxAdvOpen ? "chevron-down" : "chevron-right"
                                text: "Ajustes Avançados"
                                onClicked: root.sfxAdvOpen = !root.sfxAdvOpen
                            }
                            ColumnLayout {
                                visible: root.sfxAdvOpen
                                Layout.fillWidth: true; spacing: 8
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Steps:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    DarkSpinBox { Layout.preferredWidth: 94; from: 20; to: 100; stepSize: 5; value: root.sfxSteps; onValueModified: { root.sfxSteps = value; root.persistPrefs(); } }
                                    Label { text: "CFG: " + root.sfxCfg.toFixed(1); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider { Layout.fillWidth: true; from: 1.0; to: 12.0; stepSize: 0.5; value: root.sfxCfg; onMoved: { root.sfxCfg = Math.round(value * 2) / 2.0; root.persistPrefs(); } }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 8
                                    Label { text: "Sigma Shift: " + root.sfxSigmaShift.toFixed(1); color: Theme.textSecondary; font.pixelSize: 11 }
                                    Slider { Layout.fillWidth: true; from: 1.0; to: 12.0; stepSize: 0.5; value: root.sfxSigmaShift; onMoved: { root.sfxSigmaShift = Math.round(value * 2) / 2.0; root.persistPrefs(); } }
                                    Label { text: "Seed (-1 aleat.):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    UiTextField {
                                        Layout.preferredWidth: 88; text: String(root.sfxSeed)
                                        onEditingFinished: { var v = parseInt(text); root.sfxSeed = isNaN(v) ? -1 : v; root.persistPrefs(); }
                                    }
                                }
                            }
                        }

                        // ==================== TAB 4: VOZ (QWEN3-TTS 1.7B) ====================
                        ColumnLayout {
                            objectName: "studioVoiceControls"
                            visible: root.subTab === 4
                            Layout.fillWidth: true
                            spacing: 10

                            // Mode Switcher: Criar Voz (VoiceDesign) vs Clonar Voz (Base)
                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                UiButton {
                                    objectName: "voiceModeDesignBtn"
                                    Layout.fillWidth: true; compact: true; iconName: "sparkles"
                                    text: "Criar Voz (VoiceDesign)"
                                    variant: root.voiceMode === "design" ? "primary" : "secondary"
                                    onClicked: { root.voiceMode = "design"; root.persistPrefs(); }
                                }
                                UiButton {
                                    objectName: "voiceModeCloneBtn"
                                    Layout.fillWidth: true; compact: true; iconName: "copy"
                                    text: "Clonar Voz (Base)"
                                    variant: root.voiceMode === "clone" ? "primary" : "secondary"
                                    onClicked: {
                                        root.voiceMode = "clone";
                                        root.persistPrefs();
                                        if (hubClient.activeEngine === "voz" && hubClient.activeHealthy) {
                                            studio.refreshVoices();
                                        }
                                    }
                                }
                            }

                            // ---- VOICE DESIGN CONTROLS ----
                            ColumnLayout {
                                objectName: "voiceDesignPanel"
                                visible: root.voiceMode === "design"
                                Layout.fillWidth: true; spacing: 8

                                Label { text: "Presets rápidos de voz:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                Flow {
                                    Layout.fillWidth: true; spacing: 6
                                    Repeater {
                                        model: studio.voiceDesignPresets()
                                        delegate: UiButton {
                                            compact: true; variant: "secondary"; text: modelData.label
                                            onClicked: {
                                                root.voiceInstruct = modelData.instruct;
                                                if (root.voiceText.trim().length === 0) {
                                                    root.voiceText = modelData.sampleText;
                                                }
                                            }
                                        }
                                    }
                                }

                                Label { text: "Descrição da Voz (timbre, idade, gênero, ritmo, emoção):"; color: Theme.textSecondary; font.pixelSize: 12 }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 82
                                    radius: Theme.radiusSm; color: Theme.bgCode
                                    border.color: voiceInstructEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                    clip: true

                                    Flickable {
                                        id: voiceInstructFlick
                                        anchors.fill: parent; anchors.margins: 2
                                        contentWidth: width; contentHeight: Math.max(height, voiceInstructEdit.implicitHeight)
                                        clip: true; boundsBehavior: Flickable.StopAtBounds
                                        ScrollBar.vertical: StyledScrollBar {}
                                        SmoothWheelHandler { flickable: voiceInstructFlick; stepPx: 70 }

                                        TextArea {
                                            id: voiceInstructEdit
                                            objectName: "voiceInstructField"
                                            width: voiceInstructFlick.width - 6
                                            height: Math.max(voiceInstructFlick.height, implicitHeight)
                                            placeholderText: "Ex.: Voz masculina grave e envolvente em português brasileiro, dicção clara, ritmo energético de narrador de YouTube..."
                                            placeholderTextColor: Theme.textMuted
                                            text: root.voiceInstruct; onTextChanged: root.voiceInstruct = text
                                            color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                            background: Item {}
                                        }
                                    }
                                }
                            }

                            // ---- VOICE CLONE CONTROLS ----
                            ColumnLayout {
                                objectName: "voiceClonePanel"
                                visible: root.voiceMode === "clone"
                                Layout.fillWidth: true; spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Label { text: "Personagem / Voz salvo (" + studio.savedVoices.length + "):"; color: Theme.textSecondary; font.pixelSize: 12; Layout.fillWidth: true }
                                    UiButton {
                                        compact: true; variant: "ghost"; iconName: "refresh"; text: "Atualizar"
                                        onClicked: studio.refreshVoices()
                                    }
                                    UiButton {
                                        objectName: "voiceImportAudioBtn"
                                        compact: true; variant: "secondary"; iconName: "upload"; text: "Importar áudio..."
                                        onClicked: {
                                            var f = nativeDialog.openAudioFile("Importar áudio de referência (.wav/.mp3)", settings.studioVoiceOutDir);
                                            if (f.length > 0) {
                                                root.voiceRefAudioPath = f;
                                                root.voiceSelectedId = "";
                                            }
                                        }
                                    }
                                }

                                Flow {
                                    visible: studio.savedVoices.length > 0
                                    Layout.fillWidth: true; spacing: 6
                                    Repeater {
                                        model: studio.savedVoices
                                        delegate: UiButton {
                                            compact: true
                                            iconName: "volume-2"
                                            variant: root.voiceSelectedId === modelData.id ? "accentOutline" : "secondary"
                                            text: modelData.name + " (" + Number(modelData.duration_s || 0).toFixed(1) + "s)"
                                            onClicked: root.selectSavedVoiceById(modelData.id)
                                        }
                                    }
                                }

                                Label {
                                    visible: studio.savedVoices.length === 0 && root.voiceRefAudioPath.length === 0
                                    text: "Nenhum personagem salvo ainda. Crie uma voz em \"Criar Voz\" e clique em \"Salvar como Personagem\" ou importe um áudio de referência (>= 3s)."
                                    color: Theme.textMuted; font.pixelSize: 11; wrapMode: Text.Wrap
                                    Layout.fillWidth: true
                                }

                                Rectangle {
                                    visible: root.voiceRefAudioPath.length > 0
                                    Layout.fillWidth: true
                                    implicitHeight: refAudioRow.implicitHeight + 10
                                    radius: Theme.radiusXs; color: Theme.bgCode
                                    border.color: Theme.accentBorder; border.width: 1
                                    RowLayout {
                                        id: refAudioRow
                                        anchors.fill: parent; anchors.margins: 5; spacing: 6
                                        AppIcon { name: "paperclip"; size: 12; color: Theme.accentText }
                                        Label {
                                            Layout.fillWidth: true
                                            text: "Áudio importado: " + nativeDialog.fileNameOf(root.voiceRefAudioPath)
                                            color: Theme.textPrimary; font.pixelSize: 11; elide: Text.ElideMiddle
                                        }
                                        UiButton {
                                            compact: true; variant: "ghost"; text: "Limpar"
                                            onClicked: root.voiceRefAudioPath = ""
                                        }
                                    }
                                }

                                UiCheckBox {
                                    objectName: "voiceXVectorOnlyBox"
                                    Layout.fillWidth: true
                                    text: "Modo rápido só embedding (dispensa transcrição ref_text)"
                                    checked: root.voiceXVectorOnly
                                    onToggled: { root.voiceXVectorOnly = checked; root.persistPrefs(); }
                                }

                                ColumnLayout {
                                    visible: !root.voiceXVectorOnly
                                    Layout.fillWidth: true; spacing: 4
                                    Label { text: "Transcrição do áudio de referência (ref_text — melhora fidelidade):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                    UiTextField {
                                        objectName: "voiceRefTextField"
                                        Layout.fillWidth: true
                                        placeholderText: "Texto exato falado no áudio de referência (preenchido automaticamente ao salvar personagem)..."
                                        text: root.voiceRefText
                                        onTextChanged: root.voiceRefText = text
                                    }
                                }
                            }

                            // ---- SHARED SPEECH TEXT ----
                            Label { text: "Texto da Fala:"; color: Theme.textSecondary; font.pixelSize: 12 }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 112
                                radius: Theme.radiusSm; color: Theme.bgCode
                                border.color: voiceTextEdit.activeFocus ? Theme.accentBorder : Theme.borderSubtle; border.width: 1
                                clip: true

                                Flickable {
                                    id: voiceTextFlick
                                    anchors.fill: parent; anchors.margins: 2
                                    contentWidth: width; contentHeight: Math.max(height, voiceTextEdit.implicitHeight)
                                    clip: true; boundsBehavior: Flickable.StopAtBounds
                                    ScrollBar.vertical: StyledScrollBar {}
                                    SmoothWheelHandler { flickable: voiceTextFlick; stepPx: 70 }

                                    TextArea {
                                        id: voiceTextEdit
                                        objectName: "voiceTextField"
                                        width: voiceTextFlick.width - 6
                                        height: Math.max(voiceTextFlick.height, implicitHeight)
                                        placeholderText: "Digite a fala que o personagem vai narrar em Português (textos longos são divididos automaticamente por sentença)..."
                                        placeholderTextColor: Theme.textMuted
                                        text: root.voiceText; onTextChanged: root.voiceText = text
                                        color: Theme.textPrimary; wrapMode: TextEdit.Wrap; font.pixelSize: 12
                                        background: Item {}
                                    }
                                }
                            }

                            // Language + Sample Rate row
                            RowLayout {
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Idioma:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                DarkComboBox {
                                    objectName: "voiceLangCombo"
                                    Layout.preferredWidth: 140
                                    model: studio.voiceLanguages()
                                    currentIndex: Math.max(0, model.indexOf(root.voiceLanguage))
                                    onActivated: { root.voiceLanguage = currentText; root.persistPrefs(); }
                                }
                                Label { text: "Saída:"; color: Theme.textSecondary; font.pixelSize: 11 }
                                UiButton {
                                    Layout.fillWidth: true; compact: true; text: "48 kHz (DaVinci)"
                                    variant: root.voiceSampleRate >= 44100 ? "accentOutline" : "secondary"
                                    onClicked: { root.voiceSampleRate = 48000; root.persistPrefs(); }
                                }
                                UiButton {
                                    Layout.fillWidth: true; compact: true; text: "24 kHz"
                                    variant: root.voiceSampleRate < 44100 ? "accentOutline" : "secondary"
                                    onClicked: { root.voiceSampleRate = 24000; root.persistPrefs(); }
                                }
                            }

                            UiButton {
                                objectName: "voiceAdvancedToggle"
                                Layout.fillWidth: true; compact: true; variant: "ghost"
                                iconName: root.voiceAdvOpen ? "chevron-down" : "chevron-right"
                                text: "Ajustes Avançados"
                                onClicked: root.voiceAdvOpen = !root.voiceAdvOpen
                            }
                            RowLayout {
                                visible: root.voiceAdvOpen
                                Layout.fillWidth: true; spacing: 8
                                Label { text: "Seed (-1 aleatório):"; color: Theme.textSecondary; font.pixelSize: 11 }
                                UiTextField {
                                    Layout.preferredWidth: 110; text: String(root.voiceSeed)
                                    onEditingFinished: { var v = parseInt(text); root.voiceSeed = isNaN(v) ? -1 : v; root.persistPrefs(); }
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }

                        // Output Folder Selector Strip (shared cleanly across all 4 tabs)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: outDirRow.implicitHeight + 10
                            radius: Theme.radiusXs
                            color: Theme.bgCode
                            border.color: Theme.borderSubtle; border.width: 1

                            RowLayout {
                                id: outDirRow
                                anchors.fill: parent; anchors.margins: 5; spacing: 6
                                AppIcon { name: "folder"; size: 12; color: Theme.textMuted }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Saída: " + root.currentOutDir()
                                    color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
                                    elide: Text.ElideMiddle
                                }
                                UiButton {
                                    compact: true; variant: "ghost"; text: "Trocar Pasta"
                                    onClicked: {
                                        var d = nativeDialog.selectFolder("Escolher pasta de saída", root.currentOutDir());
                                        if (d.length > 0) {
                                            if (root.subTab === 0) settings.studioImageOutDir = d;
                                            else if (root.subTab === 1) settings.studioVideoOutDir = d;
                                            else if (root.subTab === 2) settings.studioMusicOutDir = d;
                                            else if (root.subTab === 3) settings.studioSfxOutDir = d;
                                            else settings.studioVoiceOutDir = d;
                                        }
                                    }
                                }
                                ToolButton {
                                    Layout.preferredWidth: 22; Layout.preferredHeight: 22
                                    ToolTip.visible: hovered; ToolTip.text: "Restaurar pasta padrão"
                                    onClicked: settings.resetStudioOutDir(root.subTab === 0 ? "image" : (root.subTab === 1 ? "video" : (root.subTab === 2 ? "music" : (root.subTab === 3 ? "sfx" : "voz"))))
                                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "rotate-ccw"; size: 11; color: Theme.textMuted } }
                                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.bgHover : "transparent" }
                                }
                            }
                        }

                        // Action Footer Row
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8; Layout.topMargin: 2
                            UiButton {
                                compact: true; variant: "ghost"; iconName: "rotate-ccw"
                                text: "Restaurar Padrão"
                                onClicked: root.resetCurrentTab()
                            }
                            Item { Layout.fillWidth: true }
                            UiButton {
                                objectName: "studioCancelBtn"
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
                                      : (root.subTab === 1 ? "Gerar Vídeo" : (root.subTab === 2 ? "Gerar Música" : (root.subTab === 3 ? "Gerar SFX" : (root.voiceMode === "clone" ? "Clonar Fala" : "Criar Voz"))))
                                onClicked: {
                                    root.persistPrefs();
                                    if (root.subTab === 0) {
                                        studio.generateImage({
                                            mode: root.imgMode, profile: root.neededProfile,
                                            prompt: root.imgPrompt, negativePrompt: root.imgNegPrompt,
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
                                            flowShift: root.vidFlowShift, sampler: root.vidSampler, scheduler: root.vidScheduler,
                                            seed: root.vidSeed, outputFormat: root.vidFormat,
                                            initImagePath: root.vidInitPath
                                        });
                                    } else if (root.subTab === 2) {
                                        studio.generateMusic({
                                            prompt: root.musPrompt, duration: root.musDuration,
                                            bpm: root.musBpm, keyScale: root.musKeyScale, batchSize: root.musBatch,
                                            steps: root.musSteps, guidanceScale: root.musGuidance,
                                            temperature: root.musTemp, seed: root.musSeed, audioFormat: root.musFormat
                                        });
                                    } else if (root.subTab === 3) {
                                        studio.generateSfx({
                                            prompt: root.sfxPrompt, seconds: root.sfxSeconds,
                                            steps: root.sfxSteps, cfgScale: root.sfxCfg,
                                            sigmaShift: root.sfxSigmaShift, batchSize: root.sfxBatch,
                                            trimSilence: root.sfxTrimSilence, seed: root.sfxSeed
                                        });
                                    } else if (root.voiceMode === "clone") {
                                        studio.generateVoiceClone({
                                            text: root.voiceText,
                                            voiceId: root.voiceSelectedId,
                                            refAudioPath: root.voiceRefAudioPath,
                                            refText: root.voiceRefText,
                                            xVectorOnlyMode: root.voiceXVectorOnly,
                                            language: root.voiceLanguage,
                                            sampleRate: root.voiceSampleRate,
                                            seed: root.voiceSeed
                                        });
                                    } else {
                                        studio.generateVoiceDesign({
                                            text: root.voiceText,
                                            instruct: root.voiceInstruct,
                                            language: root.voiceLanguage,
                                            sampleRate: root.voiceSampleRate,
                                            seed: root.voiceSeed
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // RIGHT COLUMN: Preview / Embedded Video & Music Player + Progress + History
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

                    // Preview / Player Canvas
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 200
                        radius: Theme.radiusMd
                        color: Theme.bgCode
                        border.color: Theme.borderSubtle
                        border.width: 1
                        clip: true

                        // TAB 0: Image Preview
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

                        // TAB 1: Embedded Native Video Player
                        ColumnLayout {
                            visible: root.subTab === 1
                            anchors.fill: parent; anchors.margins: 8; spacing: 8

                            Item {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                clip: true
                                VideoOutput {
                                    id: studioVideoOutput
                                    objectName: "studioVideoOutput"
                                    anchors.fill: parent
                                    fillMode: VideoOutput.PreserveAspectFit
                                    visible: studio.lastVideoPath.length > 0
                                }
                                ColumnLayout {
                                    visible: studio.lastVideoPath.length === 0
                                    anchors.centerIn: parent; spacing: 6
                                    AppIcon { Layout.alignment: Qt.AlignHCenter; name: "video"; size: 32; color: Theme.textMuted }
                                    Label { Layout.alignment: Qt.AlignHCenter; text: "Seus clipes Wan 2.2 TI2V-5B aparecerão aqui"; color: Theme.textMuted; font.pixelSize: 12 }
                                }
                            }

                            // Video Player Controls Bar
                            RowLayout {
                                objectName: "studioVideoControls"
                                visible: studio.lastVideoPath.length > 0
                                Layout.fillWidth: true; spacing: 6
                                UiButton {
                                    compact: true; variant: "primary"
                                    iconName: videoPlayer.playbackState === MediaPlayer.PlayingState ? "stop" : "play"
                                    text: videoPlayer.playbackState === MediaPlayer.PlayingState ? "Pausar" : "Play"
                                    onClicked: {
                                        if (videoPlayer.playbackState === MediaPlayer.PlayingState) videoPlayer.pause();
                                        else videoPlayer.play();
                                    }
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    from: 0; to: Math.max(1, videoPlayer.duration)
                                    value: videoPlayer.position
                                    onMoved: videoPlayer.position = value
                                }
                                Label {
                                    text: root.fmtClock(videoPlayer.position) + "/" + root.fmtClock(videoPlayer.duration)
                                    color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
                                }
                                UiButton {
                                    compact: true; text: "Loop"
                                    variant: root.vidLoop ? "accentOutline" : "ghost"
                                    onClicked: root.vidLoop = !root.vidLoop
                                }
                                UiButton {
                                    compact: true; text: root.vidMuted ? "Mudo" : "Som"
                                    variant: root.vidMuted ? "secondary" : "ghost"
                                    onClicked: root.vidMuted = !root.vidMuted
                                }
                                Slider { id: vidVolSlider; Layout.preferredWidth: 56; from: 0; to: 1; value: 0.85 }
                            }
                        }

                        // TAB 2: Music Player
                        ColumnLayout {
                            visible: root.subTab === 2
                            anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 24; spacing: 12

                            AppIcon { Layout.alignment: Qt.AlignHCenter; name: "sparkles"; size: 32; color: studio.lastMusicPath.length > 0 ? Theme.accentText : Theme.textMuted }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: studio.lastMusicPath.length > 0
                                      ? nativeDialog.fileNameOf(studio.lastMusicPath)
                                      : "Suas trilhas instrumentais ACE-Step XL aparecerão aqui"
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
                                Label {
                                    text: root.fmtClock(musicPlayer.position) + "/" + root.fmtClock(musicPlayer.duration)
                                    color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
                                }
                                Slider { id: volSlider; Layout.preferredWidth: 64; from: 0; to: 1; value: 0.85 }
                            }
                            Label {
                                visible: root.musExportStatus.length > 0
                                Layout.alignment: Qt.AlignHCenter
                                text: root.musExportStatus
                                color: Theme.success; font.pixelSize: 11
                            }
                        }

                        // TAB 3: SFX Player + Batch Variations
                        ColumnLayout {
                            objectName: "studioSfxPlayerPanel"
                            visible: root.subTab === 3
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 12

                            Item { Layout.fillHeight: true }

                            AppIcon {
                                Layout.alignment: Qt.AlignHCenter
                                name: "waveform"
                                size: 34
                                color: studio.lastSfxPath.length > 0 ? Theme.accentText : Theme.textMuted
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideMiddle
                                text: studio.lastSfxPath.length > 0
                                      ? nativeDialog.fileNameOf(studio.lastSfxPath)
                                      : "Seus efeitos sonoros MOSS v2.0 (48 kHz / 24-bit) aparecerão aqui"
                                color: Theme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold
                            }
                            Label {
                                visible: studio.lastSfxPath.length > 0
                                Layout.alignment: Qt.AlignHCenter
                                text: "WAV 48 kHz · 24-bit PCM · Pronto p/ DaVinci Resolve"
                                color: Theme.textMuted; font.pixelSize: 11
                            }

                            RowLayout {
                                visible: studio.lastSfxPath.length > 0
                                Layout.fillWidth: true; spacing: 8
                                UiButton {
                                    compact: true; variant: "primary"
                                    iconName: sfxPlayer.playbackState === MediaPlayer.PlayingState ? "stop" : "play"
                                    text: sfxPlayer.playbackState === MediaPlayer.PlayingState ? "Pausar" : "Play"
                                    onClicked: {
                                        if (sfxPlayer.playbackState === MediaPlayer.PlayingState) sfxPlayer.pause();
                                        else sfxPlayer.play();
                                    }
                                }
                                Slider {
                                    Layout.fillWidth: true
                                    from: 0; to: Math.max(1, sfxPlayer.duration)
                                    value: sfxPlayer.position
                                    onMoved: sfxPlayer.position = value
                                }
                                Label {
                                    text: root.fmtClock(sfxPlayer.position) + "/" + root.fmtClock(sfxPlayer.duration)
                                    color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
                                }
                                UiButton {
                                    compact: true; text: "Loop"
                                    variant: root.sfxLoop ? "accentOutline" : "ghost"
                                    onClicked: root.sfxLoop = !root.sfxLoop
                                }
                                Slider { id: sfxVolSlider; Layout.preferredWidth: 58; from: 0; to: 1; value: 0.90 }
                            }

                            // Batch Variations Strip (1-click audition)
                            ColumnLayout {
                                visible: studio.lastSfxBatch.length > 1
                                Layout.fillWidth: true; spacing: 6
                                Label {
                                    text: "Variações deste lote (" + studio.lastSfxBatch.length + "):"
                                    color: Theme.textSecondary; font.pixelSize: 11; font.weight: Font.Medium
                                }
                                Flow {
                                    Layout.fillWidth: true; spacing: 6
                                    Repeater {
                                        model: studio.lastSfxBatch
                                        delegate: UiButton {
                                            compact: true
                                            iconName: "play"
                                            variant: studio.lastSfxPath === modelData.path ? "accentOutline" : "secondary"
                                            text: "Var " + modelData.index + " · " + Number(modelData.durationS || 0).toFixed(1) + "s"
                                            onClicked: {
                                                studio.selectSfxFile(modelData.path);
                                                sfxPlayer.source = modelData.url;
                                                sfxPlayer.play();
                                            }
                                        }
                                    }
                                }
                            }

                            Item { Layout.fillHeight: true }
                        }

                        // TAB 4: Voice Player + 1-Click Save Character + Character Library
                        Flickable {
                            id: voiceRightFlick
                            objectName: "studioVoicePlayerPanel"
                            visible: root.subTab === 4
                            anchors.fill: parent
                            anchors.margins: 14
                            contentWidth: width
                            contentHeight: voiceRightCol.implicitHeight
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: StyledScrollBar {}
                            SmoothWheelHandler { flickable: voiceRightFlick; stepPx: 90 }

                            ColumnLayout {
                                id: voiceRightCol
                                width: voiceRightFlick.width - 6
                                spacing: 10

                                AppIcon {
                                    Layout.alignment: Qt.AlignHCenter
                                    name: "volume-2"
                                    size: 32
                                    color: studio.lastVoicePath.length > 0 ? Theme.accentText : Theme.textMuted
                                }
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideMiddle
                                    text: studio.lastVoicePath.length > 0
                                          ? nativeDialog.fileNameOf(studio.lastVoicePath)
                                          : "Suas narrações e vozes Qwen3-TTS (24/48 kHz WAV) aparecerão aqui"
                                    color: Theme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold
                                }
                                Label {
                                    visible: studio.lastVoicePath.length > 0
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "Qwen3-TTS 1.7B · WAV 24-bit PCM · Pronto p/ DaVinci Resolve"
                                    color: Theme.textMuted; font.pixelSize: 11
                                }

                                RowLayout {
                                    visible: studio.lastVoicePath.length > 0
                                    Layout.fillWidth: true; spacing: 8
                                    UiButton {
                                        compact: true; variant: "primary"
                                        iconName: voicePlayer.playbackState === MediaPlayer.PlayingState ? "stop" : "play"
                                        text: voicePlayer.playbackState === MediaPlayer.PlayingState ? "Pausar" : "Play"
                                        onClicked: {
                                            if (voicePlayer.playbackState === MediaPlayer.PlayingState) voicePlayer.pause();
                                            else voicePlayer.play();
                                        }
                                    }
                                    Slider {
                                        Layout.fillWidth: true
                                        from: 0; to: Math.max(1, voicePlayer.duration)
                                        value: voicePlayer.position
                                        onMoved: voicePlayer.position = value
                                    }
                                    Label {
                                        text: root.fmtClock(voicePlayer.position) + "/" + root.fmtClock(voicePlayer.duration)
                                        color: Theme.textMuted; font.pixelSize: 10; font.family: Theme.fontMono
                                    }
                                    UiButton {
                                        compact: true; text: "Loop"
                                        variant: root.voiceLoop ? "accentOutline" : "ghost"
                                        onClicked: root.voiceLoop = !root.voiceLoop
                                    }
                                    Slider { id: voiceVolSlider; Layout.preferredWidth: 56; from: 0; to: 1; value: 0.90 }
                                }

                                // 1-Click "Salvar como Personagem" Card (Design -> Save -> Clone flow)
                                Rectangle {
                                    objectName: "voiceSaveCharacterCard"
                                    visible: studio.lastVoicePath.length > 0 || root.voiceRefAudioPath.length > 0
                                    Layout.fillWidth: true
                                    implicitHeight: saveCharCol.implicitHeight + 16
                                    radius: Theme.radiusSm
                                    color: Theme.bgElevated
                                    border.color: Theme.accentBorder; border.width: 1

                                    ColumnLayout {
                                        id: saveCharCol
                                        anchors.fill: parent; anchors.margins: 8; spacing: 6
                                        Label {
                                            text: "Salvar voz atual na Biblioteca de Personagens (para clonar todas as falas):"
                                            color: Theme.textPrimary; font.pixelSize: 11; font.weight: Font.Medium
                                            wrapMode: Text.Wrap; Layout.fillWidth: true
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true; spacing: 6
                                            UiTextField {
                                                objectName: "voiceSaveNameField"
                                                Layout.fillWidth: true
                                                placeholderText: "Nome do personagem (ex.: Narrador Tech, Warou, Maya)..."
                                                text: root.voiceSaveName
                                                onTextChanged: root.voiceSaveName = text
                                            }
                                            UiButton {
                                                objectName: "voiceSaveCharacterBtn"
                                                compact: true; variant: "primary"; iconName: "plus"
                                                text: "Salvar como Personagem"
                                                enabled: root.voiceSaveName.trim().length > 0
                                                onClicked: {
                                                    var useImported = (root.voiceMode === "clone" && root.voiceRefAudioPath.length > 0);
                                                    studio.saveVoiceCharacter({
                                                        name: root.voiceSaveName.trim(),
                                                        sourceAudioPath: useImported ? root.voiceRefAudioPath : studio.lastVoicePath,
                                                        sourceAudioRemotePath: useImported ? "" : studio.lastVoiceRemotePath,
                                                        refText: useImported ? root.voiceRefText : (studio.lastVoiceText || root.voiceText),
                                                        instruct: studio.lastVoiceInstruct || root.voiceInstruct,
                                                        language: studio.lastVoiceLanguage || root.voiceLanguage
                                                    });
                                                }
                                            }
                                        }
                                        RowLayout {
                                            visible: root.voiceSaveStatus.length > 0
                                            Layout.fillWidth: true; spacing: 8
                                            Label {
                                                Layout.fillWidth: true
                                                text: root.voiceSaveStatus
                                                color: root.voiceSaveOk ? Theme.success : Theme.danger
                                                font.pixelSize: 11; wrapMode: Text.Wrap
                                            }
                                            UiButton {
                                                visible: root.voiceSaveOk && root.voiceSelectedId.length > 0 && root.voiceMode !== "clone"
                                                compact: true; variant: "accentOutline"; text: "Ir p/ Clonar Falas"
                                                onClicked: { root.voiceMode = "clone"; root.persistPrefs(); }
                                            }
                                        }
                                    }
                                }

                                // Saved Character Voices Manager Strip
                                ColumnLayout {
                                    objectName: "voiceLibrarySection"
                                    visible: studio.savedVoices.length > 0
                                    Layout.fillWidth: true; spacing: 6
                                    Label {
                                        text: "Personagens Salvos (" + studio.savedVoices.length + "):"
                                        color: Theme.textSecondary; font.pixelSize: 11; font.weight: Font.DemiBold
                                    }
                                    Repeater {
                                        model: studio.savedVoices
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: charRow.implicitHeight + 10
                                            radius: Theme.radiusXs
                                            color: root.voiceSelectedId === modelData.id ? Theme.accentMuted : Theme.bgElevated
                                            border.color: root.voiceSelectedId === modelData.id ? Theme.accentBorder : Theme.borderSubtle
                                            border.width: 1
                                            RowLayout {
                                                id: charRow
                                                anchors.fill: parent; anchors.margins: 5; spacing: 6
                                                AppIcon { name: "volume-2"; size: 13; color: root.voiceSelectedId === modelData.id ? Theme.accentText : Theme.textSecondary }
                                                ColumnLayout {
                                                    Layout.fillWidth: true; spacing: 1
                                                    Label { text: modelData.name; color: Theme.textPrimary; font.pixelSize: 11; font.weight: Font.Medium; elide: Text.ElideRight; Layout.fillWidth: true }
                                                    Label {
                                                        text: (modelData.language || "Portuguese") + " · " + Number(modelData.duration_s || 0).toFixed(1) + "s"
                                                        color: Theme.textMuted; font.pixelSize: 9; font.family: Theme.fontMono
                                                    }
                                                }
                                                UiButton {
                                                    compact: true; variant: "secondary"; text: "Usar"
                                                    onClicked: {
                                                        root.selectSavedVoiceById(modelData.id);
                                                        root.voiceMode = "clone";
                                                        root.persistPrefs();
                                                    }
                                                }
                                                ToolButton {
                                                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                                                    ToolTip.visible: hovered; ToolTip.text: "Remover personagem"
                                                    onClicked: {
                                                        if (root.voiceSelectedId === modelData.id) root.voiceSelectedId = "";
                                                        studio.deleteVoiceCharacter(modelData.id);
                                                    }
                                                    contentItem: Item { AppIcon { anchors.centerIn: parent; name: "trash"; size: 12; color: Theme.danger } }
                                                    background: Rectangle { radius: 4; color: parent.hovered ? Theme.dangerMuted : "transparent" }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Quick Action Buttons
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        UiButton {
                            compact: true; iconName: "folder"; text: "Abrir Pasta"
                            onClicked: studio.openExportsFolder(root.subTab === 0 ? "image" : (root.subTab === 1 ? "video" : (root.subTab === 2 ? "music" : (root.subTab === 3 ? "sfx" : "voz"))))
                        }
                        UiButton {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            compact: true; iconName: "download"; text: "Salvar como..."
                            onClicked: nativeDialog.saveFileCopy(studio.lastImagePath, nativeDialog.fileNameOf(studio.lastImagePath), "Salvar imagem como...")
                        }
                        UiButton {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            compact: true; iconName: "edit"; text: "Usar p/ Edição"
                            onClicked: { root.imgSourcePath = studio.lastImagePath; root.setImgModeSafe("edit"); }
                        }
                        UiButton {
                            visible: root.subTab === 0 && studio.lastImagePath.length > 0
                            compact: true; iconName: "video"; text: "Enviar p/ Vídeo"
                            onClicked: { root.subTab = 1; root.vidMode = "i2v"; root.vidInitPath = studio.lastImagePath; }
                        }
                        UiButton {
                            visible: root.subTab === 1 && studio.lastVideoPath.length > 0
                            compact: true; iconName: "external-link"; text: "Abrir no Player Externo"
                            onClicked: Qt.openUrlExternally("file://" + studio.lastVideoPath)
                        }
                        UiButton {
                            visible: root.subTab === 2 && studio.lastMusicPath.length > 0
                            compact: true; variant: "accentOutline"; iconName: "download"; text: "Exportar p/ DaVinci (48k/24b)"
                            onClicked: {
                                var out = studio.exportMusicForDaVinci(studio.lastMusicPath);
                                root.musExportStatus = "Exportado: " + nativeDialog.fileNameOf(out);
                            }
                        }
                        UiButton {
                            visible: root.subTab === 3 && studio.lastSfxPath.length > 0
                            compact: true; iconName: "download"; text: "Salvar como..."
                            onClicked: nativeDialog.saveFileCopy(studio.lastSfxPath, nativeDialog.fileNameOf(studio.lastSfxPath), "Salvar efeito sonoro (WAV) como...")
                        }
                        UiButton {
                            visible: root.subTab === 4 && studio.lastVoicePath.length > 0
                            compact: true; iconName: "download"; text: "Salvar como..."
                            onClicked: nativeDialog.saveFileCopy(studio.lastVoicePath, nativeDialog.fileNameOf(studio.lastVoicePath), "Salvar voz gerada (WAV) como...")
                        }
                    }

                    // Recent History Strip
                    Label {
                        text: "Recentes (" + (root.subTab === 0 ? studio.imageHistory.length : (root.subTab === 1 ? studio.videoHistory.length : (root.subTab === 2 ? studio.musicHistory.length : (root.subTab === 3 ? studio.sfxHistory.length : studio.voiceHistory.length)))) + ")"
                        color: Theme.textMuted; font.pixelSize: 11; font.bold: true
                    }
                    ListView {
                        Layout.fillWidth: true; Layout.preferredHeight: 62
                        orientation: ListView.Horizontal; spacing: 8; clip: true
                        model: root.subTab === 0 ? studio.imageHistory : (root.subTab === 1 ? studio.videoHistory : (root.subTab === 2 ? studio.musicHistory : (root.subTab === 3 ? studio.sfxHistory : studio.voiceHistory)))
                        delegate: Rectangle {
                            width: 124; height: 56; radius: Theme.radiusSm
                            color: ((root.subTab === 3 && studio.lastSfxPath === modelData.path) || (root.subTab === 4 && studio.lastVoicePath === modelData.path)) ? Theme.accentMuted : Theme.bgElevated
                            border.color: ((root.subTab === 3 && studio.lastSfxPath === modelData.path) || (root.subTab === 4 && studio.lastVoicePath === modelData.path)) ? Theme.accentBorder : Theme.borderSubtle
                            border.width: 1
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.subTab === 1) {
                                        videoPlayer.source = modelData.url;
                                        videoPlayer.play();
                                    } else if (root.subTab === 2) {
                                        musicPlayer.source = modelData.url;
                                        musicPlayer.play();
                                    } else if (root.subTab === 3) {
                                        studio.selectSfxFile(modelData.path);
                                        sfxPlayer.source = modelData.url;
                                        sfxPlayer.play();
                                    } else if (root.subTab === 4) {
                                        studio.selectVoiceFile(modelData.path);
                                        voicePlayer.source = modelData.url;
                                        voicePlayer.play();
                                    } else {
                                        Qt.openUrlExternally(modelData.url);
                                    }
                                }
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
