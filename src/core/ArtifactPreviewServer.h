// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QVector>

namespace dfdx {

struct PreviewArtifactPayload {
    QString id;
    QString title;
    QString kind; // "html" | "react"
    int version = 1;
    QString content;
};

class ArtifactPreviewServer : public QObject {
    Q_OBJECT
public:
    explicit ArtifactPreviewServer(QObject* parent = nullptr);
    ~ArtifactPreviewServer() override;

    bool ensureStarted();
    void stop();
    bool isRunning() const;
    quint16 port() const;
    QString baseUrl() const;
    QString previewUrlFor(const QString& artifactId) const;

    void setArtifactPayload(const PreviewArtifactPayload& payload);
    void notifyReload(const QString& artifactId, int version);

    static bool openInAppWindow(const QString& url);

signals:
    void runningChanged(bool running);

private slots:
    void onNewConnection();

private:
    void handleHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    static void sendHttpResponse(QTcpSocket* socket,
                                 const QByteArray& statusLine,
                                 const QByteArray& contentType,
                                 const QByteArray& body);
    static QByteArray buildShellHtml(const PreviewArtifactPayload& payload);
    static QByteArray buildRawDocument(const PreviewArtifactPayload& payload);

    QTcpServer m_server;
    QHash<QString, PreviewArtifactPayload> m_payloads;
    QString m_lastArtifactId;
    QVector<QPointer<QTcpSocket>> m_sseClients;
};

} // namespace dfdx
