// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "agent/AgentRunner.h"
#include "core/AppController.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/FileExporter.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/HubClient.h"
#include "network/LlmClient.h"
#include "network/WebTools.h"
#include "platform/PlatformBridge.h"
#include "stt/SpeechController.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QtTest/QtTest>
#include <signal.h>

using namespace dfdx;

class TestMessageActionsV140 : public QObject {
    Q_OBJECT
private slots:
    void testBranchChatFromMessagePreservesOriginalAndClonesExactly()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/v140_branch");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ProjectRecord proj;
        proj.name = QStringLiteral("Projeto Glimmer");
        proj.memoryMode = MemoryMode::ProjectOnly;
        const int64_t projId = db.createProject(proj);
        QVERIFY(projId > 0);

        ChatRecord src;
        src.projectId = projId;
        src.title = QStringLiteral("Arquitetura GPU");
        src.memoryModeOverride = QStringLiteral("project_only");
        src.reasoningEffort = QStringLiteral("xhigh");
        src.executionMode = QStringLiteral("agent");
        src.contextLimit = 131072;
        const int64_t srcChatId = db.createChat(src);
        QVERIFY(srcChatId > 0);

        MessageRecord m1;
        m1.chatId = srcChatId;
        m1.role = QStringLiteral("user");
        m1.content = QStringLiteral("Pergunta 1");
        m1.attachmentsJson = QStringLiteral("[{\"name\":\"doc.md\",\"kind\":\"file\"}]");
        const int64_t id1 = db.insertMessage(m1);

        MessageRecord m2;
        m2.chatId = srcChatId;
        m2.role = QStringLiteral("assistant");
        m2.content = QStringLiteral("Passo 1\n\nResposta final 1");
        m2.segmentsJson = QStringLiteral("[{\"type\":\"text\",\"text\":\"Passo 1\"},{\"type\":\"tool\",\"toolCallId\":\"t1\"},{\"type\":\"text\",\"text\":\"Resposta final 1\"}]");
        m2.toolCallsJson = QStringLiteral("[{\"id\":\"t1\",\"name\":\"read_file\",\"status\":\"done\"}]");
        const int64_t id2 = db.insertMessage(m2);

        MessageRecord m3;
        m3.chatId = srcChatId;
        m3.role = QStringLiteral("user");
        m3.content = QStringLiteral("Pergunta 2 (não deve entrar na ramificação de m2)");
        const int64_t id3 = db.insertMessage(m3);

        MessageRecord m4;
        m4.chatId = srcChatId;
        m4.role = QStringLiteral("assistant");
        m4.content = QStringLiteral("Resposta 2");
        const int64_t id4 = db.insertMessage(m4);
        QVERIFY(id1 > 0 && id2 > 0 && id3 > 0 && id4 > 0);

