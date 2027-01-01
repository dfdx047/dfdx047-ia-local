// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/AppSettings.h"
#include "stt/WhisperWorker.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QtTest/QtTest>

using namespace dfdx;

class TestSttLifecycle : public QObject {
    Q_OBJECT
private slots:
    void testOnDemandExecAndImmediateUnload()
    {
        const QString base = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/stt_test");
        QDir(base).removeRecursively();
        QDir().mkpath(base);

        // Create mock whisper-cli script that stays alive 150ms then prints transcript
        const QString mockBin = base + QStringLiteral("/mock-whisper-cli.sh");
        {
            QFile f(mockBin);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("#!/bin/bash\nsleep 0.15\necho 'Olá mundo, teste CPU sem VRAM.'\n");
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }

        const QString mockModel = base + QStringLiteral("/ggml-small-q5_1.bin");
        {
            QFile mf(mockModel);
            QVERIFY(mf.open(QIODevice::WriteOnly));
            mf.write("GGML");
        }

        const QString wavPath = base + QStringLiteral("/sample.wav");
        {
            QFile wf(wavPath);
            QVERIFY(wf.open(QIODevice::WriteOnly));
            wf.write(QByteArray(128, 'A'));
        }

        AppSettings settings(base, base + QStringLiteral("/data"));
        WhisperWorker worker(&settings);
        worker.setOverrideCommand(mockBin, mockModel);

        QVERIFY(worker.binaryAvailable());
        QVERIFY(worker.modelAvailable());
        QCOMPARE(worker.state(), QStringLiteral("idle"));
        QVERIFY(!worker.workerProcessRunning());

        QSignalSpy readySpy(&worker, &WhisperWorker::transcriptReady);
        worker.transcribeWavFile(wavPath, true);

        // Immediately while running: state=transcribing & child process alive
        QCOMPARE(worker.state(), QStringLiteral("transcribing"));
        QVERIFY(worker.workerProcessRunning());

        QVERIFY(readySpy.wait(3000));
        QCOMPARE(readySpy.count(), 1);
        QCOMPARE(readySpy.takeFirst().at(0).toString(), QStringLiteral("Olá mundo, teste CPU sem VRAM."));

        // Immediately after completion: unloaded (0 resident process) and temp WAV deleted
        QCOMPARE(worker.state(), QStringLiteral("idle"));
        QVERIFY(!worker.workerProcessRunning());
        QVERIFY(!QFile::exists(wavPath));
    }
};

QTEST_MAIN(TestSttLifecycle)
#include "test_stt_lifecycle.moc"
