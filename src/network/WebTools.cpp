// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/WebTools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThreadPool>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace dfdx {

namespace {
constexpr const char* kUserAgent = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) DFDX047/1.0 Safari/537.36";

void attachDownloadGuard(QNetworkReply* reply, qint64 maxBytes)
{
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply, maxBytes](qint64 received, qint64) {
        if (received > maxBytes) {
            reply->abort();
        }
    });
}
} // namespace

WebTools::WebTools(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
}

void WebTools::trackReply(QNetworkReply* reply)
{
    if (!reply) return;
    m_activeReplies.append(reply);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        m_activeReplies.removeAll(reply);
    });
}

void WebTools::abortAll()
{
    const auto replies = m_activeReplies;
    m_activeReplies.clear();
    for (const auto& r : replies) {
        if (r && r->isRunning()) {
            r->abort();
        }
    }
}

void WebTools::search(const QString& query, int maxResults, SearchCallback cb)
{
    const int capped = qBound(1, maxResults, 10);
    const QString provider = m_settings->webProvider();

    if (provider == QStringLiteral("brave") && !m_settings->braveApiKey().trimmed().isEmpty()) {
        searchBrave(query, capped, std::move(cb));
    } else if (provider == QStringLiteral("tavily") && !m_settings->tavilyApiKey().trimmed().isEmpty()) {
        searchTavily(query, capped, std::move(cb));
    } else if (provider == QStringLiteral("searxng") && !m_settings->searxngUrl().trimmed().isEmpty()) {
        searchSearxng(query, capped, std::move(cb));
    } else {
        searchDuckDuckGo(query, capped, false, std::move(cb));
    }
}

