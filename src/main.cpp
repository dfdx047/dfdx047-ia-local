#include "agent/AgentRunner.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "core/SvgIconProvider.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"
#include "server/BackupManager.h"
#include "server/BenchRunner.h"
#include "server/ModelScanner.h"
#include "server/ServerManager.h"
#include "server/UpdateManager.h"
#include "stt/WhisperWorker.h"

#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>
#include <QWheelEvent>
#include <cstdio>
#include <cstring>

#ifdef DFDX047_HAS_KWINDOWSYSTEM
#include <KWindowEffects>
#endif

#ifndef DFDX047_VERSION
#define DFDX047_VERSION "1.0.3"
#endif

int main(int argc, char* argv[])
{
    bool cliSoftwareRender = false;
    bool cliUiSmokeTest = false;
    bool cliUiScrollTest = false;
    QString cliDataDir;
    QString cliScreenshotDir;
    QString cliThemeOverride;
    QString cliAccentOverride;
    int cliWinW = 0;
    int cliWinH = 0;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--software-render") == 0) {
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-smoke-test") == 0) {
            cliUiSmokeTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-scroll-test") == 0) {
            cliUiScrollTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("dfdx047-ai %s\n", DFDX047_VERSION);
            return 0;
        } else if (std::strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            cliDataDir = QString::fromUtf8(argv[++i]);
        } else if (std::strcmp(argv[i], "--ui-screenshot-dir") == 0 && i + 1 < argc) {
            cliScreenshotDir = QString::fromUtf8(argv[++i]);
            cliUiSmokeTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
            cliThemeOverride = QString::fromUtf8(argv[++i]);
        } else if (std::strcmp(argv[i], "--accent") == 0 && i + 1 < argc) {
            cliAccentOverride = QString::fromUtf8(argv[++i]);
        } else if (std::strcmp(argv[i], "--window-size") == 0 && i + 1 < argc) {
            const QStringList parts = QString::fromUtf8(argv[++i]).split(QLatin1Char('x'));
            if (parts.size() == 2) {
                cliWinW = parts[0].toInt();
                cliWinH = parts[1].toInt();
            }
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

    const bool isSoftwareRender = cliSoftwareRender || dfdx::AppSettings::peekSoftwareRender(dataDir);
    if (isSoftwareRender) {
        qputenv("QSG_RHI_BACKEND", "software");
        // Avoid loading heavyweight KDEPlasmaPlatformTheme/QtWidgets/KIO plugins (~11 MiB RSS) in Zero-VRAM mode
        if (!qEnvironmentVariableIsSet("DFDX047_KEEP_PLATFORMTHEME")) {
            qputenv("QT_QPA_PLATFORMTHEME", "generic");
        }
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
    settings.setSoftwareRenderActive(isSoftwareRender);
#ifdef DFDX047_HAS_KWINDOWSYSTEM
    const bool kwinBlurSupported = !isSoftwareRender
        && QGuiApplication::platformName() != QStringLiteral("offscreen")
        && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
#else
    const bool kwinBlurSupported = false;
#endif
    settings.setKwinBlurSupported(kwinBlurSupported);
    if (!cliThemeOverride.isEmpty()) {
        settings.setThemeMode(cliThemeOverride);
    }
    if (!cliAccentOverride.isEmpty()) {
        settings.setAccentColor(cliAccentOverride);
    }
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
    engine.addImageProvider(QStringLiteral("icon"), new dfdx::SvgIconProvider());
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

    // Optional real KWin blur-behind on KDE Plasma Wayland (GPU mode only, clean fallback in --software-render)
    if (!engine.rootObjects().isEmpty()) {
        if (auto* quickWin = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
            auto applyWindowBackdrop = [quickWin, &settings, kwinBlurSupported]() {
                const bool wantBlur = kwinBlurSupported
                    && settings.kwinBlurEnabled()
                    && settings.themeMode() == QStringLiteral("liquid_glass");
#ifdef DFDX047_HAS_KWINDOWSYSTEM
                if (kwinBlurSupported) {
                    KWindowEffects::enableBlurBehind(quickWin, wantBlur);
                }
#endif
                quickWin->setProperty("windowBlurActive", wantBlur);
            };
            applyWindowBackdrop();
            QObject::connect(&settings, &dfdx::AppSettings::settingsChanged, quickWin, applyWindowBackdrop);
        }
    }

    if (cliUiScrollTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "SCROLL_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "SCROLL_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(1280, 820);

        auto sendWheel = [quickWin](QQuickItem* item, const QPoint& pixelDelta, const QPoint& angleDelta) {
            const QPointF centerScene = item->mapToScene(QPointF(item->width() * 0.5, item->height() * 0.5));
            const QPointF globalPos = quickWin->mapToGlobal(centerScene);
            QWheelEvent ev(centerScene, globalPos, pixelDelta, angleDelta,
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(quickWin, &ev);
        };

        auto flickableOf = [](QObject* obj) -> QObject* {
            if (!obj) return nullptr;
            if (obj->property("contentY").isValid()) return obj;
            return qvariant_cast<QObject*>(obj->property("contentItem"));
        };

        int stage = 0;
        double savedChatY = 0.0;
        double savedTouchY = 0.0;
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [&, rootObj, quickWin, timer]() {
            auto fail = [&](const char* msg) {
                std::fprintf(stderr, "SCROLL_E2E_FAIL stage=%d: %s\n", stage, msg);
                timer->stop();
                QCoreApplication::exit(10 + stage);
            };

            if (stage == 0) {
                // Verify initial chat opens near bottom with autoFollow=true, then wheel UP (mouse)
                auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                if (!chatView || !chatList) return fail("chatView/chatListView missing");
                const double y0 = chatList->property("contentY").toDouble();
                const double origY = chatList->property("originY").toDouble();
                const double topM = chatList->property("topMargin").toDouble();
                const double ch = chatList->property("contentHeight").toDouble();
                const double minY = origY - topM;
                if (ch <= chatList->height() + 50.0) return fail("chatList contentHeight not scrollable");
                if (!chatView->property("nearBottom").toBool() || !(y0 > minY + 40.0)) {
                    std::fprintf(stderr, "diag y0=%.1f origY=%.1f minY=%.1f ch=%.1f h=%.1f nearBottom=%d\n",
                                 y0, origY, minY, ch, chatList->height(), chatView->property("nearBottom").toBool() ? 1 : 0);
                    return fail("chatList did not start near bottom");
                }
                if (!chatView->property("autoFollow").toBool()) return fail("autoFollow should start true");
                savedChatY = y0;
                sendWheel(chatList, QPoint(0, 0), QPoint(0, 240));
                stage = 1;
            } else if (stage == 1) {
                // Verify mouse wheel UP scrolled up, disabled autoFollow, showed floating button,
                // and scrollToBottomRequested does NOT yank back down
                auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                auto* jumpBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("scrollToBottomBtn"));
                if (!chatView || !chatList || !jumpBtn) return fail("chat elements missing");
                const double y1 = chatList->property("contentY").toDouble();
                if (!(y1 < savedChatY - 40.0)) return fail("chatList did not scroll UP on mouse wheel");
                if (chatView->property("autoFollow").toBool()) return fail("autoFollow stayed true after scrolling UP");
                if (!jumpBtn->isVisible()) return fail("scrollToBottomBtn did not appear");
                savedTouchY = y1;
                // Simulate streaming token emitting scrollToBottomRequested while user is reading history
                emit controller.scrollToBottomRequested();
                stage = 2;
            } else if (stage == 2) {
                // Verify streaming did not yank contentY back down, then test touchpad pixelDelta UP
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                const double y2 = chatList->property("contentY").toDouble();
                if (qAbs(y2 - savedTouchY) > 5.0) return fail("scrollToBottomRequested yanked user back down");
                sendWheel(chatList, QPoint(0, 80), QPoint(0, 0));
                stage = 3;
            } else if (stage == 3) {
                // Verify touchpad scroll UP moved contentY immediately, then scroll back to bottom via jump helper
                auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                const double y3 = chatList->property("contentY").toDouble();
                if (!(y3 < savedTouchY - 40.0)) return fail("chatList did not scroll UP on touchpad pixelDelta");
                QMetaObject::invokeMethod(chatView, "scrollToBottomSmooth", Q_ARG(QVariant, true));
                stage = 4;
            } else if (stage == 4) {
                // Verify autoFollow re-enabled at bottom, then test Sidebar scroll DOWN
                auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
                auto* sidebarList = rootObj->findChild<QQuickItem*>(QStringLiteral("sidebarChatList"));
                if (!chatView->property("autoFollow").toBool()) return fail("autoFollow did not re-enable at bottom");
                if (!sidebarList) return fail("sidebarChatList missing");
                if (sidebarList->property("contentHeight").toDouble() <= sidebarList->height() + 20.0) {
                    return fail("sidebarChatList not scrollable");
                }
                sendWheel(sidebarList, QPoint(0, 0), QPoint(0, -240));
                stage = 5;
            } else if (stage == 5) {
                auto* sidebarList = rootObj->findChild<QQuickItem*>(QStringLiteral("sidebarChatList"));
                if (!(sidebarList->property("contentY").toDouble() > 20.0)) {
                    return fail("sidebarChatList did not scroll DOWN on wheel");
                }
                // Resize to compact 940x620 and switch to Tab 3 (ServerView) to verify responsive scroll
                quickWin->resize(940, 620);
                rootObj->setProperty("currentTab", 3);
                stage = 6;
            } else if (stage == 6) {
                auto* serverScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("serverScrollView"));
                if (!serverScroll) return fail("serverScrollView missing");
                sendWheel(serverScroll, QPoint(0, 0), QPoint(0, -240));
                stage = 7;
            } else if (stage == 7) {
                auto* serverScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("serverScrollView"));
                QObject* f = flickableOf(serverScroll);
                if (!f || !(f->property("contentY").toDouble() > 20.0)) {
                    std::fprintf(stderr, "diag server contentY=%.1f ch=%.1f h=%.1f\n",
                                 f ? f->property("contentY").toDouble() : -1.0,
                                 f ? f->property("contentHeight").toDouble() : -1.0,
                                 serverScroll->height());
                    return fail("serverScrollView did not scroll DOWN on wheel");
                }
                // Switch to Tab 2 (UpdatesView) at 940x620 and verify page scroll works
                rootObj->setProperty("currentTab", 2);
                stage = 8;
            } else if (stage == 8) {
                auto* updScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("updatesPageScroll"));
                if (!updScroll) return fail("updatesPageScroll missing");
                sendWheel(updScroll, QPoint(0, 0), QPoint(0, -240));
                stage = 9;
            } else if (stage == 9) {
                auto* updScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("updatesPageScroll"));
                QObject* f = flickableOf(updScroll);
                if (!f || !(f->property("contentY").toDouble() > 20.0)) {
                    std::fprintf(stderr, "diag updates contentY=%.1f ch=%.1f h=%.1f\n",
                                 f ? f->property("contentY").toDouble() : -1.0,
                                 f ? f->property("contentHeight").toDouble() : -1.0,
                                 updScroll->height());
                    return fail("updatesPageScroll did not scroll DOWN on wheel");
                }
                // Restore 1280x820 and switch to Tab 4 (SettingsView -> Geral subtab 0)
                quickWin->resize(1280, 820);
                rootObj->setProperty("settingsSubTab", 0);
                rootObj->setProperty("currentTab", 4);
                stage = 10;
            } else if (stage == 10) {
                auto* settingsScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("settingsScrollView"));
                if (!settingsScroll) return fail("settingsScrollView missing");
                sendWheel(settingsScroll, QPoint(0, 0), QPoint(0, -240));
                stage = 11;
            } else if (stage == 11) {
                auto* settingsScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("settingsScrollView"));
                QObject* f = flickableOf(settingsScroll);
                if (!f || !(f->property("contentY").toDouble() > 20.0)) {
                    std::fprintf(stderr, "diag settings contentY=%.1f ch=%.1f h=%.1f\n",
                                 f ? f->property("contentY").toDouble() : -1.0,
                                 f ? f->property("contentHeight").toDouble() : -1.0,
                                 settingsScroll->height());
                    return fail("settingsScrollView did not scroll DOWN on wheel");
                }
                // Switch to Settings -> Memória subtab (2) and verify memoriesListView scroll
                rootObj->setProperty("settingsSubTab", 2);
                stage = 12;
            } else if (stage == 12) {
                auto* memList = rootObj->findChild<QQuickItem*>(QStringLiteral("memoriesListView"));
                if (!memList) return fail("memoriesListView missing");
                if (memList->property("contentHeight").toDouble() > memList->height() + 20.0) {
                    sendWheel(memList, QPoint(0, 0), QPoint(0, -240));
                }
                stage = 13;
            } else if (stage == 13) {
                auto* memList = rootObj->findChild<QQuickItem*>(QStringLiteral("memoriesListView"));
                if (memList->property("contentHeight").toDouble() > memList->height() + 20.0) {
                    if (!(memList->property("contentY").toDouble() > 20.0)) {
                        return fail("memoriesListView did not scroll DOWN on wheel");
                    }
                }
                // Also test Settings -> Temas subtab (1) scroll & live theme switch
                rootObj->setProperty("settingsSubTab", 1);
                stage = 14;
            } else if (stage == 14) {
                auto* themesScroll = rootObj->findChild<QQuickItem*>(QStringLiteral("themesScrollView"));
                if (!themesScroll) return fail("themesScrollView missing");
                sendWheel(themesScroll, QPoint(0, 0), QPoint(0, -240));
                stage = 15;
            } else if (stage == 15) {
                std::printf("SCROLL_E2E_OK\n");
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(220);
    } else if (cliUiSmokeTest) {
        if (engine.rootObjects().isEmpty()) {
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (quickWin && cliWinW >= 940 && cliWinH >= 620) {
            quickWin->resize(cliWinW, cliWinH);
        }
        if (!cliScreenshotDir.isEmpty()) {
            QDir().mkpath(cliScreenshotDir);
        }
        // Visit all 5 top-level tabs + all 5 Settings sub-tabs
        struct SmokeView { int tab; int subTab; const char* name; };
        const QVector<SmokeView> views = {
            {0, 0, "00_chat"},
            {1, 0, "01_projects"},
            {2, 0, "02_updates"},
            {3, 0, "03_server"},
            {4, 0, "04_settings_geral"},
            {4, 1, "05_settings_temas"},
            {4, 2, "06_settings_memoria"},
            {4, 3, "07_settings_benchmarks"},
            {4, 4, "08_settings_backup"}
        };
        int step = 0;
        int phase = 0;
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [rootObj, quickWin, cliScreenshotDir, views, &step, &phase, timer]() {
            if (step < views.size()) {
                if (phase == 0) {
                    rootObj->setProperty("settingsSubTab", views[step].subTab);
                    rootObj->setProperty("currentTab", views[step].tab);
                    if (cliScreenshotDir.isEmpty()) {
                        ++step;
                    } else {
                        phase = 1;
                    }
                } else {
                    if (quickWin) {
                        const QImage shot = quickWin->grabWindow();
                        shot.save(QStringLiteral("%1/%2.png").arg(cliScreenshotDir, QString::fromLatin1(views[step].name)));
                    }
                    phase = 0;
                    ++step;
                }
            } else {
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(cliScreenshotDir.isEmpty() ? 90 : 200);
    }

    return app.exec();
}
