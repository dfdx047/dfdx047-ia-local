// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/FileExporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QTextDocument>
#include <cstdint>

namespace dfdx {

namespace {
uint32_t crc32Bytes(const QByteArray& data)
{
    uint32_t crc = 0xFFFFFFFFu;
    const auto* ptr = reinterpret_cast<const uint8_t*>(data.constData());
    for (int i = 0; i < data.size(); ++i) {
        crc ^= ptr[i];
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 1u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

void appendLe16(QByteArray& out, uint16_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
}

void appendLe32(QByteArray& out, uint32_t v)
{
    out.append(static_cast<char>(v & 0xFF));
    out.append(static_cast<char>((v >> 8) & 0xFF));
    out.append(static_cast<char>((v >> 16) & 0xFF));
    out.append(static_cast<char>((v >> 24) & 0xFF));
}
} // namespace

FileExporter::FileExporter(AppSettings* settings)
    : m_settings(settings)
{
}

QString FileExporter::humanSize(qint64 bytes)
{
    if (bytes >= 1024 * 1024) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(qMax<qint64>(1, bytes / 1024));
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString FileExporter::sanitizeFilename(const QString& raw, const QString& fallbackExt)
{
    QString base = QFileInfo(raw.trimmed()).fileName();
    base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._\\- ]")), QStringLiteral("_"));
    base = base.simplified().replace(QLatin1Char(' '), QLatin1Char('_'));
    while (base.startsWith(QLatin1Char('.'))) base.remove(0, 1);
    if (base.isEmpty()) {
        base = QStringLiteral("export");
    }
    const QString ext = fallbackExt.trimmed().toLower();
    if (!ext.isEmpty() && !base.endsWith(QLatin1Char('.') + ext, Qt::CaseInsensitive)) {
        const QString curExt = QFileInfo(base).suffix().toLower();
        if (curExt.isEmpty()) {
            base += QLatin1Char('.') + ext;
        }
    }
    return base;
}

bool FileExporter::writeZipArchive(const QString& destPath,
                                   const QVector<QPair<QString, QByteArray>>& entries,
                                   QString* errOut)
{
    QDir().mkpath(QFileInfo(destPath).absolutePath());
    QByteArray archive;
    QByteArray centralDir;

    uint16_t count = 0;
    for (const auto& entry : entries) {
        QString name = entry.first.trimmed();
        name.replace(QLatin1Char('\\'), QLatin1Char('/'));
        while (name.startsWith(QLatin1Char('/'))) name.remove(0, 1);
        name.replace(QStringLiteral("../"), QString());
        if (name.isEmpty()) name = QStringLiteral("file_%1.txt").arg(count + 1);

        const QByteArray nameUtf8 = name.toUtf8();
        const QByteArray& payload = entry.second;
        const uint32_t crc = crc32Bytes(payload);
        const uint32_t sz = static_cast<uint32_t>(payload.size());
        const uint32_t localOffset = static_cast<uint32_t>(archive.size());

        // Local file header (PK\x03\x04)
        appendLe32(archive, 0x04034B50u);
        appendLe16(archive, 20);      // version needed
        appendLe16(archive, 0x0800u); // UTF-8 filename flag
        appendLe16(archive, 0);       // method: store
        appendLe16(archive, 0);       // mod time
        appendLe16(archive, 0x5921u); // mod date
        appendLe32(archive, crc);
        appendLe32(archive, sz);
        appendLe32(archive, sz);
        appendLe16(archive, static_cast<uint16_t>(nameUtf8.size()));
        appendLe16(archive, 0);       // extra len
        archive.append(nameUtf8);
        archive.append(payload);

        // Central directory header (PK\x01\x02)
        appendLe32(centralDir, 0x02014B50u);
        appendLe16(centralDir, 20);      // version made by
        appendLe16(centralDir, 20);      // version needed
        appendLe16(centralDir, 0x0800u); // UTF-8
        appendLe16(centralDir, 0);       // store
        appendLe16(centralDir, 0);
        appendLe16(centralDir, 0x5921u);
        appendLe32(centralDir, crc);
        appendLe32(centralDir, sz);
        appendLe32(centralDir, sz);
        appendLe16(centralDir, static_cast<uint16_t>(nameUtf8.size()));
        appendLe16(centralDir, 0);
        appendLe16(centralDir, 0);
        appendLe16(centralDir, 0);
        appendLe16(centralDir, 0);
        appendLe32(centralDir, 0);
        appendLe32(centralDir, localOffset);
        centralDir.append(nameUtf8);

        ++count;
    }

    const uint32_t cdOffset = static_cast<uint32_t>(archive.size());
    archive.append(centralDir);

    // End of central directory record (PK\x05\x06)
    appendLe32(archive, 0x06054B50u);
    appendLe16(archive, 0);
    appendLe16(archive, 0);
    appendLe16(archive, count);
    appendLe16(archive, count);
    appendLe32(archive, static_cast<uint32_t>(centralDir.size()));
    appendLe32(archive, cdOffset);
    appendLe16(archive, 0);

    QSaveFile f(destPath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errOut) *errOut = QStringLiteral("Falha ao abrir ZIP para escrita: %1").arg(destPath);
        return false;
    }
    f.write(archive);
    if (!f.commit()) {
        if (errOut) *errOut = QStringLiteral("Falha ao salvar ZIP: %1").arg(destPath);
        return false;
    }
    return true;
}

bool FileExporter::rasterizeSvgToPng(const QString& svgContent,
                                     const QString& destPath,
                                     int scale,
                                     QString* errOut)
{
    QSvgRenderer renderer(svgContent.toUtf8());
    if (!renderer.isValid()) {
        if (errOut) *errOut = QStringLiteral("Conteúdo SVG inválido para rasterização PNG.");
        return false;
    }

    QSize baseSize = renderer.defaultSize();
    if (!baseSize.isValid() || baseSize.width() <= 0 || baseSize.height() <= 0) {
        const QRectF vb = renderer.viewBoxF();
        baseSize = (vb.isValid() && vb.width() > 0 && vb.height() > 0)
            ? QSize(qRound(vb.width()), qRound(vb.height()))
            : QSize(800, 600);
    }

    const int s = qBound(1, scale, 4);
    int w = qBound(32, baseSize.width() * s, 2400);
    int h = qBound(32, baseSize.height() * s, 2400);

    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, w, h));
    }

    QDir().mkpath(QFileInfo(destPath).absolutePath());
    if (!img.save(destPath, "PNG")) {
        if (errOut) *errOut = QStringLiteral("Falha ao gravar arquivo PNG em %1").arg(destPath);
        return false;
    }
    return true;
}

