// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/BenchParser.h"

#include <QDir>
#include <QtTest/QtTest>

using namespace dfdx;

class TestBenchParser : public QObject {
    Q_OBJECT
private slots:
    void testParseRealEngramAndUpdateBenchmarks()
    {
        const QString benchDir = QStringLiteral("/mnt/jogos/IA Local/benchmarks");
        QVERIFY(QDir(benchDir).exists());

        const auto runs = BenchParser::scanDirectory(benchDir);
        QVERIFY(runs.size() >= 3);

        bool foundV073 = false;
        bool foundA2Spill = false;
        for (const auto& r : runs) {
            if (r.label == QStringLiteral("v073_ada_engramQ8")) {
                foundV073 = true;
                QCOMPARE(r.buildSha, QStringLiteral("134b43880e"));
                QCOMPARE(qRound(r.ppTps), 6686);
                QCOMPARE(qRound(r.tgConv), 181);
                QCOMPARE(qRound(r.tgStruct), 373);
                QCOMPARE(qRound(r.tgProse), 166);
                QCOMPARE(r.peakVramMiB, 15390);
                QCOMPARE(r.peakRamMiB, 26399);
                QCOMPARE(r.ssdSpillGiB, 0.0);
            } else if (r.label == QStringLiteral("A2_Q5_1")) {
                foundA2Spill = true;
                QCOMPARE(qRound(r.ssdSpillGiB * 10.0), 50);
                QCOMPARE(qRound(r.ppTps), 1806);
            }
        }
        QVERIFY(foundV073);
        QVERIFY(foundA2Spill);
    }
};

QTEST_MAIN(TestBenchParser)
#include "test_bench_parser.moc"
