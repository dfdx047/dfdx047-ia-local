// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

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
