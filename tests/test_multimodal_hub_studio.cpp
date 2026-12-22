#include "core/AppSettings.h"
#include "network/HubClient.h"
#include "studio/StudioController.h"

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
        QCOMPARE(hub.gpuUsedMiB(), 9100);
        QCOMPARE(hub.gpuTempC(), 52);

        const QByteArray catJson = R"({"engines":[{"engine":"image","profile":"z-image-turbo","name":"Z-Image-Turbo","installed":true}]})";
        QVERIFY(hub.applyCatalogJson(catJson));
        QCOMPARE(hub.catalog().size(), 1);

        const QByteArray updJson = R"({"checked_at":"2026-12-22T15:00:00Z","updates_count":1,"engines":[{"id":"sdcpp","name":"stable-diffusion.cpp","local_short":"a1","remote_short":"b2","has_update":true,"present":true}],"apply_job":{"running":false},"errors":[]})";
        QVERIFY(hub.applyUpdatesJson(updJson));
        QCOMPARE(hub.unifiedUpdatesCount(), 1);
        QCOMPARE(hub.unifiedEngines().size(), 1);
    }

    void testStudioPayloadsAndWanAlignment()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        HubClient hub(&settings);
        StudioController studio(&settings, &hub);

        // Wan 2.2 frame alignment: 4n + 1 round up
        QCOMPARE(StudioController::alignWanFrames(32), 33);
        QCOMPARE(StudioController::alignWanFrames(33), 33);
        QCOMPARE(StudioController::alignWanFrames(34), 37);
        QCOMPARE(StudioController::alignWanFrames(1), 5);

        // Image payload
        QVariantMap imgP;
        imgP[QStringLiteral("prompt")] = QStringLiteral("youtube gaming thumbnail");
        imgP[QStringLiteral("width")] = 1280;
        imgP[QStringLiteral("height")] = 720;
        imgP[QStringLiteral("steps")] = 9;
        imgP[QStringLiteral("cfgScale")] = 1.0;
        imgP[QStringLiteral("sampler")] = QStringLiteral("euler");
        imgP[QStringLiteral("scheduler")] = QStringLiteral("discrete");
        imgP[QStringLiteral("batchCount")] = 2;
        imgP[QStringLiteral("outputFormat")] = QStringLiteral("jpg");
        imgP[QStringLiteral("vaeTiling")] = true;
        const QJsonObject imgObj = studio.buildImagePayload(imgP);
        QCOMPARE(imgObj.value(QStringLiteral("width")).toInt(), 1280);
        QCOMPARE(imgObj.value(QStringLiteral("height")).toInt(), 720);
        QCOMPARE(imgObj.value(QStringLiteral("batch_count")).toInt(), 2);
        QCOMPARE(imgObj.value(QStringLiteral("output_format")).toString(), QStringLiteral("jpeg"));
        QCOMPARE(imgObj.value(QStringLiteral("sample_params")).toObject().value(QStringLiteral("sample_steps")).toInt(), 9);
        QVERIFY(imgObj.value(QStringLiteral("vae_tiling_params")).toObject().value(QStringLiteral("enabled")).toBool());

        // Video payload (32px align + Wan 4n+1 frames + temporal tiling)
        QVariantMap vidP;
        vidP[QStringLiteral("prompt")] = QStringLiteral("slow dolly neon studio");
        vidP[QStringLiteral("width")] = 850;
        vidP[QStringLiteral("height")] = 490;
        vidP[QStringLiteral("frames")] = 34;
        vidP[QStringLiteral("fps")] = 16;
        vidP[QStringLiteral("steps")] = 16;
        const QJsonObject vidObj = studio.buildVideoPayload(vidP);
        QCOMPARE(vidObj.value(QStringLiteral("width")).toInt() % 32, 0);
        QCOMPARE(vidObj.value(QStringLiteral("height")).toInt() % 32, 0);
        QCOMPARE(vidObj.value(QStringLiteral("video_frames")).toInt(), 37);
        QVERIFY(vidObj.value(QStringLiteral("vae_tiling_params")).toObject().value(QStringLiteral("temporal_tiling")).toBool());

        // Music payload
        QVariantMap musP;
        musP[QStringLiteral("prompt")] = QStringLiteral("synthwave gamer track");
        musP[QStringLiteral("instrumental")] = true;
        musP[QStringLiteral("duration")] = 30;
        musP[QStringLiteral("bpm")] = 118;
        musP[QStringLiteral("keyScale")] = QStringLiteral("A Minor");
        musP[QStringLiteral("audioFormat")] = QStringLiteral("wav");
        musP[QStringLiteral("seed")] = 42;
        const QJsonObject musObj = studio.buildMusicPayload(musP);
        QCOMPARE(musObj.value(QStringLiteral("lyrics")).toString(), QStringLiteral("[Instrumental]"));
        QCOMPARE(musObj.value(QStringLiteral("bpm")).toInt(), 118);
        QCOMPARE(musObj.value(QStringLiteral("key_scale")).toString(), QStringLiteral("A Minor"));
        QCOMPARE(musObj.value(QStringLiteral("audio_format")).toString(), QStringLiteral("wav"));
        QCOMPARE(musObj.value(QStringLiteral("use_random_seed")).toBool(), false);
        QCOMPARE(musObj.value(QStringLiteral("seed")).toInt(), 42);

        // Prefs persistence
        const QString defs = studio.defaultPrefsJson();
        QVERIFY(QJsonDocument::fromJson(defs.toUtf8()).isObject());
        studio.savePrefsJson(defs);
        QCOMPARE(studio.prefsJson(), defs);
    }
};

QTEST_MAIN(TestMultimodalHubStudio)
#include "test_multimodal_hub_studio.moc"
