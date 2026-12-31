// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/HtmlToMarkdown.h"

#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace dfdx {

QString HtmlToMarkdown::decodeEntities(QString text)
{
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&mdash;"), QStringLiteral("—"));
    text.replace(QStringLiteral("&ndash;"), QStringLiteral("–"));
    text.replace(QStringLiteral("&hellip;"), QStringLiteral("..."));

    static const QRegularExpression hexRe(QStringLiteral("&#x([0-9a-fA-F]+);"));
    QRegularExpressionMatchIterator hi = hexRe.globalMatch(text);
    QString out;
    int last = 0;
    while (hi.hasNext()) {
        const auto m = hi.next();
        out += text.mid(last, m.capturedStart() - last);
        bool ok = false;
        const uint cp = m.captured(1).toUInt(&ok, 16);
        if (ok && cp > 0 && cp <= 0x10FFFF) {
            out += QChar::fromUcs4(cp);
        }
        last = m.capturedEnd();
    }
    out += text.mid(last);
    text = out;

    static const QRegularExpression decRe(QStringLiteral("&#([0-9]+);"));
    QRegularExpressionMatchIterator di = decRe.globalMatch(text);
    out.clear();
    last = 0;
    while (di.hasNext()) {
        const auto m = di.next();
        out += text.mid(last, m.capturedStart() - last);
        bool ok = false;
        const uint cp = m.captured(1).toUInt(&ok, 10);
        if (ok && cp > 0 && cp <= 0x10FFFF) {
            out += QChar::fromUcs4(cp);
        }
        last = m.capturedEnd();
    }
    out += text.mid(last);
    return out;
}

QString HtmlToMarkdown::stripTags(QString html)
{
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));
    html.remove(tagRe);
    return decodeEntities(html).simplified();
}

QString HtmlToMarkdown::convert(const QString& html, int maxChars)
{
    QString s = html;

    // Remove comments and non-content containers
    static const QRegularExpression commentRe(QStringLiteral("<!--[\\s\\S]*?-->"));
    static const QRegularExpression noiseBlocksRe(
        QStringLiteral("<(script|style|noscript|svg|nav|footer|header|aside|iframe)\\b[^>]*>[\\s\\S]*?</\\1>"),
        QRegularExpression::CaseInsensitiveOption);
    s.remove(commentRe);
    s.remove(noiseBlocksRe);

    // Code blocks: preserve with placeholders until after tag stripping
    QStringList preservedCodeBlocks;
    static const QRegularExpression preRe(
        QStringLiteral("<pre\\b[^>]*>([\\s\\S]*?)</pre>"),
        QRegularExpression::CaseInsensitiveOption);
    {
        QRegularExpressionMatchIterator it = preRe.globalMatch(s);
        QString out;
        int last = 0;
        while (it.hasNext()) {
            const auto m = it.next();
            out += s.mid(last, m.capturedStart() - last);
            const QString inner = stripTags(m.captured(1));
            const int idx = preservedCodeBlocks.size();
            preservedCodeBlocks.append(QStringLiteral("\n```\n") + inner + QStringLiteral("\n```\n"));
            out += QStringLiteral("\n@@DFDX_CODE_%1@@\n").arg(idx);
            last = m.capturedEnd();
        }
        out += s.mid(last);
        s = out;
    }

    // Headings
    for (int lvl = 1; lvl <= 6; ++lvl) {
        const QRegularExpression hRe(
            QStringLiteral("<h%1\\b[^>]*>([\\s\\S]*?)</h%1>").arg(lvl),
            QRegularExpression::CaseInsensitiveOption);
        QRegularExpressionMatchIterator it = hRe.globalMatch(s);
        QString out;
        int last = 0;
        while (it.hasNext()) {
            const auto m = it.next();
            out += s.mid(last, m.capturedStart() - last);
            const QString title = stripTags(m.captured(1));
            if (!title.isEmpty()) {
                out += QStringLiteral("\n\n") + QString(lvl, QLatin1Char('#')) + QLatin1Char(' ') + title + QStringLiteral("\n\n");
            }
            last = m.capturedEnd();
        }
        out += s.mid(last);
        s = out;
    }

    // Links
    static const QRegularExpression linkRe(
        QStringLiteral("<a\\b[^>]*href\\s*=\\s*[\"']([^\"']+)[\"'][^>]*>([\\s\\S]*?)</a>"),
        QRegularExpression::CaseInsensitiveOption);
    {
        QRegularExpressionMatchIterator it = linkRe.globalMatch(s);
        QString out;
        int last = 0;
        while (it.hasNext()) {
            const auto m = it.next();
            out += s.mid(last, m.capturedStart() - last);
            const QString href = decodeEntities(m.captured(1).trimmed());
            const QString label = stripTags(m.captured(2));
            if (!label.isEmpty() && !href.isEmpty() && !href.startsWith(QStringLiteral("javascript:"), Qt::CaseInsensitive)) {
                out += QStringLiteral("[%1](%2)").arg(label, href);
            } else {
                out += label;
            }
            last = m.capturedEnd();
        }
        out += s.mid(last);
        s = out;
    }

    // Lists, breaks, paragraphs
    static const QRegularExpression brRe(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression liOpenRe(QStringLiteral("<li\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression blockCloseRe(QStringLiteral("</(p|div|li|tr|blockquote|section|article)>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression anyTagRe(QStringLiteral("<[^>]+>"));

    s.replace(brRe, QStringLiteral("\n"));
    s.replace(liOpenRe, QStringLiteral("\n- "));
    s.replace(blockCloseRe, QStringLiteral("\n\n"));
    s.remove(anyTagRe);
    s = decodeEntities(s);

    for (int i = 0; i < preservedCodeBlocks.size(); ++i) {
        s.replace(QStringLiteral("@@DFDX_CODE_%1@@").arg(i), preservedCodeBlocks.at(i));
    }

    // Clean blank lines & horizontal whitespace
    const QStringList lines = s.split(QLatin1Char('\n'));
    QStringList cleaned;
    int blankRun = 0;
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty()) {
            if (blankRun == 0 && !cleaned.isEmpty()) {
                cleaned.append(QString());
            }
            ++blankRun;
        } else {
            blankRun = 0;
            cleaned.append(line);
        }
    }

    QString result = cleaned.join(QLatin1Char('\n')).trimmed();
    if (maxChars > 0 && result.size() > maxChars) {
        result = result.left(maxChars) + QStringLiteral("\n\n[... conteúdo truncado para preservar o orçamento de contexto ...]");
    }
    return result;
}

namespace {
QString unwrapDuckUrl(QString rawUrl)
{
    rawUrl = HtmlToMarkdown::decodeEntities(rawUrl.trimmed());
    if (rawUrl.startsWith(QStringLiteral("//"))) {
        rawUrl.prepend(QStringLiteral("https:"));
    }
    const QUrl parsed(rawUrl);
    const QUrlQuery q(parsed);
    if (q.hasQueryItem(QStringLiteral("uddg"))) {
        return QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("uddg"), QUrl::FullyEncoded).toUtf8());
    }
    return rawUrl;
}
} // namespace

