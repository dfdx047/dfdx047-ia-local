// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/HubClient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrl>

namespace dfdx {

HubClient::HubClient(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    m_pollTimer.setInterval(2500);
    connect(&m_pollTimer, &QTimer::timeout, this, [this]() {
        refreshStatus();
        if (m_unifiedApplying) {
            refreshUnifiedUpdates();
        }
    });
    if (m_settings) {
        m_lastHubUrl = baseUrl();
        m_lastHubToken = resolvedToken();
        connect(m_settings, &AppSettings::settingsChanged, this, [this]() {
            const QString curUrl = baseUrl();
            const QString curTok = resolvedToken();
            if (curUrl != m_lastHubUrl || curTok != m_lastHubToken) {
                m_lastHubUrl = curUrl;
                m_lastHubToken = curTok;
                refreshStatus();
                refreshCatalog();
            }
        });
    }
    m_pollTimer.start();
    refreshStatus();
    refreshCatalog();
}

void HubClient::setWindowActive(bool active)
{
    if (m_windowActive == active) return;
    m_windowActive = active;
    if (m_windowActive) {
        m_pollTimer.start();
        refreshStatus();
    } else {
        m_pollTimer.stop();
    }
}

QString HubClient::baseUrl() const
{
    QString u = m_settings ? m_settings->hubUrl().trimmed() : QString();
    if (u.isEmpty()) u = QStringLiteral("http://127.0.0.1:8079");
    while (u.endsWith(QLatin1Char('/'))) u.chop(1);
    return u;
}

QString HubClient::resolvedToken() const
{
    if (m_settings && !m_settings->hubToken().trimmed().isEmpty()) {
        return m_settings->hubToken().trimmed();
    }
    const QString url = baseUrl().toLower();
    if ((url.contains(QStringLiteral("127.0.0.1")) || url.contains(QStringLiteral("localhost"))) && m_settings) {
        QFile f(m_settings->configsDir() + QStringLiteral("/hub_token"));
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return QString::fromUtf8(f.readAll()).trimmed();
        }
    }
    return QString();
}

