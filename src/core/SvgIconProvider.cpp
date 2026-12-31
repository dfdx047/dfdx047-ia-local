// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/SvgIconProvider.h"

#include <QFile>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>

namespace dfdx {

SvgIconProvider::SvgIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage SvgIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    const int slash = id.indexOf(QLatin1Char('/'));
    const QString name = (slash > 0) ? id.left(slash) : id;
    QString colorHex = (slash > 0) ? id.mid(slash + 1) : QStringLiteral("ececf1");
    colorHex = colorHex.trimmed();
    if (!colorHex.startsWith(QLatin1Char('#'))) {
        colorHex.prepend(QLatin1Char('#'));
    }

    const int targetW = requestedSize.width() > 0 ? requestedSize.width() : 32;
    const int targetH = requestedSize.height() > 0 ? requestedSize.height() : 32;
    const QString cacheKey = QStringLiteral("%1|%2|%3x%4").arg(name, colorHex).arg(targetW).arg(targetH);

    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_cache.constFind(cacheKey);
        if (it != m_cache.constEnd()) {
            if (size) *size = it.value().size();
            return it.value();
        }
    }

    QFile f(QStringLiteral(":/dfdx047/icons/ui/%1.svg").arg(name));
    if (!f.open(QIODevice::ReadOnly)) {
        QImage empty(targetW, targetH, QImage::Format_ARGB32_Premultiplied);
        empty.fill(Qt::transparent);
        if (size) *size = empty.size();
        return empty;
    }

    QByteArray svgData = f.readAll();
    QString svgStr = QString::fromUtf8(svgData);
    static const QRegularExpression strokeRe(QStringLiteral("stroke=\"(#[0-9a-fA-F]{3,8}|currentColor)\""));
    svgStr.replace(strokeRe, QStringLiteral("stroke=\"%1\"").arg(colorHex));

    QSvgRenderer renderer(svgStr.toUtf8());
    QImage img(targetW, targetH, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    if (renderer.isValid()) {
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, targetW, targetH));
    }

    if (size) *size = img.size();

    {
        QMutexLocker lock(&m_mutex);
        if (m_cache.size() > 512) {
            m_cache.clear();
        }
        m_cache.insert(cacheKey, img);
    }
    return img;
}

} // namespace dfdx
