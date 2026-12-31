// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"

#include <QDir>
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
#include <memory>

using namespace dfdx;

namespace {

struct RecordedRequest {
    QString methodPath;
    QJsonObject body;
    int estimatedTokens = 0;
};

class FlexibleMockServer : public QObject {
    Q_OBJECT
public:
    struct Response {
        int httpStatus = 200;
        QByteArray contentType = "text/event-stream";
        QVector<QByteArray> chunks;
        int delayMs = 0;
        bool hangForever = false;
        bool closeImmediately = false;
    };

    using Handler = std::function<Response(const RecordedRequest& req)>;

    explicit FlexibleMockServer(Handler handler, QObject* parent = nullptr)
        : QObject(parent)
        , m_handler(std::move(handler))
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

                    const QByteArray firstLine = hdrs.left(hdrs.indexOf('\r'));
                    const QByteArray rawBody = buf->mid(hdrEnd + 4, contentLen);

                    RecordedRequest rec;
                    rec.methodPath = QString::fromUtf8(firstLine);
                    const QJsonDocument doc = QJsonDocument::fromJson(rawBody);
                    if (doc.isObject()) {
                        rec.body = doc.object();
                        rec.estimatedTokens = LlmClient::estimatePayloadTokens(
                            rec.body.value(QStringLiteral("messages")).toArray(),
                            rec.body.value(QStringLiteral("tools")).toArray());
                    }
                    m_requests.append(rec);

                    const Response resp = m_handler(rec);
                    if (resp.hangForever) {
                        return;
                    }
                    if (resp.closeImmediately) {
                        sock->abort();
                        return;
                    }

                    auto writeResp = [sock, resp]() {
                        if (!sock || sock->state() != QAbstractSocket::ConnectedState) return;
                        const QByteArray statusLine = QByteArray("HTTP/1.1 ")
                            + QByteArray::number(resp.httpStatus)
                            + (resp.httpStatus == 200 ? " OK\r\n" : " Error\r\n");
                        sock->write(statusLine);
                        sock->write("Content-Type: " + resp.contentType + "\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                        for (const QByteArray& c : resp.chunks) {
                            sock->write(c);
                        }
                        sock->flush();
                        sock->disconnectFromHost();
                    };

                    if (resp.delayMs > 0) {
                        QTimer::singleShot(resp.delayMs, sock, writeResp);
                    } else {
                        writeResp();
                    }
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
    }

    bool start() { return m_server.listen(QHostAddress::LocalHost, 0); }
    int port() const { return m_server.serverPort(); }
    const QVector<RecordedRequest>& requests() const { return m_requests; }
    void clearRequests() { m_requests.clear(); }

private:
    QTcpServer m_server;
    Handler m_handler;
    QVector<RecordedRequest> m_requests;
};

QByteArray sseToolCallAndUsage(const QString& callId,
                               const QString& name,
                               const QJsonObject& args,
                               int promptTok,
                               int compTok)
{
    const QString argsStr = QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact));
    QJsonObject fn{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), argsStr}};
    QJsonObject tc{{QStringLiteral("index"), 0},
                   {QStringLiteral("id"), callId},
                   {QStringLiteral("type"), QStringLiteral("function")},
                   {QStringLiteral("function"), fn}};
    QJsonObject delta{{QStringLiteral("tool_calls"), QJsonArray{tc}}};
    QJsonObject choice{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}, {QStringLiteral("finish_reason"), QStringLiteral("tool_calls")}};
    QJsonObject r1{{QStringLiteral("choices"), QJsonArray{choice}}};

    QJsonObject usage{{QStringLiteral("prompt_tokens"), promptTok},
                      {QStringLiteral("completion_tokens"), compTok},
                      {QStringLiteral("total_tokens"), promptTok + compTok}};
    QJsonObject r2{{QStringLiteral("choices"), QJsonArray{}}, {QStringLiteral("usage"), usage}};

    return "data: " + QJsonDocument(r1).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(r2).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: [DONE]\n\n";
}

QByteArray sseTextAndUsage(const QString& text, int promptTok, int compTok)
{
    QJsonObject delta{{QStringLiteral("content"), text}};
    QJsonObject c1{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), delta}};
    QJsonObject r1{{QStringLiteral("choices"), QJsonArray{c1}}};

    QJsonObject c2{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{}}, {QStringLiteral("finish_reason"), QStringLiteral("stop")}};
    QJsonObject r2{{QStringLiteral("choices"), QJsonArray{c2}}};

    QJsonObject usage{{QStringLiteral("prompt_tokens"), promptTok},
                      {QStringLiteral("completion_tokens"), compTok},
                      {QStringLiteral("total_tokens"), promptTok + compTok}};
    QJsonObject r3{{QStringLiteral("choices"), QJsonArray{}}, {QStringLiteral("usage"), usage}};

    return "data: " + QJsonDocument(r1).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(r2).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(r3).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: [DONE]\n\n";
}

bool isCompactionSummaryRequest(const RecordedRequest& req)
{
    if (!req.methodPath.contains(QStringLiteral("/v1/chat/completions"))) return false;
    const QJsonArray msgs = req.body.value(QStringLiteral("messages")).toArray();
    if (msgs.isEmpty()) return false;
    const QString lastContent = msgs.last().toObject().value(QStringLiteral("content")).toString();
    return lastContent.contains(QStringLiteral("[SOLICITAÇÃO INTERNA DE COMPACTAÇÃO DE CONTEXTO]"))
        || lastContent.contains(QStringLiteral("Resumo Estruturado de Continuidade"));
}

void verifyToolPairsIntact(const QJsonArray& messages)
{
    QSet<QString> openCallIds;
    for (int i = 0; i < messages.size(); ++i) {
        const QJsonObject obj = messages.at(i).toObject();
        const QString role = obj.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("assistant")) {
            QVERIFY2(openCallIds.isEmpty(), "Previous assistant tool_calls were not followed by matching tool results");
            const QJsonArray tcs = obj.value(QStringLiteral("tool_calls")).toArray();
            for (const auto& tc : tcs) {
                openCallIds.insert(tc.toObject().value(QStringLiteral("id")).toString());
            }
        } else if (role == QStringLiteral("tool")) {
            const QString id = obj.value(QStringLiteral("tool_call_id")).toString();
            QVERIFY2(openCallIds.contains(id),
                     qPrintable(QStringLiteral("Orphan tool result with tool_call_id=%1 at msg index %2").arg(id).arg(i)));
            openCallIds.remove(id);
        } else {
            QVERIFY2(openCallIds.isEmpty(), "Non-tool message appeared before all tool_calls got results");
        }
    }
    QVERIFY2(openCallIds.isEmpty(), "Trailing assistant tool_calls without tool results");
}

} // namespace

