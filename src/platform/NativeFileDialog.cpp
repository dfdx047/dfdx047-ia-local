// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "platform/NativeFileDialog.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#ifdef Q_OS_LINUX
#include <QProcess>
#endif

namespace dfdx {

NativeFileDialog::NativeFileDialog(QObject* parent)
    : QObject(parent)
{
}

QString NativeFileDialog::normalizeLocalPath(const QString& path)
{
    QString p = path.trimmed();
    if (p.startsWith(QStringLiteral("file://"))) {
        p = QUrl(p).toLocalFile();
    }
    return p;
}

bool NativeFileDialog::fileExists(const QString& path) const
{
    const QString clean = normalizeLocalPath(path);
    return !clean.isEmpty() && QFileInfo::exists(clean) && QFileInfo(clean).isFile();
}

QString NativeFileDialog::fileNameOf(const QString& path) const
{
    const QString clean = normalizeLocalPath(path);
    return clean.isEmpty() ? QString() : QFileInfo(clean).fileName();
}

static QString defaultStartDir(const QString& requested)
{
    const QString clean = requested.trimmed();
    if (!clean.isEmpty() && QDir(clean).exists()) return clean;
    const QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return (!pics.isEmpty() && QDir(pics).exists()) ? pics : QDir::homePath();
}

#ifdef Q_OS_LINUX
static bool shouldUseKdialogFallback()
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return false;
    const QString theme = qEnvironmentVariable("QT_QPA_PLATFORMTHEME").toLower();
    if (theme != QStringLiteral("generic")) return false;
    return !QStandardPaths::findExecutable(QStringLiteral("kdialog")).isEmpty();
}
#endif

QString NativeFileDialog::openImageFile(const QString& title, const QString& startDir) const
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return QString();
    const QString dir = defaultStartDir(startDir);

#ifdef Q_OS_LINUX
    if (shouldUseKdialogFallback()) {
        QProcess p;
        p.start(QStringLiteral("kdialog"), {
            QStringLiteral("--title"), title,
            QStringLiteral("--getopenfilename"), dir,
            QStringLiteral("Imagens (*.png *.jpg *.jpeg *.webp)")
        });
        if (p.waitForFinished(-1) && p.exitCode() == 0) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return QString();
    }
#endif

    // Native OS dialog (KDE Portal/Dolphin on Linux, Finder on macOS) — NEVER DontUseNativeDialog
    return QFileDialog::getOpenFileName(
        nullptr,
        title,
        dir,
        QStringLiteral("Imagens (*.png *.jpg *.jpeg *.webp);;Todos os arquivos (*)"));
}

QString NativeFileDialog::openAudioFile(const QString& title, const QString& startDir) const
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return QString();
    const QString dir = defaultStartDir(startDir);

#ifdef Q_OS_LINUX
    if (shouldUseKdialogFallback()) {
        QProcess p;
        p.start(QStringLiteral("kdialog"), {
            QStringLiteral("--title"), title,
            QStringLiteral("--getopenfilename"), dir,
            QStringLiteral("Áudio (*.wav *.mp3 *.flac *.ogg *.m4a)")
        });
        if (p.waitForFinished(-1) && p.exitCode() == 0) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return QString();
    }
#endif

    return QFileDialog::getOpenFileName(
        nullptr,
        title,
        dir,
        QStringLiteral("Áudio (*.wav *.mp3 *.flac *.ogg *.m4a);;Todos os arquivos (*)"));
}

QString NativeFileDialog::selectFolder(const QString& title, const QString& startDir) const
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return QString();
    const QString dir = defaultStartDir(startDir);

#ifdef Q_OS_LINUX
    if (shouldUseKdialogFallback()) {
        QProcess p;
        p.start(QStringLiteral("kdialog"), {
            QStringLiteral("--title"), title,
            QStringLiteral("--getexistingdirectory"), dir
        });
        if (p.waitForFinished(-1) && p.exitCode() == 0) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return QString();
    }
#endif

    return QFileDialog::getExistingDirectory(
        nullptr,
        title,
        dir,
        QFileDialog::ShowDirsOnly);
}

QString NativeFileDialog::saveFileAs(const QString& title, const QString& suggestedPath, const QString& filter) const
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return QString();
    QString initial = suggestedPath.trimmed();
    if (initial.isEmpty()) {
        initial = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (initial.isEmpty()) initial = QDir::homePath();
    }

#ifdef Q_OS_LINUX
    if (shouldUseKdialogFallback()) {
        QProcess p;
        p.start(QStringLiteral("kdialog"), {
            QStringLiteral("--title"), title,
            QStringLiteral("--getsavefilename"), initial
        });
        if (p.waitForFinished(-1) && p.exitCode() == 0) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return QString();
    }
#endif

    return QFileDialog::getSaveFileName(nullptr, title, initial, filter);
}

QString NativeFileDialog::saveFileCopy(const QString& sourcePath, const QString& suggestedName, const QString& title) const
{
    const QString src = normalizeLocalPath(sourcePath);
    if (src.isEmpty() || !QFileInfo::exists(src)) return QString();

    const QFileInfo fi(src);
    const QString name = suggestedName.trimmed().isEmpty() ? fi.fileName() : suggestedName.trimmed();
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (baseDir.isEmpty() || !QDir(baseDir).exists()) baseDir = QDir::homePath();
    const QString suggested = baseDir + QLatin1Char('/') + name;

    const QString ext = fi.suffix().toLower();
    QString filter = QStringLiteral("Todos os arquivos (*)");
    if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg") || ext == QStringLiteral("webp")) {
        filter = QStringLiteral("Imagem (*.%1);;Imagens (*.png *.jpg *.jpeg *.webp);;Todos os arquivos (*)").arg(ext);
    }

    const QString dest = saveFileAs(title, suggested, filter);
    if (dest.isEmpty()) return QString();

    if (QFileInfo(src).canonicalFilePath() == QFileInfo(dest).canonicalFilePath()) {
        return dest;
    }
    if (QFile::exists(dest)) {
        QFile::remove(dest);
    }
    return QFile::copy(src, dest) ? dest : QString();
}

} // namespace dfdx
