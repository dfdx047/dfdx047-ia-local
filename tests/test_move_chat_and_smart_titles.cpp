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
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QtTest>
#include <memory>

using namespace dfdx;

namespace {

QByteArray sseSimpleDone(const QString& content)
{
    QJsonObject d1{{QStringLiteral("content"), content}};
    QJsonObject c1{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), d1}, {QStringLiteral("finish_reason"), QJsonValue::Null}};
    QJsonObject p1{{QStringLiteral("choices"), QJsonArray{c1}}};

    QJsonObject c2{{QStringLiteral("index"), 0}, {QStringLiteral("delta"), QJsonObject{}}, {QStringLiteral("finish_reason"), QStringLiteral("stop")}};
    QJsonObject u2{{QStringLiteral("prompt_tokens"), 100}, {QStringLiteral("completion_tokens"), 18}, {QStringLiteral("total_tokens"), 118}};
    QJsonObject p2{{QStringLiteral("choices"), QJsonArray{c2}}, {QStringLiteral("usage"), u2}};

    return "data: " + QJsonDocument(p1).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: " + QJsonDocument(p2).toJson(QJsonDocument::Compact) + "\n\n"
         + "data: [DONE]\n\n";
}

struct MockEnv {
    QTemporaryDir tmp;
    std::unique_ptr<PlatformBridge> platform;
    std::unique_ptr<AppSettings> settings;
    Database db;
    std::unique_ptr<LlmClient> llm;
    MessageModel msgModel;
    std::unique_ptr<MemoryManager> mem;
    std::unique_ptr<WebTools> web;
    std::unique_ptr<ActivityTracker> activity;
    std::unique_ptr<ArtifactManager> artifacts;
    std::unique_ptr<AgentRunner> agent;
    std::unique_ptr<AppController> ctrl;

    bool init(int port = 1) {
        if (!tmp.isValid()) return false;
        platform = PlatformBridge::create();
        settings = std::make_unique<AppSettings>(tmp.path() + QStringLiteral("/base"),
                                                 tmp.path() + QStringLiteral("/data"));
        settings->setServerHost(QStringLiteral("127.0.0.1"));
        settings->setServerPort(port);
        settings->setIsRemote(false);
        settings->setHubUrl(QStringLiteral("http://127.0.0.1:1"));
        if (!db.open(settings->databasePath())) return false;
        llm = std::make_unique<LlmClient>(settings.get());
        mem = std::make_unique<MemoryManager>(settings.get(), &db);
        web = std::make_unique<WebTools>(settings.get());
        activity = std::make_unique<ActivityTracker>(&db, platform.get());
        artifacts = std::make_unique<ArtifactManager>(settings.get(), &db, platform.get());
        agent = std::make_unique<AgentRunner>(mem.get(), web.get(), artifacts.get(), activity.get());
        ctrl = std::make_unique<AppController>(settings.get(), &db, platform.get(), llm.get(),
                                               &msgModel, mem.get(), agent.get(),
                                               artifacts.get(), activity.get());
        return true;
    }
};

} // namespace

class TestMoveChatAndSmartTitles : public QObject {
    Q_OBJECT

private slots:
    void testMoveChatDatabaseAndPersistence()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString dbPath = tmp.path() + QStringLiteral("/test_move.db");

        int64_t projA = 0;
        int64_t projB = 0;
        int64_t chatId = 0;
        const QString artId = QStringLiteral("art_move_1");

