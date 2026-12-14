#include "agent/AgentRunner.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"
#include "server/BackupManager.h"
#include "server/BenchRunner.h"
#include "server/ModelScanner.h"
#include "server/ServerManager.h"
#include "server/UpdateManager.h"
#include "stt/WhisperWorker.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>
#include <cstdio>
#include <cstring>

#ifndef DFDX047_VERSION
#define DFDX047_VERSION "1.0.2"
#endif

int main(int argc, char* argv[])
{
    bool cliSoftwareRender = false;
    bool cliUiSmokeTest = false;
    QString cliDataDir;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--software-render") == 0) {
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-smoke-test") == 0) {
            cliUiSmokeTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("dfdx047-ai %s\n", DFDX047_VERSION);
            return 0;
        } else if (std::strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            cliDataDir = QString::fromUtf8(argv[++i]);
        }
    }

    auto platform = dfdx::PlatformBridge::create();
    const QString baseDir = platform->defaultBaseDir();
    const QString dataDir = cliDataDir.isEmpty() ? platform->defaultDataDir() : cliDataDir;

    // Prevent Qt6 Multimedia FFmpeg plugin from probing CUDA/VAAPI/LLVM at startup (saves ~70+ MiB RSS)
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "none");
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", "none");
    qputenv("QT_FFMPEG_DISABLE_ENCODER_PROBE", "1");
    qputenv("QT_DISABLE_HW_TEXTURES_CONVERSION", "1");

    if (cliSoftwareRender || dfdx::AppSettings::peekSoftwareRender(dataDir)) {
        qputenv("QSG_RHI_BACKEND", "software");
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("DFDX047"));
    app.setOrganizationName(QStringLiteral("DFDX047"));
    app.setApplicationVersion(QStringLiteral(DFDX047_VERSION));
    app.setDesktopFileName(QStringLiteral("dfdx047-ai"));
    app.setWindowIcon(QIcon(QStringLiteral(":/dfdx047/icons/dfdx047.svg")));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    dfdx::AppSettings settings(baseDir, dataDir);
    dfdx::Database db;
    if (!db.open(settings.databasePath())) {
        std::fprintf(stderr, "Falha ao abrir banco SQLite em %s: %s\n",
                     qPrintable(settings.databasePath()),
                     qPrintable(db.lastError()));
        return 1;
    }

    dfdx::LlmClient llm(&settings);
    dfdx::MessageModel messageModel;
    dfdx::MemoryManager memoryManager(&settings, &db);
    dfdx::WebTools webTools(&settings);
    dfdx::AgentRunner agentRunner(&memoryManager, &webTools);
    dfdx::WhisperWorker whisperWorker(&settings);
    dfdx::ModelScanner modelScanner(&settings, &db);
    dfdx::ServerManager serverManager(&settings, &db, platform.get(), &llm);
    dfdx::UpdateManager updateManager(&settings);
    dfdx::BenchRunner benchRunner(&settings, &db, platform.get());
    dfdx::BackupManager backupManager(&settings, &db, &memoryManager);
    dfdx::AppController controller(&settings, &db, platform.get(), &llm, &messageModel, &memoryManager, &agentRunner);

    QObject::connect(&backupManager, &dfdx::BackupManager::dataRestored, &controller, [&]() {
        controller.reloadAll();
        memoryManager.refresh();
        modelScanner.reloadProfiles();
    });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("messageModel"), &messageModel);
    engine.rootContext()->setContextProperty(QStringLiteral("memoryManager"), &memoryManager);
    engine.rootContext()->setContextProperty(QStringLiteral("agentRunner"), &agentRunner);
    engine.rootContext()->setContextProperty(QStringLiteral("whisperWorker"), &whisperWorker);
    engine.rootContext()->setContextProperty(QStringLiteral("modelScanner"), &modelScanner);
    engine.rootContext()->setContextProperty(QStringLiteral("serverManager"), &serverManager);
    engine.rootContext()->setContextProperty(QStringLiteral("updateManager"), &updateManager);
    engine.rootContext()->setContextProperty(QStringLiteral("benchRunner"), &benchRunner);
    engine.rootContext()->setContextProperty(QStringLiteral("backupManager"), &backupManager);
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);

    const QUrl url(QStringLiteral("qrc:/qt/qml/DFDX047/src/qml/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, []() { QCoreApplication::exit(-1); },
                     Qt::QueuedConnection);
    engine.load(url);

    if (cliUiSmokeTest) {
        if (engine.rootObjects().isEmpty()) {
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        int step = 0;
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [rootObj, &step, timer]() {
            if (step <= 6) {
                rootObj->setProperty("currentTab", step);
                ++step;
            } else {
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(80);
    }

    return app.exec();
}
