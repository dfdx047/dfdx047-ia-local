// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlContext>
#include <QQuickItem>
#include <QVariantMap>

namespace dfdx {

class QmlSandboxBridge : public QObject {
    Q_OBJECT
public:
    explicit QmlSandboxBridge(QObject* parent = nullptr);
    ~QmlSandboxBridge() override;

    Q_INVOKABLE QVariantMap loadInto(QQuickItem* container, const QString& qmlCode);
    Q_INVOKABLE void clear();

    static QString validateSandboxSource(const QString& qmlCode);

private:
    QPointer<QQuickItem> m_currentItem;
    QPointer<QQmlContext> m_currentContext;
};

} // namespace dfdx
