#include "agent/AgentRunner.h"
#include "agent/ToolRegistry.h"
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

        // Verify sampling settings persistence (temp, topP, topK, maxTokens, effort)
        settings.setTemperature(0.35);
        settings.setTopP(0.88);
        settings.setTopK(42);
        settings.setMaxTokens(2048);
        settings.setDefaultEffort(QStringLiteral("xhigh"));
        settings.setWebProvider(QStringLiteral("ddg"));
        settings.save();

        AppSettings reloaded(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        QVERIFY(qAbs(reloaded.temperature() - 0.35) < 0.001);
        QVERIFY(qAbs(reloaded.topP() - 0.88) < 0.001);
        QCOMPARE(reloaded.topK(), 42);
        QCOMPARE(reloaded.maxTokens(), 2048);
        QCOMPARE(reloaded.defaultEffort(), QStringLiteral("xhigh"));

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

        // Project + Chat + Controls
        const qint64 pid = ctrl.createProject(
            QStringLiteral("Proj E2E"),
            QStringLiteral("Desc"),
            work,
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("read_free"));
        QVERIFY(pid > 0);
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

        // Agent mode: writes/shell run automatically without asking, except destructive commands
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("write_file"), {{QStringLiteral("path"), work + QStringLiteral("/a.txt")}}, PermissionMode::AskAll, QString(), QStringLiteral("agent")));
        QVERIFY(!ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("ls -la")}}, PermissionMode::AskAll, QString(), QStringLiteral("agent")));
        QVERIFY(ToolRegistry::requiresApproval(QStringLiteral("run_shell"), {{QStringLiteral("command"), QStringLiteral("sudo rm -rf /")}}, PermissionMode::AutonomousInProject, work, QStringLiteral("agent")));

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
};

QTEST_MAIN(TestUiE2E)
#include "test_ui_e2e.moc"
