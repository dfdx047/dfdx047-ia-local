// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"

#include <QDir>
#include <QFile>
#include <QtTest/QtTest>

using namespace dfdx;

class TestMemoryIsolation : public QObject {
    Q_OBJECT
private slots:
    void testStrictIsolationAndMarkdownExport()
    {
        const QString base = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/mem_iso");
        QDir(base).removeRecursively();
        QDir().mkpath(base);

        AppSettings settings(base, base + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ProjectRecord pA;
        pA.name = QStringLiteral("Alpha");
        pA.memoryMode = MemoryMode::ProjectOnly;
        const int64_t idA = db.createProject(pA);
        QVERIFY(idA > 0);

        ProjectRecord pB;
        pB.name = QStringLiteral("Beta");
        pB.memoryMode = MemoryMode::ProjectOnly;
        const int64_t idB = db.createProject(pB);
        QVERIFY(idB > 0);

        MemoryManager mgr(&settings, &db);
        QVERIFY(mgr.addMemory(QStringLiteral("global"), 0, QStringLiteral("Lang"), QStringLiteral("Responda em PT-BR"), true) > 0);
        QVERIFY(mgr.addMemory(QStringLiteral("project"), idA, QStringLiteral("AlphaSecret"), QStringLiteral("Porta 9001"), false) > 0);
        QVERIFY(mgr.addMemory(QStringLiteral("project"), idB, QStringLiteral("BetaSecret"), QStringLiteral("Token XYZ"), false) > 0);

        // 1) ProjectOnly on A -> ONLY AlphaSecret (zero Global, zero Beta)
        const auto isoA = mgr.effectiveMemories(MemoryMode::ProjectOnly, idA);
        QCOMPARE(isoA.size(), 1);
        QCOMPARE(isoA.first().title, QStringLiteral("AlphaSecret"));

        // 2) ProjectOnly with no project -> empty
        QCOMPARE(mgr.effectiveMemories(MemoryMode::ProjectOnly, std::nullopt).size(), 0);

        // 3) GlobalAndProject on A -> AlphaSecret + Lang (zero Beta)
        const auto hybridA = mgr.effectiveMemories(MemoryMode::GlobalAndProject, idA);
        QCOMPARE(hybridA.size(), 2);
        for (const auto& m : hybridA) {
            QVERIFY(m.title != QStringLiteral("BetaSecret"));
        }

        // 4) GlobalOnly -> ONLY Lang
        const auto glob = mgr.effectiveMemories(MemoryMode::GlobalOnly, idA);
        QCOMPARE(glob.size(), 1);
        QCOMPARE(glob.first().title, QStringLiteral("Lang"));

        // 5) Off -> empty
        QCOMPARE(mgr.effectiveMemories(MemoryMode::Off, idA).size(), 0);

        // 6) Markdown mirror files exist and isolate contents
        QFile fGlobal(settings.memoriesExportDir() + QStringLiteral("/global.md"));
        QVERIFY(fGlobal.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString mdGlobal = QString::fromUtf8(fGlobal.readAll());
        QVERIFY(mdGlobal.contains(QStringLiteral("Responda em PT-BR")));
        QVERIFY(!mdGlobal.contains(QStringLiteral("AlphaSecret")));

        QFile fProjA(settings.memoriesExportDir() + QStringLiteral("/project_%1.md").arg(idA));
        QVERIFY(fProjA.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString mdA = QString::fromUtf8(fProjA.readAll());
        QVERIFY(mdA.contains(QStringLiteral("AlphaSecret")));
        QVERIFY(!mdA.contains(QStringLiteral("BetaSecret")));
        QVERIFY(!mdA.contains(QStringLiteral("Responda em PT-BR")));

        // 7) Edit & delete
        QVERIFY(mgr.editMemory(isoA.first().id, QStringLiteral("AlphaUpdated"), QStringLiteral("Porta 9002"), true));
        const auto afterEdit = mgr.effectiveMemories(MemoryMode::ProjectOnly, idA);
        QCOMPARE(afterEdit.first().title, QStringLiteral("AlphaUpdated"));
        QVERIFY(afterEdit.first().pinned);
        QVERIFY(mgr.removeMemory(afterEdit.first().id));
        QCOMPARE(mgr.effectiveMemories(MemoryMode::ProjectOnly, idA).size(), 0);
    }
};

QTEST_MAIN(TestMemoryIsolation)
#include "test_memory_isolation.moc"