        // Set a compaction anchor BEFORE m2 so branching at m2 preserves it with mapped ID
        QVERIFY(db.updateChatCompaction(srcChatId, id1, QStringLiteral("Resumo prévio"), 1));

        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);
        ctrl.selectChat(srcChatId);

        const qint64 branchId = ctrl.branchChatFromMessage(id2);
        QVERIFY(branchId > 0);
        QVERIFY(branchId != srcChatId);
        QCOMPARE(ctrl.currentChatId(), branchId);
        QVERIFY(ctrl.statusNotice().contains(QStringLiteral("ramificada"), Qt::CaseInsensitive));

        // Verify original chat is 100% untouched
        const auto origAfter = db.getChat(srcChatId);
        QVERIFY(origAfter.has_value());
        QCOMPARE(origAfter->title, QStringLiteral("Arquitetura GPU"));
        const auto origMsgs = db.listMessages(srcChatId);
        QCOMPARE(origMsgs.size(), 4);

        // Verify branched chat inherited project, settings, compaction anchor, and cloned exact 2 messages
        const auto brChat = db.getChat(branchId);
        QVERIFY(brChat.has_value());
        QCOMPARE(brChat->projectId, std::optional<int64_t>(projId));
        QCOMPARE(brChat->title, QStringLiteral("Ramificação: Arquitetura GPU"));
        QCOMPARE(brChat->memoryModeOverride, QStringLiteral("project_only"));
        QCOMPARE(brChat->reasoningEffort, QStringLiteral("xhigh"));
        QCOMPARE(brChat->contextLimit, 131072);
        QCOMPARE(brChat->compactionSummary, QStringLiteral("Resumo prévio"));
        QCOMPARE(brChat->compactionCount, 1);

        const auto brMsgs = db.listMessages(branchId);
        QCOMPARE(brMsgs.size(), 2);
        QCOMPARE(brMsgs[0].content, QStringLiteral("Pergunta 1"));
        QCOMPARE(brMsgs[0].attachmentsJson, m1.attachmentsJson);
        QCOMPARE(brMsgs[1].content, m2.content);
        QCOMPARE(brMsgs[1].segmentsJson, m2.segmentsJson);
        QCOMPARE(brMsgs[1].toolCallsJson, m2.toolCallsJson);
        QCOMPARE(brChat->compactedBeforeMessageId, brMsgs[0].id);
    }

    void testSpeechControllerMarkdownCleaningAndNoOrphanLifecycle()
    {
        const QString md = QStringLiteral(
            "## Resumo Técnico\n\n"
            "Veja o **resultado** em [Documentação](https://example.com) usando `basalt-bench`.\n\n"
            "```python\n"
            "def f(x):\n"
            "    return x * 2\n"
            "```\n\n"
            "| Modelo | tok/s |\n"
            "| --- | ---: |\n"
            "| Qwen4 | 195 |\n"
            "| Glimmer | 142 |\n\n"
            "- Item final com *ênfase*."
        );

        const QString cleaned = SpeechController::cleanMarkdownForSpeech(md);
        QVERIFY(!cleaned.contains(QStringLiteral("##")));
        QVERIFY(!cleaned.contains(QStringLiteral("**")));
        QVERIFY(!cleaned.contains(QStringLiteral("```")));
        QVERIFY(!cleaned.contains(QStringLiteral("https://example.com")));
        QVERIFY(!cleaned.contains(QStringLiteral("|")));
        QVERIFY(cleaned.contains(QStringLiteral("Resumo Técnico")));
        QVERIFY(cleaned.contains(QStringLiteral("Documentação")));
        QVERIFY(cleaned.contains(QStringLiteral("Bloco de código em Python omitido.")));
        QVERIFY(cleaned.contains(QStringLiteral("Tabela omitida.")));
        QVERIFY(cleaned.contains(QStringLiteral("Item final com ênfase.")));

        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/v140_tts");
        QDir(work).removeRecursively();
        QDir().mkpath(work);
        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));

        SpeechController speech(&settings);
        speech.setCustomTestCommand(QStringLiteral("/bin/sleep"), {QStringLiteral("10")});

        // Start speaking message 101
        speech.toggleSpeak(101, QStringLiteral("Texto de teste em voz alta."));
        QVERIFY(speech.speaking());
        QCOMPARE(speech.activeMessageId(), qint64(101));
        const qint64 pid1 = speech.activeProcessPid();
        QVERIFY(pid1 > 0);

        // Switching to message 202 must terminate pid1 immediately (zero orphans)
        speech.toggleSpeak(202, QStringLiteral("Segunda mensagem falada."));
        QVERIFY(speech.speaking());
        QCOMPARE(speech.activeMessageId(), qint64(202));
        const qint64 pid2 = speech.activeProcessPid();
        QVERIFY(pid2 > 0 && pid2 != pid1);
        QVERIFY2(::kill(static_cast<pid_t>(pid1), 0) != 0, "Previous TTS process leaked after switching message!");

        // Toggling same message stops cleanly with zero orphan processes
        speech.toggleSpeak(202, QStringLiteral("Segunda mensagem falada."));
        QVERIFY(!speech.speaking());
        QCOMPARE(speech.activeMessageId(), qint64(0));
        QVERIFY2(::kill(static_cast<pid_t>(pid2), 0) != 0, "TTS process leaked after stop()!");
    }

    void testMessageExportsMdHtmlTxtPdfDocxAndShareableCard()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/v140_exports");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        settings.setRepoDir(QStringLiteral(REPO_ROOT_DIR));
        Database db;
        QVERIFY(db.open(settings.databasePath()));

        ChatRecord c;
        c.title = QStringLiteral("Relatório Exportação");
        const int64_t cid = db.createChat(c);
        MessageRecord u;
        u.chatId = cid;
        u.role = QStringLiteral("user");
        u.content = QStringLiteral("Gere um resumo em Markdown.");
        db.insertMessage(u);

        MessageRecord a;
        a.chatId = cid;
        a.role = QStringLiteral("assistant");
        a.content = QStringLiteral(
            "# Título Principal\n\n"
            "Parágrafo com **negrito**, `código` e [link](https://example.org).\n\n"
            "- Ponto A\n- Ponto B\n"
        );
        const int64_t aid = db.insertMessage(a);

        auto platform = PlatformBridge::create();
        LlmClient llm(&settings);
        MessageModel msgModel;
        MemoryManager memMgr(&settings, &db);
        WebTools web(&settings);
        AgentRunner agent(&memMgr, &web);
        AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);
        ctrl.selectChat(cid);

        // Rich & plain copy helpers
        const QString plain = AppController::stripMarkdownToPlainText(a.content);
        QVERIFY(plain.contains(QStringLiteral("Título Principal")));
        QVERIFY(!plain.contains(QStringLiteral("**")));
        const QString html = AppController::markdownToRichHtml(a.content);
        QVERIFY(html.contains(QStringLiteral("<html"), Qt::CaseInsensitive));
        QVERIFY(html.contains(QStringLiteral("negrito")));

        // Export .md, .html, .txt, .pdf, .docx
        const QString mdOut = ctrl.exportMessageToPath(aid, QStringLiteral("md"), work + QStringLiteral("/out.md"));
        QVERIFY(!mdOut.isEmpty() && QFileInfo(mdOut).size() > 20);

        const QString htmlOut = ctrl.exportMessageToPath(aid, QStringLiteral("html"), work + QStringLiteral("/out.html"));
        QVERIFY(!htmlOut.isEmpty() && QFileInfo(htmlOut).size() > 100);
        {
            QFile f(htmlOut);
            QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
            const QString txt = QString::fromUtf8(f.readAll());
            QVERIFY(txt.contains(QStringLiteral("<!DOCTYPE html>")));
            QVERIFY(txt.contains(QStringLiteral("Relatório Exportação")));
        }

        const QString txtOut = ctrl.exportMessageToPath(aid, QStringLiteral("txt"), work + QStringLiteral("/out.txt"));
        QVERIFY(!txtOut.isEmpty() && QFileInfo(txtOut).size() > 20);

        const QString pdfOut = ctrl.exportMessageToPath(aid, QStringLiteral("pdf"), work + QStringLiteral("/out.pdf"));
        QVERIFY(!pdfOut.isEmpty() && QFileInfo(pdfOut).size() > 200);
        {
            QFile f(pdfOut);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY(f.read(5).startsWith("%PDF-"));
        }

        const QString docxOut = ctrl.exportMessageToPath(aid, QStringLiteral("docx"), work + QStringLiteral("/out.docx"));
        QVERIFY(!docxOut.isEmpty() && QFileInfo(docxOut).size() > 200);
        {
            QFile f(docxOut);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.read(2), QByteArray("PK"));
        }

        // Shareable HTML card + conversation export up to message
        const QString cardOut = ctrl.exportShareableCardHtml(aid, work + QStringLiteral("/card.html"));
        QVERIFY(!cardOut.isEmpty() && QFileInfo(cardOut).size() > 300);
        {
            QFile f(cardOut);
            QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
            QVERIFY(QString::fromUtf8(f.readAll()).contains(QStringLiteral("DFDX047 · IA Local")));
        }

        const QString convMd = ctrl.exportConversationUntilMessage(aid, QStringLiteral("md"), work + QStringLiteral("/conv.md"));
        QVERIFY(!convMd.isEmpty() && QFileInfo(convMd).size() > 50);
        const QString convHtml = ctrl.exportConversationUntilMessage(aid, QStringLiteral("html"), work + QStringLiteral("/conv.html"));
        QVERIFY(!convHtml.isEmpty() && QFileInfo(convHtml).size() > 300);
    }

    void testHubClientSupportsGlimmerLabelAndStatus()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/v140_hub");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        AppSettings settings(QStringLiteral("/mnt/jogos/IA Local"), work + QStringLiteral("/data"));
        HubClient hub(&settings);
        const QByteArray statusJson = R"({"engine":"glimmer","profile":"glimmer-256k","port":8080,"healthy":true,"loading":false,"switching":false})";
        QVERIFY(hub.applyStatusJson(statusJson));
        QCOMPARE(hub.activeEngine(), QStringLiteral("glimmer"));
        QCOMPARE(hub.activeLabel(), QStringLiteral("Muse Glimmer 1.5"));
        QCOMPARE(hub.endpointForEngine(QStringLiteral("glimmer")), QStringLiteral("http://127.0.0.1:8080"));
    }
};

QTEST_MAIN(TestMessageActionsV140)
#include "test_message_actions_v140.moc"
