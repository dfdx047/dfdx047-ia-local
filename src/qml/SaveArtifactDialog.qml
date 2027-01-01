// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import QtQuick.Dialogs

FileDialog {
    id: saveDlg
    title: "Salvar Artefato Como..."
    fileMode: FileDialog.SaveFile
    nameFilters: [
        "Markdown (*.md *.markdown)",
        "Todos os arquivos (*)"
    ]
}
