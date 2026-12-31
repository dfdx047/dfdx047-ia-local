// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QString>
#include <QVariantList>
#include <QVector>

namespace dfdx {

struct DiffLine {
    QString type; // "ctx" | "add" | "del" | "hunk"
    int oldLine = 0;
    int newLine = 0;
    QString text;
};

struct DiffResult {
    int addedLines = 0;
    int removedLines = 0;
    QVector<DiffLine> lines;
    QString unifiedText;

    QVariantList toVariantList() const;
};

class DiffUtil {
public:
    static DiffResult computeLineDiff(const QString& oldText,
                                      const QString& newText,
                                      int contextLines = 3);
};

} // namespace dfdx
