// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "agent/ToolRegistry.h"
#include "core/ActivityTracker.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/LlmClient.h"
#include "network/SseParser.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QtTest/QtTest>
#include <functional>

#ifdef Q_OS_UNIX
#include <csignal>
#endif

using namespace dfdx;

namespace {

class MockSseServer : public QObject {
    Q_OBJECT
public:
    using Responder = std::function<QVector<QByteArray>(int requestIndex, const QByteArray& rawRequest)>;

    explicit MockSseServer(Responder responder, QObject* parent = nullptr)
        : QObject(parent)
        , m_responder(std::move(responder))
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket* sock = m_server.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto handled = std::make_shared<bool>(false);
                connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf, handled]() {
                    buf->append(sock->readAll());
                    if (*handled || !buf->contains("\r\n\r\n")) return;
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    const QByteArray hdrs = buf->left(hdrEnd);
                    int contentLen = 0;
                    for (const QByteArray& line : hdrs.split('\n')) {
                        if (line.toLower().startsWith("content-length:")) {
                            contentLen = line.mid(15).trimmed().toInt();
                        }
                    }
                    if (buf->size() < hdrEnd + 4 + contentLen) return;
                    *handled = true;

                    const int reqIdx = m_requestCount++;
                    const QVector<QByteArray> frames = m_responder(reqIdx, *buf);
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                    for (const QByteArray& f : frames) {
                        sock->write(f);
                    }
                    sock->flush();
                    sock->disconnectFromHost();
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
    }

    bool start()
    {
        return m_server.listen(QHostAddress::LocalHost, 0);
    }

    int port() const { return m_server.serverPort(); }
    int requestCount() const { return m_requestCount; }

private:
    QTcpServer m_server;
    Responder m_responder;
    int m_requestCount = 0;
};

QByteArray sseToolCallFrame(const QString& callId, const QString& name, const QJsonObject& args)
{
    const QString argsStr = QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact));
    QJsonObject fn{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), argsStr}};
    QJsonObject tc{{QStringLiteral("index"), 0},
                   {QStringLiteral("id"), callId},
                   {QStringLiteral("type"), QStringLiteral("function")},
                   {QStringLiteral("function"), fn}};
    QJsonObject delta{{QStringLiteral("tool_calls"), QJsonArray{tc}}};
    QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}, {QStringLiteral("finish_reason"), QStringLiteral("tool_calls")}};
    QJsonObject root{{QStringLiteral("choices"), QJsonArray{choice}}};
    return "data: " + QJsonDocument(root).toJson(QJsonDocument::Compact) + "\n\n";
}

QByteArray sseContentAndUsageFrames(const QString& text, int promptTok, int compTok)
{
    QJsonObject delta{{QStringLiteral("content"), text}};
    QJsonObject c1{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
    QJsonObject r1{{QStringLiteral("choices"), QJsonArray{c1}}};

    QJsonObject c2{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{}}, {QStringLiteral("finish_reason"), QStringLiteral("stop")}};
    QJsonObject r2{{QStringLiteral("choices"), QJsonArray{c2}},
                   {QStringLiteral("timings"), QJsonObject{{QStringLiteral("predicted_per_second"), 250.0}}}};

    QJsonObject usage{{QStringLiteral("prompt_tokens"), promptTok},
                      {QStringLiteral("completion_tokens"), compTok},
                      {QStringLiteral("total_tokens"), promptTok + compTok}};
    QJsonObject r3{{QStringLiteral("choices"), QJsonArray{}}, {QStringLiteral("usage"), usage}};

    return "data: " + QJsonDocument(r1).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(r2).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(r3).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: [DONE]\n\n";
}

} // namespace

