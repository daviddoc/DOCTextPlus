import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Cómo aparece cada bloque de procesos. Por separado en los centros y en las actividades.
Dialogo {
    id: dlg
    required property var modelo
    parent: T.Overlay.overlay
    titulo: "Ajustes de Procesos"
    mensaje: "«Según vaya» despliega solo lo que está a medias."
    anchura: 560
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Interruptor { text: "Ocultar los pasos hechos"; checked: dlg.modelo.ocultar; onToggled: dlg.modelo.ocultar = checked }
    Flickable {
        width: parent.width
        height: Math.min(contentHeight, dlg.parent ? dlg.parent.height * 0.55 : 300)
        contentHeight: todas.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Column {
            id: todas
            width: parent.width - 12
            spacing: 6
            Repeater {
                model: [["cen", "Centros"], ["act", "Actividades"]]
                Column {
                    id: hoja
                    required property var modelData
                    readonly property var bloques: { dlg.modelo.version; return dlg.modelo.bloques(modelData[0]) }
                    visible: bloques.length > 0
                    width: todas.width
                    spacing: 6
                    Text { topPadding: 8; text: hoja.modelData[1]; font.pixelSize: 15; font.weight: Font.DemiBold; color: tema.texto }
                    Repeater {
                        model: hoja.bloques.length
                        Item {
                            id: uno
                            required property int index
                            readonly property var b: hoja.bloques[index] || ({ nombre: "", modo: "", clave: "" })
                            readonly property bool estrecho: width < 420
                            width: hoja.width
                            height: estrecho ? modos.height + 22 : modos.height
                            Text { width: uno.estrecho ? parent.width : parent.width - modos.width - 10; height: uno.estrecho ? 20 : parent.height; verticalAlignment: Text.AlignVCenter; text: uno.b.nombre; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 14; color: tema.texto }
                            Segmentos {
                                id: modos
                                anchors { right: parent.right; bottom: parent.bottom }
                                width: uno.estrecho ? parent.width : 290
                                implicitHeight: tema.tactil ? 38 : 30
                                opciones: [{ texto: "Según vaya" }, { texto: "Plegado" }, { texto: "Desplegado" }]
                                actual: ["", "p", "a"].indexOf(uno.b.modo)
                                onElegida: n => dlg.modelo.ponerModo(hoja.modelData[0], uno.b.clave, ["", "p", "a"][n])
                            }
                        }
                    }
                }
            }
        }
    }
    botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlg.close() }
}