        {
            Database db;
            QVERIFY(db.open(dbPath));

            ProjectRecord pA;
            pA.name = QStringLiteral("Projeto Alfa");
            pA.workingDir = QStringLiteral("/tmp/alfa");
            projA = db.createProject(pA);
            QVERIFY(projA > 0);

            ProjectRecord pB;
            pB.name = QStringLiteral("Projeto Beta");
            pB.workingDir = QStringLiteral("/tmp/beta");
            projB = db.createProject(pB);
            QVERIFY(projB > 0);

            ChatRecord c;
            c.title = QStringLiteral("Conversa para organizar");
            chatId = db.createChat(c);
            QVERIFY(chatId > 0);

            ArtifactRecord art;
            art.id = artId;
            art.chatId = chatId;
            art.projectId = std::nullopt;
            art.title = QStringLiteral("Relatório.md");
            art.kind = QStringLiteral("markdown");
            QVERIFY(db.createArtifact(art, QStringLiteral("# Olá"), QStringLiteral("v1")));

            // 1. Standalone -> Project A
            QVERIFY(db.moveChatToProject(QString::number(chatId), QString::number(projA)));
            auto cAfterA = db.getChat(chatId);
            QVERIFY(cAfterA.has_value());
            QVERIFY(cAfterA->projectId.has_value());
            QCOMPARE(*cAfterA->projectId, projA);
            auto aAfterA = db.getArtifact(artId);
            QVERIFY(aAfterA.has_value());
            QVERIFY(aAfterA->projectId.has_value());
            QCOMPARE(*aAfterA->projectId, projA);

            // 2. Safe no-op when moving to the same project
            const QString updatedBeforeNoop = cAfterA->updatedAt;
            QVERIFY(db.moveChatToProject(QString::number(chatId), QString::number(projA)));
            QCOMPARE(db.getChat(chatId)->updatedAt, updatedBeforeNoop);

            // 3. Project A -> Project B
            QVERIFY(db.moveChatToProject(QString::number(chatId), QString::number(projB)));
            QCOMPARE(*db.getChat(chatId)->projectId, projB);
            QCOMPARE(*db.getArtifact(artId)->projectId, projB);

            // 4. Clean rejection of non-existent project_id and invalid chat_id
            QVERIFY(!db.moveChatToProject(QString::number(chatId), QStringLiteral("999999")));
            QVERIFY(!db.moveChatToProject(QString::number(chatId), QStringLiteral("abc")));
            QVERIFY(!db.moveChatToProject(QStringLiteral("888888"), QString::number(projA)));
            // State unchanged after rejected moves
            QCOMPARE(*db.getChat(chatId)->projectId, projB);

            // 5. Project B -> Standalone (NULL via empty string)
            QVERIFY(db.moveChatToProject(QString::number(chatId), QString()));
            QVERIFY(!db.getChat(chatId)->projectId.has_value());
            QVERIFY(!db.getArtifact(artId)->projectId.has_value());

            // Move back to Project B before closing DB to verify persistence across reopen
            QVERIFY(db.moveChatToProject(QString::number(chatId), QString::number(projB)));
            db.close();
        }

