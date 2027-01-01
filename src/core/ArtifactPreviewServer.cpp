// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/ArtifactPreviewServer.h"

#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace dfdx {

namespace {
QString htmlEscape(QString s)
{
    s.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    s.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    s.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    s.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return s;
}
} // namespace

ArtifactPreviewServer::ArtifactPreviewServer(QObject* parent)
    : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &ArtifactPreviewServer::onNewConnection);
}

ArtifactPreviewServer::~ArtifactPreviewServer()
{
    stop();
}

bool ArtifactPreviewServer::ensureStarted()
{
    if (m_server.isListening()) {
        return true;
    }
    if (!m_server.listen(QHostAddress::LocalHost, 0)) {
        return false;
    }
    emit runningChanged(true);
    return true;
}

void ArtifactPreviewServer::stop()
{
    const bool wasRunning = m_server.isListening();
    for (auto& sock : m_sseClients) {
        if (sock) {
            sock->disconnectFromHost();
            sock->deleteLater();
        }
    }
    m_sseClients.clear();
    if (m_server.isListening()) {
        m_server.close();
    }
    if (wasRunning) {
        emit runningChanged(false);
    }
}

bool ArtifactPreviewServer::isRunning() const
{
    return m_server.isListening();
}

quint16 ArtifactPreviewServer::port() const
{
    return m_server.isListening() ? m_server.serverPort() : 0;
}

QString ArtifactPreviewServer::baseUrl() const
{
    if (!m_server.isListening()) return {};
    return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
}

QString ArtifactPreviewServer::previewUrlFor(const QString& artifactId) const
{
    if (!m_server.isListening() || artifactId.isEmpty()) return {};
    return QStringLiteral("http://127.0.0.1:%1/preview/%2")
        .arg(m_server.serverPort())
        .arg(QString::fromUtf8(QUrl::toPercentEncoding(artifactId)));
}

void ArtifactPreviewServer::setArtifactPayload(const PreviewArtifactPayload& payload)
{
    m_payloads.insert(payload.id, payload);
    m_lastArtifactId = payload.id;
}

void ArtifactPreviewServer::notifyReload(const QString& artifactId, int version)
{
    if (!m_server.isListening()) return;
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), artifactId);
    obj.insert(QStringLiteral("version"), version);
    const QByteArray payload = QByteArrayLiteral("event: reload\ndata: ")
                               + QJsonDocument(obj).toJson(QJsonDocument::Compact)
                               + QByteArrayLiteral("\n\n");

    QVector<QPointer<QTcpSocket>> alive;
    alive.reserve(m_sseClients.size());
    for (auto& sock : m_sseClients) {
        if (sock && sock->state() == QAbstractSocket::ConnectedState) {
            sock->write(payload);
            sock->flush();
            alive.append(sock);
        }
    }
    m_sseClients = alive;
}

bool ArtifactPreviewServer::openInAppWindow(const QString& url)
{
    if (url.trimmed().isEmpty()) return false;
    static const QStringList appBrowsers = {
        QStringLiteral("chromium"),
        QStringLiteral("chromium-browser"),
        QStringLiteral("brave"),
        QStringLiteral("brave-browser"),
        QStringLiteral("vivaldi"),
        QStringLiteral("vivaldi-stable"),
        QStringLiteral("microsoft-edge"),
        QStringLiteral("microsoft-edge-stable"),
        QStringLiteral("google-chrome-stable"),
        QStringLiteral("google-chrome")
    };
    for (const QString& candidate : appBrowsers) {
        const QString exe = QStandardPaths::findExecutable(candidate);
        if (!exe.isEmpty()) {
            if (QProcess::startDetached(exe, {QStringLiteral("--app=%1").arg(url)})) {
                return true;
            }
        }
    }
    return QDesktopServices::openUrl(QUrl(url));
}

