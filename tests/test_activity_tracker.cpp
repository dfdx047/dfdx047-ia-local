// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "core/ActivityTracker.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "network/WebTools.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest/QtTest>

using namespace dfdx;

class TestActivityTracker : public QObject {
    Q_OBJECT
private slots:
    void testTrackReadCreateEditDiffAndPersistence()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/activity_tracker_suite");
        QDir(work).removeRecursively();
        QDir().mkpath(work + QStringLiteral("/proj"));

        const QString existingFile = work + QStringLiteral("/proj/main.cpp");
        {
            QFile f(existingFile);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("int main() {\n    return 0;\n}\n");
        }

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ChatRecord c;
        c.title = QStringLiteral("Activity Test Chat");
        const qint64 chatId = db.createChat(c);
        QVERIFY(chatId > 0);

        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        ActivityTracker tracker(&db);
        tracker.setActiveChat(chatId, work + QStringLiteral("/proj"));

        AgentRunner runner(&mem, &web, nullptr, &tracker);

        // Execute a real batch: read_file -> edit_file -> write_file (new)
        QVector<ToolCallAcc> calls;
        {
            ToolCallAcc tc;
            tc.index = 0;
            tc.id = QStringLiteral("c1");
            tc.name = QStringLiteral("read_file");
            tc.arguments = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("path"), QStringLiteral("main.cpp")}}).toJson(QJsonDocument::Compact));
            calls.append(tc);
        }
        {
            ToolCallAcc tc;
            tc.index = 1;
            tc.id = QStringLiteral("c2");
            tc.name = QStringLiteral("edit_file");
            tc.arguments = QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("path"), QStringLiteral("main.cpp")},
                {QStringLiteral("old_text"), QStringLiteral("return 0;")},
                {QStringLiteral("new_text"), QStringLiteral("int x = 42;\n    return x;")}
            }).toJson(QJsonDocument::Compact));
            calls.append(tc);
        }
        {
            ToolCallAcc tc;
            tc.index = 2;
            tc.id = QStringLiteral("c3");
            tc.name = QStringLiteral("write_file");
            tc.arguments = QString::fromUtf8(QJsonDocument(QJsonObject{
                {QStringLiteral("path"), QStringLiteral("notes.txt")},
                {QStringLiteral("content"), QStringLiteral("line 1\nline 2\nline 3\n")}
            }).toJson(QJsonDocument::Compact));
            calls.append(tc);
        }

        AgentRunner::Context ctx;
        ctx.chatId = chatId;
        ctx.workingDir = work + QStringLiteral("/proj");
        ctx.executionMode = QStringLiteral("agent");

        bool batchDone = false;
        runner.startBatch(calls, ctx, nullptr, [&](const QJsonArray&) {
            batchDone = true;
        });

        QTRY_VERIFY_WITH_TIMEOUT(batchDone, 5000);
        QCOMPARE(tracker.touchedFileCount(), 2);
        QCOMPARE(tracker.modifiedFileCount(), 2);
        // main.cpp: -1 / +2 ; notes.txt: +3 / -0 => total +5 / -1
        QCOMPARE(tracker.totalAdded(), 5);
        QCOMPARE(tracker.totalRemoved(), 1);
        QCOMPARE(tracker.timelineCount(), 3);

        // Verify individual file statuses and diffs
        bool foundMain = false;
        bool foundNotes = false;
        for (const auto& item : tracker.files()) {
            const auto m = item.toMap();
            if (m.value(QStringLiteral("displayPath")).toString() == QStringLiteral("main.cpp")) {
                foundMain = true;
                QCOMPARE(m.value(QStringLiteral("status")).toString(), QStringLiteral("modified"));
                QCOMPARE(m.value(QStringLiteral("added")).toInt(), 2);
                QCOMPARE(m.value(QStringLiteral("removed")).toInt(), 1);
                QVERIFY(!m.value(QStringLiteral("diffLines")).toList().isEmpty());
            } else if (m.value(QStringLiteral("displayPath")).toString() == QStringLiteral("notes.txt")) {
                foundNotes = true;
                QCOMPARE(m.value(QStringLiteral("status")).toString(), QStringLiteral("created"));
                QCOMPARE(m.value(QStringLiteral("added")).toInt(), 3);
                QCOMPARE(m.value(QStringLiteral("removed")).toInt(), 0);
            }
        }
        QVERIFY(foundMain);
        QVERIFY(foundNotes);

        // Verify SQLite persistence after reloading tracker
        ActivityTracker trackerReloaded(&db);
        trackerReloaded.setActiveChat(chatId, work + QStringLiteral("/proj"));
        QCOMPARE(trackerReloaded.touchedFileCount(), 2);
        QCOMPARE(trackerReloaded.totalAdded(), 5);
        QCOMPARE(trackerReloaded.totalRemoved(), 1);
        QCOMPARE(trackerReloaded.timelineCount(), 3);
    }
};

QTEST_MAIN(TestActivityTracker)
#include "test_activity_tracker.moc"
