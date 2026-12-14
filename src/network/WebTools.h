#pragma once

#include "core/AppSettings.h"
#include "network/HtmlToMarkdown.h"

#include <QNetworkAccessManager>
#include <QObject>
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

private:
    void searchDuckDuckGo(const QString& query, int maxResults, bool liteFallback, SearchCallback cb);
    void searchSearxng(const QString& query, int maxResults, SearchCallback cb);
    void searchBrave(const QString& query, int maxResults, SearchCallback cb);
    void searchTavily(const QString& query, int maxResults, SearchCallback cb);

    AppSettings* m_settings = nullptr;
    QNetworkAccessManager m_nam;
    static constexpr qint64 MaxDownloadBytes = 2 * 1024 * 1024;
    static constexpr int RequestTimeoutMs = 10000;
};

} // namespace dfdx
