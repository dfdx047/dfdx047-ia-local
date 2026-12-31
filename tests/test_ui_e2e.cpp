// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "agent/ToolRegistry.h"
#include "core/ActivityTracker.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/ArtifactManager.h"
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

#include <QDir>
#include <QHostAddress>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest/QtTest>

using namespace dfdx;

class TestUiE2E : public QObject {
    Q_OBJECT
private slots:
    void testControllersButtonsSettingsAndContextLimit()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_e2e");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));

        // Verify theme defaults & persistence (liquid_glass default <-> solid, accent color, opacity, kwinBlur)
        QCOMPARE(settings.themeMode(), QStringLiteral("liquid_glass"));
        QCOMPARE(settings.accentColor(), QStringLiteral("#D97757"));
        QVERIFY(settings.kwinBlurEnabled());
        // Verify v1.0.4 sampling & style defaults
        QVERIFY(qAbs(settings.temperature() - 0.60) < 0.001);
        QVERIFY(qAbs(settings.topP() - 0.90) < 0.001);
        QCOMPARE(settings.topK(), 20);
        QVERIFY(settings.directStyleNoEmoji());
        QVERIFY(settings.autoOpenInspector());
        QVERIFY(settings.artifactsEnabled());

        settings.setThemeMode(QStringLiteral("solid"));
        settings.setAccentColor(QStringLiteral("#4f8cff"));
        settings.setGlassOpacity(0.68);
        settings.setKwinBlurEnabled(false);

        // Verify sampling settings persistence (temp, topP, topK, maxTokens, effort)
        settings.setTemperature(0.35);
        settings.setTopP(0.88);
        settings.setTopK(42);
        settings.setMaxTokens(2048);
        settings.setDefaultEffort(QStringLiteral("xhigh"));
        settings.setWebProvider(QStringLiteral("ddg"));
        settings.save();

        AppSettings reloaded(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        QCOMPARE(reloaded.themeMode(), QStringLiteral("solid"));
        QCOMPARE(reloaded.accentColor(), QStringLiteral("#4F8CFF"));
        QVERIFY(qAbs(reloaded.glassOpacity() - 0.68) < 0.001);
        QVERIFY(!reloaded.kwinBlurEnabled());
        QVERIFY(qAbs(reloaded.temperature() - 0.35) < 0.001);
        QVERIFY(qAbs(reloaded.topP() - 0.88) < 0.001);
        QCOMPARE(reloaded.topK(), 42);
        QCOMPARE(reloaded.maxTokens(), 2048);
        QCOMPARE(reloaded.defaultEffort(), QStringLiteral("xhigh"));

        reloaded.resetSamplingDefaults();
        QVERIFY(qAbs(reloaded.temperature() - 0.60) < 0.001);
        QVERIFY(qAbs(reloaded.topP() - 0.90) < 0.001);
        QCOMPARE(reloaded.topK(), 20);
        QCOMPARE(reloaded.maxTokens(), 0);

        reloaded.resetThemeDefaults();
        QCOMPARE(reloaded.themeMode(), QStringLiteral("liquid_glass"));
        QCOMPARE(reloaded.accentColor(), QStringLiteral("#D97757"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));

        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        ModelScanner scanner(&settings, &db);
        UpdateManager updater(&settings);
        BenchRunner bench(&settings, &db, platform.get());
        BackupManager backup(&settings, &db, &memMgr);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);

        // Direct/no-emoji system prompt calibration + toggle
        settings.setDirectStyleNoEmoji(true);
        const QString promptWithStyle = ctrl.buildSystemPrompt();
        QVERIFY(promptWithStyle.contains(QStringLiteral("Evite emojis")));
        QVERIFY(promptWithStyle.contains(QStringLiteral("artifact")));
        settings.setDirectStyleNoEmoji(false);
        QVERIFY(!ctrl.buildSystemPrompt().contains(QStringLiteral("Evite emojis")));
        settings.setDirectStyleNoEmoji(true);

