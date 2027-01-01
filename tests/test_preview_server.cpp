// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/ArtifactPreviewServer.h"

#include <QEventLoop>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>
#include <QtTest/QtTest>

using namespace dfdx;

namespace {
QByteArray httpGetSyncOnEventLoop(quint16 port, const QByteArray& path)
{
    QTcpSocket sock;
    QByteArray resp;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&sock, &QTcpSocket::connected, &sock, [&sock, &path]() {
        sock.write("GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
        sock.flush();
    });
    QObject::connect(&sock, &QTcpSocket::readyRead, &sock, [&sock, &resp]() {
        resp.append(sock.readAll());
    });
    QObject::connect(&sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
    timeout.start(2500);
    sock.connectToHost(QHostAddress::LocalHost, port);
    loop.exec();
    return resp;
}
} // namespace

class TestPreviewServer : public QObject {
    Q_OBJECT
private slots:
    void testServeHtmlReactSseReloadAndCleanShutdown()
    {
        ArtifactPreviewServer srv;
        QVERIFY(!srv.isRunning());
        QVERIFY(srv.ensureStarted());
        QVERIFY(srv.isRunning());
        QVERIFY(srv.port() > 0);
        QVERIFY(srv.baseUrl().startsWith(QStringLiteral("http://127.0.0.1:")));

        PreviewArtifactPayload htmlPayload;
        htmlPayload.id = QStringLiteral("art_demo1");
        htmlPayload.title = QStringLiteral("Demo Page");
        htmlPayload.kind = QStringLiteral("html");
        htmlPayload.version = 1;
        htmlPayload.content = QStringLiteral("<!doctype html><html><body><h1>DFDX047 Live</h1></body></html>");
        srv.setArtifactPayload(htmlPayload);

        // 1. Fetch shell preview HTML
        {
            const QByteArray resp = httpGetSyncOnEventLoop(srv.port(), "/preview/art_demo1");
            QVERIFY2(resp.contains("200 OK"), resp.constData());
            QVERIFY(resp.contains("text/html"));
            QVERIFY(resp.contains("Tablet 768px"));
            QVERIFY(resp.contains("Mobile 390px"));
            QVERIFY(resp.contains("EventSource('/events')"));
        }

        // 2. Fetch raw HTML document
        {
            const QByteArray resp = httpGetSyncOnEventLoop(srv.port(), "/raw/art_demo1");
            QVERIFY2(resp.contains("DFDX047 Live"), resp.constData());
        }

        // 3. Open SSE /events connection and receive live reload event on v2
        {
            QTcpSocket sseSock;
            QByteArray sseBuf;
            QObject::connect(&sseSock, &QTcpSocket::connected, &sseSock, [&sseSock]() {
                sseSock.write("GET /events HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: text/event-stream\r\n\r\n");
                sseSock.flush();
            });
            QObject::connect(&sseSock, &QTcpSocket::readyRead, &sseSock, [&sseSock, &sseBuf]() {
                sseBuf.append(sseSock.readAll());
            });
            sseSock.connectToHost(QHostAddress::LocalHost, srv.port());

            QTRY_VERIFY_WITH_TIMEOUT(sseBuf.contains("text/event-stream"), 2000);

            htmlPayload.version = 2;
            htmlPayload.content = QStringLiteral("<!doctype html><html><body><h1>DFDX047 v2</h1></body></html>");
            srv.setArtifactPayload(htmlPayload);
            srv.notifyReload(htmlPayload.id, 2);

            QTRY_VERIFY_WITH_TIMEOUT(sseBuf.contains("event: reload"), 2000);
            QVERIFY2(sseBuf.contains("\"version\":2"), sseBuf.constData());
            sseSock.close();
        }

        // 4. Clean shutdown
        const quint16 oldPort = srv.port();
        srv.stop();
        QVERIFY(!srv.isRunning());
        QCOMPARE(srv.port(), static_cast<quint16>(0));

        QTcpSocket checkClosed;
        checkClosed.connectToHost(QHostAddress::LocalHost, oldPort);
        QVERIFY(!checkClosed.waitForConnected(400));
    }
};

QTEST_MAIN(TestPreviewServer)
#include "test_preview_server.moc"
