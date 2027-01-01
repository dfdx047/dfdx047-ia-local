// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "core/ActivityTracker.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/ArtifactManager.h"
#include "core/ChatTitleGenerator.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/HubClient.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"
#include "server/ServerManager.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <memory>

using namespace dfdx;

namespace {

void sendHttpJson(QTcpSocket* sock, int code, const QByteArray& body)
{
    const QByteArray status = (code == 200) ? "200 OK" : "500 Internal Server Error";
    sock->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nContent-Length: "
                + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    sock->flush();
    sock->disconnectFromHost();
}

void sendHttpSse(QTcpSocket* sock, const QByteArray& sse)
{
    sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n" + sse);
    sock->flush();
    sock->disconnectFromHost();
}

struct MockHubState {
    QString engine = QStringLiteral("offline");
    QString profile;
    int port = 0;
    bool healthy = false;
    bool loading = false;
    QStringList switchHistory;
};

struct MockLlmState {
    int contextLength = 262144;
    bool isGlimmer = true;
    bool modelsReady = true;
    bool failCompaction = false;
    bool emptyTitleContent = false;
    int trimHits = 0;
    int modelsHits = 0;
    QVector<QJsonObject> chatRequests;
    QVector<QJsonObject> titleRequests;
    QVector<QJsonObject> compactionRequests;
};

QTcpServer* startMockHubServer(QObject* parent, std::shared_ptr<MockHubState> st)
{
    auto* srv = new QTcpServer(parent);
    if (!srv->listen(QHostAddress::LocalHost, 0)) return nullptr;
    QObject::connect(srv, &QTcpServer::newConnection, parent, [srv, st]() {
        while (auto* sock = srv->nextPendingConnection()) {
            auto buf = std::make_shared<QByteArray>();
            auto replied = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, replied, st]() {
                buf->append(sock->readAll());
                const int hdrEnd = buf->indexOf("\r\n\r\n");
                if (*replied || hdrEnd < 0) return;
                const QByteArray hdr = buf->left(hdrEnd);
                int contentLen = 0;
                for (const QByteArray& line : hdr.split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLen = line.mid(15).trimmed().toInt();
                    }
                }
                const QByteArray bodyBytes = buf->mid(hdrEnd + 4);
                if (bodyBytes.size() < contentLen) return;
                *replied = true;

                auto statusObj = [&]() {
                    QJsonObject o;
                    o.insert(QStringLiteral("engine"), st->engine);
                    o.insert(QStringLiteral("profile"), st->profile);
                    o.insert(QStringLiteral("port"), st->port);
                    o.insert(QStringLiteral("healthy"), st->healthy);
                    o.insert(QStringLiteral("loading"), st->loading);
                    o.insert(QStringLiteral("switching"), false);
                    return o;
                };

                if (hdr.startsWith("POST /api/switch")) {
                    const QJsonObject req = QJsonDocument::fromJson(bodyBytes.left(contentLen)).object();
                    const QString eng = req.value(QStringLiteral("engine")).toString();
                    const QString prof = req.value(QStringLiteral("profile")).toString();
                    st->switchHistory.append(eng + QStringLiteral(":") + prof);
                    st->engine = eng;
                    st->profile = prof;
                    st->port = 8080;
                    st->healthy = true;
                    st->loading = false;
                    QJsonObject resp;
                    resp.insert(QStringLiteral("ok"), true);
                    resp.insert(QStringLiteral("message"), QStringLiteral("Alternado para ") + eng);
                    resp.insert(QStringLiteral("status"), statusObj());
                    sendHttpJson(sock, 200, QJsonDocument(resp).toJson(QJsonDocument::Compact));
                } else if (hdr.startsWith("GET /api/catalog")) {
                    sendHttpJson(sock, 200, R"({"engines":[]})");
                } else {
                    sendHttpJson(sock, 200, QJsonDocument(statusObj()).toJson(QJsonDocument::Compact));
                }
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        }
    });
    return srv;
}

