// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/QmlSandboxBridge.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QUrl>

namespace dfdx {

QmlSandboxBridge::QmlSandboxBridge(QObject* parent)
    : QObject(parent)
{
}

QmlSandboxBridge::~QmlSandboxBridge()
{
    clear();
}

void QmlSandboxBridge::clear()
{
    if (m_currentItem) {
        m_currentItem->setParentItem(nullptr);
        m_currentItem->deleteLater();
        m_currentItem.clear();
    }
    if (m_currentContext) {
        m_currentContext->deleteLater();
        m_currentContext.clear();
    }
}

QString QmlSandboxBridge::validateSandboxSource(const QString& qmlCode)
{
    if (qmlCode.trimmed().isEmpty()) {
        return QStringLiteral("Código QML vazio.");
    }

    static const QVector<QPair<QRegularExpression, QString>> blockedRules = {
        {QRegularExpression(QStringLiteral("\\bimport\\s+DFDX047\\b")), QStringLiteral("Import interno 'DFDX047' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bimport\\s+QtQuick\\.Dialogs\\b")), QStringLiteral("Import 'QtQuick.Dialogs' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bimport\\s+Qt\\.labs\\.")), QStringLiteral("Imports 'Qt.labs.*' bloqueados no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bimport\\s+QtMultimedia\\b")), QStringLiteral("Import 'QtMultimedia' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bXMLHttpRequest\\b")), QStringLiteral("Acesso de rede 'XMLHttpRequest' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bQt\\.openUrlExternally\\b")), QStringLiteral("'Qt.openUrlExternally' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\bQt\\.(quit|exit)\\b")), QStringLiteral("'Qt.quit/exit' bloqueado no sandbox.")},
        {QRegularExpression(QStringLiteral("\\b(appController|agentRunner|memoryManager|serverManager|backupManager|updateManager|benchRunner|whisperWorker|artifactManager|activityTracker|qmlSandbox|database)\\b")),
         QStringLiteral("Referência a objetos internos do host bloqueada no sandbox.")}
    };

    for (const auto& rule : blockedRules) {
        if (rule.first.match(qmlCode).hasMatch()) {
            return rule.second;
        }
    }
    return {};
}

QVariantMap QmlSandboxBridge::loadInto(QQuickItem* container, const QString& qmlCode)
{
    clear();

    if (!container) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("Container QML inválido.")}};
    }

    const QString secErr = validateSandboxSource(qmlCode);
    if (!secErr.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), secErr}};
    }

    QQmlEngine* engine = qmlEngine(container);
    if (!engine) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("QQmlEngine indisponível.")}};
    }

    // Isolated child context shadowing all host context properties to undefined
    auto* sandboxCtx = new QQmlContext(engine->rootContext(), this);
    static const QStringList hostSymbols = {
        QStringLiteral("app"),
        QStringLiteral("appController"),
        QStringLiteral("settings"),
        QStringLiteral("database"),
        QStringLiteral("messageModel"),
        QStringLiteral("memoryManager"),
        QStringLiteral("agentRunner"),
        QStringLiteral("whisperWorker"),
        QStringLiteral("modelScanner"),
        QStringLiteral("serverManager"),
        QStringLiteral("updateManager"),
        QStringLiteral("benchRunner"),
        QStringLiteral("backupManager"),
        QStringLiteral("artifactManager"),
        QStringLiteral("activityTracker"),
        QStringLiteral("qmlSandbox")
    };
    for (const QString& sym : hostSymbols) {
        sandboxCtx->setContextProperty(sym, QVariant());
    }

    QQmlComponent comp(engine);
    comp.setData(qmlCode.toUtf8(), QUrl());
    if (comp.isError() || comp.status() != QQmlComponent::Ready) {
        const QString err = comp.isError()
            ? comp.errorString().trimmed()
            : QStringLiteral("Componente QML não ficou pronto (status=%1).").arg(static_cast<int>(comp.status()));
        sandboxCtx->deleteLater();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    QObject* created = comp.create(sandboxCtx);
    if (!created || comp.isError()) {
        const QString err = comp.isError() ? comp.errorString().trimmed() : QStringLiteral("Falha ao instanciar componente QML.");
        if (created) created->deleteLater();
        sandboxCtx->deleteLater();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    auto* item = qobject_cast<QQuickItem*>(created);
    if (!item) {
        created->deleteLater();
        sandboxCtx->deleteLater();
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("O componente raiz do artefato QML deve ser um Item/Rectangle/Control visual (QQuickItem).")}};
    }

    item->setParent(this);
    item->setParentItem(container);
    item->setWidth(container->width());
    item->setHeight(container->height());

    connect(container, &QQuickItem::widthChanged, item, [container, item]() {
        if (item && container) item->setWidth(container->width());
    });
    connect(container, &QQuickItem::heightChanged, item, [container, item]() {
        if (item && container) item->setHeight(container->height());
    });

    m_currentItem = item;
    m_currentContext = sandboxCtx;

    return {{QStringLiteral("ok"), true}, {QStringLiteral("error"), QString()}};
}

} // namespace dfdx