QString FileExporter::resolveExportWorkerScript() const
{
    const QStringList candidates = {
        m_settings ? (m_settings->repoDir() + QStringLiteral("/scripts/export_worker.py")) : QString(),
        QStringLiteral("/usr/share/dfdx047-ai/scripts/export_worker.py"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../scripts/export_worker.py"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../share/dfdx047-ai/scripts/export_worker.py")
    };
    for (const QString& c : candidates) {
        if (!c.isEmpty() && QFileInfo::exists(c)) {
            return c;
        }
    }
    return {};
}

bool FileExporter::writePdfNativeQt(const QString& destPath,
                                    const QString& content,
                                    const QString& title,
                                    const QString& sourceKind,
                                    QString* errOut)
{
    QDir().mkpath(QFileInfo(destPath).absolutePath());
    QPdfWriter writer(destPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(16, 16, 16, 16), QPageLayout::Millimeter);
    writer.setResolution(150);

    QTextDocument doc;
    if (sourceKind == QStringLiteral("html")) {
        doc.setHtml(content);
    } else if (sourceKind == QStringLiteral("markdown") || sourceKind.isEmpty()) {
        QString md = content;
        if (!title.isEmpty() && !md.trimmed().startsWith(QLatin1Char('#'))) {
            md = QStringLiteral("# %1\n\n%2").arg(title, md);
        }
        doc.setMarkdown(md);
    } else {
        doc.setPlainText(title.isEmpty() ? content : (title + QStringLiteral("\n\n") + content));
    }
    doc.print(&writer);

    const QFileInfo fi(destPath);
    if (!fi.exists() || fi.size() == 0) {
        if (errOut) *errOut = QStringLiteral("Falha ao gerar PDF nativo via QPdfWriter.");
        return false;
    }
    return true;
}

