#pragma once

#include "core/Database.h"

#include <QString>
#include <QVector>

namespace dfdx {

class MarkdownExporter {
public:
    static bool exportScopeToMarkdown(const QString& exportDir,
                                      const QString& filename,
                                      const QString& heading,
                                      const QVector<MemoryRecord>& memories);
};

} // namespace dfdx
