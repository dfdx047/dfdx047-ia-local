// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QObject>
#include <QString>

namespace dfdx {

/**
 * @brief Cross-platform native file/folder dialog helper.
 * Uses QFileDialog with native OS dialogs (KDE/Dolphin portal on Linux, Finder on macOS).
 * Never passes QFileDialog::DontUseNativeDialog.
 */
class NativeFileDialog : public QObject {
    Q_OBJECT

public:
    explicit NativeFileDialog(QObject* parent = nullptr);

    Q_INVOKABLE QString openImageFile(const QString& title = QStringLiteral("Escolher imagem"),
                                      const QString& startDir = QString()) const;

    Q_INVOKABLE QString openAudioFile(const QString& title = QStringLiteral("Escolher áudio de referência"),
                                      const QString& startDir = QString()) const;

    Q_INVOKABLE QString selectFolder(const QString& title = QStringLiteral("Escolher pasta de saída"),
                                     const QString& startDir = QString()) const;

    Q_INVOKABLE QString saveFileAs(const QString& title = QStringLiteral("Salvar como..."),
                                   const QString& suggestedPath = QString(),
                                   const QString& filter = QStringLiteral("Todos os arquivos (*)")) const;

    Q_INVOKABLE QString saveFileCopy(const QString& sourcePath,
                                     const QString& suggestedName = QString(),
                                     const QString& title = QStringLiteral("Salvar imagem como...")) const;

    Q_INVOKABLE bool fileExists(const QString& path) const;
    Q_INVOKABLE QString fileNameOf(const QString& path) const;

private:
    static QString normalizeLocalPath(const QString& path);
};

} // namespace dfdx