ExportResult FileExporter::exportViaPythonOrPdfFallback(const QString& destPath,
                                                        const QString& format,
                                                        const QString& content,
                                                        const QString& title,
                                                        const QString& sourceKind) const
{
    ExportResult res;
    res.format = format;
    res.filePath = destPath;
    res.fileName = QFileInfo(destPath).fileName();

    const QString scriptPath = resolveExportWorkerScript();
    QString pythonExe;
    if (m_settings && QFileInfo::exists(m_settings->venvPythonPath())) {
        pythonExe = m_settings->venvPythonPath();
    } else {
        pythonExe = QStandardPaths::findExecutable(QStringLiteral("python3"));
    }

    if (!scriptPath.isEmpty() && !pythonExe.isEmpty()) {
        QProcess proc;
        proc.start(pythonExe, {scriptPath, QStringLiteral("--format"), format, QStringLiteral("--output"), destPath});
        if (proc.waitForStarted(3000)) {
            QJsonObject payload;
            payload.insert(QStringLiteral("content"), content);
            payload.insert(QStringLiteral("title"), title);
            payload.insert(QStringLiteral("kind"), sourceKind);
            proc.write(QJsonDocument(payload).toJson(QJsonDocument::Compact));
            proc.closeWriteChannel();
            if (proc.waitForFinished(30000)) {
                const QByteArray stdoutData = proc.readAllStandardOutput();
                const QJsonObject outObj = QJsonDocument::fromJson(stdoutData).object();
                if (proc.exitCode() == 0 && QFileInfo::exists(destPath)) {
                    const QFileInfo fi(destPath);
                    res.ok = true;
                    res.sizeBytes = fi.size();
                    res.sizeText = humanSize(fi.size());
                    res.message = outObj.value(QStringLiteral("message")).toString(QStringLiteral("Arquivo exportado"));
                    return res;
                }
                if (format == QStringLiteral("pdf") && proc.exitCode() == 3) {
                    QString pdfErr;
                    if (writePdfNativeQt(destPath, content, title, sourceKind, &pdfErr)) {
                        const QFileInfo fi(destPath);
                        res.ok = true;
                        res.sizeBytes = fi.size();
                        res.sizeText = humanSize(fi.size());
                        res.message = QStringLiteral("PDF exportado via renderizador nativo Qt (weasyprint/reportlab opcionais ausentes)");
                        return res;
                    }
                    res.message = pdfErr;
                    return res;
                }
                const QString workerMsg = outObj.value(QStringLiteral("message")).toString();
                res.message = workerMsg.isEmpty()
                    ? QString::fromUtf8(proc.readAllStandardError()).trimmed()
                    : workerMsg;
                return res;
            }
            proc.kill();
            res.message = QStringLiteral("Timeout ao executar export_worker.py");
            return res;
        }
    }

    if (format == QStringLiteral("pdf")) {
        QString pdfErr;
        if (writePdfNativeQt(destPath, content, title, sourceKind, &pdfErr)) {
            const QFileInfo fi(destPath);
            res.ok = true;
            res.sizeBytes = fi.size();
            res.sizeText = humanSize(fi.size());
            res.message = QStringLiteral("PDF exportado via renderizador nativo Qt");
            return res;
        }
        res.message = pdfErr;
        return res;
    }

    res.message = QStringLiteral("Python3 ou scripts/export_worker.py indisponível para formato .%1").arg(format);
    return res;
}

