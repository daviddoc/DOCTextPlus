import QtQuick
import QtQuick.Controls.Basic

// Recuadro con título, contenido y botones.
Popup {
    id: dialogo

    property string titulo: ""
    property string mensaje: ""
    property string problema: ""
    default property alias contenido: hueco.data
    property alias botones: fila.data
    property int anchura: 520
    property Item principal: null // el botón que se pulsa con Intro

    x: (parent.width - width) / 2
    y: Math.max(8, (parent.height - height) / 3)
    width: Math.min(parent.width - 24, anchura)
    padding: 18
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: tema.ventana; radius: 8; border.color: tema.borde }

    contentItem: Column {
        spacing: 12
        focus: true
        Keys.onReturnPressed: if (dialogo.principal) dialogo.principal.clicked()
        Keys.onEnterPressed: if (dialogo.principal) dialogo.principal.clicked()
        Text {
            width: parent.width
            text: dialogo.titulo
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 19
            font.bold: true
            color: tema.texto
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: dialogo.mensaje
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 15
            color: tema.tenue
        }
        Column { id: hueco; width: parent.width; spacing: 10 }
        Text {
            width: parent.width
            visible: text !== ""
            text: dialogo.problema
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 14
            color: tema.negativo
        }
        Flow { id: fila; width: parent.width; spacing: 8 }
    }
}
