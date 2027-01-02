import QtQuick
import QtQuick.Dialogs

FileDialog {
    id: cuadro
    property string que: "archivo" // «varios» para adjuntar y «destino» para guardar
    function pedir(cual: string, nombre: string, carpeta: string) {
        que = cual
        fileMode = cual === "varios" ? FileDialog.OpenFiles : cual === "destino" ? FileDialog.SaveFile : FileDialog.OpenFile
        title = cual === "varios" ? "Adjuntar a la nota" : cual === "destino" ? "Guardar como" : cual === "notas" ? "Importar notas" : "Abrir un archivo"
        const url = c => "file://" + (c.startsWith("/") ? "" : "/") + c.split("/").map(encodeURIComponent).join("/")
        if (carpeta !== "")
            currentFolder = url(carpeta)
        if (cual === "destino")
            selectedFile = (carpeta !== "" ? url(carpeta) : currentFolder) + "/" + encodeURIComponent(nombre)
        open()
    }
}