void ArtifactPreviewServer::onNewConnection()
{
    while (QTcpSocket* socket = m_server.nextPendingConnection()) {
        auto* buffer = new QByteArray();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer]() {
            buffer->append(socket->readAll());
            if (buffer->contains("\r\n\r\n") || buffer->contains("\n\n") || buffer->size() > 65536) {
                const QByteArray req = *buffer;
                buffer->clear();
                handleHttpRequest(socket, req);
            }
        });
        connect(socket, &QTcpSocket::disconnected, socket, [socket, buffer]() {
            delete buffer;
            socket->deleteLater();
        });
    }
}

void ArtifactPreviewServer::handleHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest)
{
    const int lineEnd = rawRequest.indexOf('\n');
    const QByteArray firstLine = (lineEnd >= 0 ? rawRequest.left(lineEnd) : rawRequest).trimmed();
    const QList<QByteArray> parts = firstLine.split(' ');
    if (parts.size() < 2) {
        sendHttpResponse(socket, "HTTP/1.1 400 Bad Request", "text/plain; charset=utf-8", "Bad Request");
        return;
    }

    const QUrl reqUrl(QString::fromUtf8(parts[1]));
    const QString path = reqUrl.path();

    if (path == QStringLiteral("/events")) {
        const QByteArray headers =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream\r\n"
            "Cache-Control: no-cache\r\n"
            "Connection: keep-alive\r\n"
            "Access-Control-Allow-Origin: *\r\n\r\n"
            ": connected\n\n";
        socket->write(headers);
        socket->flush();
        m_sseClients.append(socket);
        return;
    }

    if (path == QStringLiteral("/health")) {
        sendHttpResponse(socket, "HTTP/1.1 200 OK", "application/json", R"({"ok":true})");
        return;
    }

    if (path.startsWith(QStringLiteral("/raw/"))) {
        const QString artId = QUrl::fromPercentEncoding(path.mid(5).toUtf8());
        const auto it = m_payloads.constFind(artId);
        if (it == m_payloads.constEnd()) {
            sendHttpResponse(socket, "HTTP/1.1 404 Not Found", "text/plain; charset=utf-8", "Artifact not found");
            return;
        }
        sendHttpResponse(socket, "HTTP/1.1 200 OK", "text/html; charset=utf-8", buildRawDocument(it.value()));
        return;
    }

    QString artId;
    if (path.startsWith(QStringLiteral("/preview/"))) {
        artId = QUrl::fromPercentEncoding(path.mid(9).toUtf8());
    } else if (path == QStringLiteral("/") || path.isEmpty()) {
        artId = m_lastArtifactId;
    }

    const auto it = m_payloads.constFind(artId);
    if (it == m_payloads.constEnd()) {
        sendHttpResponse(socket, "HTTP/1.1 404 Not Found", "text/html; charset=utf-8",
                         "<!doctype html><html><body style='background:#121318;color:#e5e7eb;font-family:sans-serif;padding:24px'><h2>DFDX047 Preview</h2><p>Artefato nao encontrado.</p></body></html>");
        return;
    }

    sendHttpResponse(socket, "HTTP/1.1 200 OK", "text/html; charset=utf-8", buildShellHtml(it.value()));
}

void ArtifactPreviewServer::sendHttpResponse(QTcpSocket* socket,
                                             const QByteArray& statusLine,
                                             const QByteArray& contentType,
                                             const QByteArray& body)
{
    QByteArray resp;
    resp.reserve(body.size() + 256);
    resp.append(statusLine);
    resp.append("\r\nContent-Type: ");
    resp.append(contentType);
    resp.append("\r\nContent-Length: ");
    resp.append(QByteArray::number(body.size()));
    resp.append("\r\nCache-Control: no-store");
    resp.append("\r\nConnection: close\r\n\r\n");
    resp.append(body);
    socket->write(resp);
    socket->flush();
    socket->disconnectFromHost();
}

