// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import QtQuick.Dialogs

FileDialog {
    id: dlg
    title: "Anexar Arquivos"
    fileMode: FileDialog.OpenFiles
    nameFilters: [
        "Todos os arquivos (*)",
        "Imagens e Vídeos (*.png *.jpg *.jpeg *.webp *.gif *.mp4 *.mkv *.webm *.mov)",
        "Código e Texto (*.txt *.md *.json *.yaml *.yml *.toml *.xml *.csv *.log *.cpp *.h *.hpp *.c *.qml *.kt *.java *.py *.sh *.js *.ts *.html *.css *.diff *.patch *.cmake)"
    ]
}
