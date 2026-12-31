// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/HtmlToMarkdown.h"

#include <QtTest/QtTest>

using namespace dfdx;

class TestWebTools : public QObject {
    Q_OBJECT
private slots:
    void testHtmlToMarkdownCleanupAndTruncation()
    {
        const QString html = QStringLiteral(
            "<html><head><title>Test</title><style>body{color:red}</style></head>"
            "<body><nav><a href='/menu'>Menu</a></nav>"
            "<main><h1>Título &amp; Guia</h1>"
            "<p>Veja <a href=\"https://example.org/doc\">Documentação &#39;Oficial&#39;</a>.</p>"
            "<pre>int x = 1 &lt; 2;</pre></main>"
            "<script>alert('xss');</script>"
            "<footer>Copyright</footer></body></html>");

        const QString md = HtmlToMarkdown::convert(html, 8000);
        QVERIFY(md.contains(QStringLiteral("# Título & Guia")));
        QVERIFY(md.contains(QStringLiteral("[Documentação 'Oficial'](https://example.org/doc)")));
        QVERIFY(md.contains(QStringLiteral("int x = 1 < 2;")));
        QVERIFY(!md.contains(QStringLiteral("alert(")));
        QVERIFY(!md.contains(QStringLiteral("color:red")));
        QVERIFY(!md.contains(QStringLiteral("Menu")));
        QVERIFY(!md.contains(QStringLiteral("Copyright")));

        const QString truncated = HtmlToMarkdown::convert(html, 30);
        QVERIFY(truncated.contains(QStringLiteral("truncado")));
    }

    void testDuckDuckGoHtmlParsing()
    {
        const QString ddgHtml = QStringLiteral(
            "<div class=\"result\">"
            "<a rel=\"nofollow\" class=\"result__a\" href=\"//duckduckgo.com/l/?uddg=https%3A%2F%2Fdoc.qt.io%2Fqt-6%2F&amp;rut=123\">Qt 6 Documentation</a>"
            "<a class=\"result__snippet\">Official Qt 6 framework reference &amp; guides.</a>"
            "</div>"
            "<div class=\"result\">"
            "<a class=\"result__a\" href=\"https://archlinux.org/\">Arch Linux</a>"
            "<a class=\"result__snippet\">A simple, lightweight distribution.</a>"
            "</div>");

        const auto results = HtmlToMarkdown::parseDuckDuckGo(ddgHtml, 5);
        QCOMPARE(results.size(), 2);
        QCOMPARE(results[0].title, QStringLiteral("Qt 6 Documentation"));
        QCOMPARE(results[0].url, QStringLiteral("https://doc.qt.io/qt-6/"));
        QVERIFY(results[0].snippet.contains(QStringLiteral("Official Qt 6")));
        QCOMPARE(results[1].url, QStringLiteral("https://archlinux.org/"));
    }
};

QTEST_MAIN(TestWebTools)
#include "test_web_tools.moc"
