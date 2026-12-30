import QtQuick
import QtQuick.Controls.Basic

// Lista de notas, resultados, etiquetas, encabezados…
ListaBuscada {
    id: lista

    property int notaActual: -1
    signal elegida(string tipo, string titulo, int nota, int linea, bool otra)
    signal editar(string tipo, int linea, string titulo) // un snippet, una persona o una etiqueta
    signal menuPedido(string tipo, int linea) // botón derecho o pulsación larga
    property bool conEtiquetas: false // se pueden renombrar

    elegible: i => model.elegible(i)
    onElegidaFila: (i, otra) => { const f = itemAtIndex(i); if (f) f.elegir(otra) }
    onEditarFila: i => { const f = itemAtIndex(i); if (f && f.editable) editar(f.tipo, f.linea, f.titulo) }
    reuseItems: true

    // Si la lista cambia sola (al guardar, al llegar algo de OneDrive…), se queda por donde iba.
    property real previo: 0
    Connections {
        target: lista.model
        function onAntes() { lista.previo = lista.contentY }
        function onCambio() {
            lista.forceLayout()
            lista.contentY = Math.max(lista.originY, Math.min(lista.previo, lista.originY + lista.contentHeight - lista.height))
            if (!lista.activeFocus)
                lista.marcada = Math.max(0, lista.siguiente(0, 1))
            else if (lista.siguiente(0, 1) < 0)
                lista.volver()
            else
                lista.marcada = Math.max(lista.siguiente(Math.min(lista.marcada, lista.count - 1), -1), lista.siguiente(0, 1))
        }
    }

    delegate: Rectangle {
        id: fila

        required property int index
        required property string titulo
        required property string detalle
        required property string tipo
        required property int nota
        required property int linea
        required property int sangria

        readonly property bool pulsable: tipo !== "seccion" && tipo !== "aviso" && tipo !== "rota"
        readonly property bool dosLineas: (tipo === "nota" || tipo === "apartado" || tipo === "agenda" || tipo === "proceso" || tipo === "carpeta" || tipo === "snippet" || tipo === "persona") && detalle !== ""
        readonly property bool editable: tipo === "snippet" || tipo === "persona" || (tipo === "etiqueta" && lista.conEtiquetas)

        function elegir(otra: bool) {
            if (pulsable)
                lista.elegida(tipo, titulo, nota, linea, otra)
        }

        Accessible.role: tipo === "seccion" ? Accessible.Heading : pulsable ? Accessible.ListItem : Accessible.StaticText
        Accessible.name: titulo.replace(/<[^>]*>/g, "") + (detalle !== "" ? ", " + detalle : "")
        Accessible.onPressAction: elegir(false)
        width: lista.width
        height: (tipo === "linea" ? 26 : tipo === "seccion" ? 36 : dosLineas ? 44 : 30) + (tema.tactil ? 10 : 0)
        radius: 6
        color: raton.pressed && pulsable ? tema.borde
             : lista.senalada === index ? (lista.activeFocus ? tema.pulsado : tema.marcado)
             : (tipo === "nota" && nota === lista.notaActual) ? tema.marcado
             : raton.containsMouse && pulsable ? tema.sobre : "transparent"

        Icono { id: dibujo; visible: fila.tipo === "carpeta"; x: 12; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; nombre: "folder"; color: tema.tenue }
        Text {
            id: texto
            x: (dibujo.visible ? 36 : 14) + Math.min(fila.sangria, 5) * 14
            y: fila.dosLineas ? 5 : (fila.height - height) / 2
            width: fila.width - x - 14 - (cuenta.visible ? cuenta.width + 8 : 0) - (lapiz.visible ? lapiz.width : 0)
            text: fila.tipo === "linea" ? fila.titulo.replace(/\uE000/g, tema.enlace) : fila.titulo
            textFormat: fila.tipo === "linea" ? Text.StyledText : Text.PlainText
            elide: Text.ElideRight
            maximumLineCount: 1
            font.pixelSize: fila.tipo === "seccion" ? 12 : fila.tipo === "linea" || fila.tipo === "aviso" ? 13 : 14
            font.capitalization: fila.tipo === "seccion" ? Font.AllUppercase : Font.MixedCase
            font.bold: fila.tipo === "seccion"
            font.strikeout: fila.tipo === "rota"
            color: fila.tipo === "linea" ? tema.tenue
                 : fila.tipo === "seccion" || fila.tipo === "aviso" || fila.tipo === "rota" ? tema.tenue
                 : fila.tipo === "etiqueta" ? tema.positivo : tema.texto
        }
        Text {
            visible: fila.dosLineas
            x: texto.x
            anchors.top: texto.bottom
            anchors.topMargin: 1
            width: texto.width
            text: fila.detalle
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 12
            color: tema.tenue
        }
        Text {
            id: cuenta
            visible: !fila.dosLineas && fila.detalle !== ""
            anchors { right: parent.right; rightMargin: 14 + (lapiz.visible ? lapiz.width - 6 : 0); verticalCenter: parent.verticalCenter }
            text: fila.detalle
            textFormat: Text.PlainText
            font.pixelSize: 12
            color: tema.tenue
        }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressAndHold: { lista.marcada = fila.index; lista.menuPedido(fila.tipo, fila.linea) }
            onClicked: e => {
                if (e.button === Qt.RightButton) {
                    if (fila.pulsable) {
                        lista.marcada = fila.index
                        lista.menuPedido(fila.tipo, fila.linea)
                    }
                    return
                }
                if (fila.pulsable)
                    lista.marcada = fila.index
                fila.elegir((e.modifiers & Qt.ControlModifier) !== 0)
            }
        }
        Boton {
            id: lapiz
            visible: fila.editable && (tema.tactil || raton.containsMouse || hovered || (lista.activeFocus && lista.senalada === fila.index))
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            text: fila.tipo === "etiqueta" ? "Renombrar en todas las notas (F2)" : "Editar (F2)"
            icono: "document-edit"
            soloIcono: true
            onClicked: lista.editar(fila.tipo, fila.linea, fila.titulo)
        }
    }
}
