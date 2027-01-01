// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "agent/ToolRegistry.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/HubClient.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/NativeFileDialog.h"
#include "platform/PlatformBridge.h"
#include "studio/StudioController.h"

#include <QFile>
#include <QHostAddress>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace dfdx;

class TestMultimodalHubStudio : public QObject {
    Q_OBJECT

private slots:
    void testHubStatusCatalogAndUpdatesParsing()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        settings.setHubUrl(QStringLiteral("http://192.168.1.76:8079"));

        HubClient hub(&settings);
        QCOMPARE(hub.endpointForEngine(QStringLiteral("qwen4")), QStringLiteral("http://192.168.1.76:8080"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("image")), QStringLiteral("http://192.168.1.76:8081"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("video")), QStringLiteral("http://192.168.1.76:8081"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("music")), QStringLiteral("http://192.168.1.76:8001"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("sfx")), QStringLiteral("http://192.168.1.76:8002"));

        const QByteArray statusJson = R"({"engine":"image","profile":"flux-klein","port":8081,"healthy":true,"loading":false,"switching":false,"gpu":{"available":true,"used_mib":9100,"total_mib":16376,"temp_c":52},"ram":{"used_mib":12000,"total_mib":31677}})";
        QVERIFY(hub.applyStatusJson(statusJson));
        QVERIFY(hub.reachable());
        QCOMPARE(hub.activeEngine(), QStringLiteral("image"));
        QCOMPARE(hub.activeProfile(), QStringLiteral("flux-klein"));
        QCOMPARE(hub.activeLabel(), QStringLiteral("FLUX Klein"));

        const QByteArray musicStatus = R"({"engine":"music","profile":"acestep-xl","port":8001,"healthy":true,"loading":false,"switching":false})";
        QVERIFY(hub.applyStatusJson(musicStatus));
        QCOMPARE(hub.activeLabel(), QStringLiteral("ACE-Step XL"));

        const QByteArray sfxStatus = R"({"engine":"sfx","profile":"moss-sfx-v2","port":8002,"healthy":true,"loading":false,"switching":false})";
        QVERIFY(hub.applyStatusJson(sfxStatus));
        QCOMPARE(hub.activeEngine(), QStringLiteral("sfx"));
        QCOMPARE(hub.activeProfile(), QStringLiteral("moss-sfx-v2"));
        QCOMPARE(hub.activeLabel(), QStringLiteral("MOSS SFX"));

        const QByteArray catJson = R"JSON({"engines":[{"engine":"music","profile":"acestep-xl","name":"ACE-Step 1.5 XL (4B)","installed":true},{"engine":"sfx","profile":"moss-sfx-v2","name":"Efeitos (SFX) · MOSS v2.0","installed":true}]})JSON";
        QVERIFY(hub.applyCatalogJson(catJson));
        QCOMPARE(hub.catalog().size(), 2);