void WebTools::searchDuckDuckGo(const QString& query, int maxResults, bool liteFallback, SearchCallback cb)
{
    QUrl url(liteFallback
        ? QStringLiteral("https://lite.duckduckgo.com/lite/")
        : QStringLiteral("https://html.duckduckgo.com/html/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    req.setRawHeader("Accept-Language", "pt-BR,pt;q=0.9,en;q=0.8");
    req.setTransferTimeout(RequestTimeoutMs);
    req.setMaximumRedirectsAllowed(5);

    QNetworkReply* reply = m_nam.get(req);
    trackReply(reply);
    attachDownloadGuard(reply, MaxDownloadBytes);

    connect(reply, &QNetworkReply::finished, this, [this, reply, query, maxResults, liteFallback, cb = std::move(cb)]() mutable {
        const auto err = reply->error();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err == QNetworkReply::OperationCanceledError) {
            cb(false, {}, QStringLiteral("Busca cancelada"));
            return;
        }

        if (err == QNetworkReply::NoError && (code == 200 || code == 0)) {
            if (raw.size() > 16384) {
                QPointer<WebTools> guard(this);
                auto sharedCb = std::make_shared<SearchCallback>(std::move(cb));
                QThreadPool::globalInstance()->start([guard, raw, query, maxResults, liteFallback, code, errStr, sharedCb]() {
                    const auto results = HtmlToMarkdown::parseDuckDuckGo(QString::fromUtf8(raw), maxResults);
                    if (!guard) return;
                    QMetaObject::invokeMethod(guard.data(), [guard, results, query, maxResults, liteFallback, code, errStr, sharedCb]() {
                        if (!guard) return;
                        if (!results.isEmpty()) {
                            (*sharedCb)(true, results, QString());
                            return;
                        }
                        if (!liteFallback) {
                            guard->searchDuckDuckGo(query, maxResults, true, std::move(*sharedCb));
                            return;
                        }
                        (*sharedCb)(false, {}, QStringLiteral("Falha na busca web (HTTP %1: %2)").arg(code).arg(errStr));
                    }, Qt::QueuedConnection);
                });
                return;
            }
            const auto results = HtmlToMarkdown::parseDuckDuckGo(QString::fromUtf8(raw), maxResults);
            if (!results.isEmpty()) {
                cb(true, results, QString());
                return;
            }
        }

        if (!liteFallback) {
            searchDuckDuckGo(query, maxResults, true, std::move(cb));
            return;
        }

        // Optional SearXNG fallback if configured
        if (!m_settings->searxngUrl().trimmed().isEmpty() && m_settings->webProvider() == QStringLiteral("ddg")) {
            cb(false, {}, QStringLiteral("DuckDuckGo sem resultados (HTTP %1: %2)").arg(code).arg(errStr));
            return;
        }
        cb(false, {}, QStringLiteral("Falha na busca web (HTTP %1: %2)").arg(code).arg(errStr));
    });
}

void WebTools::searchSearxng(const QString& query, int maxResults, SearchCallback cb)
{
    QString base = m_settings->searxngUrl().trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    QUrl url(base + QStringLiteral("/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    req.setTransferTimeout(RequestTimeoutMs);
    req.setMaximumRedirectsAllowed(3);

    QNetworkReply* reply = m_nam.get(req);
    trackReply(reply);
    attachDownloadGuard(reply, MaxDownloadBytes);
    connect(reply, &QNetworkReply::finished, this, [reply, maxResults, cb = std::move(cb)]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (code != 200) {
            cb(false, {}, QStringLiteral("SearXNG HTTP %1: %2").arg(code).arg(errStr));
            return;
        }
        QVector<WebSearchResult> out;
        const auto doc = QJsonDocument::fromJson(raw);
        const auto arr = doc.object().value(QStringLiteral("results")).toArray();
        for (const auto& item : arr) {
            if (out.size() >= maxResults) break;
            const auto o = item.toObject();
            WebSearchResult r;
            r.title = o.value(QStringLiteral("title")).toString();
            r.url = o.value(QStringLiteral("url")).toString();
            r.snippet = o.value(QStringLiteral("content")).toString();
            if (!r.url.isEmpty()) out.append(r);
        }
        cb(!out.isEmpty(), out, out.isEmpty() ? QStringLiteral("Nenhum resultado no SearXNG") : QString());
    });
}

void WebTools::searchBrave(const QString& query, int maxResults, SearchCallback cb)
{
    QUrl url(QStringLiteral("https://api.search.brave.com/res/v1/web/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("count"), QString::number(maxResults));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("X-Subscription-Token", m_settings->braveApiKey().trimmed().toUtf8());
    req.setTransferTimeout(RequestTimeoutMs);

    QNetworkReply* reply = m_nam.get(req);
    trackReply(reply);
    attachDownloadGuard(reply, MaxDownloadBytes);
    connect(reply, &QNetworkReply::finished, this, [reply, maxResults, cb = std::move(cb)]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const QString errStr = reply->errorString();
        reply->deleteLater();
        if (code != 200) {
            cb(false, {}, QStringLiteral("Brave API HTTP %1: %2").arg(code).arg(errStr));
            return;
        }
        QVector<WebSearchResult> out;
        const auto doc = QJsonDocument::fromJson(raw);
        const auto arr = doc.object().value(QStringLiteral("web")).toObject().value(QStringLiteral("results")).toArray();
        for (const auto& item : arr) {
            if (out.size() >= maxResults) break;
            const auto o = item.toObject();
            out.append({o.value(QStringLiteral("title")).toString(),
                        o.value(QStringLiteral("url")).toString(),
                        o.value(QStringLiteral("description")).toString()});
        }
        cb(true, out, QString());
    });
}

void WebTools::searchTavily(const QString& query, int maxResults, SearchCallback cb)
{
    QNetworkRequest req(QUrl(QStringLiteral("https://api.tavily.com/search")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(RequestTimeoutMs);

    QJsonObject body;
    body.insert(QStringLiteral("api_key"), m_settings->tavilyApiKey().trimmed());
    body.insert(QStringLiteral("query"), query);
    body.insert(QStringLiteral("max_results"), maxResults);

    QNetworkReply* reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    trackReply(reply);
    attachDownloadGuard(reply, MaxDownloadBytes);
    connect(reply, &QNetworkReply::finished, this, [reply, maxResults, cb = std::move(cb)]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const QString errStr = reply->errorString();
        reply->deleteLater();
        if (code != 200) {
            cb(false, {}, QStringLiteral("Tavily API HTTP %1: %2").arg(code).arg(errStr));
            return;
        }
        QVector<WebSearchResult> out;
        const auto doc = QJsonDocument::fromJson(raw);
        const auto arr = doc.object().value(QStringLiteral("results")).toArray();
        for (const auto& item : arr) {
            if (out.size() >= maxResults) break;
            const auto o = item.toObject();
            out.append({o.value(QStringLiteral("title")).toString(),
                        o.value(QStringLiteral("url")).toString(),
                        o.value(QStringLiteral("content")).toString()});
        }
        cb(true, out, QString());
    });
}

void WebTools::fetchWebpage(const QString& urlStr, FetchCallback cb)
{
    const QUrl url = QUrl::fromUserInput(urlStr.trimmed());
    if (!url.isValid() || (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))) {
        cb(false, QString(), urlStr, QStringLiteral("URL inválida (apenas http/https suportados)."));
        return;
    }

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    req.setRawHeader("Accept", "text/html,application/xhtml+xml,text/plain;q=0.9,*/*;q=0.8");
    req.setTransferTimeout(RequestTimeoutMs);
    req.setMaximumRedirectsAllowed(5);

    QNetworkReply* reply = m_nam.get(req);
    trackReply(reply);
    attachDownloadGuard(reply, MaxDownloadBytes);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cb = std::move(cb)]() mutable {
        const auto err = reply->error();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QUrl finalUrl = reply->url();
        const QByteArray raw = reply->readAll();
        const QString ctype = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err == QNetworkReply::OperationCanceledError) {
            cb(false, QString(), finalUrl.toString(), QStringLiteral("Requisição cancelada"));
            return;
        }
        if (err != QNetworkReply::NoError && raw.isEmpty()) {
            cb(false, QString(), finalUrl.toString(), QStringLiteral("HTTP %1: %2").arg(code).arg(errStr));
            return;
        }
        if (code >= 400) {
            cb(false, QString(), finalUrl.toString(), QStringLiteral("HTTP %1").arg(code));
            return;
        }

        const bool isPlain = ctype.contains(QStringLiteral("text/plain")) || ctype.contains(QStringLiteral("application/json"));
        if (!isPlain && raw.size() > 16384) {
            QPointer<WebTools> guard(this);
            auto sharedCb = std::make_shared<FetchCallback>(std::move(cb));
            const QString finalUrlStr = finalUrl.toString();
            QThreadPool::globalInstance()->start([guard, raw, finalUrlStr, sharedCb]() {
                const QString md = HtmlToMarkdown::convert(QString::fromUtf8(raw), 65536);
                if (!guard) return;
                QMetaObject::invokeMethod(guard.data(), [guard, md, finalUrlStr, sharedCb]() {
                    if (!guard) return;
                    (*sharedCb)(true, md, finalUrlStr, QString());
                }, Qt::QueuedConnection);
            });
            return;
        }

        const QString text = QString::fromUtf8(raw);
        QString md = isPlain ? text.left(65536) : HtmlToMarkdown::convert(text, 65536);
        cb(true, md, finalUrl.toString(), QString());
    });
}

} // namespace dfdx
