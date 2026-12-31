// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/AppSettings.h"
#include "core/FileExporter.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QtTest/QtTest>

using namespace dfdx;

class TestExportFiles : public QObject {
    Q_OBJECT
private slots:
    void testNativeHtmlSvgPngZipAndOfficeExports()
    {
        const QString work = QStringLiteral(TEST_WORK_DIR) + QStringLiteral("/export_files_suite");
        QDir(work).removeRecursively();
        QDir().mkpath(work);

        AppSettings settings(work, work + QStringLiteral("/data"));
        settings.setRepoDir(QStringLiteral(REPO_ROOT_DIR));
        FileExporter exporter(&settings);

        // 1. HTML export
        const auto htmlRes = exporter.exportFile(
            42,
            QStringLiteral("dashboard.html"),
            QStringLiteral("html"),
            QStringLiteral("<!doctype html><html><body><h1>DFDX</h1></body></html>"));
        QVERIFY2(htmlRes.ok, qPrintable(htmlRes.message));
        QVERIFY(QFile::exists(htmlRes.filePath));
        QVERIFY(htmlRes.filePath.contains(QStringLiteral("/42/")));

        // 2. SVG export
        const QString sampleSvg = QStringLiteral(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"128\" height=\"128\" viewBox=\"0 0 128 128\">"
            "<rect width=\"128\" height=\"128\" rx=\"16\" fill=\"#1B1E27\"/>"
            "<circle cx=\"64\" cy=\"64\" r=\"36\" fill=\"#D97757\"/>"
            "</svg>");
        const auto svgRes = exporter.exportFile(42, QStringLiteral("badge.svg"), QStringLiteral("svg"), sampleSvg);
        QVERIFY2(svgRes.ok, qPrintable(svgRes.message));
        QVERIFY(QFile::exists(svgRes.filePath));

        // 3. PNG rasterization from SVG — validate exact PNG magic header
        const auto pngRes = exporter.exportFile(42, QStringLiteral("badge.png"), QStringLiteral("png"), sampleSvg);
        QVERIFY2(pngRes.ok, qPrintable(pngRes.message));
        QFile pngFile(pngRes.filePath);
        QVERIFY(pngFile.open(QIODevice::ReadOnly));
        const QByteArray pngBytes = pngFile.readAll();
        QVERIFY(pngBytes.size() > 64);
        const QByteArray pngMagic("\x89PNG\r\n\x1a\n", 8);
        QCOMPARE(pngBytes.left(8), pngMagic);

        // 4. ZIP archive — validate PK header + inspect entries via python3 zipfile
        const auto zipRes = exporter.exportFile(
            42,
            QStringLiteral("bundle.zip"),
            QStringLiteral("zip"),
            QString(),
            QString(),
            QString(),
            {{QStringLiteral("index.html"), QByteArrayLiteral("<h1>Hello Zip</h1>")},
             {QStringLiteral("data.csv"), QByteArrayLiteral("a,b\n1,2\n")}});
        QVERIFY2(zipRes.ok, qPrintable(zipRes.message));
        QFile zipFile(zipRes.filePath);
        QVERIFY(zipFile.open(QIODevice::ReadOnly));
        QCOMPARE(zipFile.read(2), QByteArrayLiteral("PK"));
        zipFile.close();

        QProcess pyCheck;
        pyCheck.start(QStringLiteral("python3"), {
            QStringLiteral("-c"),
            QStringLiteral("import zipfile,sys; z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None; names=sorted(z.namelist()); assert names==['data.csv','index.html'], names; print('ZIP_OK')"),
            zipRes.filePath
        });
        QVERIFY(pyCheck.waitForFinished(5000));
        QCOMPARE(pyCheck.exitCode(), 0);

        // 5. On-demand Office/PDF exports (DOCX, XLSX, PDF)
        const auto docxRes = exporter.exportFile(
            42, QStringLiteral("relatorio.docx"), QStringLiteral("docx"),
            QStringLiteral("# Relatorio\n\n- Item A\n- Item B\n"),
            QStringLiteral("Relatorio DFDX047"), QStringLiteral("markdown"));
        QVERIFY2(docxRes.ok, qPrintable(docxRes.message));
        QVERIFY(QFileInfo(docxRes.filePath).size() > 100);

        const auto xlsxRes = exporter.exportFile(
            42, QStringLiteral("metricas.xlsx"), QStringLiteral("xlsx"),
            QStringLiteral("Perfil,Tokens_s,VRAM_MiB\n256k_int8,48.5,15200\n64k_k8v4,61.2,13800\n"),
            QStringLiteral("Metricas"), QStringLiteral("csv"));
        QVERIFY2(xlsxRes.ok, qPrintable(xlsxRes.message));
        QVERIFY(QFileInfo(xlsxRes.filePath).size() > 100);

        const auto pdfRes = exporter.exportFile(
            42, QStringLiteral("resumo.pdf"), QStringLiteral("pdf"),
            QStringLiteral("# Resumo Tecnico\n\nTexto estruturado para validacao de PDF.\n"),
            QStringLiteral("Resumo"), QStringLiteral("markdown"));
        QVERIFY2(pdfRes.ok, qPrintable(pdfRes.message));
        QFile pdfFile(pdfRes.filePath);
        QVERIFY(pdfFile.open(QIODevice::ReadOnly));
        QCOMPARE(pdfFile.read(4), QByteArrayLiteral("%PDF"));
    }
};

QTEST_MAIN(TestExportFiles)
#include "test_export_files.moc"