        const QByteArray updJson = R"JSON({"checked_at":"2026-12-23T13:30:00Z","updates_count":1,"engines":[{"id":"sdcpp","name":"stable-diffusion.cpp","local_short":"a1","remote_short":"b2","has_update":true,"present":true},{"id":"sfx","name":"MOSS-SoundEffect v2.0 (SFX)","local_short":"c3","remote_short":"c3","has_update":false,"present":true}],"apply_job":{"running":false},"errors":[]})JSON";
        QVERIFY(hub.applyUpdatesJson(updJson));
        QCOMPARE(hub.unifiedUpdatesCount(), 1);
        QCOMPARE(hub.unifiedEngines().size(), 2);
    }

    void testStudioProfilesErrorResetNegativePresetsMusicAndCustomOutDir()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        HubClient hub(&settings);
        StudioController studio(&settings, &hub);

        // 1) Profile capability separation (z-image-turbo NEVER allowed in edit mode)
        const QStringList genProfiles = StudioController::imageProfilesForMode(QStringLiteral("generate"));
        const QStringList editProfiles = StudioController::imageProfilesForMode(QStringLiteral("edit"));
        QVERIFY(genProfiles.contains(QStringLiteral("z-image-turbo")));
        QVERIFY(genProfiles.contains(QStringLiteral("flux-klein")));
        QVERIFY(!editProfiles.contains(QStringLiteral("z-image-turbo")));
        QCOMPARE(editProfiles, QStringList{QStringLiteral("flux-klein")});
        QCOMPARE(StudioController::normalizeImageProfileForMode(QStringLiteral("edit"), QStringLiteral("z-image-turbo")),
                 QStringLiteral("flux-klein"));

        // 2) Negative prompt presets
        QVERIFY(StudioController::negativePromptPreset(QStringLiteral("quality")).contains(QStringLiteral("watermark")));
        QVERIFY(StudioController::negativePromptPreset(QStringLiteral("no3d")).contains(QStringLiteral("plastic skin")));
        QVERIFY(StudioController::negativePromptPreset(QStringLiteral("clear")).isEmpty());

        // 3) Error/timeout state reset guarantees busy becomes false
        studio.simulateJobErrorForTest(QStringLiteral("Falha HTTP 500"), QStringLiteral("Backend rejected"));
        QCOMPARE(studio.busy(), false);
        QCOMPARE(studio.lastError(), QStringLiteral("Backend rejected"));

        // 4) Music 100% instrumental, 4B XL only, and includes Jazz, DnB, House chips
        const QStringList chips = StudioController::musicStyleChips();
        QVERIFY(chips.contains(QStringLiteral("Jazz")));
        QVERIFY(chips.contains(QStringLiteral("DnB")));
        QVERIFY(chips.contains(QStringLiteral("House")));

        QVariantMap musP;
        musP[QStringLiteral("prompt")] = QStringLiteral("liquid dnb jazz fusion");
        musP[QStringLiteral("duration")] = 30;
        musP[QStringLiteral("bpm")] = 172;
        musP[QStringLiteral("keyScale")] = QStringLiteral("D Minor");
        musP[QStringLiteral("audioFormat")] = QStringLiteral("wav");
        musP[QStringLiteral("seed")] = 7;
        const QJsonObject musObj = studio.buildMusicPayload(musP);
        QCOMPARE(musObj.value(QStringLiteral("lyrics")).toString(), QStringLiteral("[Instrumental]"));
        QCOMPARE(musObj.value(QStringLiteral("model")).toString(), QStringLiteral("acestep-v15-xl-turbo"));
        QCOMPARE(musObj.value(QStringLiteral("bpm")).toInt(), 172);
        QCOMPARE(musObj.value(QStringLiteral("key_scale")).toString(), QStringLiteral("D Minor"));

        // 5) Custom output directories persist & reset cleanly
        const QString customImgDir = dir.path() + QStringLiteral("/minhas_thumbs");
        settings.setStudioImageOutDir(customImgDir);
        QCOMPARE(studio.outputDirFor(QStringLiteral("image")), customImgDir);
        QVERIFY(QDir(customImgDir).exists());
        settings.resetStudioOutDir(QStringLiteral("image"));
        QVERIFY(studio.outputDirFor(QStringLiteral("image")).endsWith(QStringLiteral("/imagens")));

        // 6) Wan 2.2 frame alignment
        QCOMPARE(StudioController::alignWanFrames(32), 33);
        QCOMPARE(StudioController::alignWanFrames(34), 37);
    }

    void testPresentImageToolPersistenceAndChatAutoSwitch()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        // Create a real PNG image on disk
        const QString imgPath = dir.path() + QStringLiteral("/thumb_test.png");
        QImage img(64, 36, QImage::Format_RGBA8888);
        img.fill(QColor(QStringLiteral("#D97757")));
        QVERIFY(img.save(imgPath, "PNG"));

        NativeFileDialog nfd;
        QVERIFY(nfd.fileExists(imgPath));
        QCOMPARE(nfd.fileNameOf(imgPath), QStringLiteral("thumb_test.png"));

        // Verify present_image tool schema & read-only/no-approval flags
        QVERIFY(ToolRegistry::isReadOnlyTool(QStringLiteral("present_image")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("present_image"), QJsonObject{}, PermissionMode::ReadFreeAskWriteShell, dir.path(), QStringLiteral("agent")));

        // Execute present_image via AgentRunner and verify inline metadata + SQLite persistence
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner runner(&mem, &web);
        AgentRunner::Context ctx;
        ctx.chatId = 1;
        ctx.workingDir = dir.path();
        ctx.executionMode = QStringLiteral("agent");

        QVector<ToolCallState> finalStates;
        bool batchDone = false;
        QEventLoop loop;
        ToolCallAcc call;
        call.id = QStringLiteral("call_img_1");
        call.name = QStringLiteral("present_image");
        call.arguments = QStringLiteral("{\"path\":\"%1\",\"title\":\"Thumb Teste\"}").arg(imgPath);
        runner.startBatch(QVector<ToolCallAcc>{call},
                          ctx,
                          [&](const QVector<ToolCallState>& st, const QVector<QPair<QString, QString>>&) { finalStates = st; },
                          [&](const QJsonArray&) { batchDone = true; loop.quit(); });
        if (!batchDone) loop.exec();

        QCOMPARE(finalStates.size(), 1);
        QCOMPARE(finalStates.first().status, QStringLiteral("done"));
        QCOMPARE(finalStates.first().meta.value(QStringLiteral("cardType")).toString(), QStringLiteral("export"));
        QCOMPARE(finalStates.first().meta.value(QStringLiteral("isImage")).toBool(), true);
        QCOMPARE(finalStates.first().meta.value(QStringLiteral("filePath")).toString(), imgPath);

        // Persist message with toolCallsJson in SQLite and verify reload retains inline image metadata
        ChatRecord chat;
        chat.title = QStringLiteral("Teste Imagem Inline");
        const int64_t chatId = db.createChat(chat);
        MessageRecord msg;
        msg.chatId = chatId;
        msg.role = QStringLiteral("assistant");
        msg.content = QStringLiteral("Aqui está sua thumbnail pronta:");
        QJsonObject tcJson;
        tcJson.insert(QStringLiteral("id"), finalStates.first().id);
        tcJson.insert(QStringLiteral("name"), finalStates.first().name);
        tcJson.insert(QStringLiteral("status"), QStringLiteral("done"));
        tcJson.insert(QStringLiteral("meta"), finalStates.first().meta);
        msg.toolCallsJson = QString::fromUtf8(QJsonDocument(QJsonArray{tcJson}).toJson(QJsonDocument::Compact));
        msg.status = QStringLiteral("done");
        db.insertMessage(msg);

        const auto loaded = db.listMessages(chatId);
        QCOMPARE(loaded.size(), 1);
        const QJsonArray loadedTcs = QJsonDocument::fromJson(loaded.first().toolCallsJson.toUtf8()).array();
        QCOMPARE(loadedTcs.first().toObject().value(QStringLiteral("meta")).toObject().value(QStringLiteral("isImage")).toBool(), true);

        // Verify Chat auto-switch triggers ONLY on sendUserMessage when another engine is active on Hub
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        MessageModel model;
        HubClient hub(&settings);
        // Simulate Hub reachable with image engine active
        QVERIFY(hub.applyStatusJson(R"({"engine":"image","profile":"flux-klein","port":8081,"healthy":true})"));

        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &runner);
        ctrl.setHubClient(&hub);
        QVERIFY(ctrl.buildSystemPrompt().contains(QStringLiteral("present_image(path)")));
        QCOMPARE(ctrl.switchingToQwen(), false); // Merely instantiating / opening Chat does NOT switch

        // Default mode is "ask": opens choice dialog without switching yet, preserves draft on cancel
        QCOMPARE(settings.defaultChatEngine(), QStringLiteral("ask"));
        ctrl.sendUserMessage(QStringLiteral("Oi Qwen4!"));
        QCOMPARE(ctrl.engineChoicePending(), true);
        QCOMPARE(ctrl.switchingToQwen(), false);
        ctrl.confirmChatEngineChoice(QStringLiteral("qwen4"), false);
        QCOMPARE(ctrl.engineChoicePending(), false);
        QCOMPARE(ctrl.switchingToQwen(), true);
        QVERIFY(ctrl.engineSwitchStatus().contains(QStringLiteral("Qwen4")));
        ctrl.stopGeneration();
        QCOMPARE(ctrl.switchingToQwen(), false);

        // Also verify Chat auto-switch triggers directly when defaultChatEngine is "qwen4" and SFX is active
        settings.setDefaultChatEngine(QStringLiteral("qwen4"));
        QVERIFY(hub.applyStatusJson(R"({"engine":"sfx","profile":"moss-sfx-v2","port":8002,"healthy":true})"));
        ctrl.sendUserMessage(QStringLiteral("Agora volte para o Qwen4!"));
        QCOMPARE(ctrl.switchingToQwen(), true);
        ctrl.stopGeneration();
        QCOMPARE(ctrl.switchingToQwen(), false);
    }

    void testSfxPayloadBatchTrimCustomOutDirAutoSwitchErrorCancelAndQmlE2E()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        HubClient hub(&settings);
        StudioController studio(&settings, &hub);

        // 1) Category chips (8 categories for DaVinci Resolve workflow)
        const QVariantList chips = StudioController::sfxCategoryChips();
        QCOMPARE(chips.size(), 8);
        QStringList labels;
        for (const auto& c : chips) labels.append(c.toMap().value(QStringLiteral("label")).toString());
        QVERIFY(labels.contains(QStringLiteral("Whoosh / Transição")));
        QVERIFY(labels.contains(QStringLiteral("UI / Clique / Pop")));
        QVERIFY(labels.contains(QStringLiteral("Papel / Foley")));
        QVERIFY(labels.contains(QStringLiteral("Impacto / Hit")));
        QVERIFY(labels.contains(QStringLiteral("Riser / Tensão")));
        QVERIFY(labels.contains(QStringLiteral("Glitch / Tech")));
        QVERIFY(labels.contains(QStringLiteral("Câmera / Tape")));
        QVERIFY(labels.contains(QStringLiteral("Ambiente")));

        // 2) Custom SFX output directory persists & resets cleanly
        const QString customSfxDir = dir.path() + QStringLiteral("/meus_sfx");
        settings.setStudioSfxOutDir(customSfxDir);
        QCOMPARE(studio.outputDirFor(QStringLiteral("sfx")), customSfxDir);
        QVERIFY(QDir(customSfxDir).exists());

        // 3) Payload builder: clamping, batch 1..4, trim_silence, custom output_dir
        QVariantMap p;
        p[QStringLiteral("prompt")] = QStringLiteral("cinematic fast deep whoosh");
        p[QStringLiteral("seconds")] = 3.0;
        p[QStringLiteral("steps")] = 50;
        p[QStringLiteral("cfgScale")] = 4.0;
        p[QStringLiteral("sigmaShift")] = 5.0;
        p[QStringLiteral("batchSize")] = 4;
        p[QStringLiteral("trimSilence")] = true;
        p[QStringLiteral("seed")] = 42;
        const QJsonObject payload = studio.buildSfxPayload(p);
        QCOMPARE(payload.value(QStringLiteral("prompt")).toString(), QStringLiteral("cinematic fast deep whoosh"));
        QVERIFY(qAbs(payload.value(QStringLiteral("seconds")).toDouble() - 3.0) < 0.001);
        QCOMPARE(payload.value(QStringLiteral("num_inference_steps")).toInt(), 50);
        QVERIFY(qAbs(payload.value(QStringLiteral("cfg_scale")).toDouble() - 4.0) < 0.001);
        QVERIFY(qAbs(payload.value(QStringLiteral("sigma_shift")).toDouble() - 5.0) < 0.001);
        QCOMPARE(payload.value(QStringLiteral("batch_size")).toInt(), 4);
        QCOMPARE(payload.value(QStringLiteral("trim_silence")).toBool(), true);
        QCOMPARE(payload.value(QStringLiteral("seed")).toInt(), 42);
        QCOMPARE(payload.value(QStringLiteral("output_dir")).toString(), customSfxDir);

        // Out-of-range values are clamped cleanly
        QVariantMap pClamp;
        pClamp[QStringLiteral("prompt")] = QStringLiteral("hit");
        pClamp[QStringLiteral("seconds")] = 99.0;
        pClamp[QStringLiteral("steps")] = 5;
        pClamp[QStringLiteral("batchSize")] = 9;
        pClamp[QStringLiteral("trimSilence")] = false;
        const QJsonObject clamped = studio.buildSfxPayload(pClamp);
        QVERIFY(qAbs(clamped.value(QStringLiteral("seconds")).toDouble() - 30.0) < 0.001);
        QCOMPARE(clamped.value(QStringLiteral("num_inference_steps")).toInt(), 20);
        QCOMPARE(clamped.value(QStringLiteral("batch_size")).toInt(), 4);
        QCOMPARE(clamped.value(QStringLiteral("trim_silence")).toBool(), false);

        settings.resetStudioOutDir(QStringLiteral("sfx"));
        QVERIFY(studio.outputDirFor(QStringLiteral("sfx")).endsWith(QStringLiteral("/sfx")));

        // 4) Auto-switch triggered when Hub reports another engine active, and cancel resets busy cleanly
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        QVERIFY(hub.applyStatusJson(R"({"engine":"qwen4","profile":"qwen4-256k","port":8080,"healthy":true})"));
        studio.generateSfx(p);
        QCOMPARE(studio.busy(), true);
        QVERIFY(studio.jobStatusText().contains(QStringLiteral("MOSS-SoundEffect")));
        studio.cancelActiveJob();
        QCOMPARE(studio.busy(), false);

        // 5) Real mock HTTP test for Hub /api/switch -> sfx auto-switch + cancel + error reset
        QTcpServer mockHub;
        QVERIFY(mockHub.listen(QHostAddress::LocalHost, 0));
        bool sawSwitchToSfx = false;
        QObject::connect(&mockHub, &QTcpServer::newConnection, &mockHub, [&]() {
            auto* sock = mockHub.nextPendingConnection();
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
                const QByteArray req = sock->readAll();
                if (req.startsWith("POST /api/switch") && req.contains("\"sfx\"")) {
                    sawSwitchToSfx = true;
                    const QByteArray body = R"({"ok":true,"message":"Iniciando sfx","port":8002,"status":{"engine":"sfx","profile":"moss-sfx-v2","port":8002,"healthy":false,"loading":true}})";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                } else {
                    const QByteArray body = R"({"engine":"qwen4","profile":"qwen4-256k","port":8080,"healthy":true})";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                }
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });
        AppSettings mockSettings(dir.path(), dir.path() + QStringLiteral("/data_mock"));
        mockSettings.setHubUrl(QStringLiteral("http://127.0.0.1:%1").arg(mockHub.serverPort()));
        HubClient mockHubClient(&mockSettings);
        StudioController mockStudio(&mockSettings, &mockHubClient);
        QTRY_VERIFY_WITH_TIMEOUT(mockHubClient.reachable(), 4000);
        QCOMPARE(mockHubClient.activeEngine(), QStringLiteral("qwen4"));
        mockStudio.generateSfx(p);
        QTRY_VERIFY_WITH_TIMEOUT(sawSwitchToSfx, 4000);
        mockStudio.cancelActiveJob();
        QCOMPARE(mockStudio.busy(), false);

        // Error reset check
        studio.simulateJobErrorForTest(QStringLiteral("Falha ao gerar SFX (HTTP 500)"), QStringLiteral("CUDA error"));
        QCOMPARE(studio.busy(), false);
        QCOMPARE(studio.lastError(), QStringLiteral("CUDA error"));

        // 6) E2E QML verification of Efeitos (SFX) sub-tab at 1280x820 and 940x620 in Liquid Glass and Solid themes
        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));
        struct MatrixCase { int w; int h; const char* theme; };
        const QVector<MatrixCase> cases = {
            {1280, 820, "liquid_glass"},
            {940,  620, "solid"}
        };
        for (const auto& tc : cases) {
            const QString dataDir = dir.path() + QStringLiteral("/qml_%1_%2_%3").arg(tc.w).arg(tc.h).arg(QString::fromLatin1(tc.theme));
            QDir().mkpath(dataDir);
            AppSettings sCase(dir.path(), dataDir);
            sCase.setThemeMode(QString::fromLatin1(tc.theme));
            sCase.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
            sCase.save();

            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            if (!env.contains(QStringLiteral("WAYLAND_DISPLAY")) && !env.contains(QStringLiteral("DISPLAY"))) {
                env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            }
            proc.setProcessEnvironment(env);
            proc.setProcessChannelMode(QProcess::MergedChannels);
            proc.start(binPath, {
                QStringLiteral("--software-render"),
                QStringLiteral("--ui-smoke-test"),
                QStringLiteral("--win-size"), QStringLiteral("%1x%2").arg(tc.w).arg(tc.h),
                QStringLiteral("--data-dir"), dataDir
            });
            QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai SFX QML E2E timed out");
            const QString out = QString::fromUtf8(proc.readAllStandardOutput());
            QCOMPARE(proc.exitCode(), 0);
            QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign")),
                     qPrintable(QStringLiteral("QML errors detected (%1x%2 %3):\n%4")
                                .arg(tc.w).arg(tc.h).arg(QString::fromLatin1(tc.theme), out)));
        }
    }

    void testVoiceQwen3TtsDesignCloneLibraryAndRemoteUrl()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));

        // 1) Local default & remote URL derivation (:8003) + explicit override
        HubClient hub(&settings);
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voz")), QStringLiteral("http://127.0.0.1:8003"));

        settings.setHubUrl(QStringLiteral("http://192.168.1.76:8079"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voz")), QStringLiteral("http://192.168.1.76:8003"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voice")), QStringLiteral("http://192.168.1.76:8003"));

        settings.setHubUrl(QStringLiteral("http://127.0.0.1:8079"));
        settings.setIsRemote(true);
        settings.setServerHost(QStringLiteral("192.168.1.76"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voz")), QStringLiteral("http://192.168.1.76:8003"));

        settings.setVoiceApiUrl(QStringLiteral("http://10.0.0.5:8003/"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voz")), QStringLiteral("http://10.0.0.5:8003"));

        settings.setVoiceApiUrl(QString());
        settings.setIsRemote(false);
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("voz")), QStringLiteral("http://127.0.0.1:8003"));

        // 2) Hub activeLabel & status parsing for voz
        const QByteArray vozStatus = R"({"engine":"voz","profile":"qwen3-tts","port":8003,"healthy":true,"loading":false,"switching":false})";
        QVERIFY(hub.applyStatusJson(vozStatus));
        QCOMPARE(hub.activeEngine(), QStringLiteral("voz"));
        QCOMPARE(hub.activeProfile(), QStringLiteral("qwen3-tts"));
        QCOMPARE(hub.activeLabel(), QStringLiteral("Qwen3-TTS"));

        // 3) Presets, languages, custom voice export dir, and payload builders
        StudioController studio(&settings, &hub);
        QVERIFY(StudioController::voiceDesignPresets().size() >= 3);
        QVERIFY(StudioController::voiceLanguages().contains(QStringLiteral("Portuguese")));
        QCOMPARE(settings.voiceDefaultLanguage(), QStringLiteral("Portuguese"));
        QCOMPARE(settings.voiceDefaultSampleRate(), 48000);

        const QString customVoiceDir = dir.path() + QStringLiteral("/minhas_vozes");
        settings.setStudioVoiceOutDir(customVoiceDir);
        QCOMPARE(studio.outputDirFor(QStringLiteral("voz")), customVoiceDir);
        QVERIFY(QDir(customVoiceDir).exists());

        QVariantMap dp;
        dp[QStringLiteral("text")] = QStringLiteral("Olá mundo em português brasileiro!");
        dp[QStringLiteral("instruct")] = QStringLiteral("Voz grave de narrador de documentário");
        dp[QStringLiteral("language")] = QStringLiteral("Portuguese");
        dp[QStringLiteral("sampleRate")] = 48000;
        dp[QStringLiteral("seed")] = 77;
        const QJsonObject designObj = studio.buildVoiceDesignPayload(dp);
        QCOMPARE(designObj.value(QStringLiteral("text")).toString(), QStringLiteral("Olá mundo em português brasileiro!"));
        QCOMPARE(designObj.value(QStringLiteral("instruct")).toString(), QStringLiteral("Voz grave de narrador de documentário"));
        QCOMPARE(designObj.value(QStringLiteral("language")).toString(), QStringLiteral("Portuguese"));
        QCOMPARE(designObj.value(QStringLiteral("sample_rate")).toInt(), 48000);
        QCOMPARE(designObj.value(QStringLiteral("seed")).toInt(), 77);
        QCOMPARE(designObj.value(QStringLiteral("output_dir")).toString(), customVoiceDir);

        // Clone payload with saved voice_id + x_vector_only + 24 kHz clamping
        QVariantMap cp;
        cp[QStringLiteral("text")] = QStringLiteral("Segunda fala clonada do personagem.");
        cp[QStringLiteral("voiceId")] = QStringLiteral("narrador_01");
        cp[QStringLiteral("refText")] = QStringLiteral("Texto de referência");
        cp[QStringLiteral("xVectorOnlyMode")] = true;
        cp[QStringLiteral("sampleRate")] = 24000;
        const QJsonObject cloneObj = studio.buildVoiceClonePayload(cp);
        QCOMPARE(cloneObj.value(QStringLiteral("voice_id")).toString(), QStringLiteral("narrador_01"));
        QCOMPARE(cloneObj.value(QStringLiteral("x_vector_only_mode")).toBool(), true);
        QCOMPARE(cloneObj.value(QStringLiteral("sample_rate")).toInt(), 24000);

        // Clone payload with local file upload encodes base64 for remote LAN compatibility
        const QString dummyWav = dir.path() + QStringLiteral("/ref_sample.wav");
        {
            QFile wf(dummyWav);
            QVERIFY(wf.open(QIODevice::WriteOnly));
            wf.write("RIFF....WAVEfmt ");
            wf.close();
        }
        QVariantMap cpFile;
        cpFile[QStringLiteral("text")] = QStringLiteral("Clone de arquivo importado.");
        cpFile[QStringLiteral("refAudioPath")] = dummyWav;
        const QJsonObject cloneFileObj = studio.buildVoiceClonePayload(cpFile);
        QVERIFY(!cloneFileObj.value(QStringLiteral("ref_audio_b64")).toString().isEmpty());
        QCOMPARE(cloneFileObj.value(QStringLiteral("ref_audio_filename")).toString(), QStringLiteral("ref_sample.wav"));

        settings.resetStudioOutDir(QStringLiteral("voz"));
        QVERIFY(studio.outputDirFor(QStringLiteral("voz")).endsWith(QStringLiteral("/voz")));

        // 4) Live mock Qwen3-TTS server: /health, /v1/voices, POST /v1/voices, POST /v1/voice/design, POST /v1/voice/clone
        QTcpServer mockVoice;
        QVERIFY(mockVoice.listen(QHostAddress::LocalHost, 0));
        bool sawDesign = false;
        bool sawClone = false;
        bool sawSaveVoice = false;
        const QString outDesignWav = dir.path() + QStringLiteral("/mock_design.wav");
        const QString outCloneWav = dir.path() + QStringLiteral("/mock_clone.wav");
        {
            QFile f1(outDesignWav); QVERIFY(f1.open(QIODevice::WriteOnly)); f1.write("RIFFmock1"); f1.close();
            QFile f2(outCloneWav); QVERIFY(f2.open(QIODevice::WriteOnly)); f2.write("RIFFmock2"); f2.close();
        }
        QObject::connect(&mockVoice, &QTcpServer::newConnection, &mockVoice, [&]() {
            auto* sock = mockVoice.nextPendingConnection();
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock]() {
                const QByteArray req = sock->readAll();
                QByteArray body;
                if (req.startsWith("GET /health")) {
                    body = R"({"ok":true,"status":"ready","loaded_model":"base","attn_implementation":"sdpa","vram_used_mib":4045,"voices_count":1})";
                } else if (req.startsWith("GET /v1/voices")) {
                    body = R"({"ok":true,"count":1,"voices":[{"id":"narrador_01","name":"Narrador Tech","language":"Portuguese","duration_s":12.4,"ref_text":"Olá"}]})";
                } else if (req.startsWith("POST /v1/voices")) {
                    sawSaveVoice = true;
                    body = R"({"ok":true,"voice":{"id":"narrador_01","name":"Narrador Tech","language":"Portuguese","duration_s":12.4}})";
                } else if (req.startsWith("POST /v1/voice/design")) {
                    sawDesign = true;
                    body = QStringLiteral(R"({"ok":true,"seed":42,"duration_s":6.2,"rtf":0.66,"sample_rate":48000,"file":{"path":"%1","filename":"mock_design.wav","duration_s":6.2,"sample_rate":48000}})").arg(outDesignWav).toUtf8();
                } else if (req.startsWith("POST /v1/voice/clone")) {
                    sawClone = true;
                    body = QStringLiteral(R"({"ok":true,"seed":101,"duration_s":5.1,"rtf":0.64,"sample_rate":48000,"prompt_cached":true,"file":{"path":"%1","filename":"mock_clone.wav","duration_s":5.1,"sample_rate":48000}})").arg(outCloneWav).toUtf8();
                } else {
                    body = R"({"ok":true})";
                }
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        settings.setVoiceApiUrl(QStringLiteral("http://127.0.0.1:%1").arg(mockVoice.serverPort()));
        studio.testVoiceConnection();
        QTRY_VERIFY_WITH_TIMEOUT(studio.voiceHealthOk(), 4000);
        QVERIFY(studio.voiceHealthStatus().contains(QStringLiteral("Qwen3-TTS")));
        QTRY_COMPARE_WITH_TIMEOUT(studio.savedVoices().size(), 1, 4000);

        // VoiceDesign call
        studio.generateVoiceDesign(dp);
        QTRY_VERIFY_WITH_TIMEOUT(sawDesign && !studio.busy(), 4000);
        QCOMPARE(studio.lastVoicePath(), outDesignWav);

        // Save character call
        bool savedSignalOk = false;
        QString savedId;
        QObject::connect(&studio, &StudioController::voiceSaved, &studio, [&](bool ok, const QString&, const QString& id) {
            savedSignalOk = ok;
            savedId = id;
        });
        QVariantMap sv;
        sv[QStringLiteral("name")] = QStringLiteral("Narrador Tech");
        sv[QStringLiteral("sourceAudioPath")] = outDesignWav;
        sv[QStringLiteral("refText")] = QStringLiteral("Olá mundo em português brasileiro!");
        studio.saveVoiceCharacter(sv);
        QTRY_VERIFY_WITH_TIMEOUT(sawSaveVoice && savedSignalOk, 4000);
        QCOMPARE(savedId, QStringLiteral("narrador_01"));

        // Base Clone call
        studio.generateVoiceClone(cp);
        QTRY_VERIFY_WITH_TIMEOUT(sawClone && !studio.busy(), 4000);
        QCOMPARE(studio.lastVoicePath(), outCloneWav);
    }
};

QTEST_MAIN(TestMultimodalHubStudio)
#include "test_multimodal_hub_studio.moc"
