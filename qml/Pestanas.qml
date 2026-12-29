import QtQuick
import QtQuick.Controls.Basic

ListView {
    id: barra

    required property var sesion
    signal cerrarPedido(int pestana)
    signal menuPedido(int pestana)

    height: 38
    orientation: ListView.Horizontal
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    model: sesion
    currentIndex: sesion.activa
    highlightMoveDuration: 0
    onCountChanged: Qt.callLater(() => positionViewAtIndex(sesion.activa, ListView.Contain))
    onCurrentIndexChanged: Qt.callLater(() => positionViewAtIndex(sesion.activa, ListView.Contain))

    // La rueda del ratón desplaza las pestañas.
    WheelHandler {
        onWheel: e => barra.contentX = Math.max(0, Math.min(barra.contentX - e.angleDelta.y, barra.contentWidth - barra.width))
    }

    delegate: Rectangle {
        id: pestana

        required property int index
        required property string titulo
        required property string ruta
        required property bool sinGuardar
        required property bool problema
        required property bool activa

        width: Math.max(90, Math.min(220, nombre.implicitWidth + 54))
        height: barra.height
        color: activa ? tema.vista : raton.containsMouse ? tema.sobre : tema.ventana
        Rectangle { width: parent.width; height: 2; color: tema.acento; visible: pestana.activa }
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: tema.borde }

        Text {
            id: nombre
            anchors { left: parent.left; leftMargin: 12; right: cierre.left; verticalCenter: parent.verticalCenter }
            text: pestana.titulo
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            color: pestana.problema ? tema.negativo : pestana.activa ? tema.texto : tema.tenue
        }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            drag.target: null
            property bool moviendo: false
            onPressed: moviendo = false
            onClicked: e => {
                if (moviendo)
                    return
                if (e.button === Qt.MiddleButton)
                    barra.cerrarPedido(pestana.index)
                else if (e.button === Qt.RightButton)
                    barra.menuPedido(pestana.index)
                else
                    barra.sesion.activar(pestana.index)
            }
            // Arrastrar cambia el orden al soltar.
            preventStealing: true
            onPositionChanged: e => {
                if (pressed && Math.abs(e.x - width / 2) > width / 2 + 10)
                    moviendo = true
            }
            onReleased: e => {
                if (!moviendo)
                    return
                const p = mapToItem(barra.contentItem, e.x, e.y)
                const i = barra.indexAt(Math.max(0, Math.min(p.x, barra.contentWidth - 1)), 5)
                if (i >= 0)
                    barra.sesion.mover(pestana.index, i)
            }
            ToolTip.visible: containsMouse && !pressed && pestana.ruta.includes("/")
            ToolTip.delay: 800
            ToolTip.text: pestana.ruta
        }
        Rectangle {
            id: cierre
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            width: 24
            height: 24
            radius: 4
            color: sobre.containsMouse ? tema.borde : "transparent"
            Rectangle { // sin guardar
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: tema.neutro
                visible: pestana.sinGuardar && !sobre.containsMouse
            }
            Icono {
                anchors.centerIn: parent
                width: 16
                height: 16
                nombre: "window-close"
                color: tema.texto
                visible: !pestana.sinGuardar || sobre.containsMouse
            }
            MouseArea {
                id: sobre
                anchors.fill: parent
                hoverEnabled: true
                onClicked: barra.cerrarPedido(pestana.index)
            }
        }
    }
}
