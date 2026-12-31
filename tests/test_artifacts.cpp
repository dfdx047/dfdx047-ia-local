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
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtTest/QtTest>

using namespace dfdx;

class TestArtifacts : public QObject {
    Q_OBJECT
private slots:
    void testCreateVersionPatchDiffPersistenceAndChatIsolation()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/artifacts_suite");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ChatRecord c1;
        c1.title = QStringLiteral("Chat 1");
        const qint64 chat1 = db.createChat(c1);
        QVERIFY(chat1 > 0);

        ChatRecord c2;
        c2.title = QStringLiteral("Chat 2");
        const qint64 chat2 = db.createChat(c2);
        QVERIFY(chat2 > 0);

        ArtifactManager mgr(&settings, &db);
        mgr.setActiveChat(chat1);

        // 1. Create v1
        const auto cr = mgr.createArtifact(
            chat1,
            std::nullopt,
            QStringLiteral("Landing Hero"),
            QStringLiteral("html"),
            QStringLiteral("html"),
            QStringLiteral("<div>\n  <h1>Hello</h1>\n  <p>Old copy</p>\n</div>\n"),
            QStringLiteral("Versão inicial"));
        QVERIFY2(cr.ok, qPrintable(cr.message));
        QCOMPARE(cr.version, 1);
        QCOMPARE(mgr.artifactCount(), 1);

        // 2. Patch v1 -> v2
        const auto pt = mgr.patchArtifact(
            cr.artifactId,
            QStringLiteral("<p>Old copy</p>"),
            QStringLiteral("<p>New refined copy</p>\n  <button>Start</button>"),
            QStringLiteral("Atualiza texto e adiciona botão"));
        QVERIFY2(pt.ok, qPrintable(pt.message));
        QCOMPARE(pt.version, 2);
        QCOMPARE(mgr.viewingVersion(), 2);
        QCOMPARE(mgr.diffAdded(), 2);
        QCOMPARE(mgr.diffRemoved(), 1);
        QVERIFY(!mgr.currentDiffLines().isEmpty());

        // 3. Switch back to v1 and verify content
        mgr.selectVersion(1);
        QCOMPARE(mgr.viewingVersion(), 1);
        QVERIFY(mgr.currentArtifact().value(QStringLiteral("content")).toString().contains(QStringLiteral("Old copy")));

        // 4. Manual edit creates v3 + pending notice for next LLM turn
        QVERIFY(mgr.saveManualEdit(cr.artifactId, QStringLiteral("<div><h1>Edited by User</h1></div>\n"), QStringLiteral("Manual")));
        QCOMPARE(mgr.viewingVersion(), 3);
        const QString notice = mgr.consumeManualEditNotices(chat1);
        QVERIFY(notice.contains(QStringLiteral("v3")));
        QVERIFY(mgr.consumeManualEditNotices(chat1).isEmpty());

        // 5. Chat isolation: chat2 must NOT see chat1 artifacts
        mgr.setActiveChat(chat2);
        QCOMPARE(mgr.artifactCount(), 0);
        const auto cr2 = mgr.createArtifact(
            chat2,
            std::nullopt,
            QStringLiteral("SVG Icon"),
            QStringLiteral("svg"),
            QStringLiteral("svg"),
            QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'><circle cx='32' cy='32' r='20' fill='#D97757'/></svg>"));
        QVERIFY(cr2.ok);
        QCOMPARE(mgr.artifactCount(), 1);

        // 6. Reopen SQLite and verify persistence
        Database db2;
        QVERIFY(db2.open(settings.databasePath()));
        const auto list1 = db2.listArtifactsForChat(chat1);
        QCOMPARE(list1.size(), 1);
        QCOMPARE(list1.first().currentVersion, 3);
        const auto vers1 = db2.listArtifactVersions(cr.artifactId);
        QCOMPARE(vers1.size(), 3);

        const auto list2 = db2.listArtifactsForChat(chat2);
        QCOMPARE(list2.size(), 1);
        QCOMPARE(list2.first().kind, QStringLiteral("svg"));

        // 7. Rename & delete
        QVERIFY(mgr.renameArtifact(cr2.artifactId, QStringLiteral("SVG Badge Renamed")));
        QCOMPARE(db2.getArtifact(cr2.artifactId)->title, QStringLiteral("SVG Badge Renamed"));
        QVERIFY(mgr.deleteArtifact(cr2.artifactId));
        QVERIFY(!db2.getArtifact(cr2.artifactId).has_value());

        // 8. QML Sandbox security validator
        QVERIFY(QmlSandboxBridge::validateSandboxSource(
                    QStringLiteral("import QtQuick\nRectangle { width: 100; height: 100; color: 'red' }"))
                    .isEmpty());
        QVERIFY(!QmlSandboxBridge::validateSandboxSource(
                     QStringLiteral("import DFDX047\nRectangle { Component.onCompleted: app.deleteChat(1) }"))
                     .isEmpty());
        QVERIFY(!QmlSandboxBridge::validateSandboxSource(
                     QStringLiteral("import QtQuick\nItem { Component.onCompleted: Qt.openUrlExternally('file:///etc/passwd') }"))
                     .isEmpty());
    }

