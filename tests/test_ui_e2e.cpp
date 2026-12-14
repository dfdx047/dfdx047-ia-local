#include "agent/AgentRunner.h"
#include "agent/ToolRegistry.h"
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

#include <QDir>
#include <QImage>
#include <QProcess>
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
};

QTEST_MAIN(TestUiE2E)
#include "test_ui_e2e.moc"
