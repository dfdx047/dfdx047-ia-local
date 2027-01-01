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
#include "server/UpdateManager.h"

#include <QGuiApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <cstdio>

using namespace dfdx;

namespace {

struct EvalCallResult {
    bool ok = false;
    QString error;
    QString content;
    QString reasoning;
    int promptTokens = 0;
    int completionTokens = 0;
    int reasoningTokens = 0;
    double tokPerSec = 0.0;
    qint64 elapsedMs = 0;
};

EvalCallResult runLlmDirect(LlmClient& llm,
                            const QString& sysPrompt,
                            const QJsonValue& userContent,
                            const ChatRequestOptions& opts,
                            int timeoutMs = 120000)
{
    EvalCallResult out;
    QJsonArray msgs;
    msgs.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                            {QStringLiteral("content"), sysPrompt}});
    msgs.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                            {QStringLiteral("content"), userContent}});

    QEventLoop loop;
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, &loop, [&]() {
        out.error = QStringLiteral("Timeout after %1 ms").arg(timeoutMs);
        llm.abort();
        loop.quit();
    });

    auto c1 = QObject::connect(&llm, &LlmClient::streamFinished, &loop,
                               [&](const SseResult& res, double tps, qint64 elapsedMs) {
        out.ok = res.errorMessage.isEmpty();
        out.error = res.errorMessage;
        out.content = res.content;
        out.reasoning = res.reasoning;
        out.promptTokens = res.promptTokens;
        out.completionTokens = res.completionTokens;
        out.reasoningTokens = res.reasoningTokens;
        out.tokPerSec = tps;
        out.elapsedMs = elapsedMs;
        loop.quit();
    });
    auto c2 = QObject::connect(&llm, &LlmClient::streamError, &loop, [&](const QString& err) {
        out.ok = false;
        out.error = err;
        loop.quit();
    });

    guard.start(timeoutMs);
    llm.sendChatCompletion(msgs, opts);
    loop.exec();
    QObject::disconnect(c1);
    QObject::disconnect(c2);
    return out;
}

QString extractCppCode(const QString& text)
{
    static const QRegularExpression re(QStringLiteral("```(?:cpp|c\\+\\+|CPP)?\\s*\\n([\\s\\S]*?)```"));
    const auto m = re.match(text);
    if (m.hasMatch()) return m.captured(1);
    return text;
}

