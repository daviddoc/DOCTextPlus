import QtQuick
import QtQuick.Controls.Basic

ListView {
    id: barra

    required property var sesion
    property int llevando: -1   // la que se arrastra
    property int hueco: -1      // delante de cuál caería
    property real dedoX: 0
    readonly property bool cambia: llevando >= 0 && hueco >= 0 && hueco !== llevando && hueco !== llevando + 1
    signal cerrarPedido(int pestana)
    signal menuPedido(int pestana)

    orientation: ListView.Horizontal
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    spacing: 2
    model: sesion
    currentIndex: sesion.activa
    highlightMoveDuration: 0
    keyNavigationEnabled: false
    function ver() { positionViewAtIndex(sesion.activa, ListView.Contain) }
    onCountChanged: Qt.callLater(ver)
    onCurrentIndexChanged: Qt.callLater(ver)

    // La rueda del ratón desplaza las pestañas.
    WheelHandler { onWheel: e => barra.correr(-e.angleDelta.y - e.angleDelta.x) }
    function correr(cuanto: real) {
        contentX = Math.max(originX, Math.min(contentX + cuanto, originX + Math.max(0, contentWidth - width)))
    }

    // Dónde caería, según la mitad de pestaña sobre la que se está.
    function apuntar() {
        const x = contentX + dedoX
        let i = 0
        for (; i < count; ++i) {
            const p = itemAtIndex(i)
            if (p ? x < p.x + p.width / 2 : x < contentX)
                break
        }
        hueco = i
    }
    function lineaX(): real {
        const p = itemAtIndex(Math.min(hueco, count - 1))
        if (!p)
            return 0
        return (hueco >= count ? p.x + p.width : p.x) - contentX - (hueco === 0 ? 0 : 2.5)
    }
    Timer {
        running: barra.llevando >= 0 && (barra.dedoX < 24 || barra.dedoX > barra.width - 24)
        interval: 30
        repeat: true
        onTriggered: { barra.correr(barra.dedoX < 24 ? -10 : 10); barra.apuntar() }
    }

    delegate: Item {
        id: pestana

        required property int index
        required property string titulo
        required property string ruta
        required property bool sinGuardar
        required property bool problema
        required property bool activa

        width: Math.max(96, Math.min(210, nombre.implicitWidth + 48))
        height: barra.height
        opacity: barra.llevando === index ? 0.45 : 1

        Rectangle {
            width: parent.width
            y: 4
            height: parent.height + 6 // redonda solo por arriba
            radius: 8
            color: pestana.activa ? tema.vista : raton.containsMouse ? tema.sobre : "transparent"
        }
        Text {
            id: nombre
            anchors { left: parent.left; leftMargin: 12; right: cierre.left; rightMargin: 4; verticalCenter: parent.verticalCenter; verticalCenterOffset: 2 }
            text: pestana.titulo
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            color: pestana.problema ? tema.negativo : pestana.activa || raton.containsMouse ? tema.texto : tema.tenue
        }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            property bool dedo: false
            property bool movida: false
            property real inicio: 0
            preventStealing: !dedo
            onPressed: e => {
                dedo = e.source !== undefined && e.source !== Qt.MouseEventNotSynthesized
                movida = false
                inicio = e.x
            }
            onPressAndHold: if (dedo) barra.menuPedido(pestana.index)
            onPositionChanged: e => {
                if (!pressed || dedo || !(pressedButtons & Qt.LeftButton) || barra.count < 2)
                    return
                if (!movida && Math.abs(e.x - inicio) < 10)
                    return
                movida = true
                barra.dedoX = mapToItem(barra, e.x, 0).x
                barra.llevando = pestana.index
                barra.apuntar()
            }
            onReleased: soltar(true)
            onCanceled: soltar(false)
            function soltar(vale: bool) {
                const de = barra.llevando, a = barra.hueco, si = vale && barra.cambia
                barra.llevando = -1
                barra.hueco = -1
                if (si)
                    barra.sesion.mover(de, a > de ? a - 1 : a)
            }
            onClicked: e => {
                if (movida)
                    return
                if (e.button === Qt.MiddleButton)
                    barra.cerrarPedido(pestana.index)
                else if (e.button === Qt.RightButton)
                    barra.menuPedido(pestana.index)
                else
                    barra.sesion.activar(pestana.index)
            }
            ToolTip.visible: containsMouse && !pressed && barra.llevando < 0
            ToolTip.delay: 800
            ToolTip.text: pestana.ruta
        }
        Rectangle {
            id: cierre
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter; verticalCenterOffset: 2 }
            width: tema.tactil ? 32 : 20
            height: width
            radius: 4
            color: sobre.containsMouse ? tema.borde : "transparent"
            readonly property bool punto: pestana.sinGuardar && !sobre.containsMouse
            Rectangle { // sin guardar
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: tema.neutro
                visible: cierre.punto
            }
            Icono {
                anchors.centerIn: parent
                width: 14
                height: 14
                nombre: "window-close"
                color: tema.texto
                visible: !cierre.punto && (pestana.activa || raton.containsMouse || sobre.containsMouse)
            }
            MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: true; onClicked: barra.cerrarPedido(pestana.index) }
        }
    }

    Rectangle { // aquí caerá
        parent: barra
        z: 10
        visible: barra.cambia
        x: Math.max(0, Math.min(visible ? barra.lineaX() : 0, barra.width - width))
        y: 4
        width: 3
        height: barra.height - 6
        radius: 1.5
        color: tema.acento
    }
    Rectangle { // la que se lleva, bajo el ratón
        parent: barra
        z: 11
        visible: barra.llevando >= 0
        x: Math.max(0, Math.min(barra.dedoX + 10, barra.width - width))
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(letrero.implicitWidth + 20, 210)
        height: 24
        radius: 6
        color: tema.cabecera
        border.color: tema.acento
        opacity: 0.92
        Text {
            id: letrero
            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
            verticalAlignment: Text.AlignVCenter
            text: barra.llevando >= 0 ? barra.itemAtIndex(barra.llevando)?.titulo ?? "" : ""
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 13
            color: tema.texto
        }
    }
}
