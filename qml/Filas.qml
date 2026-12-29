import QtQuick
import QtQuick.Controls.Basic

// Lista de notas, resultados, etiquetas o encabezados.
ListView {
    id: lista

    property int notaActual: -1
    property bool conCursor: false
    signal elegida(string tipo, string titulo, int nota, int linea)

    function elegirActual() {
        if (currentItem)
            currentItem.elegir()
    }

    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    highlightMoveDuration: 0
    ScrollBar.vertical: ScrollBar {}

    // Si la lista cambia sola (al guardar, al llegar algo de OneDrive…), se queda por donde iba.
    property real previo: 0
    Connections {
        target: lista.model
        function onAntes() { lista.previo = lista.contentY }
        function onCambio() {
            lista.forceLayout()
            lista.contentY = Math.max(lista.originY, Math.min(lista.previo, lista.originY + lista.contentHeight - lista.height))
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
        readonly property bool dosLineas: tipo === "nota" && detalle !== ""

        function elegir() {
            if (pulsable)
                lista.elegida(tipo, titulo, nota, linea)
        }

        width: lista.width
        height: (tipo === "linea" ? 26 : tipo === "seccion" ? 36 : dosLineas ? 44 : 30) + (tema.tactil ? 10 : 0)
        radius: 6
        color: raton.pressed && pulsable ? tema.borde
             : (lista.conCursor && ListView.isCurrentItem) ? tema.marcado
             : (tipo === "nota" && nota === lista.notaActual) ? tema.marcado
             : raton.containsMouse && pulsable ? tema.sobre : "transparent"

        Text {
            id: texto
            x: 14 + Math.min(fila.sangria, 5) * 14
            y: fila.dosLineas ? 5 : (fila.height - height) / 2
            width: fila.width - x - 14 - (cuenta.visible ? cuenta.width + 8 : 0)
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
            anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
            text: fila.detalle
            textFormat: Text.PlainText
            font.pixelSize: 12
            color: tema.tenue
        }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                lista.currentIndex = fila.index
                fila.elegir()
            }
        }
    }
}