QString HubClient::endpointForEngine(const QString& engine) const
{
    if (engine == QStringLiteral("voz") || engine == QStringLiteral("voice")) {
        if (m_settings) {
            QString custom = m_settings->voiceApiUrl().trimmed();
            if (!custom.isEmpty()) {
                while (custom.endsWith(QLatin1Char('/'))) custom.chop(1);
                return custom;
            }
        }
    }
    const QUrl hub(baseUrl());
    const QString scheme = hub.scheme().isEmpty() ? QStringLiteral("http") : hub.scheme();
    QString host = hub.host().isEmpty() ? QStringLiteral("127.0.0.1") : hub.host();
    if ((engine == QStringLiteral("voz") || engine == QStringLiteral("voice"))
        && m_settings && m_settings->isRemote()
        && (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost"))) {
        const QString rawRemote = m_settings->serverHost().trimmed();
        if (!rawRemote.isEmpty()) {
            const QUrl ru(rawRemote.contains(QStringLiteral("://")) ? rawRemote : (QStringLiteral("http://") + rawRemote));
            if (!ru.host().isEmpty()) {
                host = ru.host();
            }
        }
    }
    int port = 8080;
    if (engine == QStringLiteral("image") || engine == QStringLiteral("video")) {
        port = 8081;
    } else if (engine == QStringLiteral("music")) {
        port = 8001;
    } else if (engine == QStringLiteral("sfx")) {
        port = 8002;
    } else if (engine == QStringLiteral("voz") || engine == QStringLiteral("voice")) {
        port = 8003;
    }
    return QStringLiteral("%1://%2:%3").arg(scheme, host).arg(port);
}

QNetworkRequest HubClient::makeRequest(const QString& path) const
{
    QNetworkRequest req(QUrl(baseUrl() + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QString tok = resolvedToken();
    if (!tok.isEmpty()) {
        req.setRawHeader("Authorization", QByteArray("Bearer ") + tok.toUtf8());
    }
    req.setTransferTimeout(15000);
    return req;
}

void HubClient::setBusy(bool v)
{
    if (m_busy == v) return;
    m_busy = v;
    emit statusChanged();
}

QString HubClient::activeLabel() const
{
    if (m_activeEngine == QStringLiteral("qwen4")) return QStringLiteral("Qwen4");
    if (m_activeEngine == QStringLiteral("glimmer")) return QStringLiteral("Muse Glimmer 1.5");
    if (m_activeEngine == QStringLiteral("image")) {
        return m_activeProfile == QStringLiteral("flux-klein")
            ? QStringLiteral("FLUX Klein")
            : QStringLiteral("Z-Image");
    }
    if (m_activeEngine == QStringLiteral("video")) return QStringLiteral("Wan 2.2");
    if (m_activeEngine == QStringLiteral("music")) return QStringLiteral("ACE-Step XL");
    if (m_activeEngine == QStringLiteral("sfx")) return QStringLiteral("MOSS SFX");
    if (m_activeEngine == QStringLiteral("voz") || m_activeEngine == QStringLiteral("voice")) return QStringLiteral("Qwen3-TTS");
    return QStringLiteral("Offline");
}

bool HubClient::applyStatusJson(const QByteArray& jsonBytes)
{
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const auto o = doc.object();
    m_reachable = true;
    m_activeEngine = o.value(QStringLiteral("engine")).toString(QStringLiteral("offline"));
    m_activeProfile = o.value(QStringLiteral("profile")).toString();
    m_activePort = o.value(QStringLiteral("port")).toInt(0);
    m_activeHealthy = o.value(QStringLiteral("healthy")).toBool(false);
    m_activeLoading = o.value(QStringLiteral("loading")).toBool(false);
    m_switching = o.value(QStringLiteral("switching")).toBool(false);
    m_lastError = o.value(QStringLiteral("last_error")).toString();
    m_lastAction = o.value(QStringLiteral("last_action")).toString();

    const auto gpu = o.value(QStringLiteral("gpu")).toObject();
    if (!gpu.isEmpty()) {
        m_gpuUsedMiB = gpu.value(QStringLiteral("used_mib")).toInt(m_gpuUsedMiB);
        m_gpuTotalMiB = gpu.value(QStringLiteral("total_mib")).toInt(m_gpuTotalMiB);
        m_gpuTempC = gpu.value(QStringLiteral("temp_c")).toInt(m_gpuTempC);
    }
    const auto ram = o.value(QStringLiteral("ram")).toObject();
    if (!ram.isEmpty()) {
        m_ramUsedMiB = ram.value(QStringLiteral("used_mib")).toInt(m_ramUsedMiB);
        m_ramTotalMiB = ram.value(QStringLiteral("total_mib")).toInt(m_ramTotalMiB);
    }
    emit statusChanged();
    return true;
}

bool HubClient::applyCatalogJson(const QByteArray& jsonBytes)
{
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const auto o = doc.object();
    QVariantList items;
    const auto arr = o.value(QStringLiteral("engines")).toArray();
    for (const auto& it : arr) {
        items.append(it.toObject().toVariantMap());
    }
    m_catalog = items;
    emit catalogChanged();
    if (o.contains(QStringLiteral("active"))) {
        applyStatusJson(QJsonDocument(o.value(QStringLiteral("active")).toObject()).toJson());
    }
    return true;
}

bool HubClient::applyUpdatesJson(const QByteArray& jsonBytes)
{
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const auto o = doc.object();
    m_unifiedCheckedAt = o.value(QStringLiteral("checked_at")).toString();
    m_unifiedUpdatesCount = o.value(QStringLiteral("updates_count")).toInt(0);
    QVariantList engs;
    for (const auto& it : o.value(QStringLiteral("engines")).toArray()) {
        engs.append(it.toObject().toVariantMap());
    }
    m_unifiedEngines = engs;
    const auto job = o.value(QStringLiteral("apply_job")).toObject();
    m_unifiedApplying = job.value(QStringLiteral("running")).toBool(false);
    m_unifiedApplyTarget = job.value(QStringLiteral("target")).toString();
    m_unifiedApplyLog = o.value(QStringLiteral("apply_log_tail")).toString();
    const auto errs = o.value(QStringLiteral("errors")).toArray();
    QStringList errList;
    for (const auto& e : errs) errList.append(e.toString());
    m_unifiedError = errList.join(QStringLiteral("; "));
    emit updatesChanged();
    return true;
}

void HubClient::refreshStatus()
{
    if (m_statusReqInFlight) return;
    m_statusReqInFlight = true;
    auto* reply = m_nam.get(makeRequest(QStringLiteral("/api/status")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_statusReqInFlight = false;
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (m_reachable) {
                m_reachable = false;
                m_lastError = reply->errorString();
                emit statusChanged();
            }
            return;
        }
        applyStatusJson(reply->readAll());
    });
}

void HubClient::refreshCatalog()
{
    auto* reply = m_nam.get(makeRequest(QStringLiteral("/api/catalog")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            applyCatalogJson(reply->readAll());
        }
    });
}

void HubClient::switchEngine(const QString& engine, const QString& profile)
{
    if (m_busy) return;
    setBusy(true);
    m_lastError.clear();
    m_lastAction = QStringLiteral("Alternando para %1...").arg(engine);
    emit statusChanged();

    QJsonObject body;
    body.insert(QStringLiteral("engine"), engine);
    if (!profile.isEmpty()) body.insert(QStringLiteral("profile"), profile);
    body.insert(QStringLiteral("wait"), false);

    auto req = makeRequest(QStringLiteral("/api/switch"));
    req.setTransferTimeout(40000);
    auto* reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        const bool ok = (reply->error() == QNetworkReply::NoError) && obj.value(QStringLiteral("ok")).toBool(true);
        const QString msg = ok
            ? obj.value(QStringLiteral("message")).toString(QStringLiteral("Alternância iniciada"))
            : obj.value(QStringLiteral("error")).toString(reply->errorString());
        if (obj.contains(QStringLiteral("status"))) {
            applyStatusJson(QJsonDocument(obj.value(QStringLiteral("status")).toObject()).toJson());
        }
        if (!ok) m_lastError = msg;
        m_lastAction = msg;
        setBusy(false);
        emit switchFinished(ok, msg);
        refreshStatus();
    });
}