class TestResponsivenessAndRecovery : public QObject {
    Q_OBJECT

private slots:
    // 1 + 2 + 6 (real QML): 400 tok/s streaming stress (30k+ chars + large reasoning),
    // GUI event loop heartbeat < 50ms, QWheelEvent UP scroll freedom during streaming,
    // and live Context Bar fillRatio + SSE usage calibration + newChat reset.
    void testStreamingStressScrollAndContextBarRealQml()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_stress_qml");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY2(QFileInfo::exists(binPath), "dfdx047-ai binary not found");

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-stress-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(25000), "dfdx047-ai --ui-stress-test timed out");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Stress E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("STRESS_E2E_OK")),
                 qPrintable(QStringLiteral("Missing STRESS_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign")),
                 qPrintable(QStringLiteral("QML warnings/errors during stress test:\n") + out));
    }

    // 3: Blocking run_shell (`sleep 30`) keeps GUI responsive, stopGeneration() cancels < 500ms with 0 orphans
    void testBlockingShellAndInstantStopNoOrphans()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_shell_stop");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        MockSseServer server([](int reqIdx, const QByteArray&) -> QVector<QByteArray> {
            if (reqIdx == 0) {
                return {
                    sseToolCallFrame(QStringLiteral("call_sleep"), QStringLiteral("run_shell"),
                                     QJsonObject{{QStringLiteral("command"), QStringLiteral("sleep 30")}}),
                    "data: [DONE]\n\n"
                };
            }
            return {sseContentAndUsageFrames(QStringLiteral("Concluído."), 100, 10)};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(server.port());
        settings.setIsRemote(false);
        settings.setDefaultExecutionMode(QStringLiteral("agent"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&mem, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
        ctrl.newChat(0);
        ctrl.setCurrentExecutionMode(QStringLiteral("agent"));

        // Measure event-loop heartbeat responsiveness while `sleep 30` runs
        qint64 maxLagMs = 0;
        QElapsedTimer hbClock;
        hbClock.start();
        QTimer hb;
        hb.setInterval(10);
        connect(&hb, &QTimer::timeout, this, [&]() {
            const qint64 d = hbClock.restart();
            maxLagMs = qMax(maxLagMs, qMax<qint64>(0, d - 10));
        });
        hb.start();

        ctrl.sendUserMessage(QStringLiteral("Execute sleep 30"));

        // Wait for `run_shell` child process to spawn
        QTRY_VERIFY_WITH_TIMEOUT(agent.activeProcessPid() > 0, 5000);
        const qint64 pgid = agent.activeProcessPid();
        QVERIFY(ctrl.isGenerating());

        // Let sleep run for 150ms while confirming event loop stays smooth (< 50ms lag)
        QTest::qWait(150);
        hb.stop();
        QVERIFY2(maxLagMs < 50, qPrintable(QStringLiteral("Event loop lagged %1 ms during sleep 30").arg(maxLagMs)));

#ifdef Q_OS_UNIX
        QVERIFY2(::kill(-static_cast<pid_t>(pgid), 0) == 0, "Expected sleep 30 process group to be running");
#endif

        // Trigger stopGeneration() and prove cancellation in < 500ms
        QElapsedTimer stopTimer;
        stopTimer.start();
        ctrl.stopGeneration();
        const qint64 stopElapsedMs = stopTimer.elapsed();

        QVERIFY(!ctrl.isGenerating());
        QVERIFY2(stopElapsedMs < 500, qPrintable(QStringLiteral("stopGeneration took %1 ms").arg(stopElapsedMs)));

#ifdef Q_OS_UNIX
        // Prove entire process group (bash + sleep 30) died with zero orphan processes
        QTRY_VERIFY_WITH_TIMEOUT(::kill(-static_cast<pid_t>(pgid), 0) != 0, 1500);
#endif

        // Prove interrupted message was persisted in SQLite with status "interrupted"
        const auto msgs = db.listMessages(ctrl.currentChatId());
        QVERIFY(msgs.size() >= 2);
        QCOMPARE(msgs.last().role, QStringLiteral("assistant"));
        QCOMPARE(msgs.last().status, QStringLiteral("interrupted"));
    }

    // 4: Crash recovery via SQLite WAL (mid-streaming + 3 tool calls without finish -> reopened as "interrupted")
    void testCrashRecoverySqliteWal()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_crash_wal");
        QDir(work).removeRecursively();
        QDir().mkpath(work);
        const QString dbPath = work + QStringLiteral("/crash.db");

        int64_t chatId = 0;
        int64_t asstMsgId = 0;
        {
            Database db;
            QVERIFY(db.open(dbPath));

            // Confirm WAL journal mode is actually active on the DB file
            sqlite3* rawDb = nullptr;
            QCOMPARE(sqlite3_open(dbPath.toUtf8().constData(), &rawDb), SQLITE_OK);
            sqlite3_stmt* stmt = nullptr;
            QCOMPARE(sqlite3_prepare_v2(rawDb, "PRAGMA journal_mode;", -1, &stmt, nullptr), SQLITE_OK);
            QCOMPARE(sqlite3_step(stmt), SQLITE_ROW);
            const QString jMode = QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))).toLower();
            sqlite3_finalize(stmt);
            sqlite3_close(rawDb);
            QCOMPARE(jMode, QStringLiteral("wal"));

            ChatRecord chat;
            chat.title = QStringLiteral("Tarefa longa antes do crash");
            chatId = db.createChat(chat);
            QVERIFY(chatId > 0);

            MessageRecord userMsg;
            userMsg.chatId = chatId;
            userMsg.role = QStringLiteral("user");
            userMsg.content = QStringLiteral("Refatore o servidor inteiro.");
            userMsg.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(userMsg) > 0);

            MessageRecord asstMsg;
            asstMsg.chatId = chatId;
            asstMsg.role = QStringLiteral("assistant");
            asstMsg.status = QStringLiteral("streaming");
            asstMsgId = db.insertMessage(asstMsg);
            QVERIFY(asstMsgId > 0);

            // Simulate incremental checkpoint after partial streaming + 3 tool calls (2 done, 1 still running)
            QVector<ToolCallState> tcStates = {
                {QStringLiteral("t1"), QStringLiteral("list_dir"), QStringLiteral("{\"path\":\".\"}"), QStringLiteral("done"), QStringLiteral("Diretório listado"), QStringLiteral("src/\n"), {}},
                {QStringLiteral("t2"), QStringLiteral("read_file"), QStringLiteral("{\"path\":\"CMakeLists.txt\"}"), QStringLiteral("done"), QStringLiteral("Arquivo lido"), QStringLiteral("cmake_minimum_required(...)"), {}},
                {QStringLiteral("t3"), QStringLiteral("run_shell"), QStringLiteral("{\"command\":\"cmake --build build\"}"), QStringLiteral("running"), QStringLiteral("Executando..."), QString(), {}}
            };
            asstMsg.id = asstMsgId;
            asstMsg.content = QStringLiteral("Iniciando diagnóstico e compilação incremental...");
            asstMsg.reasoningContent = QStringLiteral("Verificando arquivos do projeto antes do build.");
            asstMsg.toolCallsJson = QString::fromUtf8(QJsonDocument(ToolRegistry::toJsonArray(tcStates)).toJson(QJsonDocument::Compact));
            asstMsg.status = QStringLiteral("streaming");
            QVERIFY(db.updateMessage(asstMsg));
            QVERIFY(db.updateChatContextUsage(chatId, 4200, 350, 4550));
            // Do NOT call finishStreaming() / never set status = 'done' -> simulate hard crash / SIGKILL!
        }

        // Reopen Database from scratch -> automatic WAL recovery must mark streaming messages as "interrupted"
        Database reopened;
        QVERIFY(reopened.open(dbPath));

        const auto chatOpt = reopened.getChat(chatId);
        QVERIFY(chatOpt.has_value());
        QCOMPARE(chatOpt->title, QStringLiteral("Tarefa longa antes do crash"));
        QCOMPARE(chatOpt->contextTokensUsed, 4550);

        const auto msgs = reopened.listMessages(chatId);
        QCOMPARE(msgs.size(), 2);
        QCOMPARE(msgs[0].role, QStringLiteral("user"));
        QCOMPARE(msgs[0].status, QStringLiteral("done"));

        QCOMPARE(msgs[1].id, asstMsgId);
        QCOMPARE(msgs[1].status, QStringLiteral("interrupted"));
        QVERIFY(msgs[1].content.contains(QStringLiteral("compilação incremental")));
        QVERIFY(msgs[1].reasoningContent.contains(QStringLiteral("Verificando arquivos")));

        const QJsonArray recoveredTools = QJsonDocument::fromJson(msgs[1].toolCallsJson.toUtf8()).array();
        QCOMPARE(recoveredTools.size(), 3);
        QCOMPARE(recoveredTools[0].toObject().value(QStringLiteral("status")).toString(), QStringLiteral("done"));
        QCOMPARE(recoveredTools[1].toObject().value(QStringLiteral("status")).toString(), QStringLiteral("done"));
        QCOMPARE(recoveredTools[2].toObject().value(QStringLiteral("status")).toString(), QStringLiteral("interrupted"));
    }

    // 5: Circuit breakers (stdout truncation > 100 KiB -> safe 12 KiB cap, maxSteps pause + resume, 3x identical error loop breaker)
    void testCircuitBreakersTruncationMaxStepsAndLoopDetector()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_breakers");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        // 5A. Giant stdout (> 120 KiB) truncated cleanly preserving head + tail + omission notice
        QString giant;
        giant.reserve(160000);
        for (int i = 1; i <= 5000; ++i) {
            giant += QStringLiteral("LINE_%1_PAYLOAD_DATA_ABCDEFGHIJKLMNOPQRSTUVWXYZ\n").arg(i);
        }
        QVERIFY(giant.toUtf8().size() > 150 * 1024);
        const QString truncated = ToolRegistry::truncateToolOutput(giant, 12 * 1024);
        QVERIFY(truncated.toUtf8().size() < 14 * 1024);
        QVERIFY(truncated.contains(QStringLiteral("LINE_1_PAYLOAD")));
        QVERIFY(truncated.contains(QStringLiteral("LINE_5000_PAYLOAD")));
        QVERIFY(truncated.contains(QStringLiteral("omitidas")));

        // Real run_shell emitting > 110 KiB through AgentRunner
        {
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data_trunc"));
            Database db;
            QVERIFY(db.open(settings.databasePath()));
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner runner(&mem, &web);

            ToolCallAcc tc;
            tc.index = 0;
            tc.id = QStringLiteral("call_big");
            tc.name = QStringLiteral("run_shell");
            tc.arguments = QStringLiteral("{\"command\":\"seq 1 20000\"}");

            AgentRunner::Context ctx;
            ctx.workingDir = work;
            ctx.executionMode = QStringLiteral("agent");
            ctx.defaultShellTimeoutSec = 15;
            ctx.maxOutputBytes = 12 * 1024;

            QString capturedOut;
            bool done = false;
            runner.startBatch({tc}, ctx, nullptr, [&](const QJsonArray& res) {
                capturedOut = res.first().toObject().value(QStringLiteral("content")).toString();
                done = true;
            });
            QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
            QVERIFY2(capturedOut.toUtf8().size() < 15 * 1024,
                     qPrintable(QStringLiteral("Expected <= 15 KiB, got %1 bytes").arg(capturedOut.toUtf8().size())));
            QVERIFY(capturedOut.contains(QStringLiteral("exit_code=0")));
            QVERIFY(capturedOut.contains(QStringLiteral("20000")));
            QVERIFY(capturedOut.contains(QStringLiteral("saída truncada")) || capturedOut.contains(QStringLiteral("descartados")));
        }

        // 5B-1. Default agentStepLimitEnabled=false: runs past agentMaxSteps(3) without pausing until task completes
        {
            MockSseServer server([work](int reqIdx, const QByteArray&) -> QVector<QByteArray> {
                if (reqIdx < 5) {
                    return {
                        sseToolCallFrame(QStringLiteral("call_ls_unlim_%1").arg(reqIdx), QStringLiteral("list_dir"),
                                         QJsonObject{{QStringLiteral("path"), work}}),
                        "data: [DONE]\n\n"
                    };
                }
                return {sseContentAndUsageFrames(QStringLiteral("Tarefa ilimitada concluída em 5 passos."), 1400, 140)};
            });
            QVERIFY(server.start());

            auto platform = PlatformBridge::create();
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data_steps_unlim"));
            settings.setServerHost(QStringLiteral("127.0.0.1"));
            settings.setServerPort(server.port());
            settings.setIsRemote(false);
            settings.setDefaultExecutionMode(QStringLiteral("agent"));
            QVERIFY(!settings.agentStepLimitEnabled());
            settings.setAgentMaxSteps(3);

            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
            ctrl.newChat(0);
            ctrl.setCurrentExecutionMode(QStringLiteral("agent"));

            ctrl.sendUserMessage(QStringLiteral("Execute 5 passos sem pausar"));
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 8000);
            QVERIFY(!ctrl.agentPaused());
            QCOMPARE(ctrl.agentStepCount(), 5);
            QVERIFY(model.recordAt(model.rowCount() - 1).content.contains(QStringLiteral("Tarefa ilimitada concluída")));
        }

        // 5B-2. agentStepLimitEnabled=true: clean pause at configurable agentMaxSteps(3) + resume via continueAgentSteps(5)
        {
            MockSseServer server([work](int reqIdx, const QByteArray&) -> QVector<QByteArray> {
                if (reqIdx < 4) {
                    return {
                        sseToolCallFrame(QStringLiteral("call_ls_%1").arg(reqIdx), QStringLiteral("list_dir"),
                                         QJsonObject{{QStringLiteral("path"), work}}),
                        "data: [DONE]\n\n"
                    };
                }
                return {sseContentAndUsageFrames(QStringLiteral("Tarefa finalizada após retomar."), 1200, 120)};
            });
            QVERIFY(server.start());

            auto platform = PlatformBridge::create();
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data_steps"));
            settings.setServerHost(QStringLiteral("127.0.0.1"));
            settings.setServerPort(server.port());
            settings.setIsRemote(false);
            settings.setDefaultExecutionMode(QStringLiteral("agent"));
            settings.setAgentStepLimitEnabled(true);
            settings.setAgentMaxSteps(3);

            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
            ctrl.newChat(0);
            ctrl.setCurrentExecutionMode(QStringLiteral("agent"));

            ctrl.sendUserMessage(QStringLiteral("Liste o diretório várias vezes"));
            QTRY_VERIFY_WITH_TIMEOUT(ctrl.agentPaused(), 8000);
            QVERIFY(!ctrl.isGenerating());
            QVERIFY(ctrl.agentPauseCanContinue());
            QCOMPARE(ctrl.agentStepCount(), 3);
            QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("Limite de 3")));

            // Resume with +5 steps and verify it finishes cleanly
            ctrl.continueAgentSteps(5);
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.agentPaused(), 8000);
            QCOMPARE(ctrl.agentStepCount(), 4);
            QVERIFY(model.recordAt(model.rowCount() - 1).content.contains(QStringLiteral("Tarefa finalizada")));
        }

        // 5C. Stuck-loop detector: 3 identical consecutive tool errors -> auto-pause
        {
            MockSseServer server([work](int reqIdx, const QByteArray&) -> QVector<QByteArray> {
                return {
                    sseToolCallFrame(QStringLiteral("call_err_%1").arg(reqIdx), QStringLiteral("read_file"),
                                     QJsonObject{{QStringLiteral("path"), work + QStringLiteral("/nao_existe_12345.txt")}}),
                    "data: [DONE]\n\n"
                };
            });
            QVERIFY(server.start());

            auto platform = PlatformBridge::create();
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data_loop"));
            settings.setServerHost(QStringLiteral("127.0.0.1"));
            settings.setServerPort(server.port());
            settings.setIsRemote(false);
            settings.setDefaultExecutionMode(QStringLiteral("agent"));
            settings.setAgentMaxSteps(20);

            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
            ctrl.newChat(0);
            ctrl.setCurrentExecutionMode(QStringLiteral("agent"));

            ctrl.sendUserMessage(QStringLiteral("Leia arquivo inexistente"));
            QTRY_VERIFY_WITH_TIMEOUT(ctrl.agentPaused(), 8000);
            QVERIFY(!ctrl.isGenerating());
            QCOMPARE(ctrl.agentStepCount(), 3);
            QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("3×")));
        }
    }

    // 6: Context usage tracking unit + SQLite per-chat persistence + SSE include_usage chunk
    void testContextUsageSseCalibrationAndPersistence()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_context");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        // Verify SseParser emits UsageOrTimings for OpenAI/Basalt-Ada usage-only final chunk (choices: [])
        {
            SseParser parser;
            const auto evs = parser.feed(
                "data: {\"id\":\"1\",\"object\":\"chat.completion.chunk\",\"choices\":[],\"usage\":{\"prompt_tokens\":9100,\"completion_tokens\":900,\"total_tokens\":10000,\"prompt_tokens_details\":{\"cached_tokens\":2000}}}\n\n"
                "data: [DONE]\n\n");
            bool sawUsageEvent = false;
            for (const auto& e : evs) {
                if (e.type == SseParser::DeltaEvent::UsageOrTimings) sawUsageEvent = true;
            }
            QVERIFY(sawUsageEvent);
            QCOMPARE(parser.result().promptTokens, 9100);
            QCOMPARE(parser.result().completionTokens, 900);
            QCOMPARE(parser.result().cachedTokens, 2000);
        }

        // Verify full AppController context lifecycle + persistence across reopen + reset on newChat
        MockSseServer server([](int, const QByteArray&) -> QVector<QByteArray> {
            return {sseContentAndUsageFrames(QStringLiteral("Resposta calibrada com usage real."), 14300, 1700)};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
        int64_t chat1Id = 0;
        {
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
            settings.setServerHost(QStringLiteral("127.0.0.1"));
            settings.setServerPort(server.port());
            settings.setIsRemote(false);

            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);

            ctrl.newChat(0);
            chat1Id = ctrl.currentChatId();
            QCOMPARE(ctrl.usedContextTokens(), 0);
            QCOMPARE(ctrl.contextFillRatio(), 0.0);

            ctrl.sendUserMessage(QStringLiteral("Explique o uso de contexto e KV cache int8."));
            QVERIFY(ctrl.usedContextTokens() > 0);
            QVERIFY(ctrl.contextFillRatio() > 0.0);

            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 5000);
            QCOMPARE(ctrl.usedContextTokens(), 16000);
            QCOMPARE(ctrl.lastPromptTokens(), 14300);
            QCOMPARE(ctrl.lastCompletionTokens(), 1700);
            QVERIFY(ctrl.contextUsageIsExact());

            // Creating a new chat zeroes out context usage
            ctrl.newChat(0);
            QCOMPARE(ctrl.usedContextTokens(), 0);
            QCOMPARE(ctrl.contextFillRatio(), 0.0);
        }

        // Reopen completely fresh Database + AppController -> chat1's 16000 tokens must persist!
        {
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);

            ctrl.selectChat(chat1Id);
            QCOMPARE(ctrl.usedContextTokens(), 16000);
            QCOMPARE(ctrl.lastPromptTokens(), 14300);
            QCOMPARE(ctrl.lastCompletionTokens(), 1700);
            QVERIFY(ctrl.contextUsageIsExact());
        }
    }

    // 7: Multi-step chronological segments (text -> tool -> text -> tool -> text -> tool -> final markdown)
    // + mandatory \n\n paragraph breaks in plain content + SQLite persistence + legacy compatibility
    void testMultiStepChronologicalSegmentsAndParagraphBreaks()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_multistep_segments");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        auto sseTextThenToolFrames = [](const QString& text, const QString& callId, const QString& cmd) -> QVector<QByteArray> {
            QJsonObject dText{{QStringLiteral("content"), text}};
            QJsonObject cText{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), dText}};
            QJsonObject rText{{QStringLiteral("choices"), QJsonArray{cText}}};
            return {
                "data: " + QJsonDocument(rText).toJson(QJsonDocument::Compact) + "\n\n",
                sseToolCallFrame(callId, QStringLiteral("run_shell"), QJsonObject{{QStringLiteral("command"), cmd}}),
                "data: [DONE]\n\n"
            };
        };

        MockSseServer server([&](int reqIdx, const QByteArray&) -> QVector<QByteArray> {
            if (reqIdx == 0) {
                return sseTextThenToolFrames(
                    QStringLiteral("Conectado a Vodafone-5G; vou medir a latência:"),
                    QStringLiteral("call_wifi_1"),
                    QStringLiteral("printf 'rtt=14.2ms\\n'"));
            }
            if (reqIdx == 1) {
                return sseTextThenToolFrames(
                    QStringLiteral("Latência estável (14.2 ms). Medirei o download via Cloudflare:"),
                    QStringLiteral("call_wifi_2"),
                    QStringLiteral("printf 'download=318Mbps\\n'"));
            }
            if (reqIdx == 2) {
                return sseTextThenToolFrames(
                    QStringLiteral("Download consistente. Confirmando upload:"),
                    QStringLiteral("call_wifi_3"),
                    QStringLiteral("printf 'upload=154Mbps\\n'"));
            }
            return {sseContentAndUsageFrames(
                QStringLiteral("## Resultado do teste de velocidade (agora)\n\n"
                               "A conexão Wi-Fi está operando normalmente.\n\n"
                               "| Métrica | Resultado |\n"
                               "| --- | --- |\n"
                               "| Latência | **14.2 ms** |\n"
                               "| Download | **318 Mbps** |\n"
                               "| Upload | **154 Mbps** |"),
                2400, 180)};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
        int64_t chatId = 0;
        int64_t asstMsgId = 0;
        {
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
            settings.setServerHost(QStringLiteral("127.0.0.1"));
            settings.setServerPort(server.port());
            settings.setIsRemote(false);
            settings.setDefaultExecutionMode(QStringLiteral("agent"));

            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);

            ctrl.newChat(0);
            ctrl.setCurrentExecutionMode(QStringLiteral("agent"));
            chatId = ctrl.currentChatId();

            ctrl.sendUserMessage(QStringLiteral("Meça a velocidade real do meu Wi-Fi agora."));
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 10000);
            QVERIFY2(server.requestCount() >= 4 && server.requestCount() <= 5,
                     qPrintable(QStringLiteral("Expected 4 chat steps (+ optional 1 async auto-title request), got %1").arg(server.requestCount())));

            const MessageRecord rec = model.recordAt(model.rowCount() - 1);
            asstMsgId = rec.id;
            QCOMPARE(rec.role, QStringLiteral("assistant"));
            QCOMPARE(rec.status, QStringLiteral("done"));

            // Plain content MUST have \n\n paragraph breaks between every step and zero glued text
            QVERIFY2(rec.content.contains(QStringLiteral("latência:\n\nLatência estável")), qPrintable(rec.content));
            QVERIFY2(rec.content.contains(QStringLiteral("Cloudflare:\n\nDownload consistente")), qPrintable(rec.content));
            QVERIFY2(rec.content.contains(QStringLiteral("upload:\n\n## Resultado do teste de velocidade (agora)")), qPrintable(rec.content));
            QVERIFY2(!rec.content.contains(QStringLiteral(":Latência")), qPrintable(rec.content));
            QVERIFY2(!rec.content.contains(QStringLiteral(":Download")), qPrintable(rec.content));
            QVERIFY2(!rec.content.contains(QStringLiteral(":##")), qPrintable(rec.content));

            // Chronological segments order: text -> tool -> text -> tool -> text -> tool -> text
            const QJsonArray segs = QJsonDocument::fromJson(rec.segmentsJson.toUtf8()).array();
            QCOMPARE(segs.size(), 7);
            QCOMPARE(segs[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
            QCOMPARE(segs[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("tool"));
            QCOMPARE(segs[1].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_1"));
            QCOMPARE(segs[2].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
            QCOMPARE(segs[3].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("tool"));
            QCOMPARE(segs[3].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_2"));
            QCOMPARE(segs[4].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
            QCOMPARE(segs[5].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("tool"));
            QCOMPARE(segs[5].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_3"));
            QCOMPARE(segs[6].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
            QVERIFY(segs[6].toObject().value(QStringLiteral("text")).toString().startsWith(QStringLiteral("## Resultado do teste de velocidade")));

            // Insert a legacy message without segments_json to verify backward compatibility
            MessageRecord legacy;
            legacy.chatId = chatId;
            legacy.role = QStringLiteral("assistant");
            legacy.content = QStringLiteral("Mensagem antiga sem segments_json.");
            legacy.toolCallsJson = QStringLiteral("[{\"id\":\"old_1\",\"name\":\"run_shell\",\"arguments\":\"{}\",\"status\":\"done\",\"summary\":\"OK\",\"output\":\"ok\"}]");
            legacy.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(legacy) > 0);
        }

        // Reopen SQLite DB from scratch and confirm segments_json + plain content + legacy message survive cleanly
        {
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
            Database db2;
            QVERIFY(db2.open(settings.databasePath()));
            const auto msgs = db2.listMessages(chatId);
            QCOMPARE(msgs.size(), 3); // user + multi-step assistant + legacy assistant

            const MessageRecord& persisted = msgs[1];
            QCOMPARE(persisted.id, asstMsgId);
            QVERIFY(persisted.content.contains(QStringLiteral("upload:\n\n## Resultado do teste de velocidade (agora)")));
            QVERIFY(!persisted.content.contains(QStringLiteral(":##")));
            const QJsonArray segs = QJsonDocument::fromJson(persisted.segmentsJson.toUtf8()).array();
            QCOMPARE(segs.size(), 7);
            QCOMPARE(segs[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
            QCOMPARE(segs[1].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_1"));
            QCOMPARE(segs[3].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_2"));
            QCOMPARE(segs[5].toObject().value(QStringLiteral("toolCallId")).toString(), QStringLiteral("call_wifi_3"));
            QVERIFY(segs[6].toObject().value(QStringLiteral("text")).toString().contains(QStringLiteral("| Download | **318 Mbps** |")));

            const MessageRecord& legacyPersisted = msgs[2];
            QCOMPARE(legacyPersisted.content, QStringLiteral("Mensagem antiga sem segments_json."));
            QCOMPARE(legacyPersisted.segmentsJson, QStringLiteral("[]"));
        }
    }

    // 8: Regression test for ListView prepend infinite-refill freeze on tall chronological markdown
    // (delegates must compute width synchronously at componentComplete so height never collapses
    // from 0-width wrapping during positionViewAtEnd(), and parseBlocks must never loop on malformed fences/lists).
    void testTallMarkdownPrependNoListViewRefillLoop()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_tall_prepend");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        {
            Database db;
            QVERIFY(db.open(work + QStringLiteral("/dfdx047.db")));

            ChatRecord chat;
            chat.title = QStringLiteral("Tall Prepend Regression");
            const int64_t chatId = db.createChat(chat);
            QVERIFY(chatId > 0);

            // Build an ~18 KiB multi-block markdown response (paragraphs + lists + table + edge-case fences/bullets)
            QString tallMd;
            tallMd.reserve(22000);
            for (int i = 0; i < 40; ++i) {
                tallMd += QStringLiteral("## Secao %1\n\n"
                    "Paragrafo detalhado com **formatacao** e `codigo_inline_%1` explicando o comportamento "
                    "do layout sincrono no ListView durante positionViewAtEnd sem colapso de altura.\n\n"
                    "- Item de lista numero %1 com texto longo o suficiente para quebrar linhas em varias colunas.\n"
                    "- \n"
                    "1. Passo ordenado %1 validando largura sincrona do delegate.\n\n").arg(i + 1);
            }
            tallMd += QStringLiteral("```malformed fence with spaces\nnot a real fence\n\n"
                "| Gate | Resultado |\n"
                "| --- | --- |\n"
                "| Layout | OK sem loop infinito |\n"
                "| RAM | Estavel abaixo de 200 MB |\n");

            QJsonArray segs{
                QJsonObject{{QStringLiteral("type"), QStringLiteral("reasoning")},
                            {QStringLiteral("text"), QStringLiteral("Raciocinio longo. ").repeated(300)}},
                QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                            {QStringLiteral("text"), tallMd}}
            };

            auto insertMsg = [&](const QString& role, const QString& content, const QString& segJson = QStringLiteral("[]")) {
                MessageRecord m;
                m.chatId = chatId;
                m.role = role;
                m.content = content;
                m.segmentsJson = segJson;
                m.status = QStringLiteral("done");
                QVERIFY(db.insertMessage(m) > 0);
            };

            insertMsg(QStringLiteral("user"), QStringLiteral("Execute o lote completo."));
            insertMsg(QStringLiteral("assistant"), tallMd,
                      QString::fromUtf8(QJsonDocument(segs).toJson(QJsonDocument::Compact)));
            insertMsg(QStringLiteral("user"), QStringLiteral("Tem certeza?"));
            insertMsg(QStringLiteral("assistant"), QStringLiteral("Verificando agora com fatos."),
                      QStringLiteral("[{\"type\":\"text\",\"text\":\"Verificando agora com fatos.\"}]"));
        }

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY2(QFileInfo::exists(binPath), "dfdx047-ai binary not found");

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_LOGGING_RULES"), QStringLiteral("qt.quick.itemview.lifecycle=true"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-smoke-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(15000), "dfdx047-ai hung on tall markdown prepend (ListView refill loop)");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Tall prepend smoke test failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        const int prependCount = out.count(QStringLiteral("refill: prepend item"));
        const int removeFirstCount = out.count(QStringLiteral("refill: remove first"));
        QVERIFY2(prependCount < 10 && removeFirstCount == 0,
                 qPrintable(QStringLiteral("Detected ListView refill thrashing (prepend=%1, removeFirst=%2):\n%3")
                                .arg(prependCount).arg(removeFirstCount).arg(out.left(2000))));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign")),
                 qPrintable(QStringLiteral("QML warnings/errors:\n") + out));
    }

    // 9: Live streaming repetition loop guard (", Adie, Adie...") + historical tool context & repetition sanitization
    void testLiveRepetitionLoopGuardAndHistorySanitization()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_repetition_guard");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        QVector<QJsonObject> capturedBodies;
        QTcpServer srv;
        QList<QTcpSocket*> openSockets;
        int reqCount = 0;

        connect(&srv, &QTcpServer::newConnection, this, [&]() {
            while (QTcpSocket* sock = srv.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto handled = std::make_shared<bool>(false);
                connect(sock, &QTcpSocket::readyRead, this, [&, sock, buf, handled]() {
                    buf->append(sock->readAll());
                    if (*handled || !buf->contains("\r\n\r\n")) return;
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    int contentLen = 0;
                    for (const QByteArray& line : buf->left(hdrEnd).split('\n')) {
                        if (line.toLower().startsWith("content-length:")) {
                            contentLen = line.mid(15).trimmed().toInt();
                        }
                    }
                    if (buf->size() < hdrEnd + 4 + contentLen) return;
                    *handled = true;

                    const QByteArray bodyBytes = buf->mid(hdrEnd + 4, contentLen);
                    capturedBodies.append(QJsonDocument::fromJson(bodyBytes).object());
                    const int idx = reqCount++;

                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                    if (idx == 0) {
                        // Stream valid prefix followed by runaway ", Adie" repetition loop and keep socket open
                        openSockets.append(sock);
                        auto sendDelta = [sock](const QString& txt) {
                            QJsonObject delta{{QStringLiteral("content"), txt}};
                            QJsonObject c{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
                            QJsonObject r{{QStringLiteral("choices"), QJsonArray{c}}};
                            sock->write("data: " + QJsonDocument(r).toJson(QJsonDocument::Compact) + "\n\n");
                            sock->flush();
                        };
                        sendDelta(QStringLiteral("Analisando ROMs da NES em disco. "));
                        // Feed repetitive chunks gradually so the 45ms flush timer catches the loop live
                        auto stepCounter = std::make_shared<int>(0);
                        auto* t = new QTimer(sock);
                        t->setInterval(20);
                        connect(t, &QTimer::timeout, sock, [sock, sendDelta, stepCounter, t]() {
                            if (sock->state() != QAbstractSocket::ConnectedState || *stepCounter > 30) {
                                t->stop();
                                return;
                            }
                            ++(*stepCounter);
                            sendDelta(QStringLiteral(", Adie").repeated(12));
                        });
                        t->start();
                    } else {
                        sock->write(sseContentAndUsageFrames(QStringLiteral("Retomado corretamente sem loop."), 200, 20));
                        sock->flush();
                        sock->disconnectFromHost();
                    }
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(srv.serverPort());
        settings.setIsRemote(false);
        settings.setDefaultExecutionMode(QStringLiteral("agent"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&mem, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
        ctrl.newChat(0);
        ctrl.setCurrentExecutionMode(QStringLiteral("agent"));

        // Pre-populate a past historical assistant turn with tool calls + intermediate narration + final summary
        // AND a previously corrupted interrupted bubble with ", Adie" tail to verify history sanitization.
        {
            MessageRecord u0;
            u0.chatId = ctrl.currentChatId();
            u0.role = QStringLiteral("user");
            u0.content = QStringLiteral("Verifique a pasta Mega Drive.");
            u0.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(u0) > 0);

            MessageRecord a0;
            a0.chatId = ctrl.currentChatId();
            a0.role = QStringLiteral("assistant");
            a0.content = QStringLiteral("Vou listar a pasta...\n\nAgora vou rodar o script...\n\nMega Drive validada com sucesso (512 jogos).");
            a0.toolCallsJson = QStringLiteral("[{\"id\":\"call_1\",\"name\":\"run_shell\",\"arguments\":\"{\\\"command\\\":\\\"ls megadrive\\\"}\",\"status\":\"done\"}]");
            a0.segmentsJson = QStringLiteral("[{\"type\":\"text\",\"text\":\"Vou listar a pasta...\"},{\"type\":\"tool\",\"toolCallId\":\"call_1\"},{\"type\":\"text\",\"text\":\"Mega Drive validada com sucesso (512 jogos).\"}]");
            a0.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(a0) > 0);

            MessageRecord u1;
            u1.chatId = ctrl.currentChatId();
            u1.role = QStringLiteral("user");
            u1.content = QStringLiteral("Agora NES.");
            u1.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(u1) > 0);

            MessageRecord a1;
            a1.chatId = ctrl.currentChatId();
            a1.role = QStringLiteral("assistant");
            a1.content = QStringLiteral("Inicio NES valido. ") + QStringLiteral(", Adie").repeated(120);
            a1.status = QStringLiteral("interrupted");
            QVERIFY(db.insertMessage(a1) > 0);

            ctrl.selectChat(ctrl.currentChatId());
        }

        // Send message -> triggers request #0 (live repetition loop)
        ctrl.sendUserMessage(QStringLiteral("Continue a NES usando ferramentas reais."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating(), 5000);

        // Live loop guard MUST have auto-paused and trimmed the runaway ", Adie" tail!
        QVERIFY2(ctrl.agentPaused(), "Live repetition loop must trigger automatic pause");
        QVERIFY(ctrl.agentPauseCanContinue());
        QVERIFY(ctrl.agentPauseReason().contains(QStringLiteral("Loop de repetição")));

        const MessageRecord pausedRec = model.recordAt(model.rowCount() - 1);
        QVERIFY(pausedRec.content.contains(QStringLiteral("Analisando ROMs da NES")));
        QVERIFY2(pausedRec.content.count(QStringLiteral(", Adie")) < 5,
                 qPrintable(QStringLiteral("Repetitive tail was not trimmed: %1").arg(pausedRec.content)));

        // Inspect captured request #0 to verify historical tool summary & old ", Adie" sanitization
        QCOMPARE(capturedBodies.size(), 1);
        const QJsonArray sentMsgs = capturedBodies.at(0).value(QStringLiteral("messages")).toArray();
        bool sawToolSummary = false;
        bool leakedIntermediateNarration = false;
        bool leakedOldAdieLoop = false;
        for (const auto& mv : sentMsgs) {
            const QJsonObject mo = mv.toObject();
            if (mo.value(QStringLiteral("role")).toString() != QStringLiteral("assistant")) continue;
            const QString c = mo.value(QStringLiteral("content")).toString();
            if (c.contains(QStringLiteral("Ferramentas reais executadas neste turno")) && c.contains(QStringLiteral("run_shell"))) {
                sawToolSummary = true;
            }
            if (c.contains(QStringLiteral("Vou listar a pasta"))) {
                leakedIntermediateNarration = true;
            }
            if (c.count(QStringLiteral(", Adie")) >= 10) {
                leakedOldAdieLoop = true;
            }
        }
        QVERIFY2(sawToolSummary, "Historical multi-tool turn should summarize real tools executed");
        QVERIFY2(!leakedIntermediateNarration, "Historical multi-tool turn should prefer final answer over intermediate narrations");
        QVERIFY2(!leakedOldAdieLoop, "Old corrupted repetition tail must be stripped before sending history");
    }

    // 10: Message queue ("Mensagens em espera") FIFO auto-drain + edit/remove + Force Send interrupting active turn
    void testMessageQueueAutoDrainAndForceSend()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_msg_queue");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        QStringList receivedUserPrompts;
        QTcpServer srv;
        int reqCount = 0;

        connect(&srv, &QTcpServer::newConnection, this, [&]() {
            while (QTcpSocket* sock = srv.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto handled = std::make_shared<bool>(false);
                connect(sock, &QTcpSocket::readyRead, this, [&, sock, buf, handled]() {
                    buf->append(sock->readAll());
                    if (*handled || !buf->contains("\r\n\r\n")) return;
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    int contentLen = 0;
                    for (const QByteArray& line : buf->left(hdrEnd).split('\n')) {
                        if (line.toLower().startsWith("content-length:")) {
                            contentLen = line.mid(15).trimmed().toInt();
                        }
                    }
                    if (buf->size() < hdrEnd + 4 + contentLen) return;
                    *handled = true;

                    const QJsonObject body = QJsonDocument::fromJson(buf->mid(hdrEnd + 4, contentLen)).object();
                    if (!body.value(QStringLiteral("stream")).toBool(true)) {
                        const QByteArray resp = "{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Título Turno 1\"}}]}";
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                        sock->flush();
                        sock->disconnectFromHost();
                        return;
                    }
                    const QJsonArray msgs = body.value(QStringLiteral("messages")).toArray();
                    QString lastUser;
                    for (int i = msgs.size() - 1; i >= 0; --i) {
                        if (msgs.at(i).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("user")) {
                            lastUser = msgs.at(i).toObject().value(QStringLiteral("content")).toString();
                            break;
                        }
                    }
                    receivedUserPrompts.append(lastUser);
                    const int idx = reqCount++;

                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                    if (idx == 0) {
                        // Turn 1: finishes cleanly after 200ms so queued item #1 auto-drains
                        QTimer::singleShot(200, sock, [sock]() {
                            if (sock->state() != QAbstractSocket::ConnectedState) return;
                            sock->write(sseContentAndUsageFrames(QStringLiteral("Resposta do turno 1."), 100, 15));
                            sock->flush();
                            sock->disconnectFromHost();
                        });
                    } else if (idx == 1) {
                        // Turn 2 (auto-drained Msg A): streams partial token and hangs open so Force Send interrupts it
                        QJsonObject d{{QStringLiteral("content"), QStringLiteral("Parcial do turno 2...")}};
                        QJsonObject c{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), d}};
                        QJsonObject r{{QStringLiteral("choices"), QJsonArray{c}}};
                        sock->write("data: " + QJsonDocument(r).toJson(QJsonDocument::Compact) + "\n\n");
                        sock->flush();
                    } else {
                        // Turn 3 (Forced Msg B): responds immediately!
                        sock->write(sseContentAndUsageFrames(QStringLiteral("Resposta imediata da mensagem forçada!"), 120, 18));
                        sock->flush();
                        sock->disconnectFromHost();
                    }
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(srv.serverPort());
        settings.setIsRemote(false);
        settings.setDefaultExecutionMode(QStringLiteral("chat"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&mem, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);
        ctrl.newChat(0);

        // Start Turn 1 (takes 200ms)
        ctrl.sendUserMessage(QStringLiteral("Turno 1 inicial"));
        QVERIFY(ctrl.isGenerating());

        // Enqueue 3 messages while generating
        const qint64 q1 = ctrl.enqueueMessage(QStringLiteral("Mensagem em espera A"));
        const qint64 q2 = ctrl.enqueueMessage(QStringLiteral("Mensagem em espera B rascunho"));
        const qint64 q3 = ctrl.enqueueMessage(QStringLiteral("Mensagem descartada C"));
        QVERIFY(q1 > 0 && q2 > 0 && q3 > 0);
        QCOMPARE(ctrl.queuedMessageCount(), 3);

        // Edit q2 and remove q3
        ctrl.updateQueuedMessage(q2, QStringLiteral("Mensagem forçada B editada"));
        ctrl.removeQueuedMessage(q3);
        QCOMPARE(ctrl.queuedMessageCount(), 2);
        QCOMPARE(ctrl.queuedMessages().at(1).toMap().value(QStringLiteral("text")).toString(),
                 QStringLiteral("Mensagem forçada B editada"));

        // Wait for Turn 1 to finish and Msg A to auto-drain and stream its partial token
        QTRY_VERIFY_WITH_TIMEOUT(receivedUserPrompts.size() >= 2, 5000);
        QCOMPARE(receivedUserPrompts.at(0), QStringLiteral("Turno 1 inicial"));
        QCOMPARE(receivedUserPrompts.at(1), QStringLiteral("Mensagem em espera A"));
        QCOMPARE(ctrl.queuedMessageCount(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(model.recordAt(model.rowCount() - 1).content.contains(QStringLiteral("Parcial do turno 2")), 3000);

        // Now FORCE Msg B while Msg A is still generating -> must immediately interrupt Msg A (preserving partial text) and send Msg B!
        ctrl.forceSendQueuedMessage(q2);
        QCOMPARE(ctrl.queuedMessageCount(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && receivedUserPrompts.size() >= 3, 5000);

        QCOMPARE(receivedUserPrompts.at(2), QStringLiteral("Mensagem forçada B editada"));
        const auto dbMsgs = db.listMessages(ctrl.currentChatId());
        // Expect: U1, A1(done), U2(A), A2(interrupted with partial), U3(B), A3(done)
        QCOMPARE(dbMsgs.size(), 6);
        QCOMPARE(dbMsgs.at(3).status, QStringLiteral("interrupted"));
        QVERIFY(dbMsgs.at(3).content.contains(QStringLiteral("Parcial do turno 2")));
        QCOMPARE(dbMsgs.at(4).content, QStringLiteral("Mensagem forçada B editada"));
        QCOMPARE(dbMsgs.at(5).status, QStringLiteral("done"));
        QVERIFY(dbMsgs.at(5).content.contains(QStringLiteral("Resposta imediata da mensagem forçada")));
    }

    // 11: Real QML smoke test on a 66 KiB single-paragraph repetitive bubble (Chat #20 regression)
    void testGiant65kSingleParagraphBubbleSmokeTest()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/resp_giant_65k");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        {
            Database db;
            QVERIFY(db.open(work + QStringLiteral("/dfdx047.db")));
            ChatRecord chat;
            chat.title = QStringLiteral("Giant 65k Bubble Regression");
            const int64_t chatId = db.createChat(chat);
            QVERIFY(chatId > 0);

            MessageRecord u;
            u.chatId = chatId;
            u.role = QStringLiteral("user");
            u.content = QStringLiteral("Mega Drive validada no emulador.");
            u.status = QStringLiteral("done");
            QVERIFY(db.insertMessage(u) > 0);

            const QString giant = QStringLiteral("Inicio da resposta. ") + QStringLiteral(", Adie").repeated(11000);
            QJsonArray segs{
                QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                            {QStringLiteral("text"), giant}}
            };
            MessageRecord a;
            a.chatId = chatId;
            a.role = QStringLiteral("assistant");
            a.content = giant;
            a.segmentsJson = QString::fromUtf8(QJsonDocument(segs).toJson(QJsonDocument::Compact));
            a.status = QStringLiteral("interrupted");
            QVERIFY(db.insertMessage(a) > 0);
        }

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY2(QFileInfo::exists(binPath), "dfdx047-ai binary not found");

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-smoke-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(12000), "dfdx047-ai hung on 66 KiB single-paragraph bubble");
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Giant 65k smoke test failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign")),
                 qPrintable(QStringLiteral("QML warnings/errors:\n") + out));
    }
};

QTEST_MAIN(TestResponsivenessAndRecovery)
#include "test_responsiveness_and_recovery.moc"
