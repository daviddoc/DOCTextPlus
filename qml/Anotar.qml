import QtQuick
import QtQuick.Controls.Basic

// Anotar un momento de un audio o un trozo de un PDF: título, nota y categoría.
Popup {
    id: caja

    required property var boveda
    signal guardado(string destino, string letrero)

    property string archivo: ""
    property string letrero: "" // «0:04», «p. 16»
    property string cita: ""
    property int cat: 0
    property string problema: ""
    property var escribir: null // (titulo, texto, cat) → { ok, mensaje, destino }
    property var alCerrar: null

    function preparar(datos: var) {
        archivo = datos.archivo
        letrero = datos.letrero
        cita = datos.cita || ""
        escribir = datos.escribir
        alCerrar = datos.alCerrar || null
        cat = 0
        problema = ""
        titulo.clear()
        texto.clear()
    }
    function guardar() {
        Qt.inputMethod.commit()
        const r = escribir(titulo.text, texto.text, cat)
        if (!r.ok) { // lo escrito no se pierde
            problema = r.mensaje
            return
        }
        guardado(r.destino, letrero)
        close()
    }
    function conAlt(e: var): bool { return e.modifiers === Qt.AltModifier && e.key >= Qt.Key_0 && e.key <= Qt.Key_8 }

    x: (parent.width - width) / 2
    y: 8 // arriba: el teclado del móvil no la tapa
    width: Math.min(parent.width - 16, 560)
    padding: 14
    modal: true
    focus: true
    closePolicy: texto.length + titulo.length === 0 ? Popup.CloseOnEscape | Popup.CloseOnPressOutside : Popup.CloseOnEscape
    background: Rectangle { color: tema.ventana; radius: 10; border.color: tema.borde }
    onOpened: titulo.forceActiveFocus() // Intro pasa a la nota
    onClosed: if (alCerrar) alCerrar()

    contentItem: Column {
        spacing: 10
        Text {
            width: parent.width
            text: "Anotar en " + caja.letrero + "  ·  " + caja.archivo.slice(caja.archivo.lastIndexOf("/") + 1)
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 15
            font.bold: true
            color: tema.texto
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: caja.cita === "" ? "" : "“" + caja.cita + "”"
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            font.pixelSize: 14
            color: tema.tenue
        }
        Campo {
            id: titulo
            objectName: "tituloDeAnotar"
            width: parent.width
            placeholderText: "Título (opcional)"
            Keys.onShortcutOverride: e => e.accepted = caja.conAlt(e)
            Keys.onPressed: e => {
                if (caja.conAlt(e)) {
                    caja.cat = e.key - Qt.Key_0
                    e.accepted = true
                    return
                }
                if (e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter && e.key !== Qt.Key_Down)
                    return
                e.accepted = true
                if (e.modifiers & Qt.ControlModifier) caja.guardar(); else texto.forceActiveFocus()
            }
            onSalir: caja.close()
        }
        ScrollView {
            width: parent.width
            height: Math.max(90, Math.min(texto.implicitHeight, 200))
            TextArea {
                id: texto
                objectName: "notaDeAnotar"
                placeholderText: caja.cita === "" ? "Tu nota (vacía, queda como marcador)" : "Tu nota (opcional)"
                wrapMode: TextEdit.Wrap
                font.pixelSize: 15
                color: tema.texto
                placeholderTextColor: tema.tenue
                selectionColor: tema.seleccion
                selectedTextColor: tema.texto
                selectByMouse: true
                background: Rectangle { color: tema.vista; radius: 6; border.width: 1; border.color: texto.activeFocus ? tema.acento : tema.borde }
                Keys.onShortcutOverride: e => e.accepted = caja.conAlt(e)
                KeyNavigation.priority: KeyNavigation.BeforeItem
                KeyNavigation.backtab: titulo
                Keys.onPressed: e => {
                    if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier))
                        caja.guardar()
                    else if (caja.conAlt(e))
                        caja.cat = e.key - Qt.Key_0
                    else
                        return
                    e.accepted = true
                }
            }
        }
        Flow {
            width: parent.width
            spacing: 4
            Repeater {
                model: caja.visible ? caja.boveda.nombresDeCategorias() : []
                Boton {
                    required property string modelData
                    required property int index
                    readonly property var colores: tema.claro ? ["#6b737c", "#c99700", "#2b8a3e", "#d6336c", "#1971c2", "#e8590c", "#7048e8", "#0c8599", "#66800b"]
                                                              : ["#8a9199", "#ffd43b", "#51cf66", "#ff6b6b", "#4dabf7", "#ffa94d", "#b197fc", "#3bc9db", "#a9b665"]
                    text: tema.tactil ? "  " + modelData : index + "  " + modelData // los números son de Alt+número
                    elegido: caja.cat === index
                    onClicked: caja.cat = index
                    Rectangle { x: 5; anchors.verticalCenter: parent.verticalCenter; width: 5; height: 14; radius: 2; color: parent.colores[parent.index] }
                }
            }
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: caja.problema
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 14
            color: tema.negativo
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            Boton { text: "Cancelar"; onClicked: caja.close() }
            Boton { text: "Guardar"; relleno: true; atajo: "Ctrl+Intro"; onClicked: caja.guardar() }
        }
    }
}