QByteArray ArtifactPreviewServer::buildShellHtml(const PreviewArtifactPayload& payload)
{
    const QString safeTitle = htmlEscape(payload.title.isEmpty() ? QStringLiteral("DFDX047 Preview") : payload.title);
    const QString encodedId = QString::fromUtf8(QUrl::toPercentEncoding(payload.id));
    const QString rawPath = QStringLiteral("/raw/%1?v=%2").arg(encodedId).arg(payload.version);

    const QString html = QStringLiteral(R"HTML(<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>%1 — DFDX047 Live Preview</title>
<style>
  * { box-sizing: border-box; }
  html, body { margin: 0; padding: 0; width: 100%; height: 100%; background: #0e1015; color: #f2f3f7; font-family: Inter, system-ui, -apple-system, sans-serif; overflow: hidden; }
  .bar { height: 42px; display: flex; align-items: center; gap: 8px; padding: 0 14px; background: #161821; border-bottom: 1px solid rgba(255,255,255,0.1); font-size: 12px; }
  .title { font-weight: 600; color: #f2f3f7; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
  .badge { padding: 2px 8px; border-radius: 999px; background: rgba(217,119,87,0.2); border: 1px solid rgba(217,119,87,0.45); color: #f3a68c; font-family: monospace; font-size: 11px; }
  .spacer { flex: 1; }
  .btn { background: #222633; color: #c7cad6; border: 1px solid rgba(255,255,255,0.1); border-radius: 7px; padding: 5px 10px; font-size: 11px; cursor: pointer; }
  .btn:hover { background: #2d3242; color: #fff; }
  .btn.active { background: rgba(217,119,87,0.22); border-color: rgba(217,119,87,0.55); color: #fff; }
  .stage { width: 100%; height: calc(100% - 42px); display: flex; justify-content: center; align-items: stretch; padding: 0; background: #0b0c10; overflow: auto; }
  .stage.framed { padding: 16px; }
  iframe { border: 0; width: 100%; height: 100%; background: #fff; transition: width 160ms ease; }
  .stage.framed iframe { border-radius: 12px; box-shadow: 0 14px 40px rgba(0,0,0,0.45); border: 1px solid rgba(255,255,255,0.12); }
</style>
</head>
<body>
  <div class="bar">
    <span class="title">%1</span>
    <span class="badge" id="verBadge">v%2</span>
    <span class="spacer"></span>
    <button class="btn active" id="vpDesktop" onclick="setVp('desktop')">Desktop</button>
    <button class="btn" id="vpTablet" onclick="setVp('tablet')">Tablet 768px</button>
    <button class="btn" id="vpMobile" onclick="setVp('mobile')">Mobile 390px</button>
    <button class="btn" onclick="reloadFrame()">Recarregar</button>
  </div>
  <div class="stage" id="stage">
    <iframe id="frame" src="%3"></iframe>
  </div>
<script>
  var artifactId = %4;
  var currentVersion = %2;
  var rawBase = "/raw/" + encodeURIComponent(artifactId);
  function setVp(mode) {
    var st = document.getElementById('stage');
    var fr = document.getElementById('frame');
    ['vpDesktop','vpTablet','vpMobile'].forEach(function(id){ document.getElementById(id).classList.remove('active'); });
    if (mode === 'tablet') {
      st.classList.add('framed'); fr.style.width = '768px'; document.getElementById('vpTablet').classList.add('active');
    } else if (mode === 'mobile') {
      st.classList.add('framed'); fr.style.width = '390px'; document.getElementById('vpMobile').classList.add('active');
    } else {
      st.classList.remove('framed'); fr.style.width = '100%'; document.getElementById('vpDesktop').classList.add('active');
    }
  }
  function reloadFrame(ver) {
    var v = ver || currentVersion;
    currentVersion = v;
    document.getElementById('verBadge').textContent = 'v' + v;
    document.getElementById('frame').src = rawBase + '?v=' + v + '&t=' + Date.now();
  }
  var es = new EventSource('/events');
  es.addEventListener('reload', function(ev) {
    try {
      var data = JSON.parse(ev.data);
      if (!data.id || data.id === artifactId) {
        reloadFrame(data.version || (currentVersion + 1));
      }
    } catch (e) { reloadFrame(); }
  });
</script>
</body>
</html>)HTML")
                             .arg(safeTitle)
                             .arg(payload.version)
                             .arg(rawPath)
                             .arg(QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("v"), payload.id}})
                                                        .object().value(QStringLiteral("v")).toString().isEmpty()
                                                    ? QByteArrayLiteral("\"\"")
                                                    : QJsonDocument(QJsonArray{payload.id}).toJson(QJsonDocument::Compact).mid(1).chopped(1)));
    return html.toUtf8();
}

QByteArray ArtifactPreviewServer::buildRawDocument(const PreviewArtifactPayload& payload)
{
    if (payload.kind != QStringLiteral("react")) {
        const QString trimmed = payload.content.trimmed();
        if (trimmed.contains(QStringLiteral("<html"), Qt::CaseInsensitive)
            || trimmed.contains(QStringLiteral("<!doctype"), Qt::CaseInsensitive)) {
            return payload.content.toUtf8();
        }
        const QString wrapped = QStringLiteral(
            "<!doctype html><html lang=\"pt-BR\"><head><meta charset=\"utf-8\" />"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\" />"
            "<title>%1</title></head><body>%2</body></html>")
            .arg(htmlEscape(payload.title), payload.content);
        return wrapped.toUtf8();
    }

    // Wrap React/JSX component in an executable shell with Tailwind + React 18 + Babel
    QString code = payload.content;
    // Strip ES module import/export syntax cleanly so Babel UMD browser runtime can execute it
    code.replace(QRegularExpression(QStringLiteral("^\\s*import\\s+.*?;?\\s*$"), QRegularExpression::MultilineOption), QString());
    code.replace(QRegularExpression(QStringLiteral("\\bexport\\s+default\\s+function\\s+([A-Za-z0-9_]+)")), QStringLiteral("function $1; window.__DFDX_DEFAULT__ = $1; function $1"));
    // Cleaner export default handling:
    code = payload.content;
    code.replace(QRegularExpression(QStringLiteral("^\\s*import\\s+.*?;?\\s*$"), QRegularExpression::MultilineOption), QString());
    code.replace(QRegularExpression(QStringLiteral("\\bexport\\s+default\\s+")), QStringLiteral("const __DefaultExport = "));
    code.replace(QRegularExpression(QStringLiteral("\\bexport\\s+(const|let|var|function|class)\\s+")), QStringLiteral("$1 "));
    code.replace(QStringLiteral("</script>"), QStringLiteral("<\\/script>"));

    const QString reactHtml = QStringLiteral(R"HTML(<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>%1</title>
<script src="https://cdn.tailwindcss.com"></script>
<script crossorigin src="https://unpkg.com/react@18/umd/react.development.js"></script>
<script crossorigin src="https://unpkg.com/react-dom@18/umd/react-dom.development.js"></script>
<script src="https://unpkg.com/@babel/standalone/babel.min.js"></script>
<style>
  body { margin: 0; font-family: Inter, system-ui, -apple-system, sans-serif; }
  .dfdx-err { margin: 20px; padding: 16px; border-radius: 10px; background: #2c1418; color: #fecaca; border: 1px solid #ef4444; font-family: monospace; white-space: pre-wrap; }
</style>
</head>
<body>
<div id="root"></div>
<script type="text/babel">
const { useState, useEffect, useMemo, useRef, useCallback, useReducer, createContext, useContext } = React;
try {
%2
const RootComp = (typeof __DefaultExport !== 'undefined') ? __DefaultExport
  : (typeof App !== 'undefined' ? App : null);
if (RootComp) {
  ReactDOM.createRoot(document.getElementById('root')).render(React.createElement(RootComp));
} else {
  document.getElementById('root').innerHTML = '<div class="dfdx-err">Nenhum componente default ou App encontrado no código React.</div>';
}
} catch (err) {
  document.getElementById('root').innerHTML = '<div class="dfdx-err">Erro ao renderizar React:\n' + (err && err.stack ? err.stack : String(err)) + '</div>';
}
</script>
</body>
</html>)HTML").arg(htmlEscape(payload.title), code);

    return reactHtml.toUtf8();
}

} // namespace dfdx
