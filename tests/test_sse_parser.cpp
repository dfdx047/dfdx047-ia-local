// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/SseParser.h"

#include <QtTest/QtTest>

using namespace dfdx;

class TestSseParser : public QObject {
    Q_OBJECT
private slots:
    void testFragmentedSseReasoningAndToolCalls()
    {
        SseParser parser;

        // Fragment 1: keep-alive + partial data line
        auto e1 = parser.feed(": keep-alive\n\ndata: {\"choices\":[{\"index\":0,\"delta\":{\"reasoning_conte");
        QVERIFY(e1.isEmpty());

        // Fragment 2: complete reasoning + partial content
        auto e2 = parser.feed("nt\":\"Analisando...\"}}]}\n\ndata: {\"choices\":[{\"index\":0,\"delta\":{\"content\":\"Olá \"}}]}\n\n");
        QCOMPARE(e2.size(), 2);
        QCOMPARE(e2[0].type, SseParser::DeltaEvent::ReasoningDelta);
        QCOMPARE(e2[0].text, QStringLiteral("Analisando..."));
        QCOMPARE(e2[1].type, SseParser::DeltaEvent::ContentDelta);
        QCOMPARE(e2[1].text, QStringLiteral("Olá "));

        // Fragment 3: incremental tool_calls across two indices + timings + usage + [DONE]
        const QByteArray frag3 =
            "data: {\"choices\":[{\"index\":0,\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_1\",\"type\":\"function\",\"function\":{\"name\":\"read_file\",\"arguments\":\"\"}}]}}]}\n\n"
            "data: {\"choices\":[{\"index\":0,\"delta\":{\"tool_calls\":[{\"index\":0,\"function\":{\"arguments\":\"{\\\"path\\\":\\\"a.txt\\\"}\"}}]}}]}\n\n"
            "data: {\"choices\":[{\"index\":0,\"delta\":{\"tool_calls\":[{\"index\":1,\"id\":\"call_2\",\"type\":\"function\",\"function\":{\"name\":\"web_search\",\"arguments\":\"{\\\"query\\\":\\\"qt6\\\"}\"}}]}}]}\n\n"
            "data: {\"choices\":[{\"index\":0,\"delta\":{},\"finish_reason\":\"tool_calls\"}],\"usage\":{\"prompt_tokens\":120,\"completion_tokens\":45,\"prompt_tokens_details\":{\"cached_tokens\":80},\"completion_tokens_details\":{\"reasoning_tokens\":20}},\"timings\":{\"predicted_per_second\":182.4}}\n\n"
            "data: [DONE]\n\n";

        auto e3 = parser.feed(frag3);
        QVERIFY(e3.size() >= 4);
        QCOMPARE(e3.last().type, SseParser::DeltaEvent::Finished);
        QCOMPARE(e3.last().finishReason, QStringLiteral("tool_calls"));

        const auto& res = parser.result();
        QVERIFY(res.done);
        QCOMPARE(res.reasoning, QStringLiteral("Analisando..."));
        QCOMPARE(res.content, QStringLiteral("Olá "));
        QCOMPARE(res.toolCalls.size(), 2);
        QCOMPARE(res.toolCalls[0].id, QStringLiteral("call_1"));
        QCOMPARE(res.toolCalls[0].name, QStringLiteral("read_file"));
        QCOMPARE(res.toolCalls[0].arguments, QStringLiteral("{\"path\":\"a.txt\"}"));
        QCOMPARE(res.toolCalls[1].name, QStringLiteral("web_search"));
        QCOMPARE(res.promptTokens, 120);
        QCOMPARE(res.completionTokens, 45);
        QCOMPARE(res.cachedTokens, 80);
        QCOMPARE(res.reasoningTokens, 20);
        QVERIFY(qAbs(res.serverTokPerSec - 182.4) < 0.01);
    }
};

QTEST_MAIN(TestSseParser)
#include "test_sse_parser.moc"
