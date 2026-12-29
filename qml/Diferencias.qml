import QtQuick
import QtQuick.Controls.Basic

// Dos textos comparados: en rojo lo que solo está en el primero y en verde lo del otro, con las palabras que cambian más marcadas.
ListView {
    id: lista
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    activeFocusOnTab: true
    keyNavigationEnabled: false
    ScrollBar.vertical: ScrollBar {}
    Keys.onPressed: e => {
        const paso = { [Qt.Key_Down]: 40, [Qt.Key_Up]: -40, [Qt.Key_PageDown]: height - 40, [Qt.Key_PageUp]: 40 - height, [Qt.Key_Home]: -1e9, [Qt.Key_End]: 1e9 }[e.key]
        if (paso === undefined)
            return
        e.accepted = true
        if (Math.abs(paso) > 1e8)
            paso < 0 ? positionViewAtBeginning() : positionViewAtEnd()
        else
            contentY = Math.max(originY, Math.min(contentY + paso, originY + Math.max(0, contentHeight - height)))
    }
    delegate: Rectangle {
        required property string titulo
        required property string detalle
        required property string tipo
        width: ListView.view.width
        height: renglon.height + 4
        color: tipo === "mia" ? tema.fondoNegativo : tipo === "disco" ? tema.fondoPositivo : "transparent"
        Text {
            x: 8
            y: 2
            text: parent.tipo === "mia" ? "-" : parent.tipo === "disco" ? "+" : ""
            font.pixelSize: 13
            color: tema.texto
        }
        Text {
            id: renglon
            readonly property bool marcado: parent.detalle !== "" && parent.tipo !== "salto"
            x: 22
            y: 2
            width: parent.width - x - 14
            text: marcado ? parent.detalle.replace(/\uE001/g, tema.claro ? "#a01020" : "#ff9aa5").replace(/\uE002/g, tema.claro ? "#0b6b35" : "#7dffb0") : parent.titulo
            textFormat: marcado ? Text.StyledText : Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 13
            color: parent.tipo === "salto" ? tema.tenue : tema.texto
        }
    }
}