ExportResult FileExporter::exportFile(qint64 chatId,
                                      const QString& filename,
                                      const QString& formatHint,
                                      const QString& content,
                                      const QString& title,
                                      const QString& sourceKind,
                                      const QVector<QPair<QString, QByteArray>>& zipEntries) const
{
    ExportResult res;
    QString fmt = formatHint.trimmed().toLower();
    if (fmt.startsWith(QLatin1Char('.'))) fmt.remove(0, 1);
    if (fmt.isEmpty()) {
        fmt = QFileInfo(filename).suffix().toLower();
    }
    if (fmt.isEmpty()) {
        if (sourceKind == QStringLiteral("html") || sourceKind == QStringLiteral("react")) fmt = QStringLiteral("html");
        else if (sourceKind == QStringLiteral("svg")) fmt = QStringLiteral("svg");
        else if (sourceKind == QStringLiteral("csv")) fmt = QStringLiteral("csv");
        else if (sourceKind == QStringLiteral("markdown")) fmt = QStringLiteral("md");
        else fmt = QStringLiteral("txt");
    }

    const QString safeName = sanitizeFilename(filename, fmt);
    const QString baseExports = m_settings ? m_settings->exportsDir() : QDir::tempPath();
    const QString chatFolder = baseExports + QLatin1Char('/') + QString::number(qMax<qint64>(0, chatId));
    QDir().mkpath(chatFolder);
    const QString destPath = chatFolder + QLatin1Char('/') + safeName;

    res.filePath = destPath;
    res.fileName = safeName;
    res.format = fmt;

    if (fmt == QStringLiteral("png")) {
        QString err;
        if (!rasterizeSvgToPng(content, destPath, 2, &err)) {
            res.message = err;
            return res;
        }
        const QFileInfo fi(destPath);
        res.ok = true;
        res.sizeBytes = fi.size();
        res.sizeText = humanSize(fi.size());
        res.message = QStringLiteral("PNG rasterizado em HiDPI (2x)");
        return res;
    }

    if (fmt == QStringLiteral("zip")) {
        QVector<QPair<QString, QByteArray>> entries = zipEntries;
        if (entries.isEmpty()) {
            const QString innerExt = (sourceKind == QStringLiteral("html") || sourceKind == QStringLiteral("react")) ? QStringLiteral("html")
                                   : (sourceKind == QStringLiteral("svg") ? QStringLiteral("svg")
                                   : (sourceKind == QStringLiteral("csv") ? QStringLiteral("csv")
                                   : (sourceKind == QStringLiteral("markdown") ? QStringLiteral("md") : QStringLiteral("txt"))));
            const QString innerName = sanitizeFilename(QFileInfo(safeName).completeBaseName(), innerExt);
            entries.append({innerName, content.toUtf8()});
        }
        QString err;
        if (!writeZipArchive(destPath, entries, &err)) {
            res.message = err;
            return res;
        }
        const QFileInfo fi(destPath);
        res.ok = true;
        res.sizeBytes = fi.size();
        res.sizeText = humanSize(fi.size());
        res.message = QStringLiteral("ZIP criado (%1 arquivo(s))").arg(entries.size());
        return res;
    }

    if (fmt == QStringLiteral("pdf") || fmt == QStringLiteral("docx") || fmt == QStringLiteral("xlsx")) {
        return exportViaPythonOrPdfFallback(destPath, fmt, content, title, sourceKind);
    }

    // Native instant C++ text/code/html/svg/md/csv/json export
    QSaveFile f(destPath);
    if (!f.open(QIODevice::WriteOnly)) {
        res.message = QStringLiteral("Falha ao abrir %1 para escrita").arg(destPath);
        return res;
    }
    f.write(content.toUtf8());
    if (!f.commit()) {
        res.message = QStringLiteral("Falha ao gravar arquivo em %1").arg(destPath);
        return res;
    }

    const QFileInfo fi(destPath);
    res.ok = true;
    res.sizeBytes = fi.size();
    res.sizeText = humanSize(fi.size());
    res.message = QStringLiteral("Arquivo exportado");
    return res;
}

