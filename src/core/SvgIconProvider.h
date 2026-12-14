#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>

namespace dfdx {

/**
 * @brief Lightweight zero-VRAM SVG icon provider with dynamic stroke tinting.
 * Renders crisp HiDPI QImages from qrc:/dfdx047/icons/ui/<name>.svg on CPU
 * and caches them in RAM (~< 0.5 MiB total), working identically in GPU and
 * --software-render modes without any ShaderEffect/MultiEffect overhead.
 *
 * URL format: image://icon/<name>/<rrggbb>  (e.g. image://icon/chat/ececf1)
 */
class SvgIconProvider : public QQuickImageProvider {
public:
    SvgIconProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    QMutex m_mutex;
    QHash<QString, QImage> m_cache;
};

} // namespace dfdx
