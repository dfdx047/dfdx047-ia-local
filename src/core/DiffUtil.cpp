// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/DiffUtil.h"

#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <vector>

namespace dfdx {

namespace {
QStringList splitLinesKeepClean(const QString& s)
{
    if (s.isEmpty()) return {};
    QString norm = s;
    norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    QStringList lines = norm.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty() && norm.endsWith(QLatin1Char('\n'))) {
        lines.removeLast();
    }
    return lines;
}
} // namespace

QVariantList DiffResult::toVariantList() const
{
    QVariantList out;
    out.reserve(lines.size());
    for (const auto& l : lines) {
        out.append(QVariantMap{
            {QStringLiteral("type"), l.type},
            {QStringLiteral("oldLine"), l.oldLine},
            {QStringLiteral("newLine"), l.newLine},
            {QStringLiteral("text"), l.text}
        });
    }
    return out;
}

DiffResult DiffUtil::computeLineDiff(const QString& oldText, const QString& newText, int contextLines)
{
    DiffResult res;
    const QStringList a = splitLinesKeepClean(oldText);
    const QStringList b = splitLinesKeepClean(newText);

    const int n = a.size();
    const int m = b.size();

    // Trim common prefix and suffix to keep DP matrix tiny and fast
    int prefix = 0;
    while (prefix < n && prefix < m && a[prefix] == b[prefix]) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < (n - prefix) && suffix < (m - prefix)
           && a[n - 1 - suffix] == b[m - 1 - suffix]) {
        ++suffix;
    }

    const int midN = n - prefix - suffix;
    const int midM = m - prefix - suffix;

    QVector<DiffLine> raw;
    raw.reserve(n + m);

    for (int i = 0; i < prefix; ++i) {
        raw.append({QStringLiteral("ctx"), i + 1, i + 1, a[i]});
    }

    if (midN == 0 && midM == 0) {
        // identical
    } else if (midN == 0) {
        for (int j = 0; j < midM; ++j) {
            raw.append({QStringLiteral("add"), 0, prefix + j + 1, b[prefix + j]});
            ++res.addedLines;
        }
    } else if (midM == 0) {
        for (int i = 0; i < midN; ++i) {
            raw.append({QStringLiteral("del"), prefix + i + 1, 0, a[prefix + i]});
            ++res.removedLines;
        }
    } else if (static_cast<int64_t>(midN) * static_cast<int64_t>(midM) <= 2500000) {
        // Exact LCS DP on the changed middle region
        const int cols = midM + 1;
        std::vector<int> dp(static_cast<size_t>(midN + 1) * static_cast<size_t>(cols), 0);
        for (int i = midN - 1; i >= 0; --i) {
            for (int j = midM - 1; j >= 0; --j) {
                if (a[prefix + i] == b[prefix + j]) {
                    dp[static_cast<size_t>(i) * cols + j] = 1 + dp[static_cast<size_t>(i + 1) * cols + (j + 1)];
                } else {
                    const int down = dp[static_cast<size_t>(i + 1) * cols + j];
                    const int right = dp[static_cast<size_t>(i) * cols + (j + 1)];
                    dp[static_cast<size_t>(i) * cols + j] = std::max(down, right);
                }
            }
        }
        int i = 0;
        int j = 0;
        while (i < midN && j < midM) {
            if (a[prefix + i] == b[prefix + j]) {
                raw.append({QStringLiteral("ctx"), prefix + i + 1, prefix + j + 1, a[prefix + i]});
                ++i;
                ++j;
            } else if (dp[static_cast<size_t>(i + 1) * cols + j] >= dp[static_cast<size_t>(i) * cols + (j + 1)]) {
                raw.append({QStringLiteral("del"), prefix + i + 1, 0, a[prefix + i]});
                ++res.removedLines;
                ++i;
            } else {
                raw.append({QStringLiteral("add"), 0, prefix + j + 1, b[prefix + j]});
                ++res.addedLines;
                ++j;
            }
        }
        while (i < midN) {
            raw.append({QStringLiteral("del"), prefix + i + 1, 0, a[prefix + i]});
            ++res.removedLines;
            ++i;
        }
        while (j < midM) {
            raw.append({QStringLiteral("add"), 0, prefix + j + 1, b[prefix + j]});
            ++res.addedLines;
            ++j;
        }
    } else {
        // Large-file fast fallback: show middle del + add cleanly without huge matrix
        for (int i = 0; i < midN; ++i) {
            raw.append({QStringLiteral("del"), prefix + i + 1, 0, a[prefix + i]});
            ++res.removedLines;
        }
        for (int j = 0; j < midM; ++j) {
            raw.append({QStringLiteral("add"), 0, prefix + j + 1, b[prefix + j]});
            ++res.addedLines;
        }
    }

    for (int k = 0; k < suffix; ++k) {
        const int ai = n - suffix + k;
        const int bi = m - suffix + k;
        raw.append({QStringLiteral("ctx"), ai + 1, bi + 1, a[ai]});
    }

    // Filter to hunks around changed lines with contextLines
    if (res.addedLines == 0 && res.removedLines == 0) {
        return res;
    }

    const int total = raw.size();
    QVector<bool> keep(total, false);
    for (int i = 0; i < total; ++i) {
        if (raw[i].type != QStringLiteral("ctx")) {
            const int lo = std::max(0, i - contextLines);
            const int hi = std::min(total - 1, i + contextLines);
            for (int k = lo; k <= hi; ++k) keep[k] = true;
        }
    }

    QStringList unified;
    int idx = 0;
    while (idx < total) {
        if (!keep[idx]) {
            ++idx;
            continue;
        }
        const int start = idx;
        while (idx < total && keep[idx]) ++idx;
        const int end = idx; // exclusive

        int oldStart = 0, oldCount = 0, newStart = 0, newCount = 0;
        for (int k = start; k < end; ++k) {
            const auto& dl = raw[k];
            if (dl.type != QStringLiteral("add")) {
                if (oldStart == 0) oldStart = dl.oldLine;
                ++oldCount;
            }
            if (dl.type != QStringLiteral("del")) {
                if (newStart == 0) newStart = dl.newLine;
                ++newCount;
            }
        }
        const QString hdr = QStringLiteral("@@ -%1,%2 +%3,%4 @@")
                                .arg(oldStart).arg(oldCount).arg(newStart).arg(newCount);
        res.lines.append({QStringLiteral("hunk"), 0, 0, hdr});
        unified.append(hdr);
        for (int k = start; k < end; ++k) {
            const auto& dl = raw[k];
            res.lines.append(dl);
            const QChar pfx = (dl.type == QStringLiteral("add")) ? QLatin1Char('+')
                            : ((dl.type == QStringLiteral("del")) ? QLatin1Char('-') : QLatin1Char(' '));
            unified.append(QString(pfx) + dl.text);
        }
    }

    res.unifiedText = unified.join(QLatin1Char('\n'));
    return res;
}

} // namespace dfdx
