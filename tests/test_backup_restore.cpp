// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/Database.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QtTest/QtTest>

using namespace dfdx;

class TestBackupRestore : public QObject {
    Q_OBJECT
private slots:
    void testBackupAndFullRestoreRoundtrip()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/bkp_test");
        QDir(work).removeRecursively();

        const QString dataDir = work + QStringLiteral("/data");
        const QString repoDir = work + QStringLiteral("/repo");
        const QString backupsDir = work + QStringLiteral("/backups");
        const QString mirrorDir = work + QStringLiteral("/mirror");
        QDir().mkpath(dataDir + QStringLiteral("/memories_export"));
        QDir().mkpath(repoDir + QStringLiteral("/docs"));

        // Seed DB + settings + docs
        {
            Database db;
            QVERIFY(db.open(dataDir + QStringLiteral("/dfdx047.db")));
            ProjectRecord p;
            p.name = QStringLiteral("Projeto Backup Test");
            p.memoryMode = MemoryMode::ProjectOnly;
            const int64_t pid = db.createProject(p);
            QVERIFY(pid > 0);
            MemoryRecord m;
            m.scope = QStringLiteral("project");
            m.projectId = pid;
            m.title = QStringLiteral("Chave");
            m.content = QStringLiteral("Valor Intacto 42");
            QVERIFY(db.insertMemory(m) > 0);
            db.close();
        }
        {
            QFile sf(dataDir + QStringLiteral("/settings.json"));
            QVERIFY(sf.open(QIODevice::WriteOnly));
            sf.write("{\"softwareRender\":true}");
        }
        {
            QFile df(repoDir + QStringLiteral("/docs/ROADMAP_IDEAS.md"));
            QVERIFY(df.open(QIODevice::WriteOnly));
            df.write("# Roadmap Test\n- [ ] Item Preserved\n");
        }

        // Run backup-dfdx047.sh
        const QString bkpScript = QStringLiteral(REPO_ROOT_DIR) + QStringLiteral("/scripts/backup-dfdx047.sh");
        QProcess bkp;
        bkp.start(QStringLiteral("/bin/bash"), {bkpScript, dataDir, repoDir, backupsDir, mirrorDir});
        QVERIFY(bkp.waitForFinished(15000));
        QCOMPARE(bkp.exitCode(), 0);

        const auto archives = QDir(backupsDir).entryInfoList({QStringLiteral("*.tar.zst")}, QDir::Files);
        QCOMPARE(archives.size(), 1);
        const QString archivePath = archives.first().absoluteFilePath();
        QVERIFY(QFile::exists(archivePath + QStringLiteral(".sha256")));
        QVERIFY(QFile::exists(mirrorDir + QLatin1Char('/') + archives.first().fileName()));

        // Destroy original data & docs
        QFile::remove(dataDir + QStringLiteral("/dfdx047.db"));
        QFile::remove(dataDir + QStringLiteral("/settings.json"));
        QFile::remove(repoDir + QStringLiteral("/docs/ROADMAP_IDEAS.md"));

        // Run restore-dfdx047.sh
        const QString resScript = QStringLiteral(REPO_ROOT_DIR) + QStringLiteral("/scripts/restore-dfdx047.sh");
        QProcess res;
        res.start(QStringLiteral("/bin/bash"), {resScript, archivePath, dataDir, repoDir});
        QVERIFY(res.waitForFinished(15000));
        QCOMPARE(res.exitCode(), 0);

        // Verify restored SQLite DB, settings, and docs
        Database dbRestored;
        QVERIFY(dbRestored.open(dataDir + QStringLiteral("/dfdx047.db")));
        const auto projs = dbRestored.listProjects();
        QCOMPARE(projs.size(), 1);
        QCOMPARE(projs.first().name, QStringLiteral("Projeto Backup Test"));
        const auto mems = dbRestored.listMemories();
        QCOMPARE(mems.size(), 1);
        QCOMPARE(mems.first().content, QStringLiteral("Valor Intacto 42"));

        QFile rf(repoDir + QStringLiteral("/docs/ROADMAP_IDEAS.md"));
        QVERIFY(rf.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(rf.readAll()).contains(QStringLiteral("Item Preserved")));
    }
};

QTEST_MAIN(TestBackupRestore)
#include "test_backup_restore.moc"