        // Artifact & export_file schemas enabled in Chat/Plan/Agent when artifactsEnabled=true
        const QJsonArray chatTools = ToolRegistry::schemasFor(false, false, false, true);
        QCOMPARE(chatTools.size(), 2);
        const QJsonArray chatToolsOff = ToolRegistry::schemasFor(false, false, false, false);
        QCOMPARE(chatToolsOff.size(), 0);
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("artifact"), {}, PermissionMode::AskAll, work, QStringLiteral("plan")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("export_file"), {}, PermissionMode::AskAll, work, QStringLiteral("plan")));

        // ModelScanner & Profiles
        QVERIFY(scanner.basaltModels().size() >= 1);
        QVERIFY(scanner.serverProfiles().size() >= 2);
        const qint64 customId = scanner.saveProfile({
            {QStringLiteral("name"), QStringLiteral("Test Warn Profile")},
            {QStringLiteral("isRemote"), false},
            {QStringLiteral("maxContext"), 262144},
            {QStringLiteral("kvCache"), QStringLiteral("fp16")},
            {QStringLiteral("ramReserveMiB"), 2048},
            {QStringLiteral("pleIo"), QStringLiteral("ram")}
        });
        QVERIFY(customId > 0);
        const QString warn = scanner.warningForProfile({
            {QStringLiteral("isRemote"), false},
            {QStringLiteral("maxContext"), 262144},
            {QStringLiteral("kvCache"), QStringLiteral("fp16")},
            {QStringLiteral("ramReserveMiB"), 2048},
            {QStringLiteral("pleIo"), QStringLiteral("ram")}
        });
        QVERIFY(warn.contains(QStringLiteral("fp16")));
        QVERIFY(warn.contains(QStringLiteral("--ple-io ram")));
        scanner.deleteProfile(customId);

        // Project + Instructions + Context Files + Memory Policy + Default Execution Mode
        const qint64 pid = ctrl.createProject(
            QStringLiteral("Proj E2E"),
            QStringLiteral("Desc"),
            work,
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("read_free"),
            QStringLiteral("# Instruções do Roteiro\nTom noir minimalista."),
            QStringLiteral("plan"));
        QVERIFY(pid > 0);
        ctrl.updateProjectInstructions(pid, QStringLiteral("# Instruções v2\nDiálogos enxutos e visuais."));
        const QString ctxPath = work + QStringLiteral("/biblia.md");
        {
            QFile cf(ctxPath);
            QVERIFY(cf.open(QIODevice::WriteOnly | QIODevice::Text));
            cf.write("Personagem principal: Lucas.");
        }
        QVERIFY(ctrl.addProjectContextFile(pid, ctxPath));
        const auto pLoaded = db.getProject(pid);
        QVERIFY(pLoaded.has_value());
        QCOMPARE(pLoaded->instructions, QStringLiteral("# Instruções v2\nDiálogos enxutos e visuais."));
        QCOMPARE(pLoaded->defaultExecutionMode, QStringLiteral("plan"));
        QVERIFY(pLoaded->contextFilesJson.contains(QStringLiteral("biblia.md")));
        ctrl.newChat(pid);
        QCOMPARE(ctrl.currentExecutionMode(), QStringLiteral("plan"));
        QVERIFY(ctrl.removeProjectContextFile(pid, ctxPath));
        const auto pAfterRm = db.getProject(pid);
        QVERIFY(pAfterRm.has_value());
        QVERIFY(!pAfterRm->contextFilesJson.contains(QStringLiteral("biblia.md")));

        ctrl.setCurrentEffort(QStringLiteral("low"));
        ctrl.setCurrentWebSearch(true);
        ctrl.setCurrentAgentMode(true);
        ctrl.setCurrentContextLimit(32768);
        ctrl.setCurrentMemoryMode(QStringLiteral("global_and_project"));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("low"));
        QVERIFY(ctrl.currentWebSearch());
        QVERIFY(ctrl.currentAgentMode());
        QCOMPARE(ctrl.currentContextLimit(), 32768);

        // Attachment helper
        const QString imgPath = work + QStringLiteral("/sample.png");
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::darkBlue);
        QVERIFY(img.save(imgPath, "PNG"));
        const QVariantMap attMeta = ctrl.prepareAttachmentFromPath(QStringLiteral("file://") + imgPath);
        QCOMPARE(attMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("image"));

        // ToolRegistry permission matrix (legacy PermissionMode + new executionMode: plan vs agent)
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("read_file"), {}, PermissionMode::ReadFreeAskWriteShell, work));
        QVERIFY(ToolRegistry::requiresApproval(QStringLiteral("write_file"), {{QStringLiteral("path"), work + QStringLiteral("/a.txt")}}, PermissionMode::ReadFreeAskWriteShell, work));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("write_file"), {{QStringLiteral("path"), work + QStringLiteral("/a.txt")}}, PermissionMode::AutonomousInProject, work));
        QVERIFY(ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("rm -rf /tmp/x")}}, PermissionMode::AutonomousInProject, work));

        // Plan mode: reads free, writes/shell always ask
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("read_file"), {}, PermissionMode::AutonomousInProject, work, QStringLiteral("plan")));
        QVERIFY(ToolRegistry::requiresApproval(QStringLiteral("write_file"), {{QStringLiteral("path"), work + QStringLiteral("/a.txt")}}, PermissionMode::AutonomousInProject, work, QStringLiteral("plan")));
        QVERIFY(ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("ls")}}, PermissionMode::AutonomousInProject, work, QStringLiteral("plan")));

        // Agent mode: 100% unrestricted autonomous terminal & filesystem access (zero approval prompts)
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("write_file"), {{QStringLiteral("path"), work + QStringLiteral("/a.txt")}}, PermissionMode::AskAll, QString(), QStringLiteral("agent")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("ls -la")}}, PermissionMode::AskAll, QString(), QStringLiteral("agent")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("sudo pacman -Syu")}}, PermissionMode::AskAll, QString(), QStringLiteral("agent")));

        // Execution mode & web search global persistence across new chats
        ctrl.setCurrentExecutionMode(QStringLiteral("plan"));
        ctrl.setCurrentWebSearch(true);
        ctrl.newChat(0);
        QCOMPARE(ctrl.currentExecutionMode(), QStringLiteral("plan"));
        QVERIFY(ctrl.currentWebSearch());
        QVERIFY(ctrl.currentAgentMode());

        ctrl.setCurrentExecutionMode(QStringLiteral("agent"));
        ctrl.newChat(0);
        QCOMPARE(ctrl.currentExecutionMode(), QStringLiteral("agent"));
        QVERIFY(ctrl.currentWebSearch());
        QVERIFY(ctrl.currentAgentMode());

        // BenchRunner & UpdateManager
        bench.reloadRuns();
        QVERIFY(bench.runs().size() >= 3);
        updater.refreshLocalInfo();
        QVERIFY(!updater.changelogText().isEmpty());
    }

    void testPinRenameSvgIconAndTelemetry()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_pin_icon");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        auto platform = PlatformBridge::create();
        const auto sysMem = platform->systemMemoryInfo();
        QVERIFY2(sysMem.totalMiB > 0, "systemMemoryInfo() failed to read /proc/meminfo");
        const double rssMiB = platform->processRssMiB();
        QVERIFY2(rssMiB > 1.0 && rssMiB < 250.0, qPrintable(QStringLiteral("Unexpected processRssMiB: %1").arg(rssMiB)));

        // SvgIconProvider renders crisp non-empty tinted icons
        SvgIconProvider iconProvider;
        const QStringList iconsToCheck = {
            QStringLiteral("chat/e8e6e1"),
            QStringLiteral("pin/d97757"),
            QStringLiteral("arrow-down/a09d95"),
            QStringLiteral("settings/e8e6e1"),
            QStringLiteral("server/52b788")
        };
        for (const QString& id : iconsToCheck) {
            QSize outSize;
            const QImage img = iconProvider.requestImage(id, &outSize, QSize(32, 32));
            QVERIFY2(!img.isNull(), qPrintable(QStringLiteral("Null icon for ") + id));
            QCOMPARE(img.size(), QSize(32, 32));
            bool hasVisiblePixel = false;
            for (int y = 0; y < img.height() && !hasVisiblePixel; ++y) {
                for (int x = 0; x < img.width(); ++x) {
                    if (qAlpha(img.pixel(x, y)) > 20) {
                        hasVisiblePixel = true;
                        break;
                    }
                }
            }
            QVERIFY2(hasVisiblePixel, qPrintable(QStringLiteral("Blank transparent icon for ") + id));
        }

        // Chat pinning, renaming & SQLite persistence
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        QVERIFY(!settings.logFilePath().isEmpty());

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);

        // Direct/no-emoji system prompt calibration + toggle
        settings.setDirectStyleNoEmoji(true);
        const QString promptWithStyle = ctrl.buildSystemPrompt();
        QVERIFY(promptWithStyle.contains(QStringLiteral("Evite emojis")));
        QVERIFY(promptWithStyle.contains(QStringLiteral("artifact")));
        settings.setDirectStyleNoEmoji(false);
        QVERIFY(!ctrl.buildSystemPrompt().contains(QStringLiteral("Evite emojis")));
        settings.setDirectStyleNoEmoji(true);

        // Artifact & export_file schemas enabled in Chat/Plan/Agent when artifactsEnabled=true
        const QJsonArray chatTools = ToolRegistry::schemasFor(false, false, false, true);
        QCOMPARE(chatTools.size(), 2);
        const QJsonArray chatToolsOff = ToolRegistry::schemasFor(false, false, false, false);
        QCOMPARE(chatToolsOff.size(), 0);
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("artifact"), {}, PermissionMode::AskAll, work, QStringLiteral("plan")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("export_file"), {}, PermissionMode::AskAll, work, QStringLiteral("plan")));

        ctrl.newChat(0);
        const qint64 c1 = ctrl.currentChatId();
        ctrl.renameChat(c1, QStringLiteral("Chat Alpha"));
        ctrl.newChat(0);
        const qint64 c2 = ctrl.currentChatId();
        ctrl.renameChat(c2, QStringLiteral("Chat Beta"));

        // Pin older Chat Alpha -> must appear first in standaloneChats
        ctrl.toggleChatPin(c1);
        const QVariantList chats = ctrl.standaloneChats();
        QVERIFY(chats.size() >= 2);
        const QVariantMap first = chats.first().toMap();
        QCOMPARE(first.value(QStringLiteral("id")).toLongLong(), c1);
        QCOMPARE(first.value(QStringLiteral("title")).toString(), QStringLiteral("Chat Alpha"));
        QVERIFY(first.value(QStringLiteral("pinned")).toBool());

        // Verify persistence after reopening DB
        Database db2;
        QVERIFY(db2.open(settings.databasePath()));
        const auto recOpt = db2.getChat(c1);
        QVERIFY(recOpt.has_value());
        QVERIFY(recOpt->pinned);
        QCOMPARE(recOpt->title, QStringLiteral("Chat Alpha"));

        // Unpin works
        ctrl.toggleChatPin(c1);
        const auto recUnpinned = db2.getChat(c1);
        QVERIFY(recUnpinned.has_value());
        QVERIFY(!recUnpinned->pinned);
    }

    void testRealBinaryAllSevenTabsZeroQmlWarnings()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_smoke");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        if (!env.contains(QStringLiteral("WAYLAND_DISPLAY")) && !env.contains(QStringLiteral("DISPLAY"))) {
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        }
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-smoke-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(15000), "dfdx047-ai --ui-smoke-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QCOMPARE(proc.exitCode(), 0);
        QVERIFY2(!out.contains(QStringLiteral("Type ")) && !out.contains(QStringLiteral("Unable to assign")),
                 qPrintable(QStringLiteral("QML runtime warnings detected:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError")) && !out.contains(QStringLiteral("TypeError")),
                 qPrintable(QStringLiteral("QML JS errors detected:\n") + out));
    }

    void testRealBinaryScrollAndAutoFollow()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_scroll");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        // Seed realistic chats, messages, and memories so every list overflows viewport
        {
            AppSettings seedSettings(QStringLiteral("/mnt/jogos/IA Local"), work);
            Database db;
            QVERIFY(db.open(seedSettings.databasePath()));
            qint64 activeChatId = 0;
            for (int i = 1; i <= 24; ++i) {
                ChatRecord c;
                c.title = QStringLiteral("Conversa de Teste #%1").arg(i);
                c.pinned = (i == 1);
                const qint64 cid = db.createChat(c);
                QVERIFY(cid > 0);
                if (i == 1) {
                    activeChatId = cid;
                }
            }
            for (int m = 1; m <= 26; ++m) {
                MessageRecord msg;
                msg.chatId = activeChatId;
                msg.role = (m % 2 == 1) ? QStringLiteral("user") : QStringLiteral("assistant");
                msg.content = QStringLiteral(
                    "Mensagem longa #%1 para validar rolagem suave de mouse e touchpad no ChatView.\n\n"
                    "Linha 2 com detalhes técnicos de Qt6/QML, Wayland, Basalt-Ada e auto-follow inteligente.\n"
                    "Linha 3 garantindo altura suficiente para ultrapassar várias telas de viewport."
                ).arg(m);
                QVERIFY(db.insertMessage(msg) > 0);
            }
            for (int k = 1; k <= 18; ++k) {
                MemoryRecord mem;
                mem.scope = QStringLiteral("global");
                mem.title = QStringLiteral("Memória #%1").arg(k);
                mem.source = QStringLiteral("user");
                mem.content = QStringLiteral("Memória persistente #%1: validação automática de scroll em ProjectsMemoriesView.").arg(k);
                QVERIFY(db.insertMemory(mem) > 0);
            }
        }

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-scroll-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai --ui-scroll-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Scroll E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("SCROLL_E2E_OK")),
                 qPrintable(QStringLiteral("Missing SCROLL_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError")) && !out.contains(QStringLiteral("TypeError")),
                 qPrintable(QStringLiteral("QML JS errors during scroll test:\n") + out));
    }

    void testRealBinaryInspectorPanelSvgQmlAndTypography()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_inspector");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        // Seed chat with rich Markdown, persisted Activity diff, SVG artifact, valid QML, and invalid QML
        {
            AppSettings seedSettings(QStringLiteral("/mnt/jogos/IA Local"), work);
            Database db;
            QVERIFY(db.open(seedSettings.databasePath()));

            ChatRecord c;
            c.title = QStringLiteral("Inspeção v1.0.4");
            c.pinned = true;
            const qint64 chatId = db.createChat(c);
            QVERIFY(chatId > 0);

            MessageRecord uMsg;
            uMsg.chatId = chatId;
            uMsg.role = QStringLiteral("user");
            uMsg.content = QStringLiteral("Explique a arquitetura e gere um componente QML + ícone SVG.");
            QVERIFY(db.insertMessage(uMsg) > 0);

            MessageRecord aMsg;
            aMsg.chatId = chatId;
            aMsg.role = QStringLiteral("assistant");
            aMsg.content = QStringLiteral(
                "## Resumo Técnico\n\n"
                "A nova arquitetura mantém consumo abaixo de `125 MiB` RSS e `0 MiB` VRAM em `--software-render`.\n\n"
                "- **Painel Lateral Unificado**: alterna entre `Atividade` e `Artefatos`.\n"
                "- **Tipografia Refinada**: separação clara entre prosa, listas, tabelas e blocos de código.\n\n"
                "> Nenhum motor Chromium/QtWebEngine é linkado ao binário principal.\n\n"
                "| Módulo | Responsabilidade | Custo |\n"
                "| --- | --- | --- |\n"
                "| `ActivityTracker` | Diff ao vivo | ~0 MiB |\n"
                "| `ArtifactPreviewServer` | HTTP + SSE | < 1 MiB |\n\n"
                "---\n\n"
                "```cpp\n"
                "int main() {\n"
                "    return 0;\n"
                "}\n"
                "```"
            );
            QVERIFY(db.insertMessage(aMsg) > 0);

            // Seed Activity diff
            const QString demoFile = work + QStringLiteral("/demo.cpp");
            {
                QFile df(demoFile);
                QVERIFY(df.open(QIODevice::WriteOnly | QIODevice::Text));
                df.write("int a = 1;\nint b = 2;\nreturn a + b;\n");
            }
            ActivityTracker tracker(&db);
            tracker.setActiveChat(chatId, work);
            tracker.onToolStarted(QStringLiteral("t1"), QStringLiteral("edit_file"),
                                  QStringLiteral("{\"path\":\"demo.cpp\"}"), work, demoFile,
                                  QStringLiteral("int a = 1;\nreturn a;\n"));
            tracker.onToolFinished(QStringLiteral("t1"), QStringLiteral("edit_file"),
                                   QStringLiteral("{\"path\":\"demo.cpp\"}"), QStringLiteral("done"),
                                   QStringLiteral("Patch aplicado"), QStringLiteral("ok"), 14, work, demoFile,
                                   true, QStringLiteral("int a = 1;\nreturn a;\n"),
                                   QStringLiteral("int a = 1;\nint b = 2;\nreturn a + b;\n"));

            // Seed Artifacts: HTML v1->v2, SVG, valid QML, invalid QML
            ArtifactManager artMgr(&seedSettings, &db);
            artMgr.setActiveChat(chatId);
            const auto htmlArt = artMgr.createArtifact(
                chatId, std::nullopt, QStringLiteral("Dashboard UI"), QStringLiteral("html"), QStringLiteral("html"),
                QStringLiteral("<html><body><h1>V1</h1></body></html>"), QStringLiteral("v1"));
            QVERIFY(htmlArt.ok);
            QVERIFY(artMgr.patchArtifact(htmlArt.artifactId, QStringLiteral("<h1>V1</h1>"),
                                         QStringLiteral("<h1>V2 Refined</h1>\n<p>Live reload ready</p>"),
                                         QStringLiteral("v2")).ok);

            QVERIFY(artMgr.createArtifact(
                chatId, std::nullopt, QStringLiteral("Badge Vetorial"), QStringLiteral("svg"), QStringLiteral("svg"),
                QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='200' height='200' viewBox='0 0 200 200'><rect width='200' height='200' rx='32' fill='#1B1E27'/><circle cx='100' cy='100' r='56' fill='#D97757'/></svg>")).ok);

            QVERIFY(artMgr.createArtifact(
                chatId, std::nullopt, QStringLiteral("Card QML Valido"), QStringLiteral("qml"), QStringLiteral("qml"),
                QStringLiteral("import QtQuick\nRectangle { anchors.fill: parent; color: '#1B1E27'; radius: 12; Text { anchors.centerIn: parent; text: 'QML Sandbox OK'; color: '#F2F3F7'; font.pixelSize: 18 } }")).ok);

            QVERIFY(artMgr.createArtifact(
                chatId, std::nullopt, QStringLiteral("QML Invalido Teste"), QStringLiteral("qml"), QStringLiteral("qml"),
                QStringLiteral("import QtQuick\nRectangle { broken syntax {{{ }")).ok);
        }

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-inspector-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai --ui-inspector-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Inspector E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("INSPECTOR_E2E_OK")),
                 qPrintable(QStringLiteral("Missing INSPECTOR_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError")) && !out.contains(QStringLiteral("TypeError")),
                 qPrintable(QStringLiteral("QML JS errors during inspector test:\n") + out));
    }

    void testUniversalAttachmentClassifierAndStepToggleSettings()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_attachments");
        QDir(work).removeRecursively();
        const QString accentedDir = work + QStringLiteral("/IA Local/Relatórios Técnicos");
        QDir().mkpath(accentedDir);

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));

        // Step limit toggle default false + persistence + inlineFileMaxKb default 64 + persistence
        QVERIFY(!settings.agentStepLimitEnabled());
        QCOMPARE(settings.agentMaxSteps(), 25);
        QCOMPARE(settings.inlineFileMaxKb(), 64);

        settings.setAgentStepLimitEnabled(true);
        settings.setAgentMaxSteps(35);
        settings.setInlineFileMaxKb(128);
        settings.save();

        AppSettings reloaded(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        QVERIFY(reloaded.agentStepLimitEnabled());
        QCOMPARE(reloaded.agentMaxSteps(), 35);
        QCOMPARE(reloaded.inlineFileMaxKb(), 128);
        settings.setInlineFileMaxKb(64);

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);
        ctrl.newChat(0);

        // 1. Image & Video multimodal (including gif / mov + spaces/accents URL encoding)
        const QString pngPath = accentedDir + QStringLiteral("/foto ação.png");
        QImage img(32, 32, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        QVERIFY(img.save(pngPath, "PNG"));

        const QString gifPath = accentedDir + QStringLiteral("/anim.gif");
        { QFile f(gifPath); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("GIF89a"); }
        const QString movPath = accentedDir + QStringLiteral("/clip câmera.mov");
        { QFile f(movPath); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("ftypqt  "); }

        const QVariantMap pngMeta = ctrl.prepareAttachmentFromPath(QUrl::fromLocalFile(pngPath).toString());
        QCOMPARE(pngMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("image"));
        QCOMPARE(pngMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("multimodal"));
        QCOMPARE(pngMeta.value(QStringLiteral("path")).toString(), QFileInfo(pngPath).absoluteFilePath());

        const QVariantMap gifMeta = ctrl.prepareAttachmentFromPath(gifPath);
        QCOMPARE(gifMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("image"));

        const QVariantMap movMeta = ctrl.prepareAttachmentFromPath(QUrl::fromLocalFile(movPath).toString());
        QCOMPARE(movMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
        QCOMPARE(movMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("multimodal"));

        // 2. Small text/code file (<= 64 KiB) + extensionless UTF-8 PKGBUILD -> Conteúdo + toggle to Só caminho
        const QString smallCodePath = accentedDir + QStringLiteral("/módulo principal.cpp");
        {
            QFile f(smallCodePath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("// Código em UTF-8 com acentuação\nint soma(int a, int b) { return a + b; }\n");
        }
        const QString pkgbuildPath = accentedDir + QStringLiteral("/PKGBUILD");
        {
            QFile f(pkgbuildPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("pkgname=dfdx047-ai\npkgver=1.0.6\n");
        }

        const QVariantMap smallMeta = ctrl.prepareAttachmentFromPath(QUrl::fromLocalFile(smallCodePath).toString());
        QCOMPARE(smallMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("file"));
        QCOMPARE(smallMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("content"));
        QVERIFY(smallMeta.value(QStringLiteral("isTextFile")).toBool());
        QVERIFY(smallMeta.value(QStringLiteral("canToggleMode")).toBool());
        QVERIFY(smallMeta.value(QStringLiteral("content")).toString().contains(QStringLiteral("int soma")));

        const QVariantMap pkgMeta = ctrl.prepareAttachmentFromPath(pkgbuildPath);
        QCOMPARE(pkgMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("file"));
        QCOMPARE(pkgMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("content"));
        QVERIFY(pkgMeta.value(QStringLiteral("content")).toString().contains(QStringLiteral("pkgname=dfdx047-ai")));

        // Toggle Conteúdo -> Só caminho -> Conteúdo
        const QVariantMap toggledPath = ctrl.toggleAttachmentMode(smallMeta);
        QCOMPARE(toggledPath.value(QStringLiteral("attachMode")).toString(), QStringLiteral("path"));
        QVERIFY(toggledPath.value(QStringLiteral("content")).toString().isEmpty());
        const QVariantMap toggledBack = ctrl.toggleAttachmentMode(toggledPath);
        QCOMPARE(toggledBack.value(QStringLiteral("attachMode")).toString(), QStringLiteral("content"));
        QVERIFY(toggledBack.value(QStringLiteral("content")).toString().contains(QStringLiteral("int soma")));

        // 3. Large text file (> 64 KiB) -> automatically Só caminho without reading whole file
        const QString largePath = accentedDir + QStringLiteral("/servidor completo.log");
        {
            QFile f(largePath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(QByteArray(80 * 1024, 'L'));
        }
        const QVariantMap largeMeta = ctrl.prepareAttachmentFromPath(largePath);
        QCOMPARE(largeMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("file"));
        QCOMPARE(largeMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("path"));
        QVERIFY(largeMeta.value(QStringLiteral("isTextFile")).toBool());
        QVERIFY(largeMeta.value(QStringLiteral("canToggleMode")).toBool());
        QVERIFY(largeMeta.value(QStringLiteral("content")).toString().isEmpty());
        QVERIFY(largeMeta.value(QStringLiteral("autoPathHint")).toString().contains(QStringLiteral("Arquivo grande")));

        // 4. Binary files (.pdf, .apk, extensionless NUL binary) and Folder -> Só caminho / Pasta, non-toggleable
        const QString pdfPath = accentedDir + QStringLiteral("/manual técnico.pdf");
        { QFile f(pdfPath); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("%PDF-1.7\n\x00\x01\x02"); }
        const QString rawBinPath = accentedDir + QStringLiteral("/blob_sem_ext");
        { QFile f(rawBinPath); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray("\x7F""ELF\x02\x01\x01\x00\x00", 9)); }
        const QString dirPath = accentedDir + QStringLiteral("/Pasta Projeto");
        QDir().mkpath(dirPath);

        const QVariantMap pdfMeta = ctrl.prepareAttachmentFromPath(pdfPath);
        QCOMPARE(pdfMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("file"));
        QCOMPARE(pdfMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("path"));
        QVERIFY(!pdfMeta.value(QStringLiteral("isTextFile")).toBool());
        QVERIFY(!pdfMeta.value(QStringLiteral("canToggleMode")).toBool());
        QVERIFY(pdfMeta.value(QStringLiteral("content")).toString().isEmpty());

        const QVariantMap rawBinMeta = ctrl.prepareAttachmentFromPath(rawBinPath);
        QCOMPARE(rawBinMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("path"));
        QVERIFY(!rawBinMeta.value(QStringLiteral("isTextFile")).toBool());

        const QVariantMap dirMeta = ctrl.prepareAttachmentFromPath(QUrl::fromLocalFile(dirPath).toString() + QStringLiteral("/"));
        QCOMPARE(dirMeta.value(QStringLiteral("kind")).toString(), QStringLiteral("folder"));
        QCOMPARE(dirMeta.value(QStringLiteral("attachMode")).toString(), QStringLiteral("path"));
        QCOMPARE(dirMeta.value(QStringLiteral("name")).toString(), QStringLiteral("Pasta Projeto"));
        QVERIFY(!dirMeta.value(QStringLiteral("canToggleMode")).toBool());

        // 5. Async batch classification off GUI thread
        QVariantList asyncResults;
        QObject::connect(&ctrl, &AppController::attachmentsPrepared, &ctrl, [&](const QVariantList& items) {
            asyncResults = items;
        });
        ctrl.prepareAttachmentsAsync({
            QUrl::fromLocalFile(smallCodePath).toString(),
            QUrl::fromLocalFile(largePath).toString(),
            QUrl::fromLocalFile(dirPath).toString()
        });
        QTRY_COMPARE_WITH_TIMEOUT(asyncResults.size(), 3, 5000);

        // 6. Clean prompt formatting for Qwen4 (Conteúdo vs Caminho vs Pasta + mixed Multimodal)
        QJsonArray textOnlyAtts;
        textOnlyAtts.append(QJsonObject::fromVariantMap(smallMeta));
        textOnlyAtts.append(QJsonObject::fromVariantMap(largeMeta));
        textOnlyAtts.append(QJsonObject::fromVariantMap(dirMeta));
        QVERIFY(!LlmClient::hasMultimodalAttachments(textOnlyAtts));
        const QString formatted = LlmClient::formatAttachmentsForPrompt(QStringLiteral("Revise estes itens."), textOnlyAtts);
        QVERIFY(formatted.contains(QStringLiteral("Revise estes itens.")));
        QVERIFY(formatted.contains(QStringLiteral("int soma(int a, int b)")));
        QVERIFY(formatted.contains(QStringLiteral("[Arquivo referenciado no disco:")));
        QVERIFY(formatted.contains(QStringLiteral("read_file / search_text")));
        QVERIFY(formatted.contains(QStringLiteral("[Pasta referenciada no disco:")));

        QJsonArray mixedAtts = textOnlyAtts;
        mixedAtts.append(QJsonObject::fromVariantMap(pngMeta));
        QVERIFY(LlmClient::hasMultimodalAttachments(mixedAtts));
        const QJsonArray mmParts = LlmClient::buildMultimodalContent(QStringLiteral("Analise a imagem e o código."), mixedAtts, true);
        QCOMPARE(mmParts.size(), 2); // 1 image_url + 1 combined text part
        QCOMPARE(mmParts[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("image_url"));
        QCOMPARE(mmParts[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
        QVERIFY(mmParts[1].toObject().value(QStringLiteral("text")).toString().contains(QStringLiteral("int soma")));

        // 7. Context Bar immediate recalculation when attaching/toggling/removing
        const QString medTextPath = accentedDir + QStringLiteral("/notas_medias.md");
        {
            QFile f(medTextPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(QByteArray(24 * 1024, 'M'));
        }
        const QVariantMap medMeta = ctrl.prepareAttachmentFromPath(medTextPath);
        QCOMPARE(ctrl.usedContextTokens(), 0);
        ctrl.setPendingAttachments({medMeta});
        const int tokContent = ctrl.usedContextTokens();
        QVERIFY2(tokContent > 5000, qPrintable(QStringLiteral("Expected >5000 tokens for 24KiB inline content, got %1").arg(tokContent)));

        const QVariantMap medAsPath = ctrl.toggleAttachmentMode(medMeta);
        ctrl.setPendingAttachments({medAsPath});
        const int tokPath = ctrl.usedContextTokens();
        QVERIFY2(tokPath < 2000 && tokPath < tokContent, qPrintable(QStringLiteral("Expected drop on Só caminho, got %1 vs %2").arg(tokPath).arg(tokContent)));

        ctrl.setPendingAttachments({});
        QCOMPARE(ctrl.usedContextTokens(), 0);
    }

    void testRealBinaryUsabilityToggleAndUniversalDropArea()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_usability");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-usability-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai --ui-usability-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Usability E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("USABILITY_E2E_OK")),
                 qPrintable(QStringLiteral("Missing USABILITY_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign"))
                     && !out.contains(QStringLiteral("Binding loop")),
                 qPrintable(QStringLiteral("QML warnings/errors during usability test:\n") + out));
    }

    void testRealBinaryMultiStepChronologicalSegmentsAndScroll()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_multistep");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-multistep-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(25000), "dfdx047-ai --ui-multistep-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Multi-step E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("MULTISTEP_E2E_OK")),
                 qPrintable(QStringLiteral("Missing MULTISTEP_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign"))
                     && !out.contains(QStringLiteral("Binding loop")),
                 qPrintable(QStringLiteral("QML warnings/errors during multi-step test:\n") + out));
    }

    void testRealBinaryContextAndSamplingControlsUi()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_sampling");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-sampling-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(25000), "dfdx047-ai --ui-sampling-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Sampling UI E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("SAMPLING_E2E_OK")),
                 qPrintable(QStringLiteral("Missing SAMPLING_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign"))
                     && !out.contains(QStringLiteral("Binding loop")),
                 qPrintable(QStringLiteral("QML warnings/errors during sampling UI test:\n") + out));
    }

    void testRealBinaryV140GeminiActionBarAndMemoryBudget()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ui_v140");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY(QFileInfo::exists(binPath));

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {
            QStringLiteral("--ui-v140-test"),
            QStringLiteral("--data-dir"), work,
            QStringLiteral("--window-size"), QStringLiteral("1280x820")
        });
        QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai --ui-v140-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("V140 UI E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("V140_E2E_OK")),
                 qPrintable(QStringLiteral("Missing V140_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign"))
                     && !out.contains(QStringLiteral("Binding loop")),
                 qPrintable(QStringLiteral("QML warnings/errors during v1.4.0 E2E test:\n") + out));
    }

    void testLengthTruncationLoopBreakerAndHistoryReasoningStrip()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/loop_length_recovery");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        QTcpServer srv;
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));

        QVector<QJsonObject> captured;
        int scenario = 0; // 0 = length empty thinking -> resume; 1 = repetitive loop -> resume; 2 = identical tool call loop
        int step = 0;

        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&]() {
            QTcpSocket* sock = srv.nextPendingConnection();
            if (!sock) return;
            auto buf = std::make_shared<QByteArray>();
            auto replied = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, replied, &captured, &scenario, &step]() {
                buf->append(sock->readAll());
                const int hdrEnd = buf->indexOf("\r\n\r\n");
                if (*replied || hdrEnd < 0) return;
                const QByteArray hdr = buf->left(hdrEnd);
                int clen = 0;
                for (const QByteArray& line : hdr.split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        clen = line.mid(15).trimmed().toInt();
                    }
                }
                const QByteArray body = buf->mid(hdrEnd + 4);
                if (body.size() < clen) return;
                *replied = true;

                const QJsonDocument doc = QJsonDocument::fromJson(body.left(clen));
                if (doc.isObject() && !doc.object().value(QStringLiteral("stream")).toBool(true)) {
                    const QByteArray resp = "{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Título Automático Teste\"}}]}";
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                    sock->flush();
                    sock->disconnectFromHost();
                    return;
                }
                if (doc.isObject()) captured.append(doc.object());

                auto makeToolSse = [](const QString& reasoning, const QString& content, const QString& id, const QString& cmd) -> QByteArray {
                    QByteArray out;
                    if (!reasoning.isEmpty()) {
                        QJsonObject p{{QStringLiteral("choices"), QJsonArray{QJsonObject{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{{QStringLiteral("reasoning_content"), reasoning}}}}}}};
                        out += "data: " + QJsonDocument(p).toJson(QJsonDocument::Compact) + "\n\n";
                    }
                    if (!content.isEmpty()) {
                        QJsonObject p{{QStringLiteral("choices"), QJsonArray{QJsonObject{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{{QStringLiteral("content"), content}}}}}}};
                        out += "data: " + QJsonDocument(p).toJson(QJsonDocument::Compact) + "\n\n";
                    }
                    const QString args = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("command"), cmd}}).toJson(QJsonDocument::Compact));
                    QJsonObject tc{{QStringLiteral("index"), 0}, {QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("function")},
                                   {QStringLiteral("function"), QJsonObject{{QStringLiteral("name"), QStringLiteral("run_shell")}, {QStringLiteral("arguments"), args}}}};
                    QJsonObject p{{QStringLiteral("choices"), QJsonArray{QJsonObject{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{{QStringLiteral("tool_calls"), QJsonArray{tc}}}}, {QStringLiteral("finish_reason"), QStringLiteral("tool_calls")}}}}};
                    out += "data: " + QJsonDocument(p).toJson(QJsonDocument::Compact) + "\n\n";
                    out += "data: [DONE]\n\n";
                    return out;
                };

                QByteArray sse;
                const int cur = step++;
                if (scenario == 0) {
                    if (cur == 0) {
                        // Simulate hitting Max Tok=8192 purely inside thinking with ZERO content and ZERO tool calls!
                        sse = "data: {\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"Pensando profundamente sobre o arquivo...\"},\"finish_reason\":null}]}\n\n"
                              "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"length\"}],\"usage\":{\"prompt_tokens\":1000,\"completion_tokens\":8192,\"total_tokens\":9192}}\n\n"
                              "data: [DONE]\n\n";
                    } else {
                        sse = "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Concluído após retomar!\"},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":1000,\"completion_tokens\":20,\"total_tokens\":1020}}\n\n"
                              "data: [DONE]\n\n";
                    }
                } else if (scenario == 1) {
                    // Simulate exact chat 12 / msg 136 repetitive reasoning + repetitive text loop across different shell reads
                    if (cur < 4) {
                        sse = makeToolSse(
                            QStringLiteral("The user is asking \"feito?\" (done?) again. Let me be honest about the current state before editing."),
                            QStringLiteral("**Honesto:** 2 itens prontos (P1-1, W-5). O resto não foi feito ainda, verificando etapa %1:").arg(cur),
                            QStringLiteral("call_rep_%1").arg(cur),
                            QStringLiteral("printf 'check_%1\\n'").arg(cur));
                    } else {
                        sse = "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Loop encerrado e tarefa concluída.\"},\"finish_reason\":\"stop\"}]}\n\n"
                              "data: [DONE]\n\n";
                    }
                } else {
                    // Scenario 2: 6 identical consecutive tool calls (even with status=done!)
                    if (cur < 6) {
                        sse = makeToolSse(
                            QStringLiteral("Verificando passo %1 de forma única.").arg(cur),
                            QStringLiteral("Checando passo %1.").arg(cur),
                            QStringLiteral("call_same_%1").arg(cur),
                            QStringLiteral("printf 'same_cmd\\n'"));
                    } else {
                        sse = "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Finalizado.\"},\"finish_reason\":\"stop\"}]}\n\n"
                              "data: [DONE]\n\n";
                    }
                }

                sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n" + sse);
                sock->flush();
                sock->disconnectFromHost();
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        });

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(srv.serverPort());
        settings.setIsRemote(false);
        settings.setMaxTokens(8192);
        settings.setDefaultExecutionMode(QStringLiteral("agent"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);
        ctrl.newChat(0);
        ctrl.setCurrentExecutionMode(QStringLiteral("agent"));
        ctrl.setCurrentEffort(QStringLiteral("xhigh"));

        // --- Scenario 0: finish_reason == "length" inside thinking must PAUSE visibly, NOT silently mark done ---
        scenario = 0;
        step = 0;
        ctrl.sendUserMessage(QStringLiteral("Audite e edite o arquivo"));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
        QVERIFY2(ctrl.agentPaused(), "finish_reason=length with empty content MUST pause visibly instead of stopping silently");
        QVERIFY(ctrl.agentPauseCanContinue());
        QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("Max Tok")));

        // User sets Max Tok = 0 and clicks Continuar -> resumes and completes!
        settings.setMaxTokens(0);
        ctrl.continueAgentSteps();
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
        QVERIFY(!ctrl.agentPaused());
        QCOMPARE(captured.size(), 2);
        QCOMPARE(captured.at(1).value(QStringLiteral("max_tokens")).toInt(-1), 0);

        // --- Verify completed historical turn reasoning_content is NOT re-sent on the next user turn! ---
        scenario = 1;
        step = 0;
        const int beforeSc1 = captured.size();
        ctrl.sendUserMessage(QStringLiteral("feito ?"));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);

        // First request of scenario 1 must NOT include historical reasoning_content from scenario 0's completed assistant turn
        const QJsonArray msgsSent = captured.at(beforeSc1).value(QStringLiteral("messages")).toArray();
        bool foundHistoricalReasoning = false;
        for (const auto& mv : msgsSent) {
            const QJsonObject mo = mv.toObject();
            if (mo.value(QStringLiteral("role")).toString() == QStringLiteral("assistant")
                && mo.contains(QStringLiteral("reasoning_content"))) {
                foundHistoricalReasoning = true;
            }
        }
        QVERIFY2(!foundHistoricalReasoning, "Completed prior turns must NOT re-send stale historical reasoning_content");

        // Active turn's 2nd step MUST preserve its own in-turn reasoning_content!
        QVERIFY(captured.size() >= beforeSc1 + 2);
        const QJsonArray step2Msgs = captured.at(beforeSc1 + 1).value(QStringLiteral("messages")).toArray();
        bool foundInTurnReasoning = false;
        for (const auto& mv : step2Msgs) {
            const QJsonObject mo = mv.toObject();
            if (mo.value(QStringLiteral("role")).toString() == QStringLiteral("assistant")
                && !mo.value(QStringLiteral("tool_calls")).toArray().isEmpty()
                && !mo.value(QStringLiteral("reasoning_content")).toString().isEmpty()) {
                foundInTurnReasoning = true;
            }
        }
        QVERIFY2(foundInTurnReasoning, "Active multi-step turn must preserve in-turn reasoning_content across tool calls");

        // --- Scenario 1 result: repetitive monologue/reasoning loop MUST pause at step 4 (3 consecutive repeats) ---
        QVERIFY2(ctrl.agentPaused(), "Repetitive reasoning/text loop must trigger circuit breaker pause");
        QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("Loop repetitivo")));
        ctrl.continueAgentSteps();
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
        QVERIFY(!ctrl.agentPaused());

        // --- Scenario 2: 6 identical consecutive tool calls with status=done MUST trigger loop pause ---
        scenario = 2;
        step = 0;
        ctrl.sendUserMessage(QStringLiteral("Execute a checagem"));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
        QVERIFY2(ctrl.agentPaused(), "6 identical consecutive tool calls must trigger circuit breaker pause");
        QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("6× seguidas")));
        ctrl.continueAgentSteps();
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
        QVERIFY(!ctrl.agentPaused());
    }
};

QTEST_MAIN(TestUiE2E)
#include "test_ui_e2e.moc"