QString FileExporter::buildStyledHtmlDocument(const QString& title,
                                              const QString& markdownContent,
                                              bool shareableCard,
                                              const QString& subtitle)
{
    QTextDocument doc;
    doc.setMarkdown(markdownContent);
    QString rawHtml = doc.toHtml();
    // Extract inner body content cleanly
    QString bodyHtml = rawHtml;
    const int bodyStart = rawHtml.indexOf(QStringLiteral("<body"), 0, Qt::CaseInsensitive);
    if (bodyStart >= 0) {
        const int bodyTagEnd = rawHtml.indexOf(QLatin1Char('>'), bodyStart);
        const int bodyClose = rawHtml.lastIndexOf(QStringLiteral("</body>"), -1, Qt::CaseInsensitive);
        if (bodyTagEnd >= 0 && bodyClose > bodyTagEnd) {
            bodyHtml = rawHtml.mid(bodyTagEnd + 1, bodyClose - bodyTagEnd - 1);
        }
    }

    const QString safeTitle = title.trimmed().isEmpty()
        ? QStringLiteral("DFDX047 — Resposta")
        : title.trimmed().toHtmlEscaped();
    const QString safeSub = subtitle.trimmed().toHtmlEscaped();

    if (shareableCard) {
        return QStringLiteral(
            "<!DOCTYPE html>\n"
            "<html lang=\"pt-BR\">\n"
            "<head>\n"
            "<meta charset=\"utf-8\">\n"
            "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
            "<title>%1</title>\n"
            "<style>\n"
            ":root{color-scheme:dark light;--bg:#0f1117;--card:#171a22;--border:#2b3040;--text:#ececf1;--muted:#9aa3b2;--accent:#d97757;--code:#11141c;}\n"
            "@media (prefers-color-scheme:light){:root{--bg:#f4f5f8;--card:#ffffff;--border:#e2e5ee;--text:#181b22;--muted:#5b6475;--accent:#c45f3e;--code:#f1f3f8;}}\n"
            "*{box-sizing:border-box;}\n"
            "body{margin:0;padding:32px 16px;background:var(--bg);color:var(--text);font:15px/1.65 -apple-system,BlinkMacSystemFont,'Segoe UI',Inter,Roboto,sans-serif;}\n"
            ".card{max-width:820px;margin:0 auto;background:var(--card);border:1px solid var(--border);border-radius:16px;padding:28px 32px;box-shadow:0 18px 44px rgba(0,0,0,.28);}\n"
            ".hdr{display:flex;align-items:center;justify-content:space-between;gap:12px;border-bottom:1px solid var(--border);padding-bottom:14px;margin-bottom:20px;}\n"
            ".brand{display:inline-flex;align-items:center;gap:8px;font-weight:700;font-size:13px;letter-spacing:.4px;color:var(--accent);}\n"
            ".meta{font-size:12px;color:var(--muted);}\n"
            "h1,h2,h3{line-height:1.3;margin-top:1.3em;margin-bottom:.5em;}\n"
            "h1{font-size:1.45em;margin-top:0;}\n"
            "pre{background:var(--code);border:1px solid var(--border);border-radius:10px;padding:14px;overflow-x:auto;font:13px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;}\n"
            "code{background:var(--code);padding:2px 6px;border-radius:5px;font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.92em;}\n"
            "pre code{background:transparent;padding:0;}\n"
            "blockquote{margin:14px 0;padding:6px 14px;border-left:3px solid var(--accent);color:var(--muted);}\n"
            "table{width:100%%;border-collapse:collapse;margin:14px 0;}\n"
            "th,td{border:1px solid var(--border);padding:8px 10px;text-align:left;}\n"
            "th{background:var(--code);}\n"
            "a{color:var(--accent);}\n"
            ".ftr{margin-top:24px;padding-top:12px;border-top:1px solid var(--border);font-size:11px;color:var(--muted);display:flex;justify-content:space-between;}\n"
            "</style>\n"
            "</head>\n"
            "<body>\n"
            "<article class=\"card\">\n"
            "<header class=\"hdr\"><span class=\"brand\">DFDX047 · IA Local</span><span class=\"meta\">%2</span></header>\n"
            "<h1>%1</h1>\n"
            "<div class=\"content\">%3</div>\n"
            "<footer class=\"ftr\"><span>Exportado com DFDX047</span><span>100%% offline</span></footer>\n"
            "</article>\n"
            "</body>\n"
            "</html>\n")
            .arg(safeTitle, safeSub, bodyHtml);
    }

    return QStringLiteral(
        "<!DOCTYPE html>\n"
        "<html lang=\"pt-BR\">\n"
        "<head>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
        "<title>%1</title>\n"
        "<style>\n"
        "body{max-width:820px;margin:32px auto;padding:0 20px;font:15px/1.65 -apple-system,BlinkMacSystemFont,'Segoe UI',Inter,Roboto,sans-serif;color:#181b22;background:#ffffff;}\n"
        "h1,h2,h3{line-height:1.3;margin-top:1.35em;margin-bottom:.5em;}\n"
        "pre{background:#f3f5f9;border:1px solid #dfe3ec;border-radius:8px;padding:12px 14px;overflow-x:auto;font:13px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;}\n"
        "code{background:#f3f5f9;padding:2px 5px;border-radius:4px;font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.92em;}\n"
        "pre code{background:transparent;padding:0;}\n"
        "blockquote{margin:12px 0;padding:4px 14px;border-left:3px solid #d97757;color:#4a5568;}\n"
        "table{width:100%%;border-collapse:collapse;margin:12px 0;}\n"
        "th,td{border:1px solid #dfe3ec;padding:7px 10px;text-align:left;}\n"
        "th{background:#f3f5f9;}\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"
        "<h1>%1</h1>\n"
        "%2\n"
        "</body>\n"
        "</html>\n")
        .arg(safeTitle, bodyHtml);
}

