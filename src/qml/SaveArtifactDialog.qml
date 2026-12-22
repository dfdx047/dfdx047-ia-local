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
