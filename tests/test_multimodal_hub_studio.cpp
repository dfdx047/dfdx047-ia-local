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
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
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

        const QByteArray statusJson = R"({"engine":"image","profile":"flux-klein","port":8081,"healthy":true,"loading":false,"switching":false,"gpu":{"available":true,"used_mib":9100,"total_mib":16376,"temp_c":52},"ram":{"used_mib":12000,"total_mib":31677}})";
        QVERIFY(hub.applyStatusJson(statusJson));
        QVERIFY(hub.reachable());
        QCOMPARE(hub.activeEngine(), QStringLiteral("image"));
        QCOMPARE(hub.activeProfile(), QStringLiteral("flux-klein"));
        QCOMPARE(hub.activeLabel(), QStringLiteral("FLUX Klein"));

        const QByteArray musicStatus = R"({"engine":"music","profile":"acestep-xl","port":8001,"healthy":true,"loading":false,"switching":false})";
        QVERIFY(hub.applyStatusJson(musicStatus));
        QCOMPARE(hub.activeLabel(), QStringLiteral("ACE-Step XL"));

        const QByteArray catJson = R"JSON({"engines":[{"engine":"music","profile":"acestep-xl","name":"ACE-Step 1.5 XL (4B)","installed":true}]})JSON";
        QVERIFY(hub.applyCatalogJson(catJson));
        QCOMPARE(hub.catalog().size(), 1);

        const QByteArray updJson = R"({"checked_at":"2026-12-22T15:00:00Z","updates_count":1,"engines":[{"id":"sdcpp","name":"stable-diffusion.cpp","local_short":"a1","remote_short":"b2","has_update":true,"present":true}],"apply_job":{"running":false},"errors":[]})";
        QVERIFY(hub.applyUpdatesJson(updJson));
        QCOMPARE(hub.unifiedUpdatesCount(), 1);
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

        ctrl.sendUserMessage(QStringLiteral("Oi Qwen4!"));
        QCOMPARE(ctrl.switchingToQwen(), true);
        QVERIFY(ctrl.engineSwitchStatus().contains(QStringLiteral("Qwen4")));
        ctrl.stopGeneration();
        QCOMPARE(ctrl.switchingToQwen(), false);
    }
};

QTEST_MAIN(TestMultimodalHubStudio)
#include "test_multimodal_hub_studio.moc"
