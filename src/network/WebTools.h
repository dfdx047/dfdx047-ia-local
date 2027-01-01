// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "network/HtmlToMarkdown.h"

#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <functional>

namespace dfdx {

class WebTools : public QObject {
    Q_OBJECT
public:
    explicit WebTools(AppSettings* settings, QObject* parent = nullptr);

    using SearchCallback = std::function<void(bool ok, const QVector<WebSearchResult>& results, const QString& error)>;
    using FetchCallback = std::function<void(bool ok, const QString& markdown, const QString& finalUrl, const QString& error)>;

    void search(const QString& query, int maxResults, SearchCallback cb);
    void fetchWebpage(const QString& url, FetchCallback cb);
    void abortAll();

private:
    void searchDuckDuckGo(const QString& query, int maxResults, bool liteFallback, SearchCallback cb);
    void searchSearxng(const QString& query, int maxResults, SearchCallback cb);
    void searchBrave(const QString& query, int maxResults, SearchCallback cb);
    void searchTavily(const QString& query, int maxResults, SearchCallback cb);

    void trackReply(QNetworkReply* reply);

    AppSettings* m_settings = nullptr;
    QNetworkAccessManager m_nam;
    QList<QPointer<QNetworkReply>> m_activeReplies;
    static constexpr qint64 MaxDownloadBytes = 2 * 1024 * 1024;
    static constexpr int RequestTimeoutMs = 10000;
};

} // namespace dfdx