ExportResult FileExporter::exportToPath(const QString& destPath,
                                        const QString& formatHint,
                                        const QString& content,
                                        const QString& title,
                                        const QString& sourceKind) const
{
    ExportResult res;
    if (destPath.trimmed().isEmpty()) {
        res.message = QStringLiteral("Caminho de destino vazio.");
        return res;
    }

    QString fmt = formatHint.trimmed().toLower();
    if (fmt.startsWith(QLatin1Char('.'))) fmt.remove(0, 1);
    if (fmt.isEmpty()) {
        fmt = QFileInfo(destPath).suffix().toLower();
    }
    if (fmt.isEmpty()) fmt = QStringLiteral("md");

    QDir().mkpath(QFileInfo(destPath).absolutePath());
    res.filePath = destPath;
    res.fileName = QFileInfo(destPath).fileName();
    res.format = fmt;

    if (fmt == QStringLiteral("pdf") || fmt == QStringLiteral("docx") || fmt == QStringLiteral("xlsx")) {
        return exportViaPythonOrPdfFallback(destPath, fmt, content, title, sourceKind);
    }

    QString outContent = content;
    if (fmt == QStringLiteral("html") && sourceKind != QStringLiteral("html")) {
        outContent = buildStyledHtmlDocument(title, content, false);
    }

    QSaveFile f(destPath);
    if (!f.open(QIODevice::WriteOnly)) {
        res.message = QStringLiteral("Falha ao abrir %1 para escrita").arg(destPath);
        return res;
    }
    f.write(outContent.toUtf8());
    if (!f.commit()) {
        res.message = QStringLiteral("Falha ao gravar arquivo em %1").arg(destPath);
        return res;
    }

    const QFileInfo fi(destPath);
    res.ok = true;
    res.sizeBytes = fi.size();
    res.sizeText = humanSize(fi.size());
    res.message = QStringLiteral("Arquivo exportado");
    return res;
}

} // namespace dfdx
