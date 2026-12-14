import QtQuick.Dialogs

FileDialog {
    id: dlg
    title: "Anexar Imagem ou Vídeo"
    nameFilters: ["Mídia (PNG/JPG/WEBP/MP4/MKV/WEBM) (*.png *.jpg *.jpeg *.webp *.mp4 *.mkv *.webm)", "Todos (*)"]
}
