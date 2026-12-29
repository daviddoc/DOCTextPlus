import QtQuick

// Lo que va a cambiar, nota por nota. Se marca y se desmarca con la casilla o con Espacio; Intro o un clic llevan al sitio.
ListaBuscada {
    id: lista

    signal elegido(string ruta, int linea, bool otra)

    elegible: i => model.elegible(i)
    onElegidaFila: (i, otra) => { const f = itemAtIndex(i); if (f) elegido(f.ruta, f.linea, otra) }
    Keys.onSpacePressed: model.marcar(marcada)
    onCountChanged: if (!activeFocus) marcada = 0

    delegate: Rectangle {
        id: fila
        required property int index
        required property string titulo
        required property string detalle
        required property string tipo
        required property int marca
        required property string ruta
        required property int linea
        readonly property bool nota: tipo !== "caso"

        width: lista.width
        height: Math.max(tema.tactil ? 42 : nota ? 32 : 26, letrero.height + 8)
        radius: 6
        color: lista.senalada === index ? (lista.activeFocus ? tema.pulsado : tema.marcado) : raton.containsMouse ? tema.sobre : "transparent"

        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            onClicked: e => { lista.marcada = fila.index; lista.elegido(fila.ruta, fila.linea, (e.modifiers & Qt.ControlModifier) !== 0) }
        }
        Rectangle {
            id: casilla
            visible: fila.tipo !== "aviso"
            x: fila.nota ? 10 : 26
            y: fila.nota ? (fila.height - height) / 2 : 6
            width: tema.tactil ? 22 : 15
            height: width
            radius: 3
            border.color: fila.marca ? tema.acento : tema.tenue
            color: fila.marca ? tema.acento : "transparent"
            Text { anchors.centerIn: parent; text: fila.marca === 1 ? "✓" : fila.marca === 2 ? "–" : ""; font.pixelSize: parent.width - 3; font.bold: true; color: tema.sobreAcento }
            MouseArea { anchors { fill: parent; margins: -7 } onClicked: { lista.marcada = fila.index; lista.model.marcar(fila.index) } }
        }
        Text {
            id: letrero
            x: casilla.x + casilla.width + 9
            y: 4
            width: fila.width - x - 12 - (cuenta.visible ? cuenta.width + 8 : 0)
            height: Math.max(implicitHeight, fila.nota ? (tema.tactil ? 34 : 24) : 0)
            verticalAlignment: Text.AlignVCenter
            text: fila.nota ? fila.titulo : fila.titulo.replace(/\uE001/g, tema.negativo).replace(/\uE002/g, tema.positivo)
            textFormat: fila.nota ? Text.PlainText : Text.StyledText
            wrapMode: fila.nota ? Text.NoWrap : Text.Wrap
            maximumLineCount: fila.nota ? 1 : 4
            elide: Text.ElideRight
            font.pixelSize: fila.nota ? 14 : 13
            color: fila.tipo === "aviso" ? tema.tenue : fila.nota ? tema.texto : tema.tenue
        }
        Text {
            id: cuenta
            visible: fila.detalle !== ""
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, fila.width * 0.55)
            text: fila.detalle
            elide: Text.ElideRight
            font.pixelSize: 12
            color: fila.tipo === "aviso" ? tema.neutro : tema.tenue
        }
    }
}
