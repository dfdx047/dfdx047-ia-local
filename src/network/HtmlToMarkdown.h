#pragma once

#include <QString>
#include <QVector>

namespace dfdx {

struct WebSearchResult {
    QString title;
    QString url;
    QString snippet;
};

class HtmlToMarkdown {
public:
    static QString decodeEntities(QString text);
    static QString stripTags(QString html);
    static QString convert(const QString& html, int maxChars = 8000);
    static QVector<WebSearchResult> parseDuckDuckGo(const QString& html, int maxResults = 6);
};

} // namespace dfdx