void HubClient::stopAllEngines()
{
    if (m_busy) return;
    setBusy(true);
    auto req = makeRequest(QStringLiteral("/api/stop"));
    req.setTransferTimeout(35000);
    auto* reply = m_nam.post(req, QByteArray("{}"));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (obj.contains(QStringLiteral("status"))) {
            applyStatusJson(QJsonDocument(obj.value(QStringLiteral("status")).toObject()).toJson());
        }
        setBusy(false);
        emit switchFinished(reply->error() == QNetworkReply::NoError, QStringLiteral("Todos os motores encerrados"));
        refreshStatus();
    });
}

void HubClient::refreshUnifiedUpdates()
{
    auto* reply = m_nam.get(makeRequest(QStringLiteral("/api/updates")));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            applyUpdatesJson(reply->readAll());
        } else {
            m_unifiedError = reply->errorString();
            emit updatesChanged();
        }
    });
}

void HubClient::checkUnifiedUpdates()
{
    m_unifiedError.clear();
    emit updatesChanged();
    auto req = makeRequest(QStringLiteral("/api/updates/check"));
    req.setTransferTimeout(65000);
    auto* reply = m_nam.post(req, QByteArray("{}"));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            applyUpdatesJson(reply->readAll());
        } else {
            m_unifiedError = reply->errorString();
            emit updatesChanged();
        }
    });
}

void HubClient::applyUnifiedUpdate(const QString& target)
{
    QJsonObject body;
    body.insert(QStringLiteral("target"), target);
    auto* reply = m_nam.post(makeRequest(QStringLiteral("/api/updates/apply")),
                             QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_unifiedError = reply->errorString();
            emit updatesChanged();
            return;
        }
        m_unifiedApplying = true;
        emit updatesChanged();
        refreshUnifiedUpdates();
    });
}

} // namespace dfdx
