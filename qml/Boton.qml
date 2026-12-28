import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: boton
    property bool activo: false
    property bool relleno: false
    implicitHeight: 48
    implicitWidth: etiqueta.implicitWidth + 28
    focusPolicy: Qt.NoFocus
    opacity: enabled ? 1 : 0.4
    contentItem: Text {
        id: etiqueta
        text: boton.text
        font.pixelSize: 15
        font.bold: boton.activo || boton.relleno
        color: boton.relleno ? "#0b1a22" : boton.activo ? "#38bdf8" : "#e6e8eb"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: boton.relleno ? 6 : 0
        color: boton.relleno ? (boton.down ? "#1d9fd6" : "#38bdf8")
             : boton.down ? "#2c323a" : boton.hovered ? "#262b32" : "transparent"
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 2
            color: "#38bdf8"
            visible: boton.activo
        }
    }
}
