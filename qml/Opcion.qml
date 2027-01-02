import QtQuick
import QtQuick.Controls.Basic

// Una línea de un menú.
MenuItem {
    id: opcion
    property string atajo: ""
    property bool puesta: false // la que vale ahora, entre varias
    implicitWidth: letra.implicitWidth + (atajo !== "" ? teclas.implicitWidth + 14 : 0) + (puesta ? 55 : 42)
    implicitHeight: visible ? (tema.tactil ? 44 : 32) : 0
    padding: 0
    activeFocusOnTab: visible && enabled // las flechas se saltan las que no se ven
    Accessible.name: text
    contentItem: Item {
        Text {
            id: letra
            anchors { left: parent.left; leftMargin: opcion.puesta ? 27 : 14; right: teclas.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            text: opcion.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            color: opcion.enabled ? tema.texto : tema.tenue
            opacity: opcion.enabled ? 1 : 0.6
        }
        Text { visible: opcion.puesta; x: 10; anchors.verticalCenter: parent.verticalCenter; text: "✓"; font.pixelSize: 13; font.bold: true; color: tema.acento }
        Text {
            id: teclas
            anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
            text: opcion.atajo
            width: text === "" ? 0 : implicitWidth
            font.pixelSize: 12
            color: tema.tenue
        }
    }
    background: Rectangle {
        anchors { fill: parent; leftMargin: 4; rightMargin: 4 }
        radius: 4
        color: opcion.highlighted && opcion.enabled ? tema.marcado : "transparent"
    }
}