        // Reopen SQLite DB and verify persistence
        {
            Database db2;
            QVERIFY(db2.open(dbPath));
            const auto cReopen = db2.getChat(chatId);
            QVERIFY(cReopen.has_value());
            QVERIFY(cReopen->projectId.has_value());
            QCOMPARE(*cReopen->projectId, projB);
            const auto aReopen = db2.getArtifact(artId);
            QVERIFY(aReopen.has_value());
            QVERIFY(aReopen->projectId.has_value());
            QCOMPARE(*aReopen->projectId, projB);
        }
    }

    void testMoveChatControllerActiveContextSync()
    {
        MockEnv env;
        QVERIFY(env.init());

        const qint64 projA = env.ctrl->createProject(
            QStringLiteral("Projeto Android"),
            QStringLiteral("App Android"),
            QStringLiteral("/tmp/proj_android"),
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("read_free"),
            QStringLiteral("DIRETRIZ_EXCLUSIVA_ANDROID_XYZ"));

        const qint64 projB = env.ctrl->createProject(
            QStringLiteral("Projeto YouTube"),
            QStringLiteral("Canal"),
            QStringLiteral("/tmp/proj_yt"),
            QString(),
            QStringLiteral("global_and_project"),
            QStringLiteral("read_free"),
            QStringLiteral("DIRETRIZ_EXCLUSIVA_YOUTUBE_999"));

        env.ctrl->selectProject(0);
        env.ctrl->newChat(0);
        const qint64 cid = env.ctrl->currentChatId();
        QCOMPARE(env.ctrl->currentProjectId(), qint64(0));
        QVERIFY(!env.ctrl->buildSystemPrompt().contains(QStringLiteral("DIRETRIZ_EXCLUSIVA_ANDROID_XYZ")));

        // Move active standalone chat -> Projeto Android
        QVERIFY(env.ctrl->moveChatToProject(QString::number(cid), QString::number(projA)));
        QCOMPARE(env.ctrl->currentProjectId(), projA);
        QCOMPARE(env.ctrl->currentProjectName(), QStringLiteral("Projeto Android"));
        QCOMPARE(env.ctrl->currentWorkingDir(), QStringLiteral("/tmp/proj_android"));
        QCOMPARE(env.ctrl->currentMemoryMode(), QStringLiteral("project_only"));
        QVERIFY(env.ctrl->buildSystemPrompt().contains(QStringLiteral("DIRETRIZ_EXCLUSIVA_ANDROID_XYZ")));
        QVERIFY(env.ctrl->statusNotice().contains(QStringLiteral("Projeto Android")));

        // Move active chat Projeto Android -> Projeto YouTube
        QVERIFY(env.ctrl->moveChatToProject(QString::number(cid), QString::number(projB)));
        QCOMPARE(env.ctrl->currentProjectId(), projB);
        QCOMPARE(env.ctrl->currentProjectName(), QStringLiteral("Projeto YouTube"));
        QCOMPARE(env.ctrl->currentWorkingDir(), QStringLiteral("/tmp/proj_yt"));
        QCOMPARE(env.ctrl->currentMemoryMode(), QStringLiteral("global_and_project"));
        QVERIFY(env.ctrl->buildSystemPrompt().contains(QStringLiteral("DIRETRIZ_EXCLUSIVA_YOUTUBE_999")));
        QVERIFY(!env.ctrl->buildSystemPrompt().contains(QStringLiteral("DIRETRIZ_EXCLUSIVA_ANDROID_XYZ")));

        // Move active chat Projeto YouTube -> Chats Avulsos ("")
        QVERIFY(env.ctrl->moveChatToProject(QString::number(cid), QString()));
        QCOMPARE(env.ctrl->currentProjectId(), qint64(0));
        QCOMPARE(env.ctrl->currentProjectName(), QString());
        QCOMPARE(env.ctrl->currentWorkingDir(), QString());
        QCOMPARE(env.ctrl->currentMemoryMode(), QStringLiteral("global_only"));
        QVERIFY(env.ctrl->statusNotice().contains(QStringLiteral("Chats Avulsos")));

        // Reject invalid target cleanly
        QVERIFY(!env.ctrl->moveChatToProject(QString::number(cid), QStringLiteral("987654")));
    }

    void testTitleSanitizationAndFallbackHeuristics()
    {
        // Sanitization cases
        QCOMPARE(ChatTitleGenerator::sanitizeGeneratedTitle(
                     QStringLiteral("<think>Analisando conversa...</think>\n\"Título: **Correção de Bug no SQLite**.\"")),
                 QStringLiteral("Correção de Bug no SQLite"));

        QCOMPARE(ChatTitleGenerator::sanitizeGeneratedTitle(
                     QStringLiteral("`Assunto: Configuração do Servidor Local:`")),
                 QStringLiteral("Configuração do Servidor Local"));

        QCOMPARE(ChatTitleGenerator::sanitizeGeneratedTitle(
                     QStringLiteral("### Resumo: Otimização de VRAM na RTX 4080;")),
                 QStringLiteral("Otimização de VRAM na RTX 4080"));

        // Unclosed <think> discarded
        QCOMPARE(ChatTitleGenerator::sanitizeGeneratedTitle(
                     QStringLiteral("<think>pensamento truncado sem fim")),
                 QString());

        // Too short rejected
        QCOMPARE(ChatTitleGenerator::sanitizeGeneratedTitle(QStringLiteral("Oi.")), QString());

        // Word-boundary cap <= 46 chars without slicing last word
        const QString longSan = ChatTitleGenerator::sanitizeGeneratedTitle(
            QStringLiteral("Otimização completa de autenticação distribuída com tokens rotativos"));
        QVERIFY2(longSan.size() <= 46, qPrintable(longSan));
        QVERIFY2(!longSan.endsWith(QStringLiteral("distribuí")), qPrintable(longSan));
        QVERIFY2(longSan.contains(QStringLiteral("autenticação")), qPrintable(longSan));

        // Heuristic fallback: Linux project path alone
        const QString p1 = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("/home/dfdx047/AndroidStudioProjects/Tessella"));
        QVERIFY2(!p1.contains(QStringLiteral("/home/dfdx047")), qPrintable(p1));
        QVERIFY2(p1.contains(QStringLiteral("Tessella")), qPrintable(p1));

        // Heuristic fallback: Linux project path + user intent
        const QString p2 = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("Por favor, preciso que você analise /home/dfdx047/AndroidStudioProjects/Tessella e corrija o crash"));
        QVERIFY2(!p2.contains(QStringLiteral("/home/dfdx047")), qPrintable(p2));
        QVERIFY2(p2.contains(QStringLiteral("Tessella")), qPrintable(p2));
        QVERIFY2(p2.size() <= 42, qPrintable(p2));

        // Heuristic fallback: YouTube URL alone & with text
        const QString yt1 = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ"));
        QVERIFY2(!yt1.contains(QStringLiteral("https://")), qPrintable(yt1));
        QVERIFY2(yt1.contains(QStringLiteral("YouTube")), qPrintable(yt1));

        const QString yt2 = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("Resuma os pontos principais https://www.youtube.com/watch?v=abc123"));
        QVERIFY2(!yt2.contains(QStringLiteral("https://")), qPrintable(yt2));
        QVERIFY2(yt2.contains(QStringLiteral("YouTube")), qPrintable(yt2));

        // Heuristic fallback: GitHub URL
        const QString gh = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("https://github.com/dfdx047/dfdx047-ia-local"));
        QVERIFY2(!gh.contains(QStringLiteral("https://")), qPrintable(gh));
        QVERIFY2(gh.contains(QStringLiteral("dfdx047-ia-local")), qPrintable(gh));

        // Heuristic fallback: conversational filler removal & capitalization
        const QString conv = ChatTitleGenerator::buildFallbackTitle(
            QStringLiteral("por favor, quero que você crie um script de backup automático para PostgreSQL"));
        QVERIFY2(!conv.toLower().startsWith(QStringLiteral("por favor")), qPrintable(conv));
        QVERIFY2(!conv.toLower().startsWith(QStringLiteral("quero que")), qPrintable(conv));
        QVERIFY2(conv.startsWith(QStringLiteral("Crie")), qPrintable(conv));
        QVERIFY2(conv.size() <= 42, qPrintable(conv));
    }

    void testAutoTitleHttpMockAndManualLock()
    {
        QTcpServer srv;
        QVector<QJsonObject> titlePayloads;
        enum class TitleMode { Ok, DelayedForManualRace, Http500, Timeout };
        TitleMode mode = TitleMode::Ok;

        connect(&srv, &QTcpServer::newConnection, this, [&]() {
            while (QTcpSocket* sock = srv.nextPendingConnection()) {
                auto buf = std::make_shared<QByteArray>();
                auto handled = std::make_shared<bool>(false);
                connect(sock, &QTcpSocket::readyRead, this, [&, sock, buf, handled]() {
                    buf->append(sock->readAll());
                    const int hdrEnd = buf->indexOf("\r\n\r\n");
                    if (*handled || hdrEnd < 0) return;
                    int contentLen = 0;
                    for (const QByteArray& line : buf->left(hdrEnd).split('\n')) {
                        if (line.toLower().startsWith("content-length:")) {
                            contentLen = line.mid(15).trimmed().toInt();
                        }
                    }
                    if (buf->size() < hdrEnd + 4 + contentLen) return;
                    *handled = true;

                    const QJsonObject body = QJsonDocument::fromJson(buf->mid(hdrEnd + 4, contentLen)).object();
                    const bool isStream = body.value(QStringLiteral("stream")).toBool(true);

                    if (isStream) {
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
                        sock->write(sseSimpleDone(QStringLiteral("Aqui está o plano de correção do build Gradle do Tessella.")));
                        sock->flush();
                        sock->disconnectFromHost();
                        return;
                    }

                    // Isolated non-streaming title request
                    titlePayloads.append(body);
                    if (mode == TitleMode::Timeout) {
                        // Hold open until client 500ms timeout fires
                        return;
                    }
                    if (mode == TitleMode::Http500) {
                        const QByteArray err = "{\"error\":\"internal server error\"}";
                        sock->write("HTTP/1.1 500 Internal Server Error\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(err.size()) + "\r\nConnection: close\r\n\r\n" + err);
                        sock->flush();
                        sock->disconnectFromHost();
                        return;
                    }

                    auto writeOkTitle = [sock](const QString& text) {
                        if (!sock || sock->state() != QAbstractSocket::ConnectedState) return;
                        QJsonObject msg{{QStringLiteral("role"), QStringLiteral("assistant")}, {QStringLiteral("content"), text}};
                        QJsonObject ch{{QStringLiteral("index"), 0}, {QStringLiteral("message"), msg}};
                        const QByteArray resp = QJsonDocument(QJsonObject{{QStringLiteral("choices"), QJsonArray{ch}}}).toJson(QJsonDocument::Compact);
                        sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(resp.size()) + "\r\nConnection: close\r\n\r\n" + resp);
                        sock->flush();
                        sock->disconnectFromHost();
                    };

                    if (mode == TitleMode::DelayedForManualRace) {
                        QTimer::singleShot(180, sock, [writeOkTitle]() {
                            writeOkTitle(QStringLiteral("Título Automático Tardio"));
                        });
                    } else {
                        writeOkTitle(QStringLiteral("<think>ok</think>\n\"Título: Correção Gradle do Tessella.\""));
                    }
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));

        MockEnv env;
        QVERIFY(env.init(srv.serverPort()));
        env.ctrl->setTitleGenerationTimeoutMs(450);

        // Case 1: 1st turn triggers isolated AI title with reasoning_effort="off" and persists in SQLite
        env.ctrl->newChat(0);
        const qint64 chat1 = env.ctrl->currentChatId();
        env.ctrl->sendUserMessage(QStringLiteral("/home/dfdx047/AndroidStudioProjects/Tessella erro no Gradle"));
        // Provisional clean title set immediately before LLM finishes
        QVERIFY(!env.ctrl->currentChatTitle().contains(QStringLiteral("/home/dfdx047")));
        QVERIFY(env.ctrl->currentChatTitle().contains(QStringLiteral("Tessella")));

        QTRY_VERIFY_WITH_TIMEOUT(!env.ctrl->isGenerating(), 4000);
        QTRY_COMPARE_WITH_TIMEOUT(titlePayloads.size(), 1, 4000);
        QTRY_COMPARE_WITH_TIMEOUT(env.ctrl->currentChatTitle(), QStringLiteral("Correção Gradle do Tessella"), 4000);

        // Verify exact isolated request payload requirements
        const QJsonObject p = titlePayloads.at(0);
        QCOMPARE(p.value(QStringLiteral("stream")).toBool(true), false);
        QCOMPARE(p.value(QStringLiteral("reasoning_effort")).toString(), QStringLiteral("off"));
        QCOMPARE(p.value(QStringLiteral("max_tokens")).toInt(), 28);
        QVERIFY(qAbs(p.value(QStringLiteral("temperature")).toDouble() - 0.25) < 0.001);
        QVERIFY(!p.contains(QStringLiteral("tools")));

        // Verify persisted in SQLite with titleGenerated=true and titleManual=false
        const auto c1Db = env.db.getChat(chat1);
        QVERIFY(c1Db.has_value());
        QCOMPARE(c1Db->title, QStringLiteral("Correção Gradle do Tessella"));
        QCOMPARE(c1Db->titleGenerated, true);
        QCOMPARE(c1Db->titleManual, false);

        // 2nd turn must NOT trigger another automatic title request
        env.ctrl->sendUserMessage(QStringLiteral("Agora rode os testes unitários."));
        QTRY_VERIFY_WITH_TIMEOUT(!env.ctrl->isGenerating(), 4000);
        QTest::qWait(120);
        QCOMPARE(titlePayloads.size(), 1);

        // Case 2: Manual rename protects against automatic overwrite (even in-flight!)
        mode = TitleMode::DelayedForManualRace;
        env.ctrl->newChat(0);
        const qint64 chat2 = env.ctrl->currentChatId();
        env.ctrl->sendUserMessage(QStringLiteral("Crie uma arquitetura limpa em C++20"));
        QTRY_VERIFY_WITH_TIMEOUT(!env.ctrl->isGenerating(), 4000);
        // User manually renames immediately while delayed title reply is in flight
        env.ctrl->renameChat(chat2, QStringLiteral("Meu Título Fixo Manual"));
        QCOMPARE(env.db.getChat(chat2)->titleManual, true);
        QTest::qWait(320);
        QCOMPARE(env.ctrl->currentChatTitle(), QStringLiteral("Meu Título Fixo Manual"));
        QCOMPARE(env.db.getChat(chat2)->title, QStringLiteral("Meu Título Fixo Manual"));

        // Case 3: HTTP 500 keeps clean heuristic fallback intact
        mode = TitleMode::Http500;
        env.ctrl->newChat(0);
        const qint64 chat3 = env.ctrl->currentChatId();
        env.ctrl->sendUserMessage(QStringLiteral("/home/dfdx047/AndroidStudioProjects/Tessella ajustar tema escuro"));
        const QString fallback3 = env.ctrl->currentChatTitle();
        QVERIFY(fallback3.contains(QStringLiteral("Tessella")));
        QTRY_VERIFY_WITH_TIMEOUT(!env.ctrl->isGenerating(), 4000);
        QTest::qWait(200);
        QCOMPARE(env.ctrl->currentChatTitle(), fallback3);
        QCOMPARE(env.db.getChat(chat3)->title, fallback3);

        // Case 4: Timeout keeps clean heuristic fallback intact and never hangs
        mode = TitleMode::Timeout;
        env.ctrl->newChat(0);
        const qint64 chat4 = env.ctrl->currentChatId();
        env.ctrl->sendUserMessage(QStringLiteral("https://github.com/dfdx047/dfdx047-ia-local revisar CMake"));
        const QString fallback4 = env.ctrl->currentChatTitle();
        QVERIFY(fallback4.contains(QStringLiteral("dfdx047-ia-local")));
        QTRY_VERIFY_WITH_TIMEOUT(!env.ctrl->isGenerating(), 4000);
        QTRY_COMPARE_WITH_TIMEOUT(env.ctrl->titleGeneratingChatId(), qint64(0), 2500);
        QCOMPARE(env.ctrl->currentChatTitle(), fallback4);
        QCOMPARE(env.db.getChat(chat4)->title, fallback4);

        // Case 5: Manual on-demand "Gerar título com IA" works on old messy chats
        mode = TitleMode::Ok;
        env.ctrl->renameChat(chat3, QStringLiteral("/home/dfdx047/messy_old_chat"));
        env.ctrl->regenerateChatTitleWithAi(chat3);
        QTRY_COMPARE_WITH_TIMEOUT(env.db.getChat(chat3)->title, QStringLiteral("Correção Gradle do Tessella"), 4000);
    }

    void testUiE2ePopoversAndZeroQmlWarnings()
    {
        const QString appBin = QStringLiteral(CMAKE_BINARY_DIR_PATH "/dfdx047-ai");
        if (!QFileInfo::exists(appBin)) {
            QSKIP("dfdx047-ai binary not built yet");
        }

        auto runMode = [&](const QString& theme, const QString& size) {
            QTemporaryDir td;
            QVERIFY(td.isValid());
            QProcess proc;
            QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
            pe.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            proc.setProcessEnvironment(pe);
            proc.setProcessChannelMode(QProcess::MergedChannels);
            proc.start(appBin, {
                QStringLiteral("--ui-v120-test"),
                QStringLiteral("--data-dir"), td.path(),
                QStringLiteral("--theme"), theme,
                QStringLiteral("--window-size"), size
            });
            QVERIFY2(proc.waitForFinished(30000), "dfdx047-ai --ui-v120-test timed out");
            const QString out = QString::fromUtf8(proc.readAll());
            QVERIFY2(proc.exitCode() == 0, qPrintable(QStringLiteral("Exit %1 (%2 %3):\n%4").arg(proc.exitCode()).arg(theme, size, out)));
            QVERIFY2(out.contains(QStringLiteral("V120_E2E_OK")), qPrintable(out));
            QVERIFY2(!out.contains(QStringLiteral("TypeError:")), qPrintable(out));
            QVERIFY2(!out.contains(QStringLiteral("ReferenceError:")), qPrintable(out));
            QVERIFY2(!out.contains(QStringLiteral("Binding loop")), qPrintable(out));
            QVERIFY2(!out.contains(QStringLiteral("qrc:/qt/qml/DFDX047")), qPrintable(out));
        };

        runMode(QStringLiteral("liquid_glass"), QStringLiteral("1280x820"));
        runMode(QStringLiteral("solid"), QStringLiteral("1280x820"));
        runMode(QStringLiteral("liquid_glass"), QStringLiteral("940x620"));
    }
};

QTEST_MAIN(TestMoveChatAndSmartTitles)
#include "test_move_chat_and_smart_titles.moc"
