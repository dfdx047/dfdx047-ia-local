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