class TestContextAutoCompact : public QObject {
    Q_OBJECT

private slots:
    // 1. Anti-accumulation of prompt_tokens across 6 consecutive agent steps
    void testAntiAccumulationSixAgentSteps()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_anti_accum");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QVector<int> stepPrompts = {40000, 55000, 70000, 85000, 100000, 115000};
        const QVector<int> stepComps   = {500,   600,   700,   800,   900,    1000};
        int stepIdx = 0;

        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (!req.body.value(QStringLiteral("stream")).toBool(true)) {
                return {200, "application/json", {"{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Passos do Agente\"}}]}"}};
            }
            const int i = stepIdx++;
            if (i < 5) {
                return {200, "text/event-stream", {
                    sseToolCallAndUsage(QStringLiteral("step_call_%1").arg(i + 1),
                                        QStringLiteral("run_shell"),
                                        QJsonObject{{QStringLiteral("command"), QStringLiteral("printf 'step=%1\\n'").arg(i + 1)}},
                                        stepPrompts[i],
                                        stepComps[i])
                }};
            }
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Todos os 6 passos concluídos com sucesso."),
                                stepPrompts[5],
                                stepComps[5])
            }};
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

        int peakTokensSeen = 0;
        connect(&ctrl, &AppController::contextUsageChanged, this, [&]() {
            peakTokensSeen = qMax(peakTokensSeen, ctrl.usedContextTokens());
        });

        ctrl.sendUserMessage(QStringLiteral("Execute 6 passos sequenciais de verificação."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && stepIdx == 6, 15000);

        // Exact replacement: 115000 + 1000 = 116000 (NEVER cumulative 465k!)
        QCOMPARE(ctrl.lastPromptTokens(), 115000);
        QCOMPARE(ctrl.lastCompletionTokens(), 1000);
        QCOMPARE(ctrl.usedContextTokens(), 116000);
        QVERIFY(ctrl.contextUsageIsExact());
        QVERIFY2(peakTokensSeen < 130000,
                 qPrintable(QStringLiteral("usedContextTokens inflated during 6 steps: peak=%1").arg(peakTokensSeen)));

        const auto chatOpt = db.getChat(ctrl.currentChatId());
        QVERIFY(chatOpt.has_value());
        QCOMPARE(chatOpt->contextTokensUsed, 116000);
        QCOMPARE(chatOpt->lastPromptTokens, 115000);
        QCOMPARE(chatOpt->lastCompletionTokens, 1000);
    }

    // 2. Auto-compact at ~230k (88% of 262144) on user send + memory isolation (Project vs Global vs Off) + /v1/trim
    void testAutoCompactAt230kPreSendAndMemoryScopes()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_autocompact_presend");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int summaryCalls = 0;
        int trimCalls = 0;
        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                ++trimCalls;
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                ++summaryCalls;
                // Verify KV-safe summary call options: reasoning_effort="none", max_tokens=1536, temp=0.2, NO tools, same system prefix
                const QJsonArray msgs = req.body.value(QStringLiteral("messages")).toArray();
                const QString sysContent = !msgs.isEmpty() ? msgs.at(0).toObject().value(QStringLiteral("content")).toString() : QString();
                if (req.body.value(QStringLiteral("reasoning_effort")).toString() != QStringLiteral("none")
                    || req.body.value(QStringLiteral("max_tokens")).toInt() != 1536
                    || qAbs(req.body.value(QStringLiteral("temperature")).toDouble() - 0.2) > 0.01
                    || req.body.contains(QStringLiteral("tools"))
                    || !sysContent.contains(QStringLiteral("DFDX047"))) {
                    return {400, "application/json", {"{\"error\":\"invalid summary options\"}"}};
                }
                const QString summaryText = QStringLiteral(
                    "1. **Objetivo original do usuário**\n- Refatorar módulo de renderização Vulkan.\n"
                    "2. **O que já foi concluído e validado**\n- Etapas 1 a 4 concluídas.\n"
                    "3. **Arquivos lidos/alterados e comandos relevantes**\n- src/renderer.cpp\n"
                    "4. **Decisões técnicas, descobertas e problemas encontrados**\n- Uso de buffer ring validado.\n"
                    "5. **Estado atual exato e próximo passo imediato**\n- Finalizar validação de shaders.");
                return {200, "text/event-stream", {sseTextAndUsage(summaryText, 3000, 120)}};
            }
            return {200, "text/event-stream", {sseTextAndUsage(QStringLiteral("Continuando a partir do checkpoint."), 4500, 80)}};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(server.port());
        settings.setIsRemote(false);

        // Verify defaults & automatic threshold scaling
        QVERIFY(settings.autoCompactEnabled());
        QCOMPARE(settings.autoCompactThresholdPercent(), 88);
        QCOMPARE(settings.autoCompactFixedTokens(), 0);
        QVERIFY(settings.autoCompactSaveToMemory());
        QCOMPARE(settings.autoCompactKeepRecentMessages(), 4);

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        LlmClient llm(&settings);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&mem, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);

        // Verify exact trigger formula: 88% of 262144 == 230686
        QCOMPARE(ctrl.currentContextLimit(), 262144);
        QCOMPARE(ctrl.compactTriggerTokens(), 230686);
        QCOMPARE(ctrl.hardContextLimit(), 262144 - 16384);

        ctrl.setCurrentContextLimit(131072);
        QCOMPARE(ctrl.compactTriggerTokens(), qMin(static_cast<int>((131072LL * 88) / 100), ctrl.hardContextLimit()));
        ctrl.setCurrentContextLimit(65536);
        QCOMPARE(ctrl.compactTriggerTokens(), qMin(static_cast<int>((65536LL * 88) / 100), ctrl.hardContextLimit()));
        ctrl.setCurrentContextLimit(262144);

        // Fixed override respects effectiveContextLimit - 16384 cap
        settings.setAutoCompactFixedTokens(245760);
        ctrl.setCurrentContextLimit(65536);
        QCOMPARE(ctrl.compactTriggerTokens(), 65536 - 16384);
        settings.setAutoCompactFixedTokens(0);
        ctrl.setCurrentContextLimit(262144);

        // --- Case A: Project Isolated chat crossing 230,686 tokens ---
        const qint64 projId = ctrl.createProject(
            QStringLiteral("Projeto Vulkan"),
            QStringLiteral("Teste"),
            work,
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("read_free"));
        QVERIFY(projId > 0);
        ctrl.newChat(projId);
        const qint64 projChatId = ctrl.currentChatId();
        ctrl.renameChat(projChatId, QStringLiteral("Refatoracao Vulkan"));

        // Seed 6 historical messages with last assistant calibrated at 230,700 tokens (> 230,686)
        for (int i = 0; i < 6; ++i) {
            MessageRecord m;
            m.chatId = projChatId;
            m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
            m.content = QStringLiteral("Histórico turno #%1 com detalhes importantes da tarefa.").arg(i + 1);
            if (i == 5) {
                m.promptTokens = 229500;
                m.completionTokens = 1200; // total = 230,700
            }
            db.insertMessage(m);
        }
        ctrl.selectChat(projChatId);
        QCOMPARE(ctrl.usedContextTokens(), 230700);

        server.clearRequests();
        summaryCalls = 0;
        trimCalls = 0;
        ctrl.sendUserMessage(QStringLiteral("Prossiga para a validação final dos shaders."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting(), 10000);

        QCOMPARE(summaryCalls, 1);
        QVERIFY(trimCalls >= 1);
        QVERIFY(ctrl.compactionCount() == 1);
        QVERIFY(ctrl.compactedBeforeMessageId() > 0);

        // Check that outgoing chat completion request came AFTER summary and has reduced payload with anchor
        bool sawSummaryFirst = false;
        bool sawCompactedChatCall = false;
        for (const auto& r : server.requests()) {
            if (isCompactionSummaryRequest(r)) {
                QVERIFY(!sawCompactedChatCall);
                sawSummaryFirst = true;
            } else if (r.methodPath.contains(QStringLiteral("/v1/chat/completions"))) {
                QVERIFY(sawSummaryFirst);
                sawCompactedChatCall = true;
                QVERIFY2(r.estimatedTokens < 30000,
                         qPrintable(QStringLiteral("Compacted payload still too large: %1").arg(r.estimatedTokens)));
                const QJsonArray msgs = r.body.value(QStringLiteral("messages")).toArray();
                bool hasAnchor = false;
                for (const auto& mv : msgs) {
                    if (mv.toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("Resumo de Continuidade"))) {
                        hasAnchor = true;
                        break;
                    }
                }
                QVERIFY2(hasAnchor, "Compaction summary anchor missing from outgoing payload");
            }
        }
        QVERIFY(sawSummaryFirst && sawCompactedChatCall);

        // Memory saved STRICTLY to Project scope, ZERO leakage to Global
        const auto projMems = db.listMemories(QStringLiteral("project"), projId);
        const auto globalMems = db.listMemories(QStringLiteral("global"), std::nullopt);
        QCOMPARE(projMems.size(), 1);
        QVERIFY(projMems.first().title.contains(QStringLiteral("[Checkpoint de Sessão")));
        QVERIFY(projMems.first().content.contains(QStringLiteral("Refatorar módulo de renderização Vulkan")));
        QCOMPARE(globalMems.size(), 0);

        // Old messages preserved intact in SQLite + compaction divider present
        const auto allProjMsgs = db.listMessages(projChatId);
        QVERIFY(allProjMsgs.size() >= 9); // 6 old + 1 user + 1 compaction divider + 1 assistant
        bool foundOldMsg1 = false;
        bool foundDivider = false;
        for (const auto& m : allProjMsgs) {
            if (m.content.contains(QStringLiteral("Histórico turno #1"))) foundOldMsg1 = true;
            if (m.role == QStringLiteral("compaction")) foundDivider = true;
        }
        QVERIFY(foundOldMsg1);
        QVERIFY(foundDivider);

        // Second compaction updates the same checkpoint (no duplicate memory entries)
        ctrl.compactContextNow();
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isCompacting(), 10000);
        QCOMPARE(db.listMemories(QStringLiteral("project"), projId).size(), 1);

        // --- Case B: Standalone chat with Global memory ---
        ctrl.selectProject(0);
        ctrl.newChat(0);
        const qint64 globalChatId = ctrl.currentChatId();
        ctrl.renameChat(globalChatId, QStringLiteral("Chat Global"));
        ctrl.setCurrentMemoryMode(QStringLiteral("global_only"));
        {
            MessageRecord m1;
            m1.chatId = globalChatId;
            m1.role = QStringLiteral("user");
            m1.content = QStringLiteral("Conversa avulsa importante.");
            db.insertMessage(m1);
            MessageRecord m2;
            m2.chatId = globalChatId;
            m2.role = QStringLiteral("assistant");
            m2.content = QStringLiteral("Resposta detalhada.");
            m2.promptTokens = 230000;
            m2.completionTokens = 1000;
            db.insertMessage(m2);
        }
        ctrl.selectChat(globalChatId);
        ctrl.sendUserMessage(QStringLiteral("Continue."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting(), 10000);
        QCOMPARE(db.listMemories(QStringLiteral("global"), std::nullopt).size(), 1);
        QCOMPARE(db.listMemories(QStringLiteral("project"), projId).size(), 1);

        // --- Case C: MemoryMode::Off -> STRICT ZERO leakage to global or project ---
        ctrl.newChat(projId);
        const qint64 offChatId = ctrl.currentChatId();
        ctrl.setCurrentMemoryMode(QStringLiteral("off"));
        {
            MessageRecord m1;
            m1.chatId = offChatId;
            m1.role = QStringLiteral("user");
            m1.content = QStringLiteral("Dados sigilosos sem memória.");
            db.insertMessage(m1);
            MessageRecord m2;
            m2.chatId = offChatId;
            m2.role = QStringLiteral("assistant");
            m2.content = QStringLiteral("Processado.");
            m2.promptTokens = 231000;
            m2.completionTokens = 500;
            db.insertMessage(m2);
        }
        ctrl.selectChat(offChatId);
        ctrl.sendUserMessage(QStringLiteral("Prossiga sem salvar em memória."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting(), 10000);
        // Counts remain strictly 1 global (from Case B) and 1 project (from Case A)
        QCOMPARE(db.listMemories(QStringLiteral("global"), std::nullopt).size(), 1);
        QCOMPARE(db.listMemories(QStringLiteral("project"), projId).size(), 1);
        QVERIFY(!ctrl.compactionSummary().isEmpty());
    }

    // 3. Mid-turn Auto-Compact inside AgentRunner loop + auto-resume + intact tool_call/tool_result pairs
    void testAutoCompactMidAgentLoopAndAtomicToolPairs()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_mid_agent");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int chatSteps = 0;
        int summaryCalls = 0;
        int trimCalls = 0;

        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                ++trimCalls;
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                ++summaryCalls;
                return {200, "text/event-stream", {
                    sseTextAndUsage(QStringLiteral(
                        "1. **Objetivo original do usuário**\n- Inspecionar ambiente.\n"
                        "2. **O que já foi concluído e validado**\n- Passos 1 e 2 executados.\n"
                        "3. **Arquivos lidos/alterados e comandos relevantes**\n- run_shell step 1 e 2\n"
                        "4. **Decisões técnicas, descobertas e problemas encontrados**\n- Ambiente pronto.\n"
                        "5. **Estado atual exato e próximo passo imediato**\n- Emitir relatório final."), 2000, 100)
                }};
            }
            const int step = chatSteps++;
            if (step == 0) {
                return {200, "text/event-stream", {
                    sseToolCallAndUsage(QStringLiteral("mid_call_1"),
                                        QStringLiteral("run_shell"),
                                        QJsonObject{{QStringLiteral("command"), QStringLiteral("printf 'alpha_ok\\n'")}},
                                        180000,
                                        1200)
                }};
            }
            if (step == 1) {
                // Crosses 230,686 threshold right in the middle of the agent loop!
                return {200, "text/event-stream", {
                    sseToolCallAndUsage(QStringLiteral("mid_call_2"),
                                        QStringLiteral("run_shell"),
                                        QJsonObject{{QStringLiteral("command"), QStringLiteral("printf 'beta_ok\\n'")}},
                                        230500,
                                        1500)
                }};
            }
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Relatório final após compactação automática no meio do loop."), 6500, 120)
            }};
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

        ctrl.sendUserMessage(QStringLiteral("Inspecione o ambiente em múltiplos passos."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatSteps == 3, 15000);

        QCOMPARE(summaryCalls, 1);
        QVERIFY(trimCalls >= 1);
        QCOMPARE(ctrl.compactionCount(), 1);
        QCOMPARE(ctrl.usedContextTokens(), 6620); // dropped from 232k -> 6.6k!

        // Validate EVERY outgoing /v1/chat/completions request had valid, un-split tool pairs
        int normalReqs = 0;
        for (const auto& r : server.requests()) {
            if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions")) || isCompactionSummaryRequest(r)) continue;
            ++normalReqs;
            const QJsonArray msgs = r.body.value(QStringLiteral("messages")).toArray();
            verifyToolPairsIntact(msgs);
            if (normalReqs == 3) {
                // Step 3 (post-compaction resumed automatically) MUST include compaction anchor & stay compact
                QVERIFY(r.estimatedTokens < 30000);
                bool hasAnchor = false;
                for (const auto& mv : msgs) {
                    if (mv.toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("Resumo de Continuidade"))) {
                        hasAnchor = true;
                    }
                }
                QVERIFY(hasAnchor);
            }
        }
        QCOMPARE(normalReqs, 3);

        // Verify chronological DB structure: user -> assistant(steps 1-2) -> compaction divider -> assistant(final resumed)
        const auto msgs = db.listMessages(ctrl.currentChatId());
        QCOMPARE(msgs.size(), 4);
        QCOMPARE(msgs[0].role, QStringLiteral("user"));
        QCOMPARE(msgs[1].role, QStringLiteral("assistant"));
        QCOMPARE(msgs[2].role, QStringLiteral("compaction"));
        QCOMPARE(msgs[3].role, QStringLiteral("assistant"));
        QVERIFY(msgs[3].content.contains(QStringLiteral("Relatório final")));
    }

    // 4. Forced deterministic fallback on summary timeout/failure + abrupt 300k jump + LlmClient hard ceiling
    void testForcedFallbackTimeoutAnd300kJumpHardCeiling()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_forced_fallback");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        bool hangSummary = true;
        int chatReqCount = 0;
        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (!req.body.value(QStringLiteral("stream")).toBool(true)) {
                return {200, "application/json", {"{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Teste Fallback Compactação\"}}]}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                if (hangSummary) {
                    return {200, "text/event-stream", {}, 0, /*hangForever=*/true};
                }
                return {500, "application/json", {"{\"error\":\"server overloaded\"}"}};
            }
            ++chatReqCount;
            return {200, "text/event-stream", {sseTextAndUsage(QStringLiteral("Resposta segura após fallback."), 8000, 100)}};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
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
        ctrl.setCompactionSummaryTimeoutMs(350);

        // Subcase A: Summary call times out -> Camada 3 deterministic fallback saves us cleanly
        ctrl.newChat(0);
        const qint64 chatA = ctrl.currentChatId();
        for (int i = 0; i < 6; ++i) {
            MessageRecord m;
            m.chatId = chatA;
            m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
            m.content = QStringLiteral("Turno antigo %1: trabalho no módulo C++.").arg(i + 1);
            if (i == 5) {
                m.promptTokens = 232000;
                m.completionTokens = 1000;
            }
            db.insertMessage(m);
        }
        ctrl.selectChat(chatA);

        bool sawForcedFlag = false;
        connect(&ctrl, &AppController::contextCompacted, this, [&](int, int, bool, bool forced) {
            sawForcedFlag = forced;
        });

        ctrl.sendUserMessage(QStringLiteral("Continue mesmo com timeout de resumo."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqCount == 1, 10000);
        QVERIFY(sawForcedFlag);
        QVERIFY(ctrl.lastError().isEmpty());
        QVERIFY(ctrl.compactionSummary().contains(QStringLiteral("Objetivo original")));

        // Subcase B: Abrupt jump straight to ~300k tokens (single giant user prompt) -> immediate Camada 3 hard ceiling
        ctrl.newChat(0);
        server.clearRequests();
        chatReqCount = 0;
        sawForcedFlag = false;

        // ~1,180,000 chars ~= ~310,000 tokens (> 262,144!)
        const QString giantText = QStringLiteral("Bloco gigante de log e codigo fonte para testar trava rigida de 300k tokens. ").repeated(15000);
        QVERIFY(LlmClient::approxTokensForChars(giantText.size()) > 290000);

        ctrl.sendUserMessage(giantText);
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqCount == 1, 10000);

        QVERIFY(sawForcedFlag);
        QVERIFY(ctrl.lastError().isEmpty());
        for (const auto& r : server.requests()) {
            if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions"))) continue;
            QVERIFY2(!isCompactionSummaryRequest(r), "Summary LLM call should be skipped when abrupt jump exceeds hardLimit");
            QVERIFY2(r.estimatedTokens < 262144,
                     qPrintable(QStringLiteral("Hard ceiling violated! Sent %1 tokens >= 262144").arg(r.estimatedTokens)));
            QVERIFY2(r.estimatedTokens <= static_cast<int>(ctrl.hardContextLimit() * 0.75) + 512,
                     qPrintable(QStringLiteral("Expected payload <= 75%% hardLimit, got %1").arg(r.estimatedTokens)));
        }

        // Subcase C: Direct LlmClient::enforceContextCeiling preserves tool_call/tool_result pairs & enforces ceiling
        QJsonArray oversized;
        oversized.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                                     {QStringLiteral("content"), QStringLiteral("Sistema")}});
        oversized.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                     {QStringLiteral("content"), QStringLiteral("Tarefa longa")}});
        const QString bigOut = QStringLiteral("linha_de_log_muito_longa_com_dados_de_compilacao\n").repeated(600);
        for (int s = 0; s < 12; ++s) {
            const QString cid = QStringLiteral("tc_%1").arg(s);
            QJsonObject fn{{QStringLiteral("name"), QStringLiteral("run_shell")},
                           {QStringLiteral("arguments"), QStringLiteral("{\"command\":\"make\"}")}};
            QJsonObject tc{{QStringLiteral("id"), cid},
                           {QStringLiteral("type"), QStringLiteral("function")},
                           {QStringLiteral("function"), fn}};
            oversized.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                                         {QStringLiteral("content"), QStringLiteral("Executando passo %1").arg(s)},
                                         {QStringLiteral("tool_calls"), QJsonArray{tc}}});
            oversized.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("tool")},
                                         {QStringLiteral("tool_call_id"), cid},
                                         {QStringLiteral("name"), QStringLiteral("run_shell")},
                                         {QStringLiteral("content"), bigOut}});
        }
        QVERIFY(LlmClient::estimatePayloadTokens(oversized) > 32768);
        const QJsonArray safe = LlmClient::enforceContextCeiling(oversized, {}, 16384);
        QVERIFY(LlmClient::estimatePayloadTokens(safe) <= 16384);
        verifyToolPairsIntact(safe);
    }

    // 5. Persistence across Database close & reopen
    void testPersistenceAfterDatabaseRestart()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_persist_restart");
        QDir(work).removeRecursively();
        QDir().mkpath(work);
        const QString dataDir = work + QStringLiteral("/data");

        FlexibleMockServer server([](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Resumo persistido com sucesso para reinício."), 1500, 60)
            }};
        });
        QVERIFY(server.start());

        qint64 savedChatId = 0;
        int64_t savedCutoffId = 0;
        int reducedTokens = 0;
        {
            auto platform = PlatformBridge::create();
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), dataDir);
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
            savedChatId = ctrl.currentChatId();
            const QString filler = QStringLiteral("Conteúdo histórico extenso para validar persistência pós-compactação. ").repeated(400);
            for (int i = 0; i < 10; ++i) {
                MessageRecord m;
                m.chatId = savedChatId;
                m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
                m.content = QStringLiteral("Msg %1: ").arg(i + 1) + filler;
                db.insertMessage(m);
            }
            ctrl.selectChat(savedChatId);
            const int beforeTok = ctrl.usedContextTokens();
            QVERIFY(beforeTok > 25000);

            ctrl.compactContextNow();
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isCompacting() && ctrl.compactionCount() == 1, 10000);

            savedCutoffId = ctrl.compactedBeforeMessageId();
            reducedTokens = ctrl.usedContextTokens();
            QVERIFY(savedCutoffId > 0);
            QVERIFY(reducedTokens < beforeTok / 2);
        }

        // Reopen fresh Database & AppController from disk
        {
            auto platform = PlatformBridge::create();
            AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), dataDir);
            Database db;
            QVERIFY(db.open(settings.databasePath()));
            LlmClient llm(&settings);
            MessageModel model;
            MemoryManager mem(&settings, &db);
            WebTools web(&settings);
            AgentRunner agent(&mem, &web);
            AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &agent);

            ctrl.selectChat(savedChatId);
            QCOMPARE(ctrl.compactedBeforeMessageId(), savedCutoffId);
            QCOMPARE(ctrl.compactionCount(), 1);
            QVERIFY(ctrl.compactionSummary().contains(QStringLiteral("Resumo persistido com sucesso")));
            // Counter remains reduced after restart
            QVERIFY2(qAbs(ctrl.usedContextTokens() - reducedTokens) < 500,
                     qPrintable(QStringLiteral("Post-restart tokens drifted: expected ~%1 got %2")
                                    .arg(reducedTokens).arg(ctrl.usedContextTokens())));
            // All 10 old messages + 1 compaction divider still visible in model
            QCOMPARE(model.rowCount(), 11);
            QCOMPARE(model.recordAt(10).role, QStringLiteral("compaction"));
        }
    }

    // 6. Real QML UI E2E: SettingsView controls + Context popover "Compactar agora" + compaction divider card + 0 QML warnings
    void testManualButtonAndUiE2EZeroWarnings()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_ui_e2e");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        const QString binPath = QStringLiteral(CMAKE_BINARY_DIR_PATH) + QStringLiteral("/dfdx047-ai");
        QVERIFY2(QFileInfo::exists(binPath), "dfdx047-ai binary not found");

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(binPath, {QStringLiteral("--ui-compaction-test"), QStringLiteral("--data-dir"), work});
        QVERIFY2(proc.waitForFinished(20000), "dfdx047-ai --ui-compaction-test timed out");

        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        QVERIFY2(proc.exitCode() == 0,
                 qPrintable(QStringLiteral("Compaction UI E2E failed (exit %1):\n%2").arg(proc.exitCode()).arg(out)));
        QVERIFY2(out.contains(QStringLiteral("COMPACTION_E2E_OK")),
                 qPrintable(QStringLiteral("Missing COMPACTION_E2E_OK:\n") + out));
        QVERIFY2(!out.contains(QStringLiteral("ReferenceError"))
                     && !out.contains(QStringLiteral("TypeError"))
                     && !out.contains(QStringLiteral("Unable to assign"))
                     && !out.contains(QStringLiteral("QML "))
                     && !out.contains(QStringLiteral("qrc:/qt/qml/")),
                 qPrintable(QStringLiteral("QML warnings/errors detected:\n") + out));
    }

    // Scenario 1: User message crossing 230k (234k / 256k) with summary OK:
    // KV cache prefix preserved, pending user message excluded from cutoff & preserved intact,
    // 2nd /v1/chat/completions auto-dispatched without stopping or flickering isGenerating, bar drops < 30k.
    void testScenario1UserMessageAt234kKvCacheReuseAndAutoResume()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_sc1_234k_ok");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int summaryReqs = 0;
        int chatReqs = 0;
        int trimReqs = 0;
        const QString expectedPendingUserText = QStringLiteral("Agora finalize a compilacao e rode o teste final.");

        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                ++trimReqs;
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                ++summaryReqs;
                const QString summaryText = QStringLiteral(
                    "1. **Objetivo original do usuário**\n- Corrigir motor de física C++.\n"
                    "2. **O que já foi concluído e validado**\n- Etapas 1..3 validadas com sucesso.\n"
                    "3. **Arquivos lidos/alterados e comandos relevantes**\n- src/physics/solver.cpp\n"
                    "4. **Decisões técnicas, descobertas e problemas encontrados**\n- Solver estabilizado.\n"
                    "5. **Estado atual exato e próximo passo imediato**\n- Compilar e executar teste final.");
                return {200, "text/event-stream", {sseTextAndUsage(summaryText, 4000, 140)}, /*delayMs=*/60};
            }
            ++chatReqs;
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Compilação e teste final concluídos sem erros após compactação."), 5200, 90)
            }};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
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
        const qint64 chatId = ctrl.currentChatId();
        ctrl.renameChat(chatId, QStringLiteral("Sessão 234k"));

        // Seed large historical messages and calibrate last assistant at 234,000 tokens
        const QString bigOldChunk = QStringLiteral("Historico antigo extenso de depuracao do solver C++. ").repeated(1800);
        int64_t lastOldMsgId = 0;
        for (int i = 0; i < 4; ++i) {
            MessageRecord m;
            m.chatId = chatId;
            m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
            m.content = QStringLiteral("PRE_CUTOFF_MSG_%1: ").arg(i + 1) + bigOldChunk;
            if (i == 3) {
                m.promptTokens = 232000;
                m.completionTokens = 2000; // total = 234,000
            }
            lastOldMsgId = db.insertMessage(m);
        }
        ctrl.selectChat(chatId);
        QCOMPARE(ctrl.usedContextTokens(), 234000);

        const QString expectedSysPrompt = ctrl.buildSystemPrompt();

        // Track isGenerating transitions: must stay continuously TRUE from trigger until final assistant completion (zero flicker!)
        int generatingFalseTransitions = 0;
        bool sawCompactingStatus = false;
        connect(&ctrl, &AppController::compactionStateChanged, this, [&]() {
            if (ctrl.isCompacting() && ctrl.compactionStatusText().contains(QStringLiteral("Compactando contexto"))) {
                sawCompactingStatus = true;
            }
        });
        connect(&ctrl, &AppController::generatingChanged, this, [&]() {
            if (!ctrl.isGenerating()) {
                ++generatingFalseTransitions;
            }
        });

        ctrl.sendUserMessage(expectedPendingUserText);
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqs == 1, 10000);

        QCOMPARE(summaryReqs, 1);
        QCOMPARE(chatReqs, 1);
        QVERIFY(trimReqs >= 1);
        QVERIFY(sawCompactingStatus);
        QCOMPARE(generatingFalseTransitions, 1); // Only turned false ONCE at the very end!
        QVERIFY(ctrl.lastError().isEmpty());

        // Inspect all requests in exact chronological order
        RecordedRequest sumReq;
        RecordedRequest mainReq;
        bool foundSum = false;
        bool foundMain = false;
        for (const auto& r : server.requests()) {
            if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions"))) continue;
            if (isCompactionSummaryRequest(r)) {
                QVERIFY2(!foundMain, "Summary request must happen BEFORE the resumed chat completion");
                sumReq = r;
                foundSum = true;
            } else {
                QVERIFY2(foundSum, "Main chat completion must happen AFTER summary");
                mainReq = r;
                foundMain = true;
            }
        }
        QVERIFY(foundSum && foundMain);

        // (a) Verify KV cache prefix preservation on summary request:
        // messages[0] MUST be identical to normal system prompt, historical messages preserved in order,
        // pending user message MUST NOT appear in summary request, no tools, max_tokens=1536, temp=0.2
        const QJsonArray sumMsgs = sumReq.body.value(QStringLiteral("messages")).toArray();
        QVERIFY(sumMsgs.size() >= 6); // system + 4 historical + 1 short summary request
        QCOMPARE(sumMsgs.at(0).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("system"));
        QCOMPARE(sumMsgs.at(0).toObject().value(QStringLiteral("content")).toString(), expectedSysPrompt);
        QVERIFY(sumMsgs.at(1).toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("PRE_CUTOFF_MSG_1")));
        QVERIFY(sumMsgs.at(4).toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("PRE_CUTOFF_MSG_4")));
        for (const auto& mv : sumMsgs) {
            QVERIFY2(!mv.toObject().value(QStringLiteral("content")).toString().contains(expectedPendingUserText),
                     "Pending user message must NOT be part of the cached prefix sent to summary!");
        }
        QVERIFY(!sumReq.body.contains(QStringLiteral("tools")));
        QCOMPARE(sumReq.body.value(QStringLiteral("max_tokens")).toInt(), 1536);

        // (b) Verify summary saved to memory AND cutoff strictly BEFORE the pending user message
        const auto allMsgs = db.listMessages(chatId);
        int64_t pendingUserMsgId = 0;
        QString finalAssistantContent;
        QString finalAssistantStatus;
        for (const auto& m : allMsgs) {
            if (m.role == QStringLiteral("user") && m.content == expectedPendingUserText) {
                pendingUserMsgId = m.id;
            }
            if (m.role == QStringLiteral("assistant") && m.content.contains(QStringLiteral("Compilação e teste final"))) {
                finalAssistantContent = m.content;
                finalAssistantStatus = m.status;
            }
        }
        QVERIFY(pendingUserMsgId > lastOldMsgId);
        QVERIFY(ctrl.compactedBeforeMessageId() > 0);
        QVERIFY2(ctrl.compactedBeforeMessageId() < pendingUserMsgId,
                 qPrintable(QStringLiteral("Cutoff %1 swallowed pendingUserMsgId %2")
                                .arg(ctrl.compactedBeforeMessageId()).arg(pendingUserMsgId)));
        const auto globalMems = db.listMemories(QStringLiteral("global"), std::nullopt);
        QCOMPARE(globalMems.size(), 1);
        QVERIFY(globalMems.first().content.contains(QStringLiteral("Corrigir motor de física C++")));

        // (c) Verify 2nd /v1/chat/completions payload has continuity summary + pending user message intact + < 30k tokens
        const QJsonArray mainMsgs = mainReq.body.value(QStringLiteral("messages")).toArray();
        bool mainHasSummary = false;
        bool mainHasPendingUser = false;
        for (const auto& mv : mainMsgs) {
            const QString c = mv.toObject().value(QStringLiteral("content")).toString();
            if (c.contains(QStringLiteral("Resumo de Continuidade")) && c.contains(QStringLiteral("Corrigir motor de física C++"))) {
                mainHasSummary = true;
            }
            if (mv.toObject().value(QStringLiteral("role")).toString() == QStringLiteral("user") && c == expectedPendingUserText) {
                mainHasPendingUser = true;
            }
        }
        QVERIFY2(mainHasSummary, "Compaction summary missing from resumed /v1/chat/completions payload");
        QVERIFY2(mainHasPendingUser, "Pending user message missing from resumed /v1/chat/completions payload");
        QVERIFY2(mainReq.estimatedTokens < 30000,
                 qPrintable(QStringLiteral("Compacted payload too large: %1").arg(mainReq.estimatedTokens)));

        // (d) & (e) Full assistant response persisted & context bar dropped from 234k -> < 30k
        QCOMPARE(finalAssistantStatus, QStringLiteral("done"));
        QVERIFY(!finalAssistantContent.isEmpty());
        QVERIFY2(ctrl.usedContextTokens() < 30000,
                 qPrintable(QStringLiteral("Context bar did not drop < 30k: %1").arg(ctrl.usedContextTokens())));
    }

    // Scenario 2: Summary failing (HTTP 500, immediate socket drop / SIGKILL, and truncated stream) at 234k:
    // App NEVER freezes or aborts; deterministic Camada 3 fallback persists checkpoint + cutoff and auto-resumes user turn!
    void testScenario2SummaryFailureHttp500AndSigkillSocketDrop()
    {
        enum class FailMode { Http500, SocketDropSigkill, TruncatedMidStream };
        const QVector<FailMode> modes = {FailMode::Http500, FailMode::SocketDropSigkill, FailMode::TruncatedMidStream};

        for (int idx = 0; idx < modes.size(); ++idx) {
            const FailMode mode = modes.at(idx);
            const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_sc2_fail_%1").arg(idx);
            QDir(work).removeRecursively();
            QDir().mkpath(work);

            int summaryAttempts = 0;
            int chatReqs = 0;
            FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
                if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                    return {200, "application/json", {"{\"status\":\"ok\"}"}};
                }
                if (isCompactionSummaryRequest(req)) {
                    ++summaryAttempts;
                    if (mode == FailMode::Http500) {
                        return {500, "application/json", {"{\"error\":\"worker oom 500\"}"}};
                    }
                    if (mode == FailMode::SocketDropSigkill) {
                        return {200, "text/event-stream", {}, 0, /*hangForever=*/false, /*closeImmediately=*/true};
                    }
                    // Truncated mid-stream (only 7 chars, no [DONE])
                    return {200, "text/event-stream", {
                        "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"1. **Ob\"}}]}\n\n"
                    }};
                }
                ++chatReqs;
                return {200, "text/event-stream", {
                    sseTextAndUsage(QStringLiteral("Turno concluído automaticamente via fallback determinístico."), 4100, 75)
                }};
            });
            QVERIFY(server.start());

            auto platform = PlatformBridge::create();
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
            const qint64 chatId = ctrl.currentChatId();
            const QString bigChunk = QStringLiteral("Contexto anterior longo em C++ para teste de resiliencia. ").repeated(1600);
            for (int i = 0; i < 4; ++i) {
                MessageRecord m;
                m.chatId = chatId;
                m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
                m.content = QStringLiteral("Hist_%1: ").arg(i + 1) + bigChunk;
                if (i == 3) {
                    m.promptTokens = 233000;
                    m.completionTokens = 1000; // 234k
                }
                db.insertMessage(m);
            }
            ctrl.selectChat(chatId);

            bool sawForcedFallback = false;
            connect(&ctrl, &AppController::contextCompacted, this, [&](int, int, bool, bool forced) {
                sawForcedFallback = forced;
            });

            const QString pendingQuestion = QStringLiteral("Responda mesmo se o resumo falhar #%1.").arg(idx);
            ctrl.sendUserMessage(pendingQuestion);
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqs == 1, 10000);

            QCOMPARE(summaryAttempts, 1);
            QCOMPARE(chatReqs, 1);
            QVERIFY2(sawForcedFallback, "Expected deterministic fallback flag to be true");
            QVERIFY2(ctrl.lastError().isEmpty(), qPrintable(QStringLiteral("Unexpected error: ") + ctrl.lastError()));
            QCOMPARE(ctrl.compactionCount(), 1);
            QVERIFY(ctrl.usedContextTokens() < 30000);

            // Checkpoint persisted in active memory & SQLite
            QCOMPARE(db.listMemories(QStringLiteral("global"), std::nullopt).size(), 1);
            const auto chatOpt = db.getChat(chatId);
            QVERIFY(chatOpt.has_value());
            QVERIFY(chatOpt->compactedBeforeMessageId > 0);
            QVERIFY(chatOpt->compactionSummary.contains(QStringLiteral("Objetivo original")));

            // Verify resumed request actually contained the pending user question + deterministic summary
            bool foundPendingInMain = false;
            bool foundSummaryInMain = false;
            for (const auto& r : server.requests()) {
                if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions")) || isCompactionSummaryRequest(r)) continue;
                const QJsonArray msgs = r.body.value(QStringLiteral("messages")).toArray();
                for (const auto& mv : msgs) {
                    const QString c = mv.toObject().value(QStringLiteral("content")).toString();
                    if (c.contains(QStringLiteral("Resumo de Continuidade"))) foundSummaryInMain = true;
                    if (mv.toObject().value(QStringLiteral("role")).toString() == QStringLiteral("user") && c == pendingQuestion) {
                        foundPendingInMain = true;
                    }
                }
            }
            QVERIFY(foundSummaryInMain);
            QVERIFY(foundPendingInMain);
        }
    }

    // Scenario 3: Auto-compact in the middle of an AgentRunner loop (both summary OK and summary HTTP 500 fallback):
    // Step 1 tool call pushes context > 230k -> auto-compact triggers between step 1 and step 2,
    // preserves tool_call/tool_result integrity, and resumes step 2 automatically to completion!
    void testScenario3MidAgentStepAutoCompactWithFallbackResume()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_sc3_mid_agent_fallback");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int chatStep = 0;
        int summaryReqs = 0;
        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (!req.body.value(QStringLiteral("stream")).toBool(true)) {
                return {200, "application/json", {"{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Teste Fallback Compactação\"}}]}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                ++summaryReqs;
                // Simulate HTTP 500 mid-agent to prove even failing mid-agent summary resumes step 2 cleanly!
                return {500, "application/json", {"{\"error\":\"mid-agent summary failure\"}"}};
            }
            const int s = chatStep++;
            if (s == 0) {
                return {200, "text/event-stream", {
                    sseToolCallAndUsage(QStringLiteral("sc3_call_1"),
                                        QStringLiteral("run_shell"),
                                        QJsonObject{{QStringLiteral("command"), QStringLiteral("printf 'step1_result_ok\\n'")}},
                                        231500,
                                        1500) // pushes context to 233k (> 230,686) right after step 1!
                }};
            }
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Passo 2 retomado automaticamente e tarefa concluída."), 5800, 110)
            }};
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

        ctrl.sendUserMessage(QStringLiteral("Execute o passo 1 e continue para o passo 2 automaticamente."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatStep == 2, 15000);

        QCOMPARE(summaryReqs, 1);
        QCOMPARE(chatStep, 2);
        QCOMPARE(ctrl.compactionCount(), 1);
        QVERIFY(ctrl.lastError().isEmpty());
        QVERIFY(ctrl.usedContextTokens() < 30000);

        // Verify ALL chat completions preserved tool_call/tool_result integrity and step 2 had summary anchor
        int normalReqs = 0;
        for (const auto& r : server.requests()) {
            if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions")) || isCompactionSummaryRequest(r)) continue;
            ++normalReqs;
            const QJsonArray msgs = r.body.value(QStringLiteral("messages")).toArray();
            verifyToolPairsIntact(msgs);
            if (normalReqs == 2) {
                bool hasAnchor = false;
                for (const auto& mv : msgs) {
                    if (mv.toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("Resumo de Continuidade"))) {
                        hasAnchor = true;
                    }
                }
                QVERIFY2(hasAnchor, "Resumed step 2 missing continuity summary anchor");
                QVERIFY2(r.estimatedTokens < 30000, "Resumed step 2 payload not compacted");
            }
        }
        QCOMPARE(normalReqs, 2);
    }

    // Scenario 4: Follow-up message after compaction (anti-"getting lost"):
    // Inspect real JSON received by mock server on the 2nd message after compaction and prove:
    // pre-cutoff history is NOT re-sent, continuity summary IS present, and response stays coherent.
    void testScenario4FollowUpMessageAfterCompactionAntiLost()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_sc4_followup");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int chatReqs = 0;
        const QString uniqueSummaryFact = QStringLiteral("FATO_CRITICO_CHECKPOINT_ALPHA_99");
        const QString preCutoffSentinel = QStringLiteral("SENTINELA_HISTORICO_PRE_CORTE_ANTIGO");

        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (!req.body.value(QStringLiteral("stream")).toBool(true)) {
                return {200, "application/json", {"{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Teste Fallback Compactação\"}}]}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                const QString summary = QStringLiteral(
                    "1. **Objetivo original do usuário**\n- Migrar pipeline de áudio (%1).\n"
                    "2. **O que já foi concluído e validado**\n- Buffer ring implementado.\n"
                    "3. **Arquivos lidos/alterados e comandos relevantes**\n- src/audio/ring.cpp\n"
                    "4. **Decisões técnicas, descobertas e problemas encontrados**\n- Latência < 4ms confirmada.\n"
                    "5. **Estado atual exato e próximo passo imediato**\n- Integrar filtro passa-baixa.")
                                            .arg(uniqueSummaryFact);
                return {200, "text/event-stream", {sseTextAndUsage(summary, 3000, 120)}};
            }
            const int n = ++chatReqs;
            if (n == 1) {
                return {200, "text/event-stream", {
                    sseTextAndUsage(QStringLiteral("Filtro passa-baixa integrado com sucesso."), 4200, 80)
                }};
            }
            return {200, "text/event-stream", {
                sseTextAndUsage(QStringLiteral("Confirmado: pipeline coerente após compactação."), 4600, 70)
            }};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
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
        const qint64 chatId = ctrl.currentChatId();
        // Seed large pre-cutoff messages so ALL 4 historical messages are compacted before msg 1
        const QString largePreCutoff = (preCutoffSentinel + QStringLiteral(" dados antigos extensos. ")).repeated(1600);
        for (int i = 0; i < 4; ++i) {
            MessageRecord m;
            m.chatId = chatId;
            m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
            m.content = QStringLiteral("Antigo #%1: ").arg(i + 1) + largePreCutoff;
            if (i == 3) {
                m.promptTokens = 232000;
                m.completionTokens = 2000;
            }
            db.insertMessage(m);
        }
        ctrl.selectChat(chatId);

        // Turn 1: triggers auto-compact + auto-resumes
        ctrl.sendUserMessage(QStringLiteral("Integre o filtro passa-baixa agora."));
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqs == 1, 10000);
        QCOMPARE(ctrl.compactionCount(), 1);

        // Turn 2: follow-up message AFTER compaction
        server.clearRequests();
        const QString followUpText = QStringLiteral("Qual era o estado do pipeline e o que fizemos no passo anterior?");
        ctrl.sendUserMessage(followUpText);
        QTRY_VERIFY_WITH_TIMEOUT(!ctrl.isGenerating() && !ctrl.isCompacting() && chatReqs == 2, 10000);

        // Inspect real JSON sent on Turn 2
        int turn2ChatReqs = 0;
        for (const auto& r : server.requests()) {
            if (!r.methodPath.contains(QStringLiteral("/v1/chat/completions"))) continue;
            QVERIFY2(!isCompactionSummaryRequest(r), "Unexpected re-compaction on compact follow-up turn");
            ++turn2ChatReqs;
            const QJsonArray msgs = r.body.value(QStringLiteral("messages")).toArray();
            bool hasContinuitySummary = false;
            bool hasTurn1Exchange = false;
            bool hasFollowUp = false;
            for (const auto& mv : msgs) {
                const QString c = mv.toObject().value(QStringLiteral("content")).toString();
                QVERIFY2(!c.contains(preCutoffSentinel),
                         "Pre-cutoff historical message was leaked/re-sent after compaction!");
                if (c.contains(QStringLiteral("Resumo de Continuidade")) && c.contains(uniqueSummaryFact)) {
                    hasContinuitySummary = true;
                }
                if (c.contains(QStringLiteral("Filtro passa-baixa integrado com sucesso."))) {
                    hasTurn1Exchange = true;
                }
                if (mv.toObject().value(QStringLiteral("role")).toString() == QStringLiteral("user") && c == followUpText) {
                    hasFollowUp = true;
                }
            }
            QVERIFY2(hasContinuitySummary, "Continuity summary missing from follow-up turn payload");
            QVERIFY2(hasTurn1Exchange, "Post-compaction turn 1 assistant reply missing from follow-up turn payload");
            QVERIFY2(hasFollowUp, "Follow-up user message missing from turn 2 payload");
            QVERIFY2(r.estimatedTokens < 30000, "Follow-up payload unexpectedly large");
        }
        QCOMPARE(turn2ChatReqs, 1);
    }

    // Scenario 5: Stop button during Compacting cancels in < 300ms with zero orphan continuation
    void testScenario5StopButtonDuringCompactingCancelsCleanly()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/ctx_sc5_stop_compacting");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        int summaryReqs = 0;
        int chatReqs = 0;
        FlexibleMockServer server([&](const RecordedRequest& req) -> FlexibleMockServer::Response {
            if (req.methodPath.contains(QStringLiteral("/v1/trim"))) {
                return {200, "application/json", {"{\"status\":\"ok\"}"}};
            }
            if (!req.body.value(QStringLiteral("stream")).toBool(true)) {
                return {200, "application/json", {"{\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"Teste Fallback Compactação\"}}]}"}};
            }
            if (isCompactionSummaryRequest(req)) {
                ++summaryReqs;
                return {200, "text/event-stream", {}, 0, /*hangForever=*/true};
            }
            ++chatReqs;
            return {200, "text/event-stream", {sseTextAndUsage(QStringLiteral("SHOULD_NEVER_RUN"), 2000, 20)}};
        });
        QVERIFY(server.start());

        auto platform = PlatformBridge::create();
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
        ctrl.setCompactionSummaryTimeoutMs(15000);

        ctrl.newChat(0);
        const qint64 chatId = ctrl.currentChatId();
        for (int i = 0; i < 4; ++i) {
            MessageRecord m;
            m.chatId = chatId;
            m.role = (i % 2 == 0) ? QStringLiteral("user") : QStringLiteral("assistant");
            m.content = QStringLiteral("Histórico longo #%1 para testar cancelamento durante Compacting.").arg(i + 1);
            if (i == 3) {
                m.promptTokens = 232000;
                m.completionTokens = 2000;
            }
            db.insertMessage(m);
        }
        ctrl.selectChat(chatId);

        ctrl.sendUserMessage(QStringLiteral("Inicie e vou clicar em Parar durante a compactação."));
        QTRY_VERIFY_WITH_TIMEOUT(ctrl.isCompacting() && ctrl.isGenerating() && summaryReqs == 1, 5000);
        QVERIFY(ctrl.compactionStatusText().contains(QStringLiteral("Compactando contexto")));
        QCOMPARE(ctrl.turnPhaseName(), QStringLiteral("compacting"));

        QElapsedTimer stopTimer;
        stopTimer.start();
        ctrl.stopGeneration();
        const qint64 stopElapsedMs = stopTimer.elapsed();

        QVERIFY2(stopElapsedMs < 300,
                 qPrintable(QStringLiteral("stopGeneration() during Compacting took %1ms (>= 300ms)").arg(stopElapsedMs)));
        QVERIFY(!ctrl.isCompacting());
        QVERIFY(!ctrl.isGenerating());
        QCOMPARE(ctrl.turnPhaseName(), QStringLiteral("idle"));

        // Wait 600ms to confirm ZERO orphan continuation or fallback gets triggered after Stop!
        QTest::qWait(600);
        QCOMPARE(chatReqs, 0);
        QCOMPARE(ctrl.compactionCount(), 0);
        QVERIFY(!ctrl.isCompacting());
        QVERIFY(!ctrl.isGenerating());
    }
};

QTEST_MAIN(TestContextAutoCompact)
#include "test_context_autocompact.moc"