QVector<WebSearchResult> HtmlToMarkdown::parseDuckDuckGo(const QString& html, int maxResults)
{
    QVector<WebSearchResult> results;

    // 1) Try standard DDG HTML: <a ... class="result__a" href="...">Title</a> ... <a class="result__snippet"...>Snippet</a>
    static const QRegularExpression ddgHtmlLink(
        QStringLiteral("<a[^>]*class=[\"'][^\"']*result__a[^\"']*[\"'][^>]*href=[\"']([^\"']+)[\"'][^>]*>([\\s\\S]*?)</a>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression ddgSnippet(
        QStringLiteral("class=[\"'][^\"']*result__snippet[^\"']*[\"'][^>]*>([\\s\\S]*?)</(?:a|div|span)>"),
        QRegularExpression::CaseInsensitiveOption);

    QVector<WebSearchResult> temp;
    QRegularExpressionMatchIterator it = ddgHtmlLink.globalMatch(html);
    while (it.hasNext() && temp.size() < maxResults) {
        const auto m = it.next();
        WebSearchResult r;
        r.url = unwrapDuckUrl(m.captured(1));
        r.title = stripTags(m.captured(2));
        // Look ahead up to 1500 chars for snippet
        const QString tail = html.mid(m.capturedEnd(), 1500);
        const auto sm = ddgSnippet.match(tail);
        if (sm.hasMatch()) {
            r.snippet = stripTags(sm.captured(1));
        }
        if (!r.url.isEmpty() && !r.title.isEmpty() && r.url.startsWith(QStringLiteral("http"))) {
            temp.append(r);
        }
    }

    if (!temp.isEmpty()) {
        return temp;
    }

    // 2) Fallback: DDG Lite (<a rel="nofollow" href="..." class='result-link'>Title</a>)
    static const QRegularExpression ddgLiteLink(
        QStringLiteral("<a[^>]*class=[\"'][^\"']*result-link[^\"']*[\"'][^>]*href=[\"']([^\"']+)[\"'][^>]*>([\\s\\S]*?)</a>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression ddgLiteSnip(
        QStringLiteral("<td[^>]*class=[\"'][^\"']*result-snippet[^\"']*[\"'][^>]*>([\\s\\S]*?)</td>"),
        QRegularExpression::CaseInsensitiveOption);

    it = ddgLiteLink.globalMatch(html);
    while (it.hasNext() && results.size() < maxResults) {
        const auto m = it.next();
        WebSearchResult r;
        r.url = unwrapDuckUrl(m.captured(1));
        r.title = stripTags(m.captured(2));
        const QString tail = html.mid(m.capturedEnd(), 1200);
        const auto sm = ddgLiteSnip.match(tail);
        if (sm.hasMatch()) {
            r.snippet = stripTags(sm.captured(1));
        }
        if (!r.url.isEmpty() && !r.title.isEmpty() && r.url.startsWith(QStringLiteral("http"))) {
            results.append(r);
        }
    }

    return results;
}

} // namespace dfdx
