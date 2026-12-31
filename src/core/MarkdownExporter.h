// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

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
