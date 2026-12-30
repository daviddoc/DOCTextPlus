import QtQuick
import QtQuick.Controls.Basic

// Una cuenta atrás: cuánto falta, para qué y, si tiene principio, cuánto ha pasado.
AbstractButton {
    id: cuenta
    property var c: ({ texto: "", proyecto: "", queda: 0, cuando: "", avance: -1 })
    readonly property color tinte: c.queda <= 2 ? tema.negativo : c.queda <= 7 ? tema.neutro : tema.acento
    implicitWidth: Math.max(que.implicitWidth, cuando.implicitWidth) + dias.width + 34
    implicitHeight: 46
    focusPolicy: Qt.NoFocus
    Accessible.name: (c.queda === 0 ? "Hoy" : c.queda === 1 ? "Queda 1 día" : "Quedan " + c.queda + " días") + ", " + [c.texto, c.cuando, c.proyecto].filter(x => x).join(", ")
    background: Rectangle {
        radius: 10
        color: cuenta.hovered ? tema.sobre : tema.cabecera
        Rectangle { visible: cuenta.c.avance >= 0; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 5 } height: 3; radius: 2; color: tema.borde; Rectangle { height: 3; radius: 2; width: parent.width * Math.max(0, cuenta.c.avance); color: cuenta.tinte } }
    }
    contentItem: Item {
        Column {
            id: dias
            x: 10
            width: Math.max(30, numero.implicitWidth)
            anchors { verticalCenter: parent.verticalCenter; verticalCenterOffset: cuenta.c.avance >= 0 ? -3 : 0 }
            Text { id: numero; anchors.horizontalCenter: parent.horizontalCenter; text: cuenta.c.queda === 0 ? "hoy" : cuenta.c.queda; font.pixelSize: cuenta.c.queda === 0 ? 14 : 18; font.weight: Font.Bold; color: cuenta.tinte }
            Text { visible: cuenta.c.queda > 0; anchors.horizontalCenter: parent.horizontalCenter; text: cuenta.c.queda === 1 ? "día" : "días"; font.pixelSize: 10; color: tema.tenue }
        }
        Column {
            anchors { left: dias.right; leftMargin: 12; right: parent.right; rightMargin: 8; verticalCenter: dias.verticalCenter }
            Text { id: que; width: parent.width; text: cuenta.c.texto; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: tema.tactil ? 14 : 13; color: tema.texto }
            Text { id: cuando; width: parent.width; text: cuenta.c.cuando + (cuenta.c.proyecto !== "" ? " · " + cuenta.c.proyecto : ""); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 11; color: tema.tenue }
        }
    }
}