QTcpServer* startMockLlmServer(QObject* parent, std::shared_ptr<MockLlmState> st)
{
    auto* srv = new QTcpServer(parent);
    if (!srv->listen(QHostAddress::LocalHost, 0)) return nullptr;
    QObject::connect(srv, &QTcpServer::newConnection, parent, [srv, st]() {
        while (auto* sock = srv->nextPendingConnection()) {
            auto buf = std::make_shared<QByteArray>();
            auto replied = std::make_shared<bool>(false);
            QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, buf, replied, st]() {
                buf->append(sock->readAll());
                const int hdrEnd = buf->indexOf("\r\n\r\n");
                if (*replied || hdrEnd < 0) return;
                const QByteArray hdr = buf->left(hdrEnd);
                int contentLen = 0;
                for (const QByteArray& line : hdr.split('\n')) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLen = line.mid(15).trimmed().toInt();
                    }
                }
                const QByteArray bodyBytes = buf->mid(hdrEnd + 4);
                if (bodyBytes.size() < contentLen) return;
                *replied = true;

                if (hdr.startsWith("GET /health")) {
                    const QByteArray resp = QStringLiteral(
                        "{\"status\":\"ok\",\"loaded\":%1,\"loading\":%2,\"max_context\":%3,\"model\":\"local\",\"images\":true}")
                        .arg(st->modelsReady ? QStringLiteral("true") : QStringLiteral("false"))
                        .arg(st->modelsReady ? QStringLiteral("false") : QStringLiteral("true"))
                        .arg(st->contextLength)
                        .toUtf8();
                    sendHttpJson(sock, 200, resp);
                    return;
                }
                if (hdr.startsWith("GET /status")) {
                    sendHttpJson(sock, 200, R"({"busy":false,"rate":0.0})");
                    return;
                }
                if (hdr.startsWith("GET /v1/models")) {
                    ++st->modelsHits;
                    if (!st->modelsReady) {
                        sendHttpJson(sock, 503, R"({"error":"loading"})");
                        return;
                    }
                    const QString effortsJson = st->isGlimmer
                        ? QStringLiteral("[\"xhigh\",\"high\",\"medium\",\"low\"]")
                        : QStringLiteral("[\"xhigh\",\"high\",\"low\",\"off\"]");
                    const QByteArray resp = QStringLiteral(
                        "{\"object\":\"list\",\"data\":[{\"id\":\"local\",\"status\":{\"value\":\"loaded\"},"
                        "\"context_length\":%1,\"meta\":{\"n_ctx\":%1},"
                        "\"reasoning\":{\"supported_efforts\":%2,\"default_effort\":\"high\"}}]}")
                        .arg(st->contextLength)
                        .arg(effortsJson)
                        .toUtf8();
                    sendHttpJson(sock, 200, resp);
                    return;
                }
                if (hdr.startsWith("POST /v1/trim")) {
                    ++st->trimHits;
                    sendHttpJson(sock, 200, R"({"status":"ok","before_mib":14400,"after_mib":14520})");
                    return;
                }
                if (hdr.startsWith("POST /v1/chat/completions")) {
                    const QJsonObject req = QJsonDocument::fromJson(bodyBytes.left(contentLen)).object();
                    const bool stream = req.value(QStringLiteral("stream")).toBool(true);
                    if (!stream) {
                        // Title generation request
                        st->titleRequests.append(req);
                        QJsonObject msg;
                        msg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
                        msg.insert(QStringLiteral("reasoning_content"), QStringLiteral("Vou pensar internamente sobre o título..."));
                        msg.insert(QStringLiteral("content"), st->emptyTitleContent ? QString() : QStringLiteral("Paridade Muse Glimmer no Chat"));
                        QJsonObject choice;
                        choice.insert(QStringLiteral("index"), 0);
                        choice.insert(QStringLiteral("message"), msg);
                        choice.insert(QStringLiteral("finish_reason"), QStringLiteral("stop"));
                        QJsonObject resp;
                        resp.insert(QStringLiteral("choices"), QJsonArray{choice});
                        sendHttpJson(sock, 200, QJsonDocument(resp).toJson(QJsonDocument::Compact));
                        return;
                    }

                    // Distinguish compaction vs regular chat by checking prompt text
                    const QJsonArray msgs = req.value(QStringLiteral("messages")).toArray();
                    const QString lastUser = !msgs.isEmpty()
                        ? msgs.last().toObject().value(QStringLiteral("content")).toString()
                        : QString();
                    const bool isCompaction = lastUser.contains(QStringLiteral("Resumo de Continuidade"), Qt::CaseInsensitive)
                        || lastUser.contains(QStringLiteral("compactação"), Qt::CaseInsensitive);
                    if (isCompaction) {
                        st->compactionRequests.append(req);
                        if (st->failCompaction) {
                            sendHttpJson(sock, 500, R"({"error":"simulated failure"})");
                            return;
                        }
                        const QByteArray sse =
                            "data: {\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"Raciocinio interno secreto do Glimmer...\"},\"finish_reason\":null}]}\n\n"
                            "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"### Resumo de Continuidade\\n- Objetivo: validar Glimmer 1.5\\n- Decisoes: manter trim e contexto\"},\"finish_reason\":null}]}\n\n"
                            "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
                            "data: [DONE]\n\n";
                        sendHttpSse(sock, sse);
                        return;
                    }

                    st->chatRequests.append(req);
                    const QByteArray sse =
                        "data: {\"choices\":[{\"index\":0,\"delta\":{\"reasoning_content\":\"Analise interna...\"},\"finish_reason\":null}]}\n\n"
                        "data: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Resposta OK do motor ativo.\"},\"finish_reason\":null}]}\n\n"
                        "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":320,\"completion_tokens\":24,\"total_tokens\":344}}\n\n"
                        "data: [DONE]\n\n";
                    sendHttpSse(sock, sse);
                    return;
                }
                sendHttpJson(sock, 404, R"({"error":"not found"})");
            });
            QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        }
    });
    return srv;
}

} // namespace