    void testDiskBackedMarkdownSessionSummaryMultiReleaseReadmeAndPerChatToggle()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/artifacts_md_suite");
        QDir(work).removeRecursively();
        const QString projectDir = work + QStringLiteral("/meu_projeto");
        QDir().mkpath(projectDir + QStringLiteral("/docs"));

        // Seed an existing README.md and docs/GUIDE.md in project directory
        {
            QFile rf(projectDir + QStringLiteral("/README.md"));
            QVERIFY(rf.open(QIODevice::WriteOnly | QIODevice::Text));
            rf.write("# Meu Projeto\n\n- [x] Setup\n- [ ] Release\n\nVeja [Guia](docs/GUIDE.md).\n");
        }
        {
            QFile gf(projectDir + QStringLiteral("/docs/GUIDE.md"));
            QVERIFY(gf.open(QIODevice::WriteOnly | QIODevice::Text));
            gf.write("# Guia Técnico\n\nInstruções detalhadas.\n");
        }

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ProjectRecord proj;
        proj.name = QStringLiteral("Projeto Demo");
        proj.workingDir = projectDir;
        const int64_t projId = db.createProject(proj);
        QVERIFY(projId > 0);

        ChatRecord c1;
        c1.projectId = projId;
        c1.title = QStringLiteral("Sessão MD");
        const qint64 chat1 = db.createChat(c1);
        QVERIFY(chat1 > 0);

        ArtifactManager mgr(&settings, &db);
        mgr.setActiveChat(chat1, projId, projectDir);

        // 1. Project README & .md discovery
        QVERIFY(mgr.hasProjectReadme());
        QCOMPARE(QFileInfo(mgr.projectReadmePath()).fileName(), QStringLiteral("README.md"));
        QVERIFY(mgr.projectMarkdownFiles().size() >= 2);
        QCOMPARE(mgr.projectMarkdownFiles().first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("README.md"));

        // 2. Open README.md directly in viewer & edit it back to disk
        QVERIFY(mgr.openProjectReadme());
        QCOMPARE(mgr.artifactCount(), 1);
        const QString readmeArtId = mgr.selectedArtifactId();
        QVERIFY(mgr.currentArtifact().value(QStringLiteral("isReadme")).toBool());
        QCOMPARE(mgr.currentArtifact().value(QStringLiteral("displayPath")).toString(), QStringLiteral("README.md"));

