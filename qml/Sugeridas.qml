import QtQuick
import QtQuick.Controls.Basic

// Lo que se puede poner donde se escribe. El teclado sigue en la nota: las teclas las lleva Ayudas.
Rectangle {
    id: cuadro
    required property var ayudas
    readonly property int alto: tema.tactil ? 42 : 28
    property real tope: 400 // el sitio que hay
    width: Math.min(tope - 16, 420)
    height: Math.min(lista.count, tema.tactil ? 4 : 8) * alto + 8
    radius: 8
    color: tema.cabecera
    border.color: tema.borde
    ListView {
        id: lista
        anchors { fill: parent; margins: 4 }
        clip: true
        model: cuadro.ayudas.sugerencias
        currentIndex: cuadro.ayudas.marcada
        highlightMoveDuration: 0
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: fila
            required property int index
            required property string titulo
            required property string detalle
            required property string tipo
            Accessible.role: Accessible.ListItem
            Accessible.name: titulo + (detalle !== "" ? ", " + detalle : "")
            Accessible.selected: cuadro.ayudas.marcada === index
            Accessible.onPressAction: cuadro.ayudas.elegirSugerencia(index)
            width: ListView.view.width
            height: cuadro.alto
            radius: 5
            color: cuadro.ayudas.marcada === index ? tema.pulsado : raton.containsMouse ? tema.sobre : "transparent"
            Text {
                anchors { left: parent.left; leftMargin: 10; right: lado.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                text: fila.titulo
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 14
                color: fila.tipo === "etiqueta" ? tema.positivo : tema.texto
            }
            Text {
                id: lado
                anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                width: Math.min(implicitWidth, fila.width * 0.45)
                text: fila.detalle
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: 12
                color: tema.tenue
            }
            MouseArea { id: raton; anchors.fill: parent; hoverEnabled: true; onClicked: cuadro.ayudas.elegirSugerencia(fila.index) }
        }
    }
}