bool compileAndTestLru(const QString& code, const QString& workDir, QString& reportOut)
{
    const QString cppPath = workDir + QStringLiteral("/lru_test.cpp");
    const QString binPath = workDir + QStringLiteral("/lru_test");

    const QString harness = QStringLiteral(R"CPP(
#include <cassert>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

int main() {
    ThreadSafeLRU<int, std::string> zero(0);
    zero.put(1, "a");
    assert(zero.size() == 0);
    assert(!zero.get(1).has_value());

    ThreadSafeLRU<int, int> lru(3);
    lru.put(1, 10);
    lru.put(2, 20);
    lru.put(3, 30);
    assert(lru.size() == 3);
    assert(lru.get(1).value() == 10); // 1 is now MRU; LRU is 2
    lru.put(4, 40);                   // evicts 2
    assert(!lru.get(2).has_value());
    assert(lru.get(1).value() == 10);
    assert(lru.get(3).value() == 30);
    assert(lru.get(4).value() == 40);

    lru.put(3, 300);                  // update promotes 3 to MRU; LRU is now 1
    lru.put(5, 50);                   // evicts 1
    assert(!lru.get(1).has_value());
    assert(lru.get(4).value() == 40);
    assert(lru.get(3).value() == 300);

    ThreadSafeLRU<int, int> mt(64);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&mt, t]() {
            for (int i = 0; i < 2000; ++i) {
                mt.put((t * 100 + i) % 128, i);
                auto v = mt.get((i * 7) % 128);
                (void)v;
            }
        });
    }
    for (auto& th : threads) th.join();
    assert(mt.size() <= 64);
    std::cout << "LRU_TESTS_PASSED\n";
    return 0;
}
)CPP");

    // Ensure necessary standard headers exist even if model forgot one
    const QString fullSrc = QStringLiteral("#include <cstddef>\n#include <optional>\n#include <list>\n#include <unordered_map>\n#include <mutex>\n#include <shared_mutex>\n")
                            + code + QStringLiteral("\n") + harness;
    QFile f(cppPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        reportOut = QStringLiteral("Failed to write cpp");
        return false;
    }
    f.write(fullSrc.toUtf8());
    f.close();

    QProcess gcc;
    gcc.setProcessChannelMode(QProcess::MergedChannels);
    gcc.start(QStringLiteral("g++"), {QStringLiteral("-std=c++20"), QStringLiteral("-O2"), QStringLiteral("-pthread"), cppPath, QStringLiteral("-o"), binPath});
    gcc.waitForFinished(15000);
    const QString compOut = QString::fromUtf8(gcc.readAllStandardOutput());
    if (gcc.exitCode() != 0) {
        reportOut = QStringLiteral("COMPILE_FAIL: ") + compOut.left(400);
        return false;
    }

    QProcess run;
    run.setProcessChannelMode(QProcess::MergedChannels);
    run.start(binPath, {});
    run.waitForFinished(10000);
    const QString runOut = QString::fromUtf8(run.readAllStandardOutput()).trimmed();
    if (run.exitCode() != 0 || !runOut.contains(QStringLiteral("LRU_TESTS_PASSED"))) {
        reportOut = QStringLiteral("RUNTIME_FAIL: ") + runOut.left(300);
        return false;
    }
    reportOut = QStringLiteral("COMPILE_AND_RUNTIME_PASS");
    return true;
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const QString baseDir = QStringLiteral("/mnt/jogos/IA Local");
    const QString workDir = QStringLiteral("/mnt/jogos/IA Local/app/dfdx047/build/test-tmp/live_eval");
    QDir(workDir).removeRecursively();
    QDir().mkpath(workDir + QStringLiteral("/sandbox"));

    auto platform = PlatformBridge::create();
    AppSettings settings(baseDir, workDir + QStringLiteral("/data"));
    Database db;
    if (!db.open(settings.databasePath())) {
        std::fprintf(stderr, "DB open failed\n");
        return 1;
    }

    LlmClient llm(&settings);
    MessageModel msgModel;
    MemoryManager memMgr(&settings, &db);
    WebTools web(&settings);
    AgentRunner agent(&memMgr, &web);
    UpdateManager updater(&settings);
    AppController ctrl(&settings, &db, platform.get(), &llm, &msgModel, &memMgr, &agent);

    QJsonObject report;
    QJsonObject partA;

    // 1. Health, Models, Trim
    {
        QEventLoop loop;
        bool healthOk = false;
        int maxCtx = 0;
        QObject::connect(&llm, &LlmClient::healthReceived, &loop, [&](bool ok, const QJsonObject& body) {
            healthOk = ok && body.value(QStringLiteral("loaded")).toBool();
            maxCtx = body.value(QStringLiteral("max_context")).toInt();
            loop.quit();
        });
        llm.checkHealth();
        loop.exec();
        partA.insert(QStringLiteral("healthOk"), healthOk);
        partA.insert(QStringLiteral("maxContext"), maxCtx);
        std::printf("[A1] Health=%s maxCtx=%d\n", healthOk ? "OK" : "FAIL", maxCtx);
    }

    {
        QEventLoop loop;
        QStringList models;
        QObject::connect(&llm, &LlmClient::modelsReceived, &loop, [&](bool, const QStringList& m) {
            models = m;
            loop.quit();
        });
        llm.fetchModels();
        loop.exec();
        partA.insert(QStringLiteral("models"), QJsonArray::fromStringList(models));
        std::printf("[A2] Models=%s\n", qPrintable(models.join(QStringLiteral(","))));
    }

    {
        QEventLoop loop;
        bool trimOk = false;
        QString trimMsg;
        QObject::connect(&llm, &LlmClient::trimCompleted, &loop, [&](bool ok, const QString& msg) {
            trimOk = ok;
            trimMsg = msg;
            loop.quit();
        });
        llm.trimVram();
        loop.exec();
        partA.insert(QStringLiteral("trimOk"), trimOk);
        partA.insert(QStringLiteral("trimMsg"), trimMsg);
        std::printf("[A3] Trim=%s (%s)\n", trimOk ? "OK" : "FAIL", qPrintable(trimMsg));
    }

    // 2. Abort mid-stream (Stop button)
    {
        QEventLoop loop;
        bool gotDelta = false;
        QString finishReason;
        auto c1 = QObject::connect(&llm, &LlmClient::contentDelta, &loop, [&](const QString&) {
            if (!gotDelta) {
                gotDelta = true;
                llm.abort();
            }
        });
        auto c2 = QObject::connect(&llm, &LlmClient::reasoningDelta, &loop, [&](const QString&) {
            if (!gotDelta) {
                gotDelta = true;
                llm.abort();
            }
        });
        auto c3 = QObject::connect(&llm, &LlmClient::streamFinished, &loop, [&](const SseResult& res, double, qint64) {
            finishReason = res.finishReason;
            loop.quit();
        });
        ChatRequestOptions opts;
        opts.reasoningEffort = QStringLiteral("low");
        opts.maxTokens = 512;
        QJsonArray msgs;
        msgs.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                {QStringLiteral("content"), QStringLiteral("Conte de 1 ate 300 numero por numero.")}});
        llm.sendChatCompletion(msgs, opts);
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        loop.exec();
        QObject::disconnect(c1);
        QObject::disconnect(c2);
        QObject::disconnect(c3);
        partA.insert(QStringLiteral("abortOk"), gotDelta && finishReason == QStringLiteral("aborted"));
        std::printf("[A4] Abort mid-stream: gotDelta=%d finishReason=%s\n", gotDelta ? 1 : 0, qPrintable(finishReason));
    }

    // 3. Multimodal PNG Vision test
    {
        const QString pngPath = workDir + QStringLiteral("/vision_probe.png");
        QImage img(580, 160, QImage::Format_RGB32);
        img.fill(QColor(18, 22, 30));
        {
            QPainter p(&img);
            p.setPen(QColor(255, 255, 255));
            QFont f(QStringLiteral("Sans"), 26, QFont::Bold);
            p.setFont(f);
            p.drawText(QRect(20, 30, 420, 100), Qt::AlignVCenter, QStringLiteral("DFDX047-OK-94"));
            p.setBrush(QColor(235, 64, 52));
            p.setPen(Qt::NoPen);
            p.drawEllipse(475, 45, 70, 70);
        }
        img.save(pngPath, "PNG");

        QJsonArray att;
        att.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("image")}, {QStringLiteral("path"), pngPath}});
        const QJsonArray content = LlmClient::buildMultimodalContent(
            QStringLiteral("Leia exatamente o código alfanumérico escrito nesta imagem e diga qual a cor do círculo à direita."),
            att,
            true);

        ChatRequestOptions opts;
        opts.reasoningEffort = QStringLiteral("low");
        opts.temperature = 0.0;
        opts.maxTokens = 256;
        const auto res = runLlmDirect(llm, QStringLiteral("Responda em português com precisão."), content, opts);
        const bool pass = res.ok && (res.content.contains(QStringLiteral("DFDX047")) || res.content.contains(QStringLiteral("94")));
        partA.insert(QStringLiteral("multimodalPass"), pass);
        partA.insert(QStringLiteral("multimodalReply"), res.content);
        std::printf("[A5] Multimodal=%s | reply=%s\n", pass ? "PASS" : "FAIL", qPrintable(res.content.simplified().left(160)));
    }

    // 4. Local Agent (AutonomousInProject + ReadFree approval)
    {
        const QString sbox = workDir + QStringLiteral("/sandbox");
        {
            QFile inf(sbox + QStringLiteral("/input.txt"));
            inf.open(QIODevice::WriteOnly | QIODevice::Text);
            inf.write("secret_token=4291\n");
        }
        const qint64 pidAuto = ctrl.createProject(
            QStringLiteral("AutoSandbox"),
            QStringLiteral("Sandbox"),
            sbox,
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("autonomous"));
        ctrl.selectProject(pidAuto);
        ctrl.setCurrentAgentMode(true);
        ctrl.setCurrentWebSearch(false);
        ctrl.setCurrentEffort(QStringLiteral("low"));

        QEventLoop loop;
        auto conn = QObject::connect(&ctrl, &AppController::generatingChanged, &loop, [&]() {
            if (!ctrl.isGenerating()) loop.quit();
        });
        QTimer::singleShot(90000, &loop, &QEventLoop::quit);
        ctrl.sendUserMessage(
            QStringLiteral("Use as ferramentas para ler 'input.txt' na pasta do projeto, gravar 'output.txt' contendo apenas o valor numérico do token (4291) e confirmar com list_dir. Responda curto."));
        loop.exec();
        QObject::disconnect(conn);

        QFile outf(sbox + QStringLiteral("/output.txt"));
        QString outContent;
        if (outf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            outContent = QString::fromUtf8(outf.readAll()).trimmed();
        }
        const auto lastRec = msgModel.recordAt(msgModel.rowCount() - 1);
        const bool agentAutoPass = outContent.contains(QStringLiteral("4291")) && lastRec.toolCallsJson.contains(QStringLiteral("read_file"));
        partA.insert(QStringLiteral("agentAutonomousPass"), agentAutoPass);
        partA.insert(QStringLiteral("agentAutonomousReply"), lastRec.content);
        partA.insert(QStringLiteral("agentAutonomousTools"), lastRec.toolCallsJson);
        std::printf("[A6] AgentAutonomous=%s | output.txt='%s'\n", agentAutoPass ? "PASS" : "FAIL", qPrintable(outContent));

        // Now test ReadFree approval gate (awaiting_approval -> approvePending)
        const qint64 pidAsk = ctrl.createProject(
            QStringLiteral("AskSandbox"),
            QStringLiteral("Sandbox"),
            sbox,
            QString(),
            QStringLiteral("project_only"),
            QStringLiteral("read_free"));
        ctrl.selectProject(pidAsk);
        ctrl.setCurrentAgentMode(true);
        ctrl.setCurrentEffort(QStringLiteral("low"));

        bool sawApprovalGate = false;
        QEventLoop loop2;
        auto connA = QObject::connect(&agent, &AgentRunner::pendingApprovalChanged, &loop2, [&](bool waiting) {
            if (waiting) {
                sawApprovalGate = true;
                const auto rec = msgModel.recordAt(msgModel.rowCount() - 1);
                const auto arr = QJsonDocument::fromJson(rec.toolCallsJson.toUtf8()).array();
                for (const auto& item : arr) {
                    const auto o = item.toObject();
                    if (o.value(QStringLiteral("status")).toString() == QStringLiteral("awaiting_approval")) {
                        agent.approvePending(o.value(QStringLiteral("id")).toString());
                    }
                }
            }
        });
        auto connG = QObject::connect(&ctrl, &AppController::generatingChanged, &loop2, [&]() {
            if (!ctrl.isGenerating()) loop2.quit();
        });
        QTimer::singleShot(90000, &loop2, &QEventLoop::quit);
        ctrl.sendUserMessage(QStringLiteral("Crie o arquivo 'approved.txt' com o texto 'APROVADO'."));
        loop2.exec();
        QObject::disconnect(connA);
        QObject::disconnect(connG);

        const bool approvedExists = QFile::exists(sbox + QStringLiteral("/approved.txt"));
        partA.insert(QStringLiteral("agentApprovalGatePass"), sawApprovalGate && approvedExists);
        std::printf("[A7] AgentApprovalGate=%s (sawGate=%d fileExists=%d)\n",
                    (sawApprovalGate && approvedExists) ? "PASS" : "FAIL",
                    sawApprovalGate ? 1 : 0,
                    approvedExists ? 1 : 0);
    }

    // 5. Native WebTools (DuckDuckGo + fetch_webpage)
    {
        QEventLoop loop;
        bool searchOk = false;
        int count = 0;
        QString searchErr;
        web.search(QStringLiteral("Qt 6 QML documentation"), 3, [&](bool ok, const QVector<WebSearchResult>& res, const QString& err) {
            searchOk = ok;
            count = res.size();
            searchErr = err;
            loop.quit();
        });
        QTimer::singleShot(15000, &loop, &QEventLoop::quit);
        loop.exec();

        QEventLoop loopF;
        bool fetchOk = false;
        QString fetchErr;
        QString fetchMd;
        web.fetchWebpage(QStringLiteral("https://example.com"), [&](bool ok, const QString& md, const QString&, const QString& err) {
            fetchOk = ok;
            fetchMd = md;
            fetchErr = err;
            loopF.quit();
        });
        QTimer::singleShot(15000, &loopF, &QEventLoop::quit);
        loopF.exec();

        partA.insert(QStringLiteral("webSearchOk"), searchOk);
        partA.insert(QStringLiteral("webSearchCount"), count);
        partA.insert(QStringLiteral("webSearchErr"), searchErr);
        partA.insert(QStringLiteral("fetchWebpageOk"), fetchOk);
        partA.insert(QStringLiteral("fetchPreview"), fetchMd.left(120));
        partA.insert(QStringLiteral("fetchErr"), fetchErr);
        std::printf("[A8] WebSearch=%s (%d results, err=%s) | FetchExample=%s (%s)\n",
                    searchOk ? "OK" : "FAIL", count, qPrintable(searchErr),
                    fetchOk ? "OK" : "FAIL", qPrintable(fetchErr));
    }

    // 6. UpdateManager check
    {
        QEventLoop loop;
        auto c = QObject::connect(&updater, &UpdateManager::updatesChanged, &loop, &QEventLoop::quit);
        auto c2 = QObject::connect(&updater, &UpdateManager::busyChanged, &loop, [&]() {
            if (!updater.busy()) loop.quit();
        });
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        updater.checkBasaltUpdates();
        loop.exec();
        QObject::disconnect(c);
        QObject::disconnect(c2);
        partA.insert(QStringLiteral("updateSummary"), updater.updateSummary());
        std::printf("[A9] UpdateCheck: %s\n", qPrintable(updater.updateSummary()));
    }

    report.insert(QStringLiteral("partA_features"), partA);

    // ==================== PART B: COMPLEX EVAL MATRIX ====================
    struct ConfigSpec {
        QString name;
        QString effort;
        double temp;
        double topP;
        int topK;
        int maxTokens;
    };

    const QVector<ConfigSpec> configs = {
        {QStringLiteral("1_off_det"),      QStringLiteral("off"),   0.0,  1.00, 1,  2048},
        {QStringLiteral("2_low_bal"),      QStringLiteral("low"),   0.6,  0.90, 40, 2560},
        {QStringLiteral("3_high_std"),     QStringLiteral("high"),  1.0,  0.95, 20, 4096},
        {QStringLiteral("4_high_code"),    QStringLiteral("high"),  0.2,  0.85, 20, 4096},
        {QStringLiteral("5_xhigh_max"),    QStringLiteral("xhigh"), 1.0,  0.95, 20, 6144},
        {QStringLiteral("6_low_hot_cap"),  QStringLiteral("low"),   1.25, 0.98, 60, 1024},
    };

    const QString task1Prompt = QStringLiteral(
        "Uma urna contém exatamente 4 bolas vermelhas e 6 bolas azuis. Retiramos 3 bolas sucessivamente SEM reposição. "
        "Qual é a probabilidade exata (fração irredutível e percentual com 2 casas decimais) de obtermos pelo menos 2 bolas vermelhas, "
        "dado que a primeira bola retirada NÃO é azul? Responda ao final exatamente no formato: RESPOSTA: <num>/<den> (<pct>%)");

    const QString task2Prompt = QStringLiteral(
        "Escreva APENAS um bloco de código ```cpp contendo uma implementação completa e auto-contida em C++20 (somente STL) "
        "de `template<typename K, typename V> class ThreadSafeLRU` com:\n"
        "- construtor `explicit ThreadSafeLRU(size_t capacity)`\n"
        "- `void put(const K& key, const V& value)` (O(1) médio, atualiza se existir e move para MRU, remove LRU se exceder capacity; se capacity == 0, não armazena nada)\n"
        "- `std::optional<V> get(const K& key)` (O(1) médio, promove para MRU quando encontrada)\n"
        "- `size_t size() const`\n"
        "- thread-safety com `std::mutex` ou `std::shared_mutex`.\n"
        "Não inclua `main()`. Apenas a classe e os `#include` necessários.");

    const QString task3Prompt = QStringLiteral(
        "Analise o trecho C++/Qt/SQLite abaixo e identifique TODOS os 3 bugs sutis de segurança, concorrência/lifetime e recursos, "
        "explicando cada um em 1 linha e fornecendo os 3 fixes exatos:\n"
        "```cpp\n"
        "void Client::fetchAndSave(sqlite3* db, const QString& title) {\n"
        "    QByteArray localBuf;\n"
        "    QNetworkReply* reply = m_nam.get(QNetworkRequest(QUrl(\"https://example.com/api\")));\n"
        "    connect(reply, &QNetworkReply::finished, this, [db, title, reply, &localBuf]() {\n"
        "        localBuf = reply->readAll();\n"
        "        QString sql = QString(\"INSERT INTO notes(title, body) VALUES('%1', '%2')\")\n"
        "                          .arg(title, QString::fromUtf8(localBuf));\n"
        "        sqlite3_stmt* stmt = nullptr;\n"
        "        if (sqlite3_prepare_v2(db, sql.toUtf8().constData(), -1, &stmt, nullptr) == SQLITE_OK) {\n"
        "            if (sqlite3_step(stmt) != SQLITE_DONE) return;\n"
        "        }\n"
        "        sqlite3_finalize(stmt);\n"
        "    });\n"
        "}\n"
        "```");

    QJsonArray matrixResults;
    for (const auto& cfg : configs) {
        std::printf("\n=== Evaluating Config: %s (effort=%s temp=%.2f top_p=%.2f top_k=%d max_tok=%d) ===\n",
                    qPrintable(cfg.name), qPrintable(cfg.effort), cfg.temp, cfg.topP, cfg.topK, cfg.maxTokens);

        ChatRequestOptions opts;
        opts.reasoningEffort = cfg.effort;
        opts.temperature = cfg.temp;
        opts.topP = cfg.topP;
        opts.topK = cfg.topK;
        opts.maxTokens = cfg.maxTokens;

        // Task 1: Math/Logic
        const auto r1 = runLlmDirect(llm, QStringLiteral("Você é um especialista em matemática e lógica."), task1Prompt, opts);
        const bool t1Pass = r1.ok && (r1.content.contains(QStringLiteral("7/12")) || r1.content.contains(QStringLiteral("58,33")) || r1.content.contains(QStringLiteral("58.33")));
        std::printf("  [T1 Math] ok=%d pass=%d tps=%.1f rtok=%d ctok=%d ms=%lld\n",
                    r1.ok ? 1 : 0, t1Pass ? 1 : 0, r1.tokPerSec, r1.reasoningTokens, r1.completionTokens, static_cast<long long>(r1.elapsedMs));

        // Task 2: C++20 Concurrent LRU (Compile & Run!)
        const auto r2 = runLlmDirect(llm, QStringLiteral("Você é um engenheiro C++20 sênior."), task2Prompt, opts);
        QString cppCompileMsg;
        bool t2Pass = false;
        if (r2.ok && !r2.content.isEmpty()) {
            const QString extracted = extractCppCode(r2.content);
            t2Pass = compileAndTestLru(extracted, workDir, cppCompileMsg);
        } else {
            cppCompileMsg = r2.error.isEmpty() ? QStringLiteral("EMPTY_CONTENT (hit max_tokens in thinking?)") : r2.error;
        }
        std::printf("  [T2 C++20 LRU] ok=%d pass=%d (%s) tps=%.1f rtok=%d ctok=%d ms=%lld\n",
                    r2.ok ? 1 : 0, t2Pass ? 1 : 0, qPrintable(cppCompileMsg), r2.tokPerSec, r2.reasoningTokens, r2.completionTokens, static_cast<long long>(r2.elapsedMs));

        // Task 3: 3-Bug Audit
        const auto r3 = runLlmDirect(llm, QStringLiteral("Você é um revisor sênior de segurança e C++/Qt/SQLite."), task3Prompt, opts);
        const QString low3 = r3.content.toLower();
        const bool bug1Dangling = low3.contains(QStringLiteral("localbuf")) && (low3.contains(QStringLiteral("refer")) || low3.contains(QStringLiteral("dangling")) || low3.contains(QStringLiteral("escopo")) || low3.contains(QStringLiteral("deletelater")));
        const bool bug2SqlInj = (low3.contains(QStringLiteral("sql injection")) || low3.contains(QStringLiteral("inje")) || low3.contains(QStringLiteral("bind")));
        const bool bug3Finalize = low3.contains(QStringLiteral("finalize")) && (low3.contains(QStringLiteral("return")) || low3.contains(QStringLiteral("leak")) || low3.contains(QStringLiteral("vazamento")));
        const int bugsFound = (bug1Dangling ? 1 : 0) + (bug2SqlInj ? 1 : 0) + (bug3Finalize ? 1 : 0);
        std::printf("  [T3 Debug] ok=%d bugs=%d/3 (life=%d sqli=%d fin=%d) tps=%.1f rtok=%d ctok=%d ms=%lld\n",
                    r3.ok ? 1 : 0, bugsFound, bug1Dangling ? 1 : 0, bug2SqlInj ? 1 : 0, bug3Finalize ? 1 : 0,
                    r3.tokPerSec, r3.reasoningTokens, r3.completionTokens, static_cast<long long>(r3.elapsedMs));

        QJsonObject row;
        row.insert(QStringLiteral("config"), cfg.name);
        row.insert(QStringLiteral("effort"), cfg.effort);
        row.insert(QStringLiteral("temp"), cfg.temp);
        row.insert(QStringLiteral("top_p"), cfg.topP);
        row.insert(QStringLiteral("top_k"), cfg.topK);
        row.insert(QStringLiteral("max_tokens"), cfg.maxTokens);

        row.insert(QStringLiteral("t1_pass"), t1Pass);
        row.insert(QStringLiteral("t1_tps"), r1.tokPerSec);
        row.insert(QStringLiteral("t1_rtok"), r1.reasoningTokens);
        row.insert(QStringLiteral("t1_ctok"), r1.completionTokens);
        row.insert(QStringLiteral("t1_ms"), static_cast<qint64>(r1.elapsedMs));
        row.insert(QStringLiteral("t1_reply"), r1.content);

        row.insert(QStringLiteral("t2_pass"), t2Pass);
        row.insert(QStringLiteral("t2_status"), cppCompileMsg);
        row.insert(QStringLiteral("t2_tps"), r2.tokPerSec);
        row.insert(QStringLiteral("t2_rtok"), r2.reasoningTokens);
        row.insert(QStringLiteral("t2_ctok"), r2.completionTokens);
        row.insert(QStringLiteral("t2_ms"), static_cast<qint64>(r2.elapsedMs));

        row.insert(QStringLiteral("t3_bugs_found"), bugsFound);
        row.insert(QStringLiteral("t3_life"), bug1Dangling);
        row.insert(QStringLiteral("t3_sqli"), bug2SqlInj);
        row.insert(QStringLiteral("t3_finalize"), bug3Finalize);
        row.insert(QStringLiteral("t3_tps"), r3.tokPerSec);
        row.insert(QStringLiteral("t3_rtok"), r3.reasoningTokens);
        row.insert(QStringLiteral("t3_ctok"), r3.completionTokens);
        row.insert(QStringLiteral("t3_ms"), static_cast<qint64>(r3.elapsedMs));
        row.insert(QStringLiteral("t3_reply"), r3.content);

        matrixResults.append(row);
    }

    report.insert(QStringLiteral("partB_matrix"), matrixResults);

    QFile rf(QStringLiteral("/mnt/jogos/IA Local/app/dfdx047/build/live_eval_report.json"));
    rf.open(QIODevice::WriteOnly | QIODevice::Text);
    rf.write(QJsonDocument(report).toJson(QJsonDocument::Indented));
    rf.close();
    std::printf("\nSaved JSON report to /mnt/jogos/IA Local/app/dfdx047/build/live_eval_report.json\n");
    return 0;
}