        QVERIFY(mgr.saveManualEdit(readmeArtId, QStringLiteral("# Meu Projeto Atualizado\n\nEditado direto no visualizador.\n")));
        {
            QFile rf(projectDir + QStringLiteral("/README.md"));
            QVERIFY(rf.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString onDisk = QString::fromUtf8(rf.readAll());
            QVERIFY(onDisk.contains(QStringLiteral("Editado direto no visualizador")));
        }

        // 3. Single-file session summary updates the SAME RESUMO_SESSAO.md without creating duplicates
        const auto s1 = mgr.upsertSessionSummaryMarkdown(chat1, projId, QStringLiteral("Resumo da Sessão"),
                                                         QStringLiteral("# Resumo v1\n\nEtapa 1 concluída.\n"),
                                                         QStringLiteral("Etapa 1"));
        QVERIFY2(s1.ok, qPrintable(s1.message));
        QCOMPARE(s1.version, 1);
        QCOMPARE(QFileInfo(s1.filePath).fileName(), QStringLiteral("RESUMO_SESSAO.md"));
        QCOMPARE(QFileInfo(s1.filePath).absolutePath(), QFileInfo(projectDir).absoluteFilePath());

        const auto s2 = mgr.upsertSessionSummaryMarkdown(chat1, projId, QStringLiteral("Resumo da Sessão"),
                                                         QStringLiteral("# Resumo v2\n\nEtapa 1 e 2 concluídas.\n"),
                                                         QStringLiteral("Etapa 2"));
        QVERIFY2(s2.ok, qPrintable(s2.message));
        QCOMPARE(s2.artifactId, s1.artifactId); // Same artifact reused!
        QCOMPARE(s2.version, 2);
        {
            QFile sf(projectDir + QStringLiteral("/RESUMO_SESSAO.md"));
            QVERIFY(sf.open(QIODevice::ReadOnly | QIODevice::Text));
            QVERIFY(QString::fromUtf8(sf.readAll()).contains(QStringLiteral("Etapa 1 e 2")));
        }
        // Verify no duplicate RESUMO_* files in projectDir
        const QStringList resumoFiles = QDir(projectDir).entryList({QStringLiteral("*RESUMO*.md")}, QDir::Files);
        QCOMPARE(resumoFiles.size(), 1);

        // 4. Multi-language release .md files when explicitly requested via file_path
        const auto relPt = mgr.createArtifact(chat1, projId, QStringLiteral("Release PT"),
                                              QStringLiteral("markdown"), QStringLiteral("md"),
                                              QStringLiteral("# Notas da Versão (PT)\n"),
                                              QStringLiteral("Release PT"), QString(),
                                              QStringLiteral("RELEASE_PT.md"), false, true);
        const auto relEn = mgr.createArtifact(chat1, projId, QStringLiteral("Release EN"),
                                              QStringLiteral("markdown"), QStringLiteral("md"),
                                              QStringLiteral("# Release Notes (EN)\n"),
                                              QStringLiteral("Release EN"), QString(),
                                              QStringLiteral("RELEASE_EN.md"), false, true);
        QVERIFY(relPt.ok && relEn.ok);
        QVERIFY(relPt.artifactId != relEn.artifactId);
        QVERIFY(QFile::exists(projectDir + QStringLiteral("/RELEASE_PT.md")));
        QVERIFY(QFile::exists(projectDir + QStringLiteral("/RELEASE_EN.md")));

        // Updating RELEASE_EN.md by same file_path reuses artifact instead of duplicating
        const auto relEn2 = mgr.createArtifact(chat1, projId, QStringLiteral("Release EN"),
                                               QStringLiteral("markdown"), QStringLiteral("md"),
                                               QStringLiteral("# Release Notes (EN) - Final\n"),
                                               QStringLiteral("Final EN"), QString(),
                                               QStringLiteral("RELEASE_EN.md"), false, true);
        QVERIFY(relEn2.ok);
        QCOMPARE(relEn2.artifactId, relEn.artifactId);
        QCOMPARE(relEn2.version, 2);

        // 5. Save Copy As (Download)
        const QString copyDest = work + QStringLiteral("/downloaded_release_en.md");
        const QVariantMap copyRes = mgr.saveArtifactCopyAs(relEn.artifactId, copyDest);
        QVERIFY(copyRes.value(QStringLiteral("ok")).toBool());
        QVERIFY(QFile::exists(copyDest));

        // 6. Per-chat toggle isolation & dynamic system prompt update via AppController
        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools webTools(&settings);
        ActivityTracker actTracker(&db, platform.get());
        AgentRunner runner(&memMgr, &webTools, &mgr, &actTracker);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &runner, &mgr, &actTracker);

        ctrl.selectChat(chat1);
        QCOMPARE(ctrl.currentMarkdownSummaryEnabled(), false); // global default false
        QVERIFY(!ctrl.buildSystemPrompt().contains(QStringLiteral("RESUMO_SESSAO.md")));

        // Turn ON for chat1
        ctrl.setCurrentMarkdownSummaryEnabled(true);
        QCOMPARE(ctrl.currentMarkdownSummaryEnabled(), true);
        QVERIFY(ctrl.buildSystemPrompt().contains(QStringLiteral("RESUMO_SESSAO.md")));

        // Create chat2 -> must stay OFF (isolated per chat!)
        ctrl.newChat(projId);
        const qint64 chat2 = ctrl.currentChatId();
        QVERIFY(chat2 != chat1);
        QCOMPARE(ctrl.currentMarkdownSummaryEnabled(), false);
        QCOMPARE(ctrl.currentArtifactsEnabled(), true);

        // Turn Artifacts OFF in chat2 only -> chat1 must still have Artifacts ON & MD Summary ON
        ctrl.setCurrentArtifactsEnabled(false);
        QCOMPARE(ctrl.currentArtifactsEnabled(), false);

        ctrl.selectChat(chat1);
        QCOMPARE(ctrl.currentArtifactsEnabled(), true);
        QCOMPARE(ctrl.currentMarkdownSummaryEnabled(), true);

        // Turn MD Summary OFF in chat1 -> system prompt immediately drops RESUMO_SESSAO directive
        ctrl.setCurrentMarkdownSummaryEnabled(false);
        QVERIFY(!ctrl.buildSystemPrompt().contains(QStringLiteral("[RESUMO .MD DA SESSÃO ATIVO]")));
    }
};

QTEST_MAIN(TestArtifacts)
#include "test_artifacts.moc"
