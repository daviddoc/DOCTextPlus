import QtQuick
import QtQuick.Controls.Basic

// Barra de desplazamiento de lado: siempre a la vista mientras haga falta.
ScrollBar {
    id: barra
    orientation: Qt.Horizontal
    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    minimumSize: 0.08
    padding: 2
    background: Rectangle { color: tema.vista; opacity: 0.85 }
    contentItem: Rectangle {
        implicitWidth: 60
        implicitHeight: tema.tactil ? 5 : 8
        radius: height / 2
        color: barra.pressed ? tema.acento : tema.tenue
        opacity: barra.pressed || barra.hovered ? 1 : 0.55
    }
}
