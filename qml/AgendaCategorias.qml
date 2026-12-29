import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Categorías propias: columnas del tablero y grupos de la lista. Cada cambio se hace al momento.
Dialogo {
    id: dlg
    required property var modelo
    property string error: ""
    signal hecho(var r)
    parent: T.Overlay.overlay
    titulo: "Categorías"
    mensaje: "Además de Tareas, En espera y Difusión. En la nota, cada una es un apartado «## Nombre»."
    problema: error
    anchura: 440
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function abrir(cual: string) {
        error = ""
        nueva.text = ""
        open()
        const i = modelo.categorias.indexOf(cual)
        Qt.callLater(() => { if (i >= 0 && !tema.tactil) filas.itemAt(i).nombrar(); else if (i < 0) nueva.forceActiveFocus() })
    }
    function hacer(que: string, nombre: string, otro: string, paso: int): bool {
        const r = modelo.categoria(que, nombre, otro, paso)
        error = r.ok ? "" : r.mensaje
        if (r.ok)
            hecho(r)
        return r.ok
    }
    function crear() {
        Qt.inputMethod.commit()
        if (hacer("crear", nueva.text, "", 0))
            nueva.text = ""
        nueva.forceActiveFocus()
    }

    Column {
        width: parent.width
        spacing: 4
        Repeater {
            id: filas
            model: dlg.modelo.categorias
            Item {
                id: fila
                required property int index
                required property string modelData
                readonly property int cuantas: { dlg.modelo.version; return dlg.modelo.tareasDe(modelData) }
                function nombrar() { nombre.enfocarTodo() }
                width: parent.width
                height: nombre.height
                Campo {
                    id: nombre
                    anchors { left: parent.left; right: botones.left; rightMargin: 4 }
                    text: fila.modelData
                    function cambiar() { if (text !== fila.modelData && !dlg.hacer("renombrar", fila.modelData, text, 0)) text = fila.modelData }
                    onEditingFinished: Qt.callLater(cambiar)
                }
                Row {
                    id: botones
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    Boton { text: "Subir"; icono: "go-up"; soloIcono: true; enabled: fila.index > 0; onClicked: dlg.hacer("mover", fila.modelData, "", -1) }
                    Boton { text: "Bajar"; icono: "go-down"; soloIcono: true; enabled: fila.index < filas.count - 1; onClicked: dlg.hacer("mover", fila.modelData, "", 1) }
                    Boton { text: fila.cuantas > 0 ? "Tiene " + fila.cuantas + (fila.cuantas === 1 ? " tarea" : " tareas") + ": pásalas a otra para borrarla" : "Borrar"; icono: "edit-delete"; soloIcono: true; enabled: fila.cuantas === 0; onClicked: dlg.hacer("borrar", fila.modelData, "", 0) }
                }
            }
        }
        Item {
            width: parent.width
            height: nueva.height + 6
            Campo { id: nueva; objectName: "categoriaNueva"; y: 6; anchors { left: parent.left; right: botonCrear.left; rightMargin: 8 } placeholderText: "Nueva categoría"; onAccepted: dlg.crear() }
            Boton { id: botonCrear; y: 6; anchors.right: parent.right; text: "Crear"; relleno: true; enabled: nueva.displayText.trim() !== ""; onClicked: dlg.crear() }
        }
    }
    botones: Boton { text: "Cerrar"; onClicked: dlg.close() }
}
