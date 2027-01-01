// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "core/ActivityTracker.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/ArtifactManager.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "core/QmlSandboxBridge.h"
#include "core/SvgIconProvider.h"
#include "network/HubClient.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/NativeFileDialog.h"
#include "studio/StudioController.h"
#include "platform/PlatformBridge.h"
#include "server/BackupManager.h"
#include "server/BenchRunner.h"
#include "server/ModelScanner.h"
#include "server/ServerManager.h"
#include "server/UpdateManager.h"
#include "stt/SpeechController.h"
#include "stt/WhisperWorker.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHostAddress>
#include <QIcon>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QMimeData>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QWheelEvent>
#include <cstdio>
#include <cstring>

#ifdef DFDX047_HAS_KWINDOWSYSTEM
#include <KWindowEffects>
#endif

#ifndef DFDX047_VERSION
#define DFDX047_VERSION "1.0.9"
#endif

int main(int argc, char* argv[])
{
    bool cliSoftwareRender = false;
    bool cliUiSmokeTest = false;
    bool cliUiScrollTest = false;
    bool cliUiInspectorTest = false;
    bool cliUiStressTest = false;
    bool cliUiUsabilityTest = false;
    bool cliUiMultistepTest = false;
    bool cliUiCompactionTest = false;
    bool cliUiSamplingTest = false;
    bool cliUiStudioShots = false;
    bool cliUiV120Test = false;
    bool cliUiV140Test = false;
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
        } else if (std::strcmp(argv[i], "--ui-inspector-test") == 0) {
            cliUiInspectorTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-stress-test") == 0) {
            cliUiStressTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-usability-test") == 0) {
            cliUiUsabilityTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-multistep-test") == 0) {
            cliUiMultistepTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-compaction-test") == 0) {
            cliUiCompactionTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-sampling-test") == 0) {
            cliUiSamplingTest = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-studio-shots") == 0) {
            cliUiStudioShots = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-v120-test") == 0) {
            cliUiV120Test = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--ui-v140-test") == 0) {
            cliUiV140Test = true;
            cliSoftwareRender = true;
        } else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("dfdx047-ai %s\n", DFDX047_VERSION);
            return 0;
        } else if (std::strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            cliDataDir = QString::fromUtf8(argv[++i]);
        } else if (std::strcmp(argv[i], "--ui-screenshot-dir") == 0 && i + 1 < argc) {
            cliScreenshotDir = QString::fromUtf8(argv[++i]);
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
        if (!cliScreenshotDir.isEmpty()
            && !cliUiScrollTest && !cliUiInspectorTest && !cliUiStressTest
            && !cliUiUsabilityTest && !cliUiMultistepTest && !cliUiCompactionTest
            && !cliUiSamplingTest && !cliUiStudioShots && !cliUiV120Test && !cliUiV140Test) {
            cliUiSmokeTest = true;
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

    QApplication app(argc, argv);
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

    if (cliUiSamplingTest || cliUiCompactionTest || cliUiStressTest || cliUiMultistepTest || cliUiV140Test) {
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
    }

    dfdx::LlmClient llm(&settings);
    dfdx::HubClient hubClient(&settings);
    dfdx::StudioController studio(&settings, &hubClient);
    dfdx::NativeFileDialog nativeDialog;
    dfdx::MessageModel messageModel;
    dfdx::MemoryManager memoryManager(&settings, &db);
    dfdx::WebTools webTools(&settings);
    dfdx::ActivityTracker activityTracker(&db, platform.get());
    dfdx::ArtifactManager artifactManager(&settings, &db, platform.get());
    dfdx::QmlSandboxBridge qmlSandbox;
    dfdx::AgentRunner agentRunner(&memoryManager, &webTools, &artifactManager, &activityTracker);
    dfdx::WhisperWorker whisperWorker(&settings);
    dfdx::SpeechController speechController(&settings);
    dfdx::ModelScanner modelScanner(&settings, &db);
    dfdx::ServerManager serverManager(&settings, &db, platform.get(), &llm);
    dfdx::UpdateManager updateManager(&settings);
    dfdx::BenchRunner benchRunner(&settings, &db, platform.get());
    dfdx::BackupManager backupManager(&settings, &db, &memoryManager);
    dfdx::AppController controller(&settings, &db, platform.get(), &llm, &messageModel, &memoryManager, &agentRunner, &artifactManager, &activityTracker);
    controller.setHubClient(&hubClient);
    controller.setServerManager(&serverManager);
    controller.setSpeechController(&speechController);
    controller.setNativeFileDialog(&nativeDialog);

    QObject::connect(&backupManager, &dfdx::BackupManager::dataRestored, &controller, [&]() {
        controller.reloadAll();
        memoryManager.refresh();
        modelScanner.reloadProfiles();
    });

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new dfdx::SvgIconProvider());
    engine.addImageProvider(QStringLiteral("artifactsvg"), new dfdx::ArtifactSvgProvider(&artifactManager));
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("messageModel"), &messageModel);
    engine.rootContext()->setContextProperty(QStringLiteral("memoryManager"), &memoryManager);
    engine.rootContext()->setContextProperty(QStringLiteral("agentRunner"), &agentRunner);
    engine.rootContext()->setContextProperty(QStringLiteral("activityTracker"), &activityTracker);
    engine.rootContext()->setContextProperty(QStringLiteral("artifactManager"), &artifactManager);
    engine.rootContext()->setContextProperty(QStringLiteral("qmlSandbox"), &qmlSandbox);
    engine.rootContext()->setContextProperty(QStringLiteral("whisperWorker"), &whisperWorker);
    engine.rootContext()->setContextProperty(QStringLiteral("speechController"), &speechController);
    engine.rootContext()->setContextProperty(QStringLiteral("modelScanner"), &modelScanner);
    engine.rootContext()->setContextProperty(QStringLiteral("serverManager"), &serverManager);
    engine.rootContext()->setContextProperty(QStringLiteral("hubClient"), &hubClient);
    engine.rootContext()->setContextProperty(QStringLiteral("studio"), &studio);
    engine.rootContext()->setContextProperty(QStringLiteral("nativeDialog"), &nativeDialog);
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

        struct ScrollState {
            int stage = 0;
            double savedChatY = 0.0;
            double savedTouchY = 0.0;
        };
        auto st = std::make_shared<ScrollState>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, sendWheel, flickableOf, &controller]() {
            int& stage = st->stage;
            double& savedChatY = st->savedChatY;
            double& savedTouchY = st->savedTouchY;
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
    } else if (cliUiInspectorTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "INSPECTOR_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "INSPECTOR_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        if (cliWinW >= 940 && cliWinH >= 620) {
            quickWin->resize(cliWinW, cliWinH);
        } else {
            quickWin->resize(1280, 820);
        }
        if (!cliScreenshotDir.isEmpty()) {
            QDir().mkpath(cliScreenshotDir);
        }

        auto stagePtr = std::make_shared<int>(0);
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [stagePtr, rootObj, quickWin, timer, cliScreenshotDir, &activityTracker, &artifactManager, &settings]() {
            int& stage = *stagePtr;
            auto fail = [&](const char* msg) {
                std::fprintf(stderr, "INSPECTOR_E2E_FAIL stage=%d: %s\n", stage, msg);
                timer->stop();
                QCoreApplication::exit(30 + stage);
            };

            auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
            if (!chatView) return fail("tabChatView missing");

            if (stage == 0) {
                // Stage 0: Panel collapsed cleanly
                chatView->setProperty("inspectorOpen", false);
                stage = 1;
            } else if (stage == 1) {
                if (chatView->property("inspectorOpen").toBool()) return fail("inspectorOpen should be false");
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_collapsed.png"));
                }
                // Stage 1 -> Open panel on Atividade tab (0) and select first file diff
                chatView->setProperty("inspectorTab", 0);
                chatView->setProperty("inspectorOpen", true);
                if (!activityTracker.files().isEmpty()) {
                    activityTracker.selectFile(activityTracker.files().first().toMap().value(QStringLiteral("path")).toString());
                }
                stage = 2;
            } else if (stage == 2) {
                if (!chatView->property("inspectorOpen").toBool()) return fail("inspectorOpen should be true");
                auto* panel = rootObj->findChild<QQuickItem*>(QStringLiteral("rightInspectorPanel"));
                if (!panel || panel->width() < 260) return fail("rightInspectorPanel did not expand");
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_activity_diff.png"));
                }
                // Stage 2 -> Switch to Artefatos tab (1), Preview mode (0) — SVG artifact
                chatView->setProperty("inspectorTab", 1);
                const auto arts = artifactManager.artifacts();
                for (const auto& item : arts) {
                    const auto m = item.toMap();
                    if (m.value(QStringLiteral("kind")).toString() == QStringLiteral("svg")) {
                        artifactManager.selectArtifact(m.value(QStringLiteral("id")).toString());
                        break;
                    }
                }
                stage = 3;
            } else if (stage == 3) {
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_artifact_svg.png"));
                }
                // Select valid QML artifact
                const auto arts = artifactManager.artifacts();
                for (const auto& item : arts) {
                    const auto m = item.toMap();
                    const QString t = m.value(QStringLiteral("title")).toString();
                    if (m.value(QStringLiteral("kind")).toString() == QStringLiteral("qml")
                        && t.contains(QStringLiteral("Valido"), Qt::CaseSensitive)) {
                        artifactManager.selectArtifact(m.value(QStringLiteral("id")).toString());
                        break;
                    }
                }
                stage = 4;
            } else if (stage == 4) {
                auto* sandbox = rootObj->findChild<QQuickItem*>(QStringLiteral("qmlSandboxPreview"));
                if (!sandbox || !sandbox->property("sandboxOk").toBool()) {
                    return fail("valid QML sandbox artifact failed to render");
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_artifact_qml.png"));
                }
                // Select invalid QML artifact -> must catch error safely without crashing
                const auto arts = artifactManager.artifacts();
                for (const auto& item : arts) {
                    const auto m = item.toMap();
                    const QString t = m.value(QStringLiteral("title")).toString();
                    if (m.value(QStringLiteral("kind")).toString() == QStringLiteral("qml")
                        && t.contains(QStringLiteral("Invalido"), Qt::CaseSensitive)) {
                        artifactManager.selectArtifact(m.value(QStringLiteral("id")).toString());
                        break;
                    }
                }
                stage = 5;
            } else if (stage == 5) {
                auto* sandbox = rootObj->findChild<QQuickItem*>(QStringLiteral("qmlSandboxPreview"));
                if (!sandbox || sandbox->property("sandboxOk").toBool() || sandbox->property("sandboxError").toString().isEmpty()) {
                    return fail("invalid QML sandbox artifact did not report isolated error");
                }
                // Select HTML v1->v2 artifact first, then switch Artifacts view mode to Diff (2)
                const auto arts = artifactManager.artifacts();
                for (const auto& item : arts) {
                    const auto m = item.toMap();
                    if (m.value(QStringLiteral("kind")).toString() == QStringLiteral("html")) {
                        artifactManager.selectArtifact(m.value(QStringLiteral("id")).toString());
                        break;
                    }
                }
                auto* artView = rootObj->findChild<QQuickItem*>(QStringLiteral("artifactsTabView"));
                if (artView) {
                    artView->setProperty("viewMode", 2);
                }
                stage = 6;
            } else if (stage == 6) {
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_artifact_diff.png"));
                }
                // Test compact 940x620 + Solid theme (collapse sidebar as well for clean compact layout)
                auto* sb = rootObj->findChild<QQuickItem*>(QStringLiteral("mainSidebar"));
                if (sb) sb->setProperty("collapsed", true);
                quickWin->resize(940, 620);
                settings.setThemeMode(QStringLiteral("solid"));
                stage = 7;
            } else if (stage == 7) {
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_compact_solid.png"));
                }
                // Close panel again
                chatView->setProperty("inspectorOpen", false);
                stage = 8;
            } else if (stage == 8) {
                if (chatView->property("inspectorOpen").toBool()) return fail("inspectorOpen did not close");
                std::printf("INSPECTOR_E2E_OK\n");
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(260);
    } else if (cliUiMultistepTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "MULTISTEP_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "MULTISTEP_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        if (cliWinW >= 940 && cliWinH >= 620) {
            quickWin->resize(cliWinW, cliWinH);
        } else {
            quickWin->resize(1280, 820);
        }
        if (!cliScreenshotDir.isEmpty()) {
            QDir().mkpath(cliScreenshotDir);
        }

        auto* mockServer = new QTcpServer(&app);
        if (!mockServer->listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "MULTISTEP_E2E_FAIL: failed to listen on localhost\n");
            return 4;
        }
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(mockServer->serverPort());
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setIsRemote(false);
        settings.setDefaultExecutionMode(QStringLiteral("agent"));

        auto reqCount = std::make_shared<int>(0);

        auto buildFramesForStep = [](int step) -> QVector<QByteArray> {
            auto textChunk = [](const QString& piece) -> QByteArray {
                QJsonObject delta{{QStringLiteral("content"), piece}};
                QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
                QJsonObject payload{{QStringLiteral("choices"), QJsonArray{choice}}};
                return "data: " + QJsonDocument(payload).toJson(QJsonDocument::Compact) + "\n\n";
            };
            auto toolFrame = [](const QString& callId, const QString& cmd) -> QByteArray {
                const QString argsStr = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("command"), cmd}}).toJson(QJsonDocument::Compact));
                QJsonObject fn{{QStringLiteral("name"), QStringLiteral("run_shell")}, {QStringLiteral("arguments"), argsStr}};
                QJsonObject tc{{QStringLiteral("index"), 0}, {QStringLiteral("id"), callId}, {QStringLiteral("type"), QStringLiteral("function")}, {QStringLiteral("function"), fn}};
                QJsonObject delta{{QStringLiteral("tool_calls"), QJsonArray{tc}}};
                QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}, {QStringLiteral("finish_reason"), QStringLiteral("tool_calls")}};
                QJsonObject payload{{QStringLiteral("choices"), QJsonArray{choice}}};
                return "data: " + QJsonDocument(payload).toJson(QJsonDocument::Compact) + "\n\n";
            };

            if (step == 0) {
                return {
                    textChunk(QStringLiteral("Conectado à rede Vodafone-5G (Wi-Fi 6). ")),
                    textChunk(QStringLiteral("Primeiro vou verificar a interface ativa e medir a latência:")),
                    toolFrame(QStringLiteral("call_wifi_1"), QStringLiteral("printf 'iface=wlp4s0 link=866Mbps rtt_avg=14.2ms\\n'")),
                    "data: [DONE]\n\n"
                };
            }
            if (step == 1) {
                return {
                    textChunk(QStringLiteral("Latência estável (14,2 ms). ")),
                    textChunk(QStringLiteral("Agora medirei a velocidade de download via Cloudflare:")),
                    toolFrame(QStringLiteral("call_wifi_2"), QStringLiteral("printf 'cloudflare_dl=318.4 Mbps\\n'")),
                    "data: [DONE]\n\n"
                };
            }
            if (step == 2) {
                return {
                    textChunk(QStringLiteral("Download consistente em 318 Mbps. ")),
                    textChunk(QStringLiteral("Confirmando em um segundo servidor:")),
                    toolFrame(QStringLiteral("call_wifi_3"), QStringLiteral("printf 'mirror_dl=311.8 Mbps\\n'")),
                    "data: [DONE]\n\n"
                };
            }
            if (step == 3) {
                return {
                    textChunk(QStringLiteral("Taxa de download consistente. ")),
                    textChunk(QStringLiteral("Por fim, medindo o upload:")),
                    toolFrame(QStringLiteral("call_wifi_4"), QStringLiteral("printf 'cloudflare_ul=154.6 Mbps\\n'")),
                    "data: [DONE]\n\n"
                };
            }
            QVector<QByteArray> out;
            out.append(textChunk(QStringLiteral("## Resultado do teste de velocidade (agora)\n\n")));
            out.append(textChunk(QStringLiteral("A conexão Wi-Fi está estável e próxima do limite contratado.\n\n")));
            out.append(textChunk(QStringLiteral("| Métrica | Medição | Avaliação |\n| --- | --- | --- |\n")));
            out.append(textChunk(QStringLiteral("| **Latência (Ping)** | `14,2 ms` | Excelente |\n")));
            out.append(textChunk(QStringLiteral("| **Download (Cloudflare)** | `318,4 Mbps` | Consistente |\n")));
            out.append(textChunk(QStringLiteral("| **Download (Confirmação)** | `311,8 Mbps` | Estável |\n")));
            out.append(textChunk(QStringLiteral("| **Upload** | `154,6 Mbps` | Ótimo |\n\n")));
            out.append(textChunk(QStringLiteral("- Zero perda de pacotes durante as medições.\n- Canal 5 GHz operando sem sinais de congestionamento.")));
            out.append("data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}],\"timings\":{\"predicted_per_second\":185.0}}\n\n");
            out.append("data: {\"id\":\"chatcmpl-ms\",\"object\":\"chat.completion.chunk\",\"choices\":[],\"usage\":{\"prompt_tokens\":3200,\"completion_tokens\":420,\"total_tokens\":3620}}\n\n");
            out.append("data: [DONE]\n\n");
            return out;
        };

        QObject::connect(mockServer, &QTcpServer::newConnection, &app, [mockServer, reqCount, buildFramesForStep]() {
            QTcpSocket* sock = mockServer->nextPendingConnection();
            if (!sock) return;
            auto reqBuf = std::make_shared<QByteArray>();
            auto started = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, reqBuf, started, reqCount, buildFramesForStep]() {
                reqBuf->append(sock->readAll());
                if (*started || !reqBuf->contains("\r\n\r\n")) return;
                *started = true;
                const int step = (*reqCount)++;
                const QVector<QByteArray> frames = buildFramesForStep(step);
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                sock->flush();

                auto idx = std::make_shared<int>(0);
                auto* feedTimer = new QTimer(sock);
                feedTimer->setInterval(45);
                QObject::connect(feedTimer, &QTimer::timeout, sock, [sock, feedTimer, idx, frames]() {
                    if (sock->state() != QAbstractSocket::ConnectedState) {
                        feedTimer->stop();
                        return;
                    }
                    if (*idx < frames.size()) {
                        sock->write(frames.at(*idx));
                        sock->flush();
                        ++(*idx);
                    }
                    if (*idx >= frames.size()) {
                        feedTimer->stop();
                        sock->disconnectFromHost();
                    }
                });
                feedTimer->start();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        auto sendWheel = [quickWin](QQuickItem* item, const QPoint& pixelDelta, const QPoint& angleDelta) {
            const QPointF centerScene = item->mapToScene(QPointF(item->width() * 0.5, item->height() * 0.5));
            const QPointF globalPos = quickWin->mapToGlobal(centerScene);
            QWheelEvent ev(centerScene, globalPos, pixelDelta, angleDelta,
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(quickWin, &ev);
        };

        struct MultiStepState {
            int stage = 0;
            int waitTicks = 0;
            double savedUpY = 0.0;
            qint64 screenshotChatId = 0;
        };
        auto st = std::make_shared<MultiStepState>();
        auto* driver = new QTimer(&app);
        QObject::connect(driver, &QTimer::timeout, &app, [st, rootObj, quickWin, driver, sendWheel, reqCount, cliScreenshotDir, &db, &controller, &messageModel]() {
            int& stage = st->stage;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "MULTISTEP_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                driver->stop();
                QCoreApplication::exit(60 + stage);
            };

            auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
            auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
            if (!chatView || !chatList) return fail(QStringLiteral("chatView/chatListView missing"));

            if (stage == 0) {
                // Create chat with 3 filler exchanges so the list overflows viewport immediately for scroll-under-streaming test
                controller.newChat(0);
                controller.renameChat(controller.currentChatId(), QStringLiteral("Teste de velocidade Wi-Fi"));
                const qint64 cid = controller.currentChatId();
                for (int i = 1; i <= 3; ++i) {
                    dfdx::MessageRecord u;
                    u.chatId = cid;
                    u.role = QStringLiteral("user");
                    u.content = QStringLiteral("Diagnóstico prévio #%1 da rede local e interface Wi-Fi.").arg(i);
                    db.insertMessage(u);
                    dfdx::MessageRecord a;
                    a.chatId = cid;
                    a.role = QStringLiteral("assistant");
                    a.content = QStringLiteral("Registro #%1 verificado: interface `wlp4s0` ativa no canal 5 GHz com sinal estável.\n\nTudo pronto para iniciar a medição de velocidade quando solicitado.").arg(i);
                    db.insertMessage(a);
                }
                controller.selectChat(cid);
                controller.setCurrentExecutionMode(QStringLiteral("agent"));
                controller.sendUserMessage(QStringLiteral("Teste a velocidade real do meu Wi-Fi agora."));
                stage = 1;
            } else if (stage == 1) {
                // Wait until mid-stream (at least step 2 started and list overflows) then wheel UP
                const double ch = chatList->property("contentHeight").toDouble();
                if (*reqCount >= 2 && controller.isGenerating() && ch > chatList->height() + 120.0) {
                    st->savedUpY = chatList->property("contentY").toDouble();
                    sendWheel(chatList, QPoint(0, 0), QPoint(0, 360));
                    stage = 2;
                } else if (!controller.isGenerating()) {
                    return fail(QStringLiteral("Multi-step turn finished before mid-stream scroll check (reqCount=%1 ch=%.1f)")
                                    .arg(*reqCount).arg(ch));
                }
            } else if (stage == 2) {
                const double yAfter = chatList->property("contentY").toDouble();
                if (!(yAfter < st->savedUpY - 40.0)) {
                    return fail(QStringLiteral("Scroll UP blocked during multi-step streaming: before=%.1f after=%.1f")
                                    .arg(st->savedUpY).arg(yAfter));
                }
                if (chatView->property("autoFollow").toBool()) {
                    return fail(QStringLiteral("autoFollow remained true after wheel UP during multi-step streaming"));
                }
                st->savedUpY = yAfter;
                stage = 3;
            } else if (stage == 3) {
                // Verify subsequent tool steps & streaming chunks do NOT yank user back down
                const double yNow = chatList->property("contentY").toDouble();
                if (yNow > st->savedUpY + 15.0) {
                    return fail(QStringLiteral("Multi-step streaming yanked user back down: locked=%.1f now=%.1f")
                                    .arg(st->savedUpY).arg(yNow));
                }
                if (chatView->property("autoFollow").toBool()) {
                    return fail(QStringLiteral("autoFollow re-enabled unexpectedly during multi-step streaming"));
                }
                if (!controller.isGenerating()) {
                    // Scroll to bottom so the finished multi-step bubble is instantiated & visible
                    QMetaObject::invokeMethod(chatView, "scrollToBottomSmooth", Q_ARG(QVariant, true));
                    stage = 4;
                    st->waitTicks = 0;
                }
            } else if (stage == 4) {
                if (++st->waitTicks < 2) return;

                // Validate plain content paragraph breaks
                const auto lastRec = messageModel.recordAt(messageModel.rowCount() - 1);
                if (!lastRec.content.contains(QStringLiteral("latência:\n\nLatência estável"))
                    || !lastRec.content.contains(QStringLiteral("Cloudflare:\n\nDownload consistente"))
                    || !lastRec.content.contains(QStringLiteral("upload:\n\n## Resultado do teste de velocidade (agora)"))) {
                    return fail(QStringLiteral("Missing \\n\\n breaks in plain content: %1").arg(lastRec.content.left(300)));
                }
                if (lastRec.content.contains(QStringLiteral(":Latência"))
                    || lastRec.content.contains(QStringLiteral(":Download"))
                    || lastRec.content.contains(QStringLiteral(":##"))) {
                    return fail(QStringLiteral("Detected glued multi-step text in plain content"));
                }

                // Validate chronological visual order in the live QML scene graph (ListView delegates live in childItems())
                auto findVisualItem = [](QQuickItem* root, const QString& name) -> QQuickItem* {
                    std::function<QQuickItem*(QQuickItem*)> dfs = [&](QQuickItem* cur) -> QQuickItem* {
                        if (!cur) return nullptr;
                        if (cur->objectName() == name) return cur;
                        for (QQuickItem* ch : cur->childItems()) {
                            if (QQuickItem* found = dfs(ch)) return found;
                        }
                        return nullptr;
                    };
                    return dfs(root);
                };

                const QStringList expectedNames = {
                    QStringLiteral("segment_intermediate_text_0"),
                    QStringLiteral("segment_tool_call_wifi_1"),
                    QStringLiteral("segment_intermediate_text_2"),
                    QStringLiteral("segment_tool_call_wifi_2"),
                    QStringLiteral("segment_intermediate_text_4"),
                    QStringLiteral("segment_tool_call_wifi_3"),
                    QStringLiteral("segment_intermediate_text_6"),
                    QStringLiteral("segment_tool_call_wifi_4"),
                    QStringLiteral("segment_final_text_8")
                };

                double prevY = -1e9;
                QQuickItem* finalSegItem = nullptr;
                for (const QString& name : expectedNames) {
                    auto* segItem = findVisualItem(chatList, name);
                    if (!segItem || !segItem->isVisible() || segItem->height() <= 0.0) {
                        return fail(QStringLiteral("Missing or invisible chronological segment: %1").arg(name));
                    }
                    const double sy = segItem->mapToScene(QPointF(0, 0)).y();
                    if (sy <= prevY + 1.0) {
                        return fail(QStringLiteral("Out-of-order Y for %1: %.1f <= %.1f").arg(name).arg(sy).arg(prevY));
                    }
                    prevY = sy;
                    if (name == QStringLiteral("segment_final_text_8")) {
                        finalSegItem = segItem;
                    }
                }

                // Verify "## Resultado do teste de velocidade (agora)" rendered as a real H2 heading, not raw "## "
                auto* headingItem = finalSegItem ? findVisualItem(finalSegItem, QStringLiteral("markdownHeading")) : nullptr;
                if (!headingItem) {
                    return fail(QStringLiteral("Final answer did not render a real markdownHeading item"));
                }
                const int headingLvl = headingItem->property("lvl").toInt();
                const QString headingPlain = headingItem->property("plainHeadingText").toString();
                const QString headingRich = headingItem->property("text").toString();
                if (headingLvl != 2 || !headingPlain.contains(QStringLiteral("Resultado do teste de velocidade"))) {
                    return fail(QStringLiteral("Unexpected heading lvl=%1 text='%2'").arg(headingLvl).arg(headingPlain));
                }
                if (headingRich.contains(QStringLiteral("##"))) {
                    return fail(QStringLiteral("Heading still contains raw '##': %1").arg(headingRich));
                }

                if (cliScreenshotDir.isEmpty()) {
                    std::printf("MULTISTEP_E2E_OK segments=9 heading_lvl=%d\n", headingLvl);
                    std::fflush(stdout);
                    driver->stop();
                    QCoreApplication::quit();
                    return;
                }

                // For clean 1280x820 visual inspection screenshot: create a clean single-turn chat with the exact persisted message
                controller.newChat(0);
                st->screenshotChatId = controller.currentChatId();
                controller.renameChat(st->screenshotChatId, QStringLiteral("Teste de velocidade Wi-Fi"));
                dfdx::MessageRecord cleanUser;
                cleanUser.chatId = st->screenshotChatId;
                cleanUser.role = QStringLiteral("user");
                cleanUser.content = QStringLiteral("Teste a velocidade real do meu Wi-Fi agora.");
                db.insertMessage(cleanUser);
                dfdx::MessageRecord cleanAsst = lastRec;
                cleanAsst.id = 0;
                cleanAsst.chatId = st->screenshotChatId;
                db.insertMessage(cleanAsst);
                controller.selectChat(st->screenshotChatId);
                stage = 5;
                st->waitTicks = 0;
            } else if (stage == 5) {
                if (++st->waitTicks < 3) return;
                // Capture bottom (divider + H2 + table + steps) and top (user prompt + early steps) screenshots
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/multistep_wifi_bottom_1280x820.png"));
                chatList->setProperty("contentY", chatList->property("originY").toDouble() - chatList->property("topMargin").toDouble());
                stage = 6;
                st->waitTicks = 0;
            } else if (stage == 6) {
                if (++st->waitTicks < 2) return;
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/multistep_wifi_top_1280x820.png"));
                std::printf("MULTISTEP_E2E_OK segments=9 heading_lvl=2 screenshots_saved=1\n");
                std::fflush(stdout);
                driver->stop();
                QCoreApplication::quit();
            }
        });
        driver->start(120);
    } else if (cliUiStudioShots && !cliScreenshotDir.isEmpty()) {
        if (engine.rootObjects().isEmpty()) return 2;
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (quickWin) quickWin->resize(cliWinW >= 940 ? cliWinW : 1280, cliWinH >= 620 ? cliWinH : 820);
        QDir().mkpath(cliScreenshotDir);
        auto st = std::make_shared<int>(0);
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, cliScreenshotDir, &db, &controller, &studio]() {
            const int s = (*st)++;
            if (s == 1) {
                // Seed a realistic Chat message with an inline generated image (present_image)
                const QString sampleImg = QStringLiteral("/mnt/jogos/IA Local/exports/imagens/phase4_zimage_thumb_1280x720.png");
                if (QFileInfo::exists(sampleImg)) {
                    controller.newChat(0);
                    controller.renameChat(controller.currentChatId(), QStringLiteral("Thumbnail RTX 4080"));
                    dfdx::MessageRecord u;
                    u.chatId = controller.currentChatId();
                    u.role = QStringLiteral("user");
                    u.content = QStringLiteral("Gere uma thumbnail 1280x720 destacando a RTX 4080 SUPER e mostre aqui no chat.");
                    u.status = QStringLiteral("done");
                    db.insertMessage(u);

                    QJsonObject meta;
                    meta.insert(QStringLiteral("cardType"), QStringLiteral("export"));
                    meta.insert(QStringLiteral("isImage"), true);
                    meta.insert(QStringLiteral("filePath"), sampleImg);
                    meta.insert(QStringLiteral("fileName"), QStringLiteral("phase4_zimage_thumb_1280x720.png"));
                    meta.insert(QStringLiteral("title"), QStringLiteral("Thumbnail RTX 4080 SUPER"));
                    meta.insert(QStringLiteral("sizeText"), QStringLiteral("1.38 MB"));
                    meta.insert(QStringLiteral("format"), QStringLiteral("PNG"));
                    QJsonObject tc;
                    tc.insert(QStringLiteral("id"), QStringLiteral("call_present_1"));
                    tc.insert(QStringLiteral("name"), QStringLiteral("present_image"));
                    tc.insert(QStringLiteral("status"), QStringLiteral("done"));
                    tc.insert(QStringLiteral("meta"), meta);

                    dfdx::MessageRecord a;
                    a.chatId = controller.currentChatId();
                    a.role = QStringLiteral("assistant");
                    a.content = QStringLiteral("Aqui está a thumbnail gerada em 1280×720 pronta para download:");
                    a.toolCallsJson = QString::fromUtf8(QJsonDocument(QJsonArray{tc}).toJson(QJsonDocument::Compact));
                    a.status = QStringLiteral("done");
                    db.insertMessage(a);
                    controller.selectChat(controller.currentChatId());
                }
            } else if (s == 4) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_inline_image.png"));
                if (auto* btn = rootObj->findChild<QObject*>(QStringLiteral("footerEngineSwitchBtn"))) {
                    QMetaObject::invokeMethod(btn, "click");
                }
            } else if (s == 6) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/sidebar_engine_popover.png"));
                if (auto* pop = rootObj->findChild<QObject*>(QStringLiteral("engineSwitcherPopover"))) {
                    QMetaObject::invokeMethod(pop, "close");
                }
                rootObj->setProperty("currentTab", 5);
            } else if (s == 9) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/studio_image.png"));
                if (auto* v = rootObj->findChild<QObject*>(QStringLiteral("studioViewRoot"))) {
                    QMetaObject::invokeMethod(v, "setImgModeSafe", Q_ARG(QVariant, QStringLiteral("edit")));
                    v->setProperty("imgAdvOpen", true);
                }
            } else if (s == 11) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/studio_edit_adv.png"));
                if (auto* v = rootObj->findChild<QObject*>(QStringLiteral("studioViewRoot"))) {
                    v->setProperty("imgAdvOpen", false);
                    v->setProperty("subTab", 1);
                }
            } else if (s == 14) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/studio_video_player.png"));
                if (auto* v = rootObj->findChild<QObject*>(QStringLiteral("studioViewRoot"))) {
                    v->setProperty("subTab", 2);
                }
            } else if (s == 16) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/studio_music_xl.png"));
                if (auto* v = rootObj->findChild<QObject*>(QStringLiteral("studioViewRoot"))) {
                    v->setProperty("subTab", 3);
                    v->setProperty("sfxPrompt", QStringLiteral("cinematic fast deep whoosh transition sound effect, clean studio foley"));
                    v->setProperty("sfxSeconds", 3.0);
                    v->setProperty("sfxBatch", 2);
                }
            } else if (s == 19) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/studio_sfx.png"));
                rootObj->setProperty("currentTab", 2);
            } else if (s == 23) {
                quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/updates_sfx.png"));
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(180);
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
        // Visit all top-level tabs + Settings sub-tabs + Studio sub-tabs (including Efeitos SFX & Voz Qwen3-TTS)
        struct SmokeView { int tab; int subTab; const char* name; };
        const QVector<SmokeView> views = {
            {0, 0, "00_chat"},
            {1, 0, "01_projects"},
            {2, 0, "02_updates"},
            {3, 0, "03_server"},
            {4, 0, "04_settings_geral"},
            {4, 0, "04b_settings_voz"},
            {4, 1, "05_settings_temas"},
            {4, 2, "06_settings_memoria"},
            {4, 3, "07_settings_benchmarks"},
            {4, 4, "08_settings_backup"},
            {5, 0, "09_studio_image"},
            {5, 3, "10_studio_sfx"},
            {5, 4, "11_studio_voz_design"},
            {5, 4, "12_studio_voz_clone"}
        };
        auto stepPtr = std::make_shared<int>(0);
        auto phasePtr = std::make_shared<int>(0);
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [rootObj, quickWin, cliScreenshotDir, views, stepPtr, phasePtr, timer, &studio]() {
            int& step = *stepPtr;
            int& phase = *phasePtr;
            if (step < views.size()) {
                if (phase == 0) {
                    if (views[step].tab == 4) {
                        rootObj->setProperty("settingsSubTab", views[step].subTab);
                    }
                    rootObj->setProperty("currentTab", views[step].tab);
                    if (std::strcmp(views[step].name, "04b_settings_voz") == 0) {
                        if (auto* flick = rootObj->findChild<QObject*>(QStringLiteral("settingsScrollView"))) {
                            flick->setProperty("contentY", 1080);
                        }
                    }
                    if (views[step].tab == 5) {
                        if (auto* sv = rootObj->findChild<QObject*>(QStringLiteral("studioViewRoot"))) {
                            sv->setProperty("subTab", views[step].subTab);
                            if (views[step].subTab == 3) {
                                sv->setProperty("sfxAdvOpen", true);
                            } else if (views[step].subTab == 4) {
                                if (std::strcmp(views[step].name, "11_studio_voz_design") == 0) {
                                    sv->setProperty("voiceMode", QStringLiteral("design"));
                                    sv->setProperty("voiceInstruct", QStringLiteral("Voz masculina jovem-adulta em português brasileiro, timbre grave e envolvente, ritmo energético de narrador de tecnologia no YouTube."));
                                    sv->setProperty("voiceText", QStringLiteral("Bem-vindos de volta ao canal! Hoje vamos testar o motor local Qwen3-TTS rodando cem por cento offline na RTX 4080 Super."));
                                } else {
                                    studio.applyVoicesListJson(R"JSON({"ok":true,"count":2,"voices":[{"id":"narrador_tech_01","name":"Narrador Tech","language":"Portuguese","duration_s":18.3,"ref_text":"Bem-vindos de volta ao canal!","instruct":"Timbre grave energético"},{"id":"warou_protagonista_02","name":"Warou (Protagonista)","language":"Portuguese","duration_s":6.4,"ref_text":"O vale inteiro precisa da nossa ajuda.","instruct":"Voz firme e dramática"}]})JSON");
                                    sv->setProperty("voiceMode", QStringLiteral("clone"));
                                    QMetaObject::invokeMethod(sv, "selectSavedVoiceById", Q_ARG(QVariant, QStringLiteral("narrador_tech_01")));
                                    sv->setProperty("voiceText", QStringLiteral("Agora estamos clonando a mesma voz travada na biblioteca de personagens em 48 kHz pronto para o DaVinci Resolve."));
                                }
                            }
                        }
                    }
                    if (cliScreenshotDir.isEmpty()) {
                        ++step;
                    } else {
                        phase = 1;
                    }
                } else {
                    if (quickWin) {
                        const QImage shot = quickWin->grabWindow();
                        shot.save(QStringLiteral("%1/%2.png").arg(cliScreenshotDir, QString::fromLatin1(views[step].name)));
                        if (std::strcmp(views[step].name, "04_settings_geral") == 0) {
                            if (auto* flick = rootObj->findChild<QObject*>(QStringLiteral("settingsGeralFlick"))) {
                                flick->setProperty("contentY", 540);
                            }
                        }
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
    } else if (cliUiStressTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "STRESS_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "STRESS_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(1280, 820);

        // Local mock Basalt-Ada SSE server streaming 32,000+ chars + 12,000+ chars reasoning at ~400 tok/s
        auto* mockServer = new QTcpServer(&app);
        if (!mockServer->listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "STRESS_E2E_FAIL: failed to listen on localhost\n");
            return 4;
        }
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(mockServer->serverPort());
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setIsRemote(false);

        auto streamFinishedFlag = std::make_shared<bool>(false);
        auto chunksSent = std::make_shared<int>(0);
        auto totalCharsSent = std::make_shared<int>(0);
        auto scrollTested = std::make_shared<bool>(false);
        auto savedUpY = std::make_shared<double>(0.0);
        auto wheelSentAtChunk = std::make_shared<int>(0);

        // Pre-build realistic Markdown + reasoning chunks (total > 32,000 content chars + > 12,000 reasoning chars)
        QVector<QByteArray> sseFrames;
        for (int i = 0; i < 160; ++i) {
            const QString reasoningPiece = QStringLiteral("Passo %1: Analisando arquitetura assincrona, filas Qt6, PGID e memoria em tempo real. ").arg(i + 1);
            QJsonObject delta{{QStringLiteral("reasoning_content"), reasoningPiece}};
            QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
            QJsonObject payload{{QStringLiteral("choices"), QJsonArray{choice}}};
            sseFrames.append("data: " + QJsonDocument(payload).toJson(QJsonDocument::Compact) + "\n\n");
        }
        for (int p = 0; p < 220; ++p) {
            QString mdChunk;
            if (p % 10 == 0) {
                mdChunk = QStringLiteral("\n\n## Secao Tecnica %1\n\nParagrafo detalhado com **negrito**, `codigo_inline_%1` e explicacao completa sobre estabilidade do event loop Qt6 sob streaming intenso de 400 tokens por segundo.\n\n```cpp\nint step_%1(int x) {\n    return x * 2 + %1;\n}\n```\n\n").arg(p);
            } else {
                mdChunk = QStringLiteral("Bloco %1: validacao de responsividade, rolagem livre com SmoothWheelHandler e barra de contexto em tempo real sem congelamento da GUI thread. ").arg(p);
            }
            QJsonObject delta{{QStringLiteral("content"), mdChunk}};
            QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
            QJsonObject payload{{QStringLiteral("choices"), QJsonArray{choice}}};
            sseFrames.append("data: " + QJsonDocument(payload).toJson(QJsonDocument::Compact) + "\n\n");
        }
        // Final finish chunk + OpenAI/Basalt-Ada include_usage chunk (choices: [], usage: {...})
        sseFrames.append("data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}],\"timings\":{\"predicted_per_second\":395.0}}\n\n");
        sseFrames.append("data: {\"id\":\"chatcmpl-test\",\"object\":\"chat.completion.chunk\",\"choices\":[],\"usage\":{\"prompt_tokens\":18500,\"completion_tokens\":7500,\"total_tokens\":26000,\"prompt_tokens_details\":{\"cached_tokens\":4000},\"completion_tokens_details\":{\"reasoning_tokens\":3000}}}\n\n");
        sseFrames.append("data: [DONE]\n\n");

        QObject::connect(mockServer, &QTcpServer::newConnection, &app, [mockServer, sseFrames, chunksSent, totalCharsSent, streamFinishedFlag]() {
            QTcpSocket* sock = mockServer->nextPendingConnection();
            if (!sock) return;
            auto reqBuf = std::make_shared<QByteArray>();
            auto started = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, reqBuf, started, sseFrames, chunksSent, totalCharsSent, streamFinishedFlag]() {
                reqBuf->append(sock->readAll());
                if (*started || !reqBuf->contains("\r\n\r\n")) return;
                *started = true;
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                sock->flush();

                auto idx = std::make_shared<int>(0);
                auto* feedTimer = new QTimer(sock);
                // 5ms tick sending 2 frames per tick => ~400 frames/sec (~400+ tok/s)
                feedTimer->setInterval(5);
                QObject::connect(feedTimer, &QTimer::timeout, sock, [sock, feedTimer, idx, sseFrames, chunksSent, totalCharsSent, streamFinishedFlag]() {
                    if (sock->state() != QAbstractSocket::ConnectedState) {
                        feedTimer->stop();
                        return;
                    }
                    for (int k = 0; k < 2 && *idx < sseFrames.size(); ++k) {
                        const QByteArray& frame = sseFrames.at(*idx);
                        sock->write(frame);
                        *totalCharsSent += frame.size();
                        ++(*idx);
                        ++(*chunksSent);
                    }
                    sock->flush();
                    if (*idx >= sseFrames.size()) {
                        feedTimer->stop();
                        *streamFinishedFlag = true;
                        sock->disconnectFromHost();
                    }
                });
                feedTimer->start();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QTcpSocket::deleteLater);
        });

        // Heartbeat timer on GUI thread measuring max scheduling lag during 400 tok/s streaming
        struct StressState {
            QElapsedTimer hbClock;
            qint64 maxHeartbeatLagMs = 0;
            bool measuringHeartbeat = false;
            int stage = 0;
            qint64 firstChatId = 0;
            int tokensAfterSend = 0;
            int tokensMidStream = 0;
        };
        auto st = std::make_shared<StressState>();

        auto* hbTimer = new QTimer(&app);
        hbTimer->setInterval(10);
        QObject::connect(hbTimer, &QTimer::timeout, &app, [st]() {
            if (!st->measuringHeartbeat) {
                st->hbClock.start();
                return;
            }
            const qint64 delta = st->hbClock.restart();
            const qint64 lag = qMax<qint64>(0, delta - 10);
            if (lag > st->maxHeartbeatLagMs) {
                st->maxHeartbeatLagMs = lag;
            }
        });
        hbTimer->start();

        auto sendWheel = [quickWin](QQuickItem* item, const QPoint& pixelDelta, const QPoint& angleDelta) {
            const QPointF centerScene = item->mapToScene(QPointF(item->width() * 0.5, item->height() * 0.5));
            const QPointF globalPos = quickWin->mapToGlobal(centerScene);
            QWheelEvent ev(centerScene, globalPos, pixelDelta, angleDelta,
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(quickWin, &ev);
        };

        auto* driver = new QTimer(&app);
        QObject::connect(driver, &QTimer::timeout, &app, [st, rootObj, quickWin, driver, hbTimer, sendWheel, streamFinishedFlag, chunksSent, scrollTested, savedUpY, wheelSentAtChunk, &controller, &messageModel]() {
            int& stage = st->stage;
            qint64& firstChatId = st->firstChatId;
            int& tokensAfterSend = st->tokensAfterSend;
            int& tokensMidStream = st->tokensMidStream;
            bool& measuringHeartbeat = st->measuringHeartbeat;
            QElapsedTimer& hbClock = st->hbClock;
            qint64& maxHeartbeatLagMs = st->maxHeartbeatLagMs;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "STRESS_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                driver->stop();
                hbTimer->stop();
                QCoreApplication::exit(40 + stage);
            };

            auto* chatView = rootObj->findChild<QQuickItem*>(QStringLiteral("tabChatView"));
            auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
            auto* ctxBarFill = rootObj->findChild<QQuickItem*>(QStringLiteral("contextUsageBarFill"));
            if (!chatView || !chatList || !ctxBarFill) {
                return fail(QStringLiteral("Missing chatView/chatListView/contextUsageBarFill"));
            }

            if (stage == 0) {
                // Verify empty new chat starts at 0 tokens and 0 fillRatio
                controller.newChat(0);
                firstChatId = controller.currentChatId();
                if (controller.usedContextTokens() != 0) {
                    return fail(QStringLiteral("New chat usedContextTokens=%1 expected 0").arg(controller.usedContextTokens()));
                }
                if (ctxBarFill->property("fillRatio").toDouble() != 0.0) {
                    return fail(QStringLiteral("New chat fillRatio non-zero"));
                }
                // Send user message and begin 400 tok/s stress test
                measuringHeartbeat = true;
                hbClock.restart();
                controller.sendUserMessage(QStringLiteral("Gere uma analise tecnica longa e completa sobre arquitetura Qt6."));
                tokensAfterSend = controller.usedContextTokens();
                if (tokensAfterSend <= 0) {
                    return fail(QStringLiteral("usedContextTokens did not rise immediately on sendUserMessage"));
                }
                stage = 1;
            } else if (stage == 1) {
                // Wait until content has grown enough to overflow viewport while STILL streaming
                const double ch = chatList->property("contentHeight").toDouble();
                if (ch > chatList->height() + 260.0 && controller.isGenerating() && *chunksSent > 180) {
                    tokensMidStream = controller.usedContextTokens();
                    if (tokensMidStream <= tokensAfterSend) {
                        return fail(QStringLiteral("usedContextTokens did not increase during streaming (%1 <= %2)")
                                        .arg(tokensMidStream).arg(tokensAfterSend));
                    }
                    // Fire mouse wheel UP during active streaming
                    const double yBefore = chatList->property("contentY").toDouble();
                    *savedUpY = yBefore;
                    *wheelSentAtChunk = *chunksSent;
                    sendWheel(chatList, QPoint(0, 0), QPoint(0, 360));
                    stage = 2;
                } else if (!controller.isGenerating() && *streamFinishedFlag) {
                    return fail(QStringLiteral("Stream finished before scroll-under-load check triggered (ch=%1 h=%2)")
                                    .arg(ch).arg(chatList->height()));
                }
            } else if (stage == 2) {
                // After wheel UP while streaming continues, verify contentY went UP and autoFollow stayed false
                const double yAfter = chatList->property("contentY").toDouble();
                if (!(yAfter < *savedUpY - 40.0)) {
                    return fail(QStringLiteral("Scroll UP blocked during streaming: yBefore=%1 yAfter=%2")
                                    .arg(*savedUpY).arg(yAfter));
                }
                if (chatView->property("autoFollow").toBool()) {
                    return fail(QStringLiteral("autoFollow remained true after scrolling UP during streaming"));
                }
                *savedUpY = yAfter;
                *scrollTested = true;
                stage = 3;
            } else if (stage == 3) {
                // Ensure subsequent streaming chunks do NOT yank contentY back down
                if (*chunksSent >= *wheelSentAtChunk + 25 || !controller.isGenerating()) {
                    const double yNow = chatList->property("contentY").toDouble();
                    if (yNow > *savedUpY + 15.0) {
                        return fail(QStringLiteral("Streaming yanked contentY back down: saved=%1 now=%2")
                                        .arg(*savedUpY).arg(yNow));
                    }
                    if (chatView->property("autoFollow").toBool()) {
                        return fail(QStringLiteral("autoFollow got re-enabled during streaming"));
                    }
                    if (!controller.isGenerating()) {
                        measuringHeartbeat = false;
                        stage = 4;
                    }
                }
            } else if (stage == 4) {
                // Verify heartbeat max latency < 50ms, exact SSE usage calibration, fillRatio, limit scaling & persistence
                if (maxHeartbeatLagMs >= 50) {
                    return fail(QStringLiteral("GUI heartbeat lag exceeded 50ms during 400 tok/s stress: %1 ms")
                                    .arg(maxHeartbeatLagMs));
                }
                const auto lastRec = messageModel.recordAt(messageModel.rowCount() - 1);
                if (lastRec.content.size() < 25000 || lastRec.reasoningContent.size() < 10000) {
                    return fail(QStringLiteral("Insufficient stress payload: content=%1 reasoning=%2")
                                    .arg(lastRec.content.size()).arg(lastRec.reasoningContent.size()));
                }
                if (controller.usedContextTokens() != 26000 || !controller.contextUsageIsExact()) {
                    return fail(QStringLiteral("Expected exact 26000 tokens from SSE usage, got %1 (exact=%2)")
                                    .arg(controller.usedContextTokens()).arg(controller.contextUsageIsExact()));
                }
                const double ratio256k = ctxBarFill->property("fillRatio").toDouble();
                const double expected256k = 26000.0 / 262144.0;
                if (qAbs(ratio256k - expected256k) > 0.002) {
                    return fail(QStringLiteral("Unexpected fillRatio at 256k: %1 vs %2").arg(ratio256k).arg(expected256k));
                }
                if (ctxBarFill->width() < 3.0) {
                    return fail(QStringLiteral("Context bar fill width too small: %1").arg(ctxBarFill->width()));
                }

                // Change context limit to 64k and verify fillRatio scales proportionally
                controller.setCurrentContextLimit(65536);
                const double ratio64k = ctxBarFill->property("fillRatio").toDouble();
                const double expected64k = 26000.0 / 65536.0;
                if (qAbs(ratio64k - expected64k) > 0.002) {
                    return fail(QStringLiteral("Unexpected fillRatio at 64k: %1 vs %2").arg(ratio64k).arg(expected64k));
                }

                // New chat resets usedContextTokens and fillRatio to 0
                controller.newChat(0);
                if (controller.usedContextTokens() != 0 || ctxBarFill->property("fillRatio").toDouble() != 0.0) {
                    return fail(QStringLiteral("newChat did not reset context bar to 0"));
                }

                // Switching back restores persisted 26000 tokens from SQLite
                controller.selectChat(firstChatId);
                if (controller.usedContextTokens() != 26000) {
                    return fail(QStringLiteral("selectChat did not restore persisted context tokens (got %1)")
                                    .arg(controller.usedContextTokens()));
                }

                std::printf("STRESS_E2E_OK max_hb_lag_ms=%lld content_chars=%lld reasoning_chars=%lld tokens=%d\n",
                            static_cast<long long>(maxHeartbeatLagMs),
                            static_cast<long long>(lastRec.content.size()),
                            static_cast<long long>(lastRec.reasoningContent.size()),
                            controller.usedContextTokens());
                std::fflush(stdout);
                driver->stop();
                hbTimer->stop();
                QCoreApplication::quit();
            }
        });
        driver->start(120);
    } else if (cliUiUsabilityTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "USABILITY_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "USABILITY_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(1280, 820);

        // Prepare real test files (including spaces & accents, large > 64 KiB file, binary, folder, image)
        const QString dropDir = dataDir + QStringLiteral("/IA Local Áreas/Subpasta Teste");
        QDir().mkpath(dropDir);
        const QString smallTextPath = dropDir + QStringLiteral("/relatório código.cpp");
        {
            QFile f(smallTextPath);
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QByteArray payload;
                for (int i = 0; i < 400; ++i) {
                    payload += "int valor_" + QByteArray::number(i) + " = " + QByteArray::number(i * 2) + "; // código útil\n";
                }
                f.write(payload);
            }
        }
        const QString largeLogPath = dropDir + QStringLiteral("/build gigante.log");
        {
            QFile f(largeLogPath);
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QByteArray big(90 * 1024, 'A');
                f.write(big);
            }
        }
        const QString binPath = dropDir + QStringLiteral("/pacote.apk");
        {
            QFile f(binPath);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(QByteArray("\x50\x4B\x03\x04\x00\x00\xFF\xFE\x01\x02", 10));
            }
        }
        const QString imgPath = dropDir + QStringLiteral("/captura tela.png");
        {
            QImage img(48, 48, QImage::Format_RGB32);
            img.fill(Qt::darkCyan);
            img.save(imgPath, "PNG");
        }
        const QString subFolderPath = dropDir + QStringLiteral("/pasta projeto");
        QDir().mkpath(subFolderPath);

        struct UsabilityState {
            int stage = 0;
            int tokensWithContent = 0;
            int stage4Retries = 0;
        };
        auto st = std::make_shared<UsabilityState>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, smallTextPath, largeLogPath, binPath, imgPath, subFolderPath, &settings, &controller]() {
            int& stage = st->stage;
            int& tokensWithContent = st->tokensWithContent;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "USABILITY_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                timer->stop();
                QCoreApplication::exit(50 + stage);
            };

            if (stage == 0) {
                // Stage 0: Switch to Settings -> Geral (tab 4, subtab 0) and inspect step-limit toggle + preserved SpinBox
                rootObj->setProperty("settingsSubTab", 0);
                rootObj->setProperty("currentTab", 4);
                stage = 1;
            } else if (stage == 1) {
                auto* sw = rootObj->findChild<QQuickItem*>(QStringLiteral("agentStepLimitSwitch"));
                auto* badge = rootObj->findChild<QQuickItem*>(QStringLiteral("agentStepLimitUnlimitedBadge"));
                auto* spin = rootObj->findChild<QQuickItem*>(QStringLiteral("agentMaxStepsSpinBox"));
                auto* inlineSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("inlineFileMaxKbSpinBox"));
                if (!sw || !badge || !spin || !inlineSpin) {
                    return fail(QStringLiteral("Missing Settings controls (sw=%1 badge=%2 spin=%3 inlineSpin=%4)")
                                    .arg(sw != nullptr).arg(badge != nullptr).arg(spin != nullptr).arg(inlineSpin != nullptr));
                }
                if (sw->property("checked").toBool()) return fail(QStringLiteral("agentStepLimitSwitch should default to false"));
                if (!badge->isVisible()) return fail(QStringLiteral("Ilimitado badge should be visible when switch is off"));
                if (spin->isEnabled()) return fail(QStringLiteral("agentMaxStepsSpinBox should be disabled when switch is off"));
                if (spin->property("stepSize").toInt() != 5) return fail(QStringLiteral("agentMaxStepsSpinBox stepSize must stay 5"));
                if (spin->property("value").toInt() != 25) return fail(QStringLiteral("agentMaxStepsSpinBox default value should be 25"));
                if (inlineSpin->property("value").toInt() != 64) return fail(QStringLiteral("inlineFileMaxKbSpinBox default should be 64"));

                // Enable toggle and confirm SpinBox activates and badge hides
                settings.setAgentStepLimitEnabled(true);
                stage = 2;
            } else if (stage == 2) {
                auto* sw = rootObj->findChild<QQuickItem*>(QStringLiteral("agentStepLimitSwitch"));
                auto* badge = rootObj->findChild<QQuickItem*>(QStringLiteral("agentStepLimitUnlimitedBadge"));
                auto* spin = rootObj->findChild<QQuickItem*>(QStringLiteral("agentMaxStepsSpinBox"));
                if (!sw->property("checked").toBool()) return fail(QStringLiteral("agentStepLimitSwitch did not reflect true"));
                if (badge->isVisible()) return fail(QStringLiteral("Ilimitado badge should hide when switch is on"));
                if (!spin->isEnabled()) return fail(QStringLiteral("agentMaxStepsSpinBox did not enable when switch turned on"));

                // Switch back to Chat tab (0) to verify quick shortcut + universal DropArea + chips + Context Bar
                rootObj->setProperty("currentTab", 0);
                stage = 3;
            } else if (stage == 3) {
                auto* stepLbl = rootObj->findChild<QObject*>(QStringLiteral("composerStepLimitLabel"));
                if (!stepLbl) return fail(QStringLiteral("composerStepLimitLabel missing"));
                if (stepLbl->property("text").toString() != QStringLiteral("Passos: 25")) {
                    return fail(QStringLiteral("Expected 'Passos: 25', got '%1'").arg(stepLbl->property("text").toString()));
                }
                settings.setAgentStepLimitEnabled(false);
                if (stepLbl->property("text").toString() != QStringLiteral("Passos: Ilimitado")) {
                    return fail(QStringLiteral("Expected 'Passos: Ilimitado', got '%1'").arg(stepLbl->property("text").toString()));
                }

                // Start fresh chat so context usage begins at 0
                controller.newChat(0);
                if (controller.usedContextTokens() != 0) {
                    return fail(QStringLiteral("Fresh chat should start at 0 tokens"));
                }

                // Verify universal DropArea covers active chat area and accepts multi-item QDropEvent
                auto* dropArea = rootObj->findChild<QQuickItem*>(QStringLiteral("chatUniversalDropArea"));
                if (!dropArea || dropArea->width() < 400 || dropArea->height() < 400) {
                    return fail(QStringLiteral("chatUniversalDropArea missing or too small"));
                }
                const QPointF dropPt = dropArea->mapToScene(QPointF(dropArea->width() * 0.5, dropArea->height() * 0.35));
                QMimeData mime;
                mime.setUrls({
                    QUrl::fromLocalFile(smallTextPath),
                    QUrl::fromLocalFile(largeLogPath),
                    QUrl::fromLocalFile(binPath),
                    QUrl::fromLocalFile(subFolderPath),
                    QUrl::fromLocalFile(imgPath)
                });
                QDragEnterEvent enterEv(dropPt, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(quickWin, &enterEv);
                QDropEvent dropEv(dropPt, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(quickWin, &dropEv);
                stage = 4;
            } else if (stage == 4) {
                auto* composer = rootObj->findChild<QQuickItem*>(QStringLiteral("composerBar"));
                auto* largeHint = rootObj->findChild<QQuickItem*>(QStringLiteral("largeFileAutoPathHint"));
                if (!composer) return fail(QStringLiteral("composerBar missing"));
                const QVariantList pending = composer->property("pendingAttachments").toList();
                if (pending.size() != 5) {
                    if (st->stage4Retries < 10) {
                        ++st->stage4Retries;
                        return;
                    }
                    return fail(QStringLiteral("Expected 5 dropped attachments, got %1").arg(pending.size()));
                }
                if (!largeHint || !largeHint->isVisible()) {
                    return fail(QStringLiteral("largeFileAutoPathHint should be visible for >64KiB text file"));
                }

                // Verify each classified item
                const QVariantMap item0 = pending[0].toMap();
                const QVariantMap item1 = pending[1].toMap();
                const QVariantMap item2 = pending[2].toMap();
                const QVariantMap item3 = pending[3].toMap();
                const QVariantMap item4 = pending[4].toMap();
                if (item0.value(QStringLiteral("attachMode")).toString() != QStringLiteral("content")) {
                    return fail(QStringLiteral("Small text file should attach as 'content'"));
                }
                if (item1.value(QStringLiteral("attachMode")).toString() != QStringLiteral("path")
                    || !item1.value(QStringLiteral("content")).toString().isEmpty()) {
                    return fail(QStringLiteral("Large text file (>64KiB) should attach as 'path' with empty content"));
                }
                if (item2.value(QStringLiteral("attachMode")).toString() != QStringLiteral("path")
                    || item2.value(QStringLiteral("canToggleMode")).toBool()) {
                    return fail(QStringLiteral("Binary file (.apk) must be non-toggleable 'path'"));
                }
                if (item3.value(QStringLiteral("kind")).toString() != QStringLiteral("folder")) {
                    return fail(QStringLiteral("Directory must have kind='folder'"));
                }
                if (item4.value(QStringLiteral("kind")).toString() != QStringLiteral("image")) {
                    return fail(QStringLiteral("PNG must have kind='image'"));
                }

                tokensWithContent = controller.usedContextTokens();
                if (tokensWithContent < 3000) {
                    return fail(QStringLiteral("Context bar did not recalculate with inline text content (tokens=%1)").arg(tokensWithContent));
                }

                // Toggle item 0 (small text file) from Conteúdo -> Só caminho and confirm Context Bar drops immediately
                QMetaObject::invokeMethod(composer, "toggleAttachmentModeAt", Q_ARG(QVariant, 0));
                stage = 5;
            } else if (stage == 5) {
                auto* composer = rootObj->findChild<QQuickItem*>(QStringLiteral("composerBar"));
                const QVariantList pending = composer->property("pendingAttachments").toList();
                if (pending[0].toMap().value(QStringLiteral("attachMode")).toString() != QStringLiteral("path")) {
                    return fail(QStringLiteral("toggleAttachmentModeAt(0) did not switch to 'path'"));
                }
                const int tokensAfterToggle = controller.usedContextTokens();
                if (tokensAfterToggle >= tokensWithContent - 1500) {
                    return fail(QStringLiteral("Context bar did not drop after switching Conteúdo -> Só caminho (%1 vs %2)")
                                    .arg(tokensAfterToggle).arg(tokensWithContent));
                }

                // Clear all attachments -> Context Bar returns to 0
                composer->setProperty("pendingAttachments", QVariantList{});
                if (controller.usedContextTokens() != 0) {
                    return fail(QStringLiteral("Clearing pending attachments did not reset Context Bar to 0 (got %1)")
                                    .arg(controller.usedContextTokens()));
                }

                std::printf("USABILITY_E2E_OK tokens_content=%d tokens_path=%d\n",
                            tokensWithContent, tokensAfterToggle);
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(180);
    } else if (cliUiCompactionTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "COMPACTION_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "COMPACTION_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(1280, 820);

        auto* mockServer = new QTcpServer(&app);
        if (!mockServer->listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "COMPACTION_E2E_FAIL: failed to listen\n");
            return 4;
        }
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(mockServer->serverPort());
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setIsRemote(false);

        auto trimCalls = std::make_shared<int>(0);
        QObject::connect(mockServer, &QTcpServer::newConnection, &app, [mockServer, trimCalls]() {
            QTcpSocket* sock = mockServer->nextPendingConnection();
            if (!sock) return;
            auto reqBuf = std::make_shared<QByteArray>();
            auto handled = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, reqBuf, handled, trimCalls]() {
                reqBuf->append(sock->readAll());
                if (*handled || !reqBuf->contains("\r\n\r\n")) return;
                const int hdrEnd = reqBuf->indexOf("\r\n\r\n");
                int contentLen = 0;
                for (const QByteArray& line : reqBuf->left(hdrEnd).split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLen = line.mid(15).trimmed().toInt();
                    }
                }
                if (reqBuf->size() < hdrEnd + 4 + contentLen) return;
                *handled = true;

                if (reqBuf->startsWith("POST /v1/trim")) {
                    ++(*trimCalls);
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\n\r\n{\"status\":\"ok\"}");
                    sock->flush();
                    sock->disconnectFromHost();
                    return;
                }

                const QString summary = QStringLiteral(
                    "1. **Objetivo original do usuário**\n- Validar compactação manual na interface.\n"
                    "2. **O que já foi concluído e validado**\n- Histórico longo gerado para teste.\n"
                    "3. **Arquivos lidos/alterados e comandos relevantes**\n- src/core/AppController.cpp\n"
                    "4. **Decisões técnicas, descobertas e problemas encontrados**\n- Contagem exata validada.\n"
                    "5. **Estado atual exato e próximo passo imediato**\n- Continuar sessão com contexto enxuto.");
                QJsonObject delta{{QStringLiteral("content"), summary}};
                QJsonObject c1{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
                QJsonObject r1{{QStringLiteral("choices"), QJsonArray{c1}}};
                QJsonObject c2{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{}}, {QStringLiteral("finish_reason"), QStringLiteral("stop")}};
                QJsonObject r2{{QStringLiteral("choices"), QJsonArray{c2}}};
                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n");
                sock->write("data: " + QJsonDocument(r1).toJson(QJsonDocument::Compact) + "\n\n");
                sock->write("data: " + QJsonDocument(r2).toJson(QJsonDocument::Compact) + "\n\n");
                sock->write("data: [DONE]\n\n");
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        auto findVisualItem = [](QQuickItem* root, const QString& name) -> QQuickItem* {
            std::function<QQuickItem*(QQuickItem*)> dfs = [&](QQuickItem* cur) -> QQuickItem* {
                if (!cur) return nullptr;
                if (cur->objectName() == name) return cur;
                for (QQuickItem* ch : cur->childItems()) {
                    if (QQuickItem* found = dfs(ch)) return found;
                }
                return nullptr;
            };
            return dfs(root);
        };

        struct CompactionUiState {
            int stage = 0;
            int beforeTokens = 0;
            int waitTicks = 0;
        };
        auto st = std::make_shared<CompactionUiState>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, timer, trimCalls, findVisualItem, &db, &settings, &controller]() {
            int& stage = st->stage;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "COMPACTION_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                timer->stop();
                QCoreApplication::exit(70 + stage);
            };

            if (stage == 0) {
                // Verify SettingsView Auto-Compact controls
                rootObj->setProperty("settingsSubTab", 0);
                rootObj->setProperty("currentTab", 4);
                stage = 1;
            } else if (stage == 1) {
                auto* sw = rootObj->findChild<QQuickItem*>(QStringLiteral("autoCompactEnabledSwitch"));
                auto* pctSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("autoCompactThresholdPercentSpinBox"));
                auto* fixSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("autoCompactFixedTokensSpinBox"));
                auto* keepSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("autoCompactKeepRecentSpinBox"));
                auto* saveMemChk = rootObj->findChild<QQuickItem*>(QStringLiteral("autoCompactSaveToMemoryCheckBox"));
                if (!sw || !pctSpin || !fixSpin || !keepSpin || !saveMemChk) {
                    return fail(QStringLiteral("Missing SettingsView Auto-Compact controls"));
                }
                if (!sw->property("checked").toBool()) return fail(QStringLiteral("autoCompactEnabledSwitch default should be true"));
                if (pctSpin->property("value").toInt() != 88) return fail(QStringLiteral("autoCompactThresholdPercent default should be 88"));
                if (fixSpin->property("value").toInt() != 0) return fail(QStringLiteral("autoCompactFixedTokens default should be 0"));
                if (keepSpin->property("value").toInt() != 4) return fail(QStringLiteral("autoCompactKeepRecentMessages default should be 4"));
                if (!saveMemChk->property("checked").toBool()) return fail(QStringLiteral("autoCompactSaveToMemory default should be true"));

                // Switch back to Chat tab with populated chat history
                rootObj->setProperty("currentTab", 0);
                controller.newChat(0);
                controller.renameChat(controller.currentChatId(), QStringLiteral("Sessão Compactação UI"));
                const qint64 cid = controller.currentChatId();
                const QString bigChunk = QStringLiteral("Detalhe técnico relevante sobre arquitetura local DFDX047 e memória. ").repeated(350);
                for (int i = 0; i < 6; ++i) {
                    dfdx::MessageRecord u;
                    u.chatId = cid;
                    u.role = QStringLiteral("user");
                    u.content = QStringLiteral("Pergunta #%1: ").arg(i + 1) + bigChunk;
                    db.insertMessage(u);
                    dfdx::MessageRecord a;
                    a.chatId = cid;
                    a.role = QStringLiteral("assistant");
                    a.content = QStringLiteral("Resposta #%1: ").arg(i + 1) + bigChunk;
                    db.insertMessage(a);
                }
                controller.selectChat(cid);
                st->beforeTokens = controller.usedContextTokens();
                if (st->beforeTokens < 20000) {
                    return fail(QStringLiteral("Expected large context before manual compact, got %1").arg(st->beforeTokens));
                }
                stage = 2;
            } else if (stage == 2) {
                auto* ctxBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("contextUsageBtn"));
                if (!ctxBtn) return fail(QStringLiteral("contextUsageBtn missing"));
                QMetaObject::invokeMethod(ctxBtn, "click");
                stage = 3;
            } else if (stage == 3) {
                auto* statusLbl = rootObj->findChild<QObject*>(QStringLiteral("autoCompactStatusLabel"));
                auto* compactBtn = rootObj->findChild<QObject*>(QStringLiteral("compactContextNowBtn"));
                if (!statusLbl || !compactBtn) {
                    return fail(QStringLiteral("Missing autoCompactStatusLabel or compactContextNowBtn in Context popover"));
                }
                const QString statusTxt = statusLbl->property("text").toString();
                if (!statusTxt.contains(QStringLiteral("88%"))) {
                    return fail(QStringLiteral("Unexpected autoCompactStatusLabel text: %1").arg(statusTxt));
                }
                // Trigger manual "Compactar agora" button directly
                QMetaObject::invokeMethod(compactBtn, "click");
                stage = 4;
            } else if (stage == 4) {
                if (controller.isCompacting() || controller.compactionCount() == 0) {
                    if (++st->waitTicks > 40) return fail(QStringLiteral("Timed out waiting for manual compaction"));
                    return;
                }
                const int afterTokens = controller.usedContextTokens();
                if (afterTokens >= st->beforeTokens / 2) {
                    return fail(QStringLiteral("Context bar did not drop after manual compact: before=%1 after=%2")
                                    .arg(st->beforeTokens).arg(afterTokens));
                }
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                if (!chatList) return fail(QStringLiteral("chatListView missing"));
                QMetaObject::invokeMethod(chatList, "positionViewAtEnd");
                stage = 5;
                st->waitTicks = 0;
            } else if (stage == 5) {
                if (++st->waitTicks < 2) return;
                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("chatListView"));
                auto* divCard = findVisualItem(chatList, QStringLiteral("compactionDividerCard"));
                auto* divLbl = findVisualItem(chatList, QStringLiteral("compactionDividerLabel"));
                if (!divCard || !divCard->isVisible() || !divLbl) {
                    return fail(QStringLiteral("compactionDividerCard or label missing/invisible in ChatView"));
                }
                const QString divText = divLbl->property("text").toString();
                if (!divText.contains(QStringLiteral("Contexto compactado")) || !divText.contains(QStringLiteral("Resumo salvo na memória"))) {
                    return fail(QStringLiteral("Unexpected compaction divider label: %1").arg(divText));
                }
                std::printf("COMPACTION_E2E_OK before=%d after=%d trim=%d\n",
                            st->beforeTokens, controller.usedContextTokens(), *trimCalls);
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(120);
    } else if (cliUiSamplingTest) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "SAMPLING_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "SAMPLING_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(1280, 820);
        if (!cliScreenshotDir.isEmpty()) {
            QDir().mkpath(cliScreenshotDir);
        }

        // Capture real HTTP requests sent by the UI to /v1/chat/completions and /v1/trim
        auto* mockServer = new QTcpServer(&app);
        if (!mockServer->listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "SAMPLING_E2E_FAIL: mock server listen failed\n");
            return 4;
        }
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(mockServer->serverPort());
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setIsRemote(false);

        auto capturedBodies = std::make_shared<QVector<QJsonObject>>();
        auto trimHits = std::make_shared<int>(0);

        QObject::connect(mockServer, &QTcpServer::newConnection, &app, [mockServer, capturedBodies, trimHits]() {
            QTcpSocket* sock = mockServer->nextPendingConnection();
            if (!sock) return;
            auto buf = std::make_shared<QByteArray>();
            auto replied = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, replied, capturedBodies, trimHits]() {
                buf->append(sock->readAll());
                const int hdrEnd = buf->indexOf("\r\n\r\n");
                if (*replied || hdrEnd < 0) return;
                const QByteArray hdr = buf->left(hdrEnd);
                int contentLen = 0;
                for (const QByteArray& line : hdr.split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLen = line.mid(15).trimmed().toInt();
                    }
                }
                const QByteArray bodyBytes = buf->mid(hdrEnd + 4);
                if (bodyBytes.size() < contentLen) return;
                *replied = true;

                if (hdr.startsWith("GET /health")) {
                    const QByteArray resp = "{\"status\":\"ok\",\"loaded\":true,\"loading\":false,\"max_context\":262144,\"model\":\"local\",\"images\":true}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                } else if (hdr.startsWith("GET /status")) {
                    const QByteArray resp = "{\"busy\":false,\"rate\":0.0}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                } else if (hdr.startsWith("POST /v1/trim")) {
                    ++(*trimHits);
                    const QByteArray resp = "{\"status\":\"ok\",\"before_mib\":6152,\"after_mib\":6361}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                } else {
                    const QJsonDocument doc = QJsonDocument::fromJson(bodyBytes.left(contentLen));
                    const bool isStreamingReq = !doc.isObject() || doc.object().value(QStringLiteral("stream")).toBool(true);
                    if (!isStreamingReq) {
                        const QByteArray resp = "{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Teste de Parâmetros UI\"}}]}";
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                    } else {
                        if (doc.isObject()) {
                            capturedBodies->append(doc.object());
                        }
                        const QByteArray sse =
                            "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"OK recebido\"},\"finish_reason\":null}]}\n\n"
                            "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":120,\"completion_tokens\":8,\"total_tokens\":128}}\n\n"
                            "data: [DONE]\n\n";
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n" + sse);
                    }
                }
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        struct SamplingUiState {
            int stage = 0;
            int waitTicks = 0;
        };
        auto st = std::make_shared<SamplingUiState>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, capturedBodies, trimHits, cliScreenshotDir, &settings, &controller, &serverManager, &updateManager]() {
            int& stage = st->stage;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "SAMPLING_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                timer->stop();
                QCoreApplication::exit(80 + stage);
            };

            if (stage == 0) {
                // Start with non-default legacy-like settings to verify UI reflects them & updates them properly
                settings.setTemperature(0.90);
                settings.setTopP(0.95);
                settings.setTopK(20);
                settings.setMaxTokens(8192);
                controller.newChat(0);
                controller.setCurrentEffort(QStringLiteral("xhigh"));
                auto* ctxBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("contextUsageBtn"));
                if (!ctxBtn) return fail(QStringLiteral("contextUsageBtn missing"));
                QMetaObject::invokeMethod(ctxBtn, "click");
                stage = 1;
            } else if (stage == 1) {
                auto* popup = rootObj->findChild<QObject*>(QStringLiteral("contextSamplingPopup"));
                auto* ctxSlider = rootObj->findChild<QQuickItem*>(QStringLiteral("contextLimitSlider"));
                auto* tempSlider = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTempSlider"));
                auto* topPSlider = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTopPSlider"));
                auto* topKSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTopKSpinBox"));
                auto* maxTokSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingMaxTokensSpinBox"));
                auto* tempLbl = rootObj->findChild<QObject*>(QStringLiteral("samplingTempLabel"));
                auto* topPLbl = rootObj->findChild<QObject*>(QStringLiteral("samplingTopPLabel"));
                if (!popup || !ctxSlider || !tempSlider || !topPSlider || !topKSpin || !maxTokSpin || !tempLbl || !topPLbl) {
                    return fail(QStringLiteral("Missing controls inside Contexto & Amostragem popup"));
                }
                if (!popup->property("visible").toBool()) return fail(QStringLiteral("contextSamplingPopup did not open"));
                if (tempLbl->property("text").toString() != QStringLiteral("0.90")) return fail(QStringLiteral("Initial temp label mismatch"));
                if (topPLbl->property("text").toString() != QStringLiteral("0.95")) return fail(QStringLiteral("Initial topP label mismatch"));
                if (topKSpin->property("value").toInt() != 20) return fail(QStringLiteral("Initial topK spin mismatch"));
                if (maxTokSpin->property("value").toInt() != 8192) return fail(QStringLiteral("Initial maxTok spin mismatch"));

                // Exercise EVERY control directly through the QML control signals (simulating real user manipulation)
                ctxSlider->setProperty("value", 65536.0);
                QMetaObject::invokeMethod(ctxSlider, "moved");

                tempSlider->setProperty("value", 1.15);
                QMetaObject::invokeMethod(tempSlider, "moved");

                topPSlider->setProperty("value", 0.75);
                QMetaObject::invokeMethod(topPSlider, "moved");

                topKSpin->setProperty("value", 35);
                QMetaObject::invokeMethod(topKSpin, "valueModified");

                // Test Max Tok SpinBox text edit via contentItem (editingFinished -> valueFromText)
                if (auto* maxTokInput = qvariant_cast<QObject*>(maxTokSpin->property("contentItem"))) {
                    maxTokInput->setProperty("text", QStringLiteral("4096"));
                    QMetaObject::invokeMethod(maxTokInput, "editingFinished");
                } else {
                    return fail(QStringLiteral("maxTokSpin contentItem missing"));
                }

                stage = 2;
            } else if (stage == 2) {
                auto* ctxLbl = rootObj->findChild<QObject*>(QStringLiteral("popupContextWindowLabel"));
                auto* effLbl = rootObj->findChild<QObject*>(QStringLiteral("popupEffectiveLimitLabel"));
                auto* tempLbl = rootObj->findChild<QObject*>(QStringLiteral("samplingTempLabel"));
                auto* topPLbl = rootObj->findChild<QObject*>(QStringLiteral("samplingTopPLabel"));
                auto* topKSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTopKSpinBox"));
                auto* maxTokSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingMaxTokensSpinBox"));

                if (controller.currentContextLimit() != 65536) return fail(QStringLiteral("contextLimitSlider did not update controller"));
                if (!ctxLbl || !ctxLbl->property("text").toString().contains(QStringLiteral("64k"))) return fail(QStringLiteral("popupContextWindowLabel did not update to 64k"));
                if (!effLbl || !effLbl->property("text").toString().contains(QStringLiteral("65536"))) return fail(QStringLiteral("popupEffectiveLimitLabel did not update"));
                if (qAbs(settings.temperature() - 1.15) > 0.001 || tempLbl->property("text").toString() != QStringLiteral("1.15")) return fail(QStringLiteral("Temp slider update failed"));
                if (qAbs(settings.topP() - 0.75) > 0.001 || topPLbl->property("text").toString() != QStringLiteral("0.75")) return fail(QStringLiteral("Top-P slider update failed"));
                if (settings.topK() != 35 || topKSpin->property("value").toInt() != 35) return fail(QStringLiteral("Top-K spinbox update failed"));
                if (settings.maxTokens() != 4096 || maxTokSpin->property("value").toInt() != 4096) return fail(QStringLiteral("Max Tok spinbox text edit to 4096 failed"));

                // Send a real chat request and verify the EXACT JSON payload over HTTP matches UI values
                controller.sendUserMessage(QStringLiteral("Teste de parametros da UI"));
                stage = 3;
                st->waitTicks = 0;
            } else if (stage == 3) {
                if (controller.isGenerating() || capturedBodies->isEmpty()) {
                    if (++st->waitTicks > 40) return fail(QStringLiteral("Timed out waiting for first HTTP request"));
                    return;
                }
                const QJsonObject req1 = capturedBodies->at(0);
                if (qAbs(req1.value(QStringLiteral("temperature")).toDouble(-1.0) - 1.15) > 0.001) return fail(QStringLiteral("HTTP payload temperature != 1.15"));
                if (qAbs(req1.value(QStringLiteral("top_p")).toDouble(-1.0) - 0.75) > 0.001) return fail(QStringLiteral("HTTP payload top_p != 0.75"));
                if (req1.value(QStringLiteral("top_k")).toInt(-1) != 35) return fail(QStringLiteral("HTTP payload top_k != 35"));
                if (req1.value(QStringLiteral("max_tokens")).toInt(-1) != 4096) return fail(QStringLiteral("HTTP payload max_tokens != 4096"));
                if (req1.contains(QStringLiteral("reasoning_budget_tokens"))) return fail(QStringLiteral("HTTP payload must NOT send reasoning_budget_tokens=0 (breaks Basalt answer-room)"));
                const QJsonObject kw1 = req1.value(QStringLiteral("chat_template_kwargs")).toObject();
                if (kw1.value(QStringLiteral("preserve_reasoning")).toBool(true) != false) return fail(QStringLiteral("HTTP payload preserve_reasoning must be false"));

                // Test Max Tok text edit to "Ilimitado" -> 0, then test Restaurar Padrão button visually resets ALL controls
                auto* maxTokSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingMaxTokensSpinBox"));
                auto* maxTokInput = qvariant_cast<QObject*>(maxTokSpin->property("contentItem"));
                maxTokInput->setProperty("text", QStringLiteral("Ilimitado"));
                QMetaObject::invokeMethod(maxTokInput, "editingFinished");
                if (settings.maxTokens() != 0 || maxTokSpin->property("value").toInt() != 0) {
                    return fail(QStringLiteral("Typing 'Ilimitado' in Max Tok did not set maxTokens=0"));
                }

                // Test +/- step on Max Tok SpinBox (0 -> 1024 -> 0)
                QMetaObject::invokeMethod(maxTokSpin, "increase");
                QMetaObject::invokeMethod(maxTokSpin, "valueModified");
                if (settings.maxTokens() != 1024) return fail(QStringLiteral("Max Tok increase failed"));
                QMetaObject::invokeMethod(maxTokSpin, "decrease");
                QMetaObject::invokeMethod(maxTokSpin, "valueModified");
                if (settings.maxTokens() != 0) return fail(QStringLiteral("Max Tok decrease back to 0 failed"));

                // Click "Restaurar Padrão" button and verify ALL 4 sliders/spinboxes visually snap back!
                auto* resetBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("resetSamplingDefaultsBtn"));
                if (!resetBtn) return fail(QStringLiteral("resetSamplingDefaultsBtn missing"));
                QMetaObject::invokeMethod(resetBtn, "click");

                // Click "Trim VRAM" button and verify HTTP /v1/trim + inline UI feedback label
                auto* trimBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("popupTrimVramBtn"));
                if (!trimBtn) return fail(QStringLiteral("popupTrimVramBtn missing"));
                QMetaObject::invokeMethod(trimBtn, "click");
                stage = 4;
                st->waitTicks = 0;
            } else if (stage == 4) {
                if (*trimHits < 1 || serverManager.lastTrimStatus().isEmpty()) {
                    if (++st->waitTicks > 30) return fail(QStringLiteral("Timed out waiting for Trim VRAM HTTP & UI status"));
                    return;
                }
                auto* tempSlider = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTempSlider"));
                auto* topPSlider = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTopPSlider"));
                auto* topKSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingTopKSpinBox"));
                auto* maxTokSpin = rootObj->findChild<QQuickItem*>(QStringLiteral("samplingMaxTokensSpinBox"));
                auto* trimLbl = rootObj->findChild<QObject*>(QStringLiteral("popupTrimStatusLabel"));

                if (qAbs(tempSlider->property("value").toDouble() - 0.60) > 0.001) return fail(QStringLiteral("Temp slider did not visually reset to 0.60"));
                if (qAbs(topPSlider->property("value").toDouble() - 0.90) > 0.001) return fail(QStringLiteral("Top-P slider did not visually reset to 0.90"));
                if (topKSpin->property("value").toInt() != 20) return fail(QStringLiteral("Top-K spinbox did not visually reset to 20"));
                if (maxTokSpin->property("value").toInt() != 0) return fail(QStringLiteral("Max Tok spinbox did not visually reset to 0"));
                if (auto* maxTokInput = qvariant_cast<QObject*>(maxTokSpin->property("contentItem"))) {
                    if (maxTokInput->property("text").toString() != QStringLiteral("Ilimitado")) {
                        return fail(QStringLiteral("Max Tok text did not display 'Ilimitado' after reset, got: %1").arg(maxTokInput->property("text").toString()));
                    }
                }
                if (!trimLbl || !trimLbl->property("visible").toBool() || !trimLbl->property("text").toString().contains(QStringLiteral("+209 MiB"))) {
                    return fail(QStringLiteral("popupTrimStatusLabel did not show inline trim confirmation"));
                }

                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/context_sampling_popup.png"));
                }

                // Send second request after Restaurar Padrão and verify HTTP JSON has 0.60 / 0.90 / 20 / 0
                controller.sendUserMessage(QStringLiteral("Segunda chamada apos restaurar padrao"));
                stage = 5;
                st->waitTicks = 0;
            } else if (stage == 5) {
                if (controller.isGenerating() || capturedBodies->size() < 2) {
                    if (++st->waitTicks > 40) return fail(QStringLiteral("Timed out waiting for second HTTP request"));
                    return;
                }
                const QJsonObject req2 = capturedBodies->at(1);
                if (qAbs(req2.value(QStringLiteral("temperature")).toDouble(-1.0) - 0.60) > 0.001) return fail(QStringLiteral("Post-reset HTTP temperature != 0.60"));
                if (qAbs(req2.value(QStringLiteral("top_p")).toDouble(-1.0) - 0.90) > 0.001) return fail(QStringLiteral("Post-reset HTTP top_p != 0.90"));
                if (req2.value(QStringLiteral("top_k")).toInt(-1) != 20) return fail(QStringLiteral("Post-reset HTTP top_k != 20"));
                if (req2.value(QStringLiteral("max_tokens")).toInt(-1) != 0) return fail(QStringLiteral("Post-reset HTTP max_tokens != 0"));

                // Close popup and test live in-app Update Notification Banner + UpdatesView navigation
                if (auto* popup = rootObj->findChild<QObject*>(QStringLiteral("contextSamplingPopup"))) {
                    QMetaObject::invokeMethod(popup, "close");
                }
                const QByteArray fakeUpdateJson = R"({"checked_at":"2026-12-17T21:40:00Z","local_sha":"a1d431ff915d","updates":[{"kind":"engine","actionable_sm89":true,"name":"GitHub KurrynDev13/Basalt-Ada","old_sha":"a1d431ff","new_sha":"d55dc5a0","date":"2026-12-17T01:31:52Z","title":"Merge the Basalt v0.8.0 rebase and Ada fixes into main","size":""}],"errors":[]})";
                if (!updateManager.applyCheckResultJson(fakeUpdateJson, false, false)) {
                    return fail(QStringLiteral("updateManager.applyCheckResultJson failed"));
                }
                stage = 6;
            } else if (stage == 6) {
                auto* notifBanner = rootObj->findChild<QQuickItem*>(QStringLiteral("updateNotificationBanner"));
                auto* notifBody = rootObj->findChild<QObject*>(QStringLiteral("updateNotificationBody"));
                auto* openUpdBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("openUpdatesFromNotifBtn"));
                if (!notifBanner || !notifBanner->isVisible() || !notifBody || !openUpdBtn) {
                    return fail(QStringLiteral("In-app updateNotificationBanner did not appear when app is open on Chat tab"));
                }
                if (!notifBody->property("text").toString().contains(QStringLiteral("d55dc5a0"))) {
                    return fail(QStringLiteral("updateNotificationBody missing new SHA"));
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/update_notification_banner.png"));
                }
                QMetaObject::invokeMethod(openUpdBtn, "click");
                stage = 7;
            } else if (stage == 7) {
                if (rootObj->property("currentTab").toInt() != 2) {
                    return fail(QStringLiteral("Clicking Ver Atualizações did not switch to Updates tab"));
                }
                if (updateManager.notificationVisible()) {
                    return fail(QStringLiteral("Update notification banner stayed visible after clicking Ver Atualizações"));
                }
                auto* updSummary = rootObj->findChild<QObject*>(QStringLiteral("updateSummaryLabel"));
                if (!updSummary || !updSummary->property("text").toString().contains(QStringLiteral("1 atualização"))) {
                    return fail(QStringLiteral("UpdatesView updateSummaryLabel mismatch"));
                }
                // Verify error reporting never falsely says "Tudo atualizado"
                const QByteArray errJson = R"({"checked_at":"2026-12-17T21:41:00Z","local_sha":"a1d431ff915d","updates":[],"errors":["GitHub API rate limit"]})";
                if (updateManager.applyCheckResultJson(errJson, true, false)) {
                    return fail(QStringLiteral("Error result should have returned false / checkFailed=true"));
                }
                if (!updateManager.checkFailed() || updateManager.updateSummary().contains(QStringLiteral("Tudo atualizado"))) {
                    return fail(QStringLiteral("UpdateManager falsely reported up-to-date on network error"));
                }

                std::printf("SAMPLING_E2E_OK requests=%d trim=%d updates_ui=ok\n",
                            static_cast<int>(capturedBodies->size()), *trimHits);
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(120);
    } else if (cliUiV120Test) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "V120_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "V120_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        if (cliWinW >= 940 && cliWinH >= 620) {
            quickWin->resize(cliWinW, cliWinH);
        } else {
            quickWin->resize(1280, 820);
        }
        if (!cliScreenshotDir.isEmpty()) {
            QDir().mkpath(cliScreenshotDir);
        }

        auto* mockServer = new QTcpServer(&app);
        if (!mockServer->listen(QHostAddress::LocalHost, 0)) {
            std::fprintf(stderr, "V120_E2E_FAIL: mock server listen failed\n");
            return 4;
        }
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(mockServer->serverPort());
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setIsRemote(false);
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));

        auto titleReqs = std::make_shared<int>(0);
        QObject::connect(mockServer, &QTcpServer::newConnection, &app, [mockServer, titleReqs]() {
            QTcpSocket* sock = mockServer->nextPendingConnection();
            if (!sock) return;
            auto buf = std::make_shared<QByteArray>();
            auto replied = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, replied, titleReqs]() {
                buf->append(sock->readAll());
                const int hdrEnd = buf->indexOf("\r\n\r\n");
                if (*replied || hdrEnd < 0) return;
                const QByteArray hdr = buf->left(hdrEnd);
                int contentLen = 0;
                for (const QByteArray& line : hdr.split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLen = line.mid(15).trimmed().toInt();
                    }
                }
                const QByteArray bodyBytes = buf->mid(hdrEnd + 4);
                if (bodyBytes.size() < contentLen) return;
                *replied = true;

                if (hdr.startsWith("GET /health")) {
                    const QByteArray resp = "{\"status\":\"ok\",\"loaded\":true,\"loading\":false,\"max_context\":262144,\"model\":\"Qwen4-35B-A3B\"}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                } else if (hdr.startsWith("GET /status")) {
                    const QByteArray resp = "{\"busy\":false,\"rate\":0.0}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                } else {
                    const QJsonDocument doc = QJsonDocument::fromJson(bodyBytes.left(contentLen));
                    const bool isStream = !doc.isObject() || doc.object().value(QStringLiteral("stream")).toBool(true);
                    if (!isStream) {
                        const int n = ++(*titleReqs);
                        const QString titleText = (n == 1)
                            ? QStringLiteral("Correção de Crash no Tessella")
                            : QStringLiteral("Guia de Otimização no Android");
                        QJsonObject msg{{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), titleText}};
                        QJsonObject ch{{QStringLiteral("index"), 0}, {QStringLiteral("message"), msg}};
                        const QByteArray resp = QJsonDocument(QJsonObject{{QStringLiteral("choices"), QJsonArray{ch}}}).toJson(QJsonDocument::Compact);
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                    } else {
                        const QByteArray sse =
                            "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Identifiquei o NullPointerException no MainActivity do Tessella e preparei a correção segura.\"},\"finish_reason\":null}]}\n\n"
                            "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":140,\"completion_tokens\":24,\"total_tokens\":164}}\n\n"
                            "data: [DONE]\n\n";
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n" + sse);
                    }
                }
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        struct V120State {
            int stage = 0;
            int waitTicks = 0;
            qint64 projA = 0;
            qint64 projB = 0;
            qint64 chatMain = 0;
            qint64 chatOld = 0;
        };
        auto st = std::make_shared<V120State>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, titleReqs, cliScreenshotDir, &db, &controller, &serverManager]() {
            int& stage = st->stage;
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "V120_E2E_FAIL stage=%d: %s\n", stage, qPrintable(msg));
                timer->stop();
                QCoreApplication::exit(90 + stage);
            };

            if (stage == 0) {
                serverManager.refreshNow();
                st->projA = controller.createProject(QStringLiteral("App Android Tessella"),
                                                     QStringLiteral("App nativo Kotlin/Compose"),
                                                     QStringLiteral("/tmp/tessella"),
                                                     QString(),
                                                     QStringLiteral("project_only"),
                                                     QStringLiteral("read_free"),
                                                     QStringLiteral("Sempre priorize Kotlin idiomático no Tessella."));
                st->projB = controller.createProject(QStringLiteral("Canal YouTube"),
                                                     QStringLiteral("Roteiros e thumbnails"),
                                                     QStringLiteral("/tmp/yt"),
                                                     QString(),
                                                     QStringLiteral("project_only"),
                                                     QStringLiteral("read_free"));
                controller.selectProject(0);

                // Seed an older messy chat + a fresh chat that will receive auto-title
                controller.newChat(0);
                st->chatOld = controller.currentChatId();
                db.updateChatTitle(st->chatOld, QStringLiteral("/home/dfdx047/AndroidStudioProj..."), false, false);
                dfdx::MessageRecord uOld;
                uOld.chatId = st->chatOld;
                uOld.role = QStringLiteral("user");
                uOld.content = QStringLiteral("Como melhorar a performance de listas no Jetpack Compose Android?");
                db.insertMessage(uOld);
                dfdx::MessageRecord aOld;
                aOld.chatId = st->chatOld;
                aOld.role = QStringLiteral("assistant");
                aOld.content = QStringLiteral("Use chaves estáveis em LazyColumn e evite recomposições desnecessárias.");
                db.insertMessage(aOld);

                controller.newChat(0);
                st->chatMain = controller.currentChatId();
                controller.sendUserMessage(QStringLiteral("/home/dfdx047/AndroidStudioProjects/Tessella corrija o crash ao abrir a tela inicial"));
                stage = 1;
                st->waitTicks = 0;
            } else if (stage == 1) {
                // Wait for both streaming turn AND isolated background AI title update
                if (controller.isGenerating() || *titleReqs < 1 || controller.currentChatTitle() != QStringLiteral("Correção de Crash no Tessella")) {
                    if (++st->waitTicks > 50) {
                        return fail(QStringLiteral("Auto-title did not update UI (title='%1', titleReqs=%2)")
                                        .arg(controller.currentChatTitle()).arg(*titleReqs));
                    }
                    return;
                }
                // Wait 1 extra tick so ListView delegate polish reflects the new sectionedChats model
                stage = 10;
            } else if (stage == 10) {
                std::function<QQuickItem*(QQuickItem*, const QString&)> findVisual =
                    [&findVisual](QQuickItem* item, const QString& objName) -> QQuickItem* {
                        if (!item) return nullptr;
                        if (item->objectName() == objName) return item;
                        for (QQuickItem* child : item->childItems()) {
                            if (auto* hit = findVisual(child, objName)) return hit;
                        }
                        return nullptr;
                    };

                auto* chatList = rootObj->findChild<QQuickItem*>(QStringLiteral("sidebarChatList"));
                if (!chatList) return fail(QStringLiteral("sidebarChatList missing"));
                auto* sbTitle = findVisual(chatList, QStringLiteral("sidebarChatTitle_%1").arg(st->chatMain));
                if (!sbTitle || sbTitle->property("text").toString() != QStringLiteral("Correção de Crash no Tessella")) {
                    return fail(QStringLiteral("Sidebar title label did not reflect AI title (got '%1')")
                                    .arg(sbTitle ? sbTitle->property("text").toString() : QStringLiteral("<null>")));
                }

                // Open Sidebar chat actions menu to audit "Gerar título com IA" + "Mover para projeto..."
                auto* sidebar = rootObj->findChild<QQuickItem*>(QStringLiteral("mainSidebar"));
                if (!sidebar) return fail(QStringLiteral("mainSidebar missing"));
                QMetaObject::invokeMethod(sidebar, "openChatActionsMenu",
                                          Q_ARG(QVariant, st->chatOld),
                                          Q_ARG(QVariant, QStringLiteral("/home/dfdx047/AndroidStudioProj...")),
                                          Q_ARG(QVariant, false),
                                          Q_ARG(QVariant, 0),
                                          Q_ARG(QVariant, QVariant()));
                stage = 2;
            } else if (stage == 2) {
                auto* menu = rootObj->findChild<QObject*>(QStringLiteral("sidebarChatActionsMenu"));
                auto* genBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("chatActionGenTitleBtn"));
                if (!menu || !menu->property("opened").toBool() || !genBtn) {
                    return fail(QStringLiteral("sidebarChatActionsMenu or chatActionGenTitleBtn did not open"));
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/sidebar_chat_menu.png"));
                }
                // Click "Mover para projeto..." from menu -> opens sidebarMoveChatPopover
                auto* moveActBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("chatActionMoveBtn"));
                if (!moveActBtn) return fail(QStringLiteral("chatActionMoveBtn missing"));
                QMetaObject::invokeMethod(moveActBtn, "click");
                stage = 3;
            } else if (stage == 3) {
                auto* sbPop = rootObj->findChild<QObject*>(QStringLiteral("sidebarMoveChatPopover"));
                if (!sbPop || !sbPop->property("opened").toBool()) {
                    return fail(QStringLiteral("sidebarMoveChatPopover did not open"));
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/sidebar_move_popover.png"));
                }
                QMetaObject::invokeMethod(sbPop, "close");

                // Now open Move Chat Popover from active Chat Header button
                auto* hdrMoveBtn = rootObj->findChild<QQuickItem*>(QStringLiteral("chatHeaderMoveBtn"));
                if (!hdrMoveBtn) return fail(QStringLiteral("chatHeaderMoveBtn missing"));
                QMetaObject::invokeMethod(hdrMoveBtn, "click");
                stage = 4;
            } else if (stage == 4) {
                auto* hdrPop = rootObj->findChild<QObject*>(QStringLiteral("chatHeaderMovePopover"));
                if (!hdrPop || !hdrPop->property("opened").toBool()) {
                    return fail(QStringLiteral("chatHeaderMovePopover did not open"));
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_header_move_popover.png"));
                }
                // Click destination Project A inside the header popover!
                std::function<QQuickItem*(QQuickItem*, const QString&)> findVisual =
                    [&findVisual](QQuickItem* item, const QString& objName) -> QQuickItem* {
                        if (!item) return nullptr;
                        if (item->objectName() == objName) return item;
                        for (QQuickItem* child : item->childItems()) {
                            if (auto* hit = findVisual(child, objName)) return hit;
                        }
                        return nullptr;
                    };
                auto* popContent = qvariant_cast<QQuickItem*>(hdrPop->property("contentItem"));
                auto* destBtn = findVisual(popContent, QStringLiteral("moveChatDest_%1").arg(st->projA));
                if (!destBtn) return fail(QStringLiteral("Destination project button missing in chatHeaderMovePopover"));
                QMetaObject::invokeMethod(destBtn, "click");
                stage = 5;
            } else if (stage == 5) {
                if (controller.currentProjectId() != st->projA) {
                    return fail(QStringLiteral("Active chat did not move to Project A (got %1)").arg(controller.currentProjectId()));
                }
                if (!controller.statusNotice().contains(QStringLiteral("App Android Tessella"))) {
                    return fail(QStringLiteral("Missing status notice after moving chat: '%1'").arg(controller.statusNotice()));
                }
                auto* noticeBanner = rootObj->findChild<QQuickItem*>(QStringLiteral("chatStatusNoticeBanner"));
                if (!noticeBanner || !noticeBanner->isVisible()) {
                    return fail(QStringLiteral("chatStatusNoticeBanner not visible after move"));
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/chat_moved_banner.png"));
                }
                std::printf("V120_E2E_OK title='%s' moved_to=%lld title_reqs=%d\n",
                            qPrintable(controller.currentChatTitle()),
                            static_cast<long long>(controller.currentProjectId()),
                            *titleReqs);
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(140);
    }

    if (cliUiV140Test) {
        if (engine.rootObjects().isEmpty()) {
            std::fprintf(stderr, "V140_E2E_FAIL: no root QML object\n");
            return 2;
        }
        QObject* rootObj = engine.rootObjects().first();
        auto* quickWin = qobject_cast<QQuickWindow*>(rootObj);
        if (!quickWin) {
            std::fprintf(stderr, "V140_E2E_FAIL: root is not QQuickWindow\n");
            return 3;
        }
        quickWin->resize(cliWinW > 0 ? cliWinW : 1280, cliWinH > 0 ? cliWinH : 820);
        if (!cliScreenshotDir.isEmpty()) QDir().mkpath(cliScreenshotDir);

        // Seed a completed assistant message and test streaming visibility toggle
        dfdx::ChatRecord c;
        c.title = QStringLiteral("Comparativo Qwen4 vs Muse Glimmer 1.5");
        c.contextLimit = 262144;
        const int64_t cid = db.createChat(c);
        dfdx::MessageRecord u1;
        u1.chatId = cid;
        u1.role = QStringLiteral("user");
        u1.content = QStringLiteral("Resuma as diferenças entre Qwen4-35B-A3B e Muse Glimmer 1.5 STQ na RTX 4080 SUPER.");
        db.insertMessage(u1);

        dfdx::MessageRecord a1;
        a1.chatId = cid;
        a1.role = QStringLiteral("assistant");
        a1.content = QStringLiteral(
            "## Comparativo na RTX 4080 SUPER (16 GiB)\n\n"
            "- **Qwen4-35B-A3B (MoE + Engram Q8_0):** arquitetura esparsa com 3B ativos, contexto `256K` em KV `int8` e excelente throughput em código e raciocínio.\n"
            "- **Muse Glimmer 1.5 (Dense 30B STQ 3.00bpw):** modelo denso completo residente em ~13,5 GiB de VRAM com `--kv-resident auto`, visão `ViT-G/14` dinâmica e especulação **DFlash-2**.\n\n"
            "Use a barra abaixo para **copiar**, **ouvir em voz alta** (Piper TTS CPU), **ramificar**, **exportar** ou **compartilhar** esta resposta."
        );
        a1.tokPerSec = 198.4;
        a1.completionTokens = 142;
        a1.elapsedMs = 715;
        a1.status = QStringLiteral("done");
        const int64_t a1Id = db.insertMessage(a1);
        controller.selectChat(cid);

        struct V140State { int stage = 0; int streamingRow = -1; };
        auto st = std::make_shared<V140State>();
        auto* timer = new QTimer(&app);
        QObject::connect(timer, &QTimer::timeout, &app, [st, rootObj, quickWin, timer, &messageModel, &controller, &platform, cliScreenshotDir, cid, a1Id]() {
            auto fail = [&](const QString& msg) {
                std::fprintf(stderr, "V140_E2E_FAIL stage=%d: %s\n", st->stage, qPrintable(msg));
                timer->stop();
                QCoreApplication::exit(40 + st->stage);
            };
            std::function<QQuickItem*(QQuickItem*, const QString&)> findVisual =
                [&findVisual](QQuickItem* item, const QString& objName) -> QQuickItem* {
                    if (!item) return nullptr;
                    if (item->objectName() == objName) return item;
                    for (QQuickItem* child : item->childItems()) {
                        if (auto* hit = findVisual(child, objName)) return hit;
                    }
                    return nullptr;
                };

            auto collectBars = [&](QQuickItem* rootItem) {
                QVector<QQuickItem*> bars;
                std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                    if (!item) return;
                    if (item->objectName() == QStringLiteral("geminiMessageActionBar")) {
                        bars.append(item);
                    }
                    for (QQuickItem* child : item->childItems()) walk(child);
                };
                walk(rootItem);
                return bars;
            };

            if (st->stage == 0) {
                const auto bars = collectBars(quickWin->contentItem());
                QQuickItem* visibleBar = nullptr;
                int visibleCount = 0;
                for (QQuickItem* b : bars) {
                    if (b->isVisible()) {
                        ++visibleCount;
                        visibleBar = b;
                    }
                }
                if (!visibleBar || visibleCount != 1) {
                    return fail(QStringLiteral("Expected exactly 1 visible geminiMessageActionBar on completed assistant message (found %1 of %2)")
                                    .arg(visibleCount).arg(bars.size()));
                }
                for (const char* btnName : {"msgActionCopyBtn", "msgActionSpeakBtn", "msgActionBranchBtn", "msgActionExportBtn", "msgActionShareBtn"}) {
                    auto* b = findVisual(visibleBar, QString::fromLatin1(btnName));
                    if (!b || !b->isVisible()) {
                        return fail(QStringLiteral("Missing or hidden action button: %1").arg(QString::fromLatin1(btnName)));
                    }
                }
                if (!cliScreenshotDir.isEmpty()) {
                    quickWin->grabWindow().save(cliScreenshotDir + QStringLiteral("/v140_gemini_action_bar_1280x820.png"));
                }

                // Append a streaming assistant message and verify its footer bar is HIDDEN while streaming
                dfdx::MessageRecord sMsg;
                sMsg.id = a1Id + 100;
                sMsg.chatId = cid;
                sMsg.role = QStringLiteral("assistant");
                sMsg.content = QStringLiteral("Resposta parcial em streaming...");
                sMsg.status = QStringLiteral("streaming");
                st->streamingRow = messageModel.appendMessage(sMsg, /*streaming=*/true);
                st->stage = 1;
            } else if (st->stage == 1) {
                const auto bars = collectBars(quickWin->contentItem());
                int visBars = 0;
                for (QQuickItem* b : bars) if (b->isVisible()) ++visBars;
                if (bars.size() < 3 || visBars != 1) {
                    return fail(QStringLiteral("Expected >=3 message items with exactly 1 visible bar while 2nd assistant is streaming, got total=%1 visible=%2")
                                    .arg(bars.size()).arg(visBars));
                }
                // Finish streaming on 2nd message and verify bar appears
                messageModel.setStreamingState(st->streamingRow, false, QStringLiteral("done"));
                st->stage = 2;
            } else if (st->stage == 2) {
                const auto bars = collectBars(quickWin->contentItem());
                int visBars = 0;
                for (QQuickItem* b : bars) if (b->isVisible()) ++visBars;
                if (visBars != 2) {
                    return fail(QStringLiteral("Expected 2 visible action bars after streaming finished, got %1").arg(visBars));
                }
                const double rssMiB = platform->processRssMiB();
                std::printf("V140_E2E_OK bars_visible=%d rss_mib=%.1f\n", visBars, rssMiB);
                std::fflush(stdout);
                timer->stop();
                QCoreApplication::quit();
            }
        });
        timer->start(180);
    }

    return app.exec();
}