class TestGlimmerParityV141 : public QObject {
    Q_OBJECT

private slots:
    void testChatEngineChoiceAskCancelRememberAndAutoModes()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto hubState = std::make_shared<MockHubState>();
        auto llmState = std::make_shared<MockLlmState>();
        auto* hubSrv = startMockHubServer(this, hubState);
        auto* llmSrv = startMockLlmServer(this, llmState);
        QVERIFY(hubSrv != nullptr);
        QVERIFY(llmSrv != nullptr);

        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:%1").arg(hubSrv->serverPort()));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(llmSrv->serverPort());
        settings.setIsRemote(false);

        // Verify persistence of defaultChatEngine & lastActiveLlmEngine
        QCOMPARE(settings.defaultChatEngine(), QStringLiteral("ask"));
        QCOMPARE(settings.lastActiveLlmEngine(), QStringLiteral("qwen4"));

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        HubClient hub(&settings);
        ServerManager srvMgr(&settings, &db, platform.get(), &llm);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner runner(&mem, &web);

        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &runner);
        ctrl.setHubClient(&hub);
        ctrl.setServerManager(&srvMgr);
        ctrl.setHubManagedPortForTest(llmSrv->serverPort());
        ctrl.setSwitchPollIntervalMsForTest(25);

        // Wait for initial Hub status ("offline")
        QTRY_VERIFY_WITH_TIMEOUT(hub.reachable(), 3000);
        QCOMPARE(hub.activeEngine(), QStringLiteral("offline"));

        // 1) Mode "ask": holds message + attachments, does NOT insert in DB, restores intact on Cancel
        QVariantList atts;
        atts.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("spec.md")},
                                {QStringLiteral("path"), QStringLiteral("/tmp/spec.md")},
                                {QStringLiteral("kind"), QStringLiteral("file")}});
        QSignalSpy restoreSpy(&ctrl, &AppController::restoreComposerDraftRequested);

        ctrl.sendUserMessage(QStringLiteral("Revisar arquitetura Glimmer"), atts);
        QCOMPARE(ctrl.engineChoicePending(), true);
        QCOMPARE(ctrl.switchingToQwen(), false);
        QCOMPARE(ctrl.pendingChoiceText(), QStringLiteral("Revisar arquitetura Glimmer"));
        QCOMPARE(ctrl.pendingChoiceAttachments().size(), 1);
        QCOMPARE(model.rowCount(), 0);

        ctrl.cancelChatEngineChoice();
        QCOMPARE(ctrl.engineChoicePending(), false);
        QCOMPARE(restoreSpy.count(), 1);
        QCOMPARE(restoreSpy.at(0).at(0).toString(), QStringLiteral("Revisar arquitetura Glimmer"));
        QCOMPARE(restoreSpy.at(0).at(1).toList().size(), 1);
        QCOMPARE(model.rowCount(), 0);

        // 2) Mode "ask" -> choose "glimmer" with rememberAsDefault=true -> starts glimmer, waits /v1/models, auto-sends!
        ctrl.sendUserMessage(QStringLiteral("Suba o Glimmer e responda"), atts);
        QCOMPARE(ctrl.engineChoicePending(), true);
        ctrl.confirmChatEngineChoice(QStringLiteral("glimmer"), true);
        QCOMPARE(ctrl.engineChoicePending(), false);
        QCOMPARE(settings.defaultChatEngine(), QStringLiteral("glimmer"));
        QCOMPARE(ctrl.switchingToQwen(), true);
        QCOMPARE(ctrl.switchingTargetEngine(), QStringLiteral("glimmer"));
        QVERIFY(ctrl.engineSwitchStatus().contains(QStringLiteral("Muse Glimmer 1.5")));

        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 1 && !ctrl.isGenerating(), 5000);
        QVERIFY(llmState->modelsHits >= 1);
        QVERIFY(hubState->switchHistory.contains(QStringLiteral("glimmer:glimmer-256k")));
        QCOMPARE(settings.lastActiveLlmEngine(), QStringLiteral("glimmer"));
        QCOMPARE(ctrl.activeLlmEngine(), QStringLiteral("glimmer"));

        // 3) Reload settings from disk to confirm defaultChatEngine & lastActiveLlmEngine persisted
        AppSettings reloaded(dir.path(), dir.path() + QStringLiteral("/data"));
        QCOMPARE(reloaded.defaultChatEngine(), QStringLiteral("glimmer"));
        QCOMPARE(reloaded.lastActiveLlmEngine(), QStringLiteral("glimmer"));

        // 4) Already-online LLM sends immediately even when defaultChatEngine == "ask"
        settings.setDefaultChatEngine(QStringLiteral("ask"));
        ctrl.sendUserMessage(QStringLiteral("Segunda mensagem com Glimmer ja online"));
        QCOMPARE(ctrl.engineChoicePending(), false);
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 2 && !ctrl.isGenerating(), 5000);

        // 5) Mode "qwen4" with Studio engine active (flux-klein): auto-switches to qwen4 without asking
        hubState->engine = QStringLiteral("image");
        hubState->profile = QStringLiteral("flux-klein");
        hubState->port = 8081;
        hubState->healthy = true;
        llmState->isGlimmer = false;
        QVERIFY(hub.applyStatusJson(R"({"engine":"image","profile":"flux-klein","port":8081,"healthy":true})"));
        settings.setDefaultChatEngine(QStringLiteral("qwen4"));
        ctrl.sendUserMessage(QStringLiteral("Voltar para Qwen4"));
        QCOMPARE(ctrl.engineChoicePending(), false);
        QCOMPARE(ctrl.switchingToQwen(), true);
        QCOMPARE(ctrl.switchingTargetEngine(), QStringLiteral("qwen4"));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 3 && !ctrl.isGenerating(), 5000);
        QVERIFY(hubState->switchHistory.last() == QStringLiteral("qwen4:qwen4-256k"));
        QCOMPARE(settings.lastActiveLlmEngine(), QStringLiteral("qwen4"));

        // 6) Mode "last" when offline uses lastActiveLlmEngine ("glimmer")
        hubState->engine = QStringLiteral("offline");
        hubState->healthy = false;
        llmState->isGlimmer = true;
        QVERIFY(hub.applyStatusJson(R"({"engine":"offline","profile":"","port":0,"healthy":false})"));
        QTest::qWait(50);
        settings.setLastActiveLlmEngine(QStringLiteral("glimmer"));
        settings.setDefaultChatEngine(QStringLiteral("last"));
        ctrl.sendUserMessage(QStringLiteral("Subir ultimo LLM usado"));
        QCOMPARE(ctrl.engineChoicePending(), false);
        QCOMPARE(ctrl.switchingToQwen(), true);
        QCOMPARE(ctrl.switchingTargetEngine(), QStringLiteral("glimmer"));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 4 && !ctrl.isGenerating(), 5000);
        QVERIFY(hubState->switchHistory.last() == QStringLiteral("glimmer:glimmer-256k"));
    }

    void testReasoningEffortMappingTitleAndCompactionOnGlimmer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto llmState = std::make_shared<MockLlmState>();
        llmState->isGlimmer = true;
        auto* llmSrv = startMockLlmServer(this, llmState);
        QVERIFY(llmSrv != nullptr);

        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(llmSrv->serverPort());
        settings.setIsRemote(false);

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        HubClient hub(&settings);
        hub.setWindowActive(false); // Prevent background poll against port 1 from clearing synthetic status
        QTest::qWait(80);           // Let constructor's initial probe against port 1 finish
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner runner(&mem, &web);

        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &runner);
        ctrl.setHubClient(&hub);

        // 1) Dynamic reasoning_effort mapping between Qwen4 and Glimmer
        QVERIFY(hub.applyStatusJson(R"({"engine":"qwen4","profile":"qwen4-256k","port":8080,"healthy":true})"));
        QCOMPARE(ctrl.activeLlmEngine(), QStringLiteral("qwen4"));
        QCOMPARE(ctrl.availableReasoningEfforts(), QStringList({QStringLiteral("off"), QStringLiteral("low"), QStringLiteral("high"), QStringLiteral("xhigh")}));
        ctrl.setCurrentEffort(QStringLiteral("off"));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("off"));

        // Switch Qwen4 -> Glimmer: "off" automatically converts to "low"
        QVERIFY(hub.applyStatusJson(R"({"engine":"glimmer","profile":"glimmer-256k","port":8080,"healthy":true})"));
        QCOMPARE(ctrl.activeLlmEngine(), QStringLiteral("glimmer"));
        QCOMPARE(ctrl.isGlimmerActive(), true);
        QCOMPARE(ctrl.availableReasoningEfforts(), QStringList({QStringLiteral("low"), QStringLiteral("medium"), QStringLiteral("high"), QStringLiteral("xhigh")}));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("low"));

        // Set "medium" on Glimmer, then switch back to Qwen4 -> automatically converts to "high"
        ctrl.setCurrentEffort(QStringLiteral("medium"));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("medium"));
        QVERIFY(hub.applyStatusJson(R"({"engine":"qwen4","profile":"qwen4-256k","port":8080,"healthy":true})"));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("high"));

        // Switch back to Glimmer with "medium"
        QVERIFY(hub.applyStatusJson(R"({"engine":"glimmer","profile":"glimmer-256k","port":8080,"healthy":true})"));
        ctrl.setCurrentEffort(QStringLiteral("medium"));
        QCOMPARE(ctrl.currentEffort(), QStringLiteral("medium"));

        // 2) Title generator with Glimmer: sends reasoning_effort="low", max_tokens=448, extracts ONLY content
        {
            ChatTitleGenerator titleGen(&settings);
            bool called = false;
            bool gotOk = false;
            QString gotTitle;
            titleGen.generateTitle(1, QStringLiteral("Configurar Glimmer"), QStringLiteral("Feito"),
                                   [&](int64_t, bool ok, const QString& title, const QString&) {
                                       called = true;
                                       gotOk = ok;
                                       gotTitle = title;
                                   }, 5000, QStringLiteral("glimmer"));
            QTRY_VERIFY_WITH_TIMEOUT(called, 4000);
            QVERIFY(gotOk);
            QCOMPARE(gotTitle, QStringLiteral("Paridade Muse Glimmer no Chat"));
            QVERIFY(!llmState->titleRequests.isEmpty());
            const QJsonObject treq = llmState->titleRequests.last();
            QCOMPARE(treq.value(QStringLiteral("reasoning_effort")).toString(), QStringLiteral("low"));
            QVERIFY(treq.value(QStringLiteral("max_tokens")).toInt() >= 384
                    && treq.value(QStringLiteral("max_tokens")).toInt() <= 512);
        }

        // Title generator when Glimmer returns only reasoning_content and empty content -> ok=false (preserves fallback)
        {
            llmState->emptyTitleContent = true;
            ChatTitleGenerator titleGen(&settings);
            bool called = false;
            bool gotOk = true;
            titleGen.generateTitle(2, QStringLiteral("Configurar Glimmer"), QStringLiteral("Feito"),
                                   [&](int64_t, bool ok, const QString&, const QString&) {
                                       called = true;
                                       gotOk = ok;
                                   }, 5000, QStringLiteral("glimmer"));
            QTRY_VERIFY_WITH_TIMEOUT(called, 4000);
            QVERIFY(!gotOk);
            llmState->emptyTitleContent = false;
        }

        // 3) Manual compaction on Glimmer: sends reasoning_effort="low", max_tokens in [2048,4096], ignores reasoning_content, fires /v1/trim
        ctrl.newChat(0);
        ctrl.setCurrentEffort(QStringLiteral("medium"));
        ctrl.sendUserMessage(QStringLiteral("Mensagem inicial para compactar no Glimmer"));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 1 && !ctrl.isGenerating(), 5000);
        QCOMPARE(llmState->chatRequests.last().value(QStringLiteral("reasoning_effort")).toString(), QStringLiteral("medium"));

        QSignalSpy compactSpy(&ctrl, &AppController::contextCompacted);
        ctrl.compactContextNow();
        QTRY_VERIFY_WITH_TIMEOUT(compactSpy.count() == 1 && !ctrl.isCompacting(), 5000);
        QVERIFY(!llmState->compactionRequests.isEmpty());
        const QJsonObject creq = llmState->compactionRequests.last();
        QCOMPARE(creq.value(QStringLiteral("reasoning_effort")).toString(), QStringLiteral("low"));
        QVERIFY(creq.value(QStringLiteral("max_tokens")).toInt() >= 2048
                && creq.value(QStringLiteral("max_tokens")).toInt() <= 4096);
        QVERIFY(ctrl.compactionSummary().contains(QStringLiteral("validar Glimmer 1.5")));
        QVERIFY(!ctrl.compactionSummary().contains(QStringLiteral("Raciocinio interno secreto")));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->trimHits >= 1, 3000);

        // 4) Compaction fallback when Glimmer returns HTTP 500
        llmState->failCompaction = true;
        ctrl.sendUserMessage(QStringLiteral("Segunda mensagem antes do fallback"));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 2 && !ctrl.isGenerating(), 5000);
        ctrl.compactContextNow();
        QTRY_VERIFY_WITH_TIMEOUT(compactSpy.count() == 2 && !ctrl.isCompacting(), 5000);
        QCOMPARE(compactSpy.at(1).at(3).toBool(), true); // forcedFallback == true
        QVERIFY(!ctrl.compactionSummary().trimmed().isEmpty());
    }

    void testSamplingPresetsContextWindowAndTrimOnGlimmer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto llmState = std::make_shared<MockLlmState>();
        llmState->isGlimmer = true;
        llmState->contextLength = 131072; // Non-default 128k context returned by /v1/models
        auto* llmSrv = startMockLlmServer(this, llmState);
        QVERIFY(llmSrv != nullptr);

        AppSettings settings(dir.path(), dir.path() + QStringLiteral("/data"));
        settings.setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        settings.setServerHost(QStringLiteral("127.0.0.1"));
        settings.setServerPort(llmSrv->serverPort());
        settings.setIsRemote(false);

        // 1) Sampling presets per engine
        settings.resetSamplingDefaultsForEngine(QStringLiteral("qwen4"), QStringLiteral("high"));
        QVERIFY(qAbs(settings.temperature() - 1.0) < 0.001);
        QVERIFY(qAbs(settings.topP() - 0.95) < 0.001);
        QCOMPARE(settings.topK(), 20);
        QCOMPARE(settings.maxTokens(), 0);

        settings.resetSamplingDefaultsForEngine(QStringLiteral("qwen4"), QStringLiteral("off"));
        QVERIFY(qAbs(settings.temperature() - 0.70) < 0.001);
        QVERIFY(qAbs(settings.topP() - 0.80) < 0.001);
        QCOMPARE(settings.topK(), 20);

        settings.resetSamplingDefaultsForEngine(QStringLiteral("glimmer"), QStringLiteral("low"));
        QVERIFY(qAbs(settings.temperature() - 1.0) < 0.001);
        QVERIFY(qAbs(settings.topP() - 0.95) < 0.001);
        QCOMPARE(settings.topK(), 64);
        QCOMPARE(settings.maxTokens(), 0);

        Database db;
        QVERIFY(db.open(settings.databasePath()));
        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        ServerManager srvMgr(&settings, &db, platform.get(), &llm);
        MessageModel model;
        MemoryManager mem(&settings, &db);
        WebTools web(&settings);
        AgentRunner runner(&mem, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &model, &mem, &runner);
        ctrl.setServerManager(&srvMgr);

        // 2) ServerManager reads /v1/models context_length & detects Glimmer even without Hub!
        srvMgr.refreshNow();
        QTRY_VERIFY_WITH_TIMEOUT(srvMgr.serverLoaded() && srvMgr.detectedLlmEngine() == QStringLiteral("glimmer"), 5000);
        QCOMPARE(srvMgr.serverMaxContext(), 131072);
        QCOMPARE(ctrl.activeLlmEngine(), QStringLiteral("glimmer"));
        QCOMPARE(ctrl.currentContextLimit(), 131072);

        // 3) Low max_tokens guard on Glimmer (< 512 bumped to 512) + top_k=64 + no presence_penalty
        settings.setMaxTokens(128);
        ctrl.sendUserMessage(QStringLiteral("Teste amostragem Glimmer"));
        QTRY_VERIFY_WITH_TIMEOUT(llmState->chatRequests.size() == 1 && !ctrl.isGenerating(), 5000);
        const QJsonObject req = llmState->chatRequests.last();
        QVERIFY(qAbs(req.value(QStringLiteral("temperature")).toDouble() - 1.0) < 0.001);
        QVERIFY(qAbs(req.value(QStringLiteral("top_p")).toDouble() - 0.95) < 0.001);
        QCOMPARE(req.value(QStringLiteral("top_k")).toInt(), 64);
        QCOMPARE(req.value(QStringLiteral("max_tokens")).toInt(), 512);
        QVERIFY(!req.contains(QStringLiteral("presence_penalty")));
        // Usage prompt_tokens calibrated directly (320 + 24 = 344, no double counting)
        QCOMPARE(ctrl.lastPromptTokens(), 320);
        QCOMPARE(ctrl.usedContextTokens(), 344);
        QVERIFY(ctrl.contextUsageIsExact());

        // 4) Manual Trim VRAM with Glimmer active dispatches POST /v1/trim and updates status
        srvMgr.trimVram();
        QTRY_VERIFY_WITH_TIMEOUT(llmState->trimHits >= 1 && srvMgr.lastTrimOk(), 4000);
        QVERIFY(srvMgr.lastTrimStatus().contains(QStringLiteral("+120 MiB")));
    }
};

QTEST_MAIN(TestGlimmerParityV141)
#include "test_glimmer_parity_v141.moc"
