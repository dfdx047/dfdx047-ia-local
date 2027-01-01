// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"

#include <QPair>
#include <QString>
#include <QVector>

namespace dfdx {

struct ExportResult {
    bool ok = false;
    QString filePath;
    QString fileName;
    qint64 sizeBytes = 0;
    QString sizeText;
    QString format;
    QString message;
};

class FileExporter {
public:
    explicit FileExporter(AppSettings* settings);

    ExportResult exportFile(qint64 chatId,
                            const QString& filename,
                            const QString& formatHint,
                            const QString& content,
                            const QString& title = QString(),
                            const QString& sourceKind = QString(),
                            const QVector<QPair<QString, QByteArray>>& zipEntries = {}) const;

    ExportResult exportToPath(const QString& destPath,
                              const QString& formatHint,
                              const QString& content,
                              const QString& title = QString(),
                              const QString& sourceKind = QStringLiteral("markdown")) const;

    static QString buildStyledHtmlDocument(const QString& title,
                                           const QString& markdownContent,
                                           bool shareableCard = false,
                                           const QString& subtitle = QString());

    static QString sanitizeFilename(const QString& raw, const QString& fallbackExt);
    static QString humanSize(qint64 bytes);
    static bool writeZipArchive(const QString& destPath, const QVector<QPair<QString, QByteArray>>& entries, QString* errOut = nullptr);
    static bool rasterizeSvgToPng(const QString& svgContent, const QString& destPath, int scale = 2, QString* errOut = nullptr);

private:
    QString resolveExportWorkerScript() const;
    ExportResult exportViaPythonOrPdfFallback(const QString& destPath,
                                              const QString& format,
                                              const QString& content,
                                              const QString& title,
                                              const QString& sourceKind) const;
    static bool writePdfNativeQt(const QString& destPath,
                                 const QString& content,
                                 const QString& title,
                                 const QString& sourceKind,
                                 QString* errOut = nullptr);

    AppSettings* m_settings = nullptr;
};

} // namespace dfdx
