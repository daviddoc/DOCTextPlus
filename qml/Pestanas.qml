import QtQuick
import QtQuick.Controls.Basic

ListView {
    id: barra

    required property var grupo
    property bool apagada: false // el foco está en otro panel
    property int cogida: -1     // la suya que se arrastra
    property int hueco: -1      // delante de cuál caería la que se arrastra, suya o de otro panel
    property int suya: -1       // si es de esta barra, cuál
    property real dedoX: 0
    readonly property bool cambia: hueco >= 0 && (suya < 0 || (hueco !== suya && hueco !== suya + 1))
    signal elegida(int pestana)
    signal arrastrada(int pestana, real x, real y) // en coordenadas del panel
    signal soltada(bool vale)
    signal cerrarPedido(int pestana)
    signal menuPedido(int pestana, var debajo) // «debajo»: la pestaña, si ha sido con el dedo

    orientation: ListView.Horizontal
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    spacing: 2
    model: grupo
    currentIndex: grupo.activa
    highlightMoveDuration: 0
    keyNavigationEnabled: false
    function ver() { positionViewAtIndex(grupo.activa, ListView.Contain) }
    onCountChanged: Qt.callLater(ver)
    onCurrentIndexChanged: Qt.callLater(ver)

    // La rueda del ratón desplaza las pestañas.
    function rodar(cuanto: real): bool { correr(-cuanto); return true }
    function rodarDeLado(cuanto: real): bool { return rodar(cuanto) }
    function correr(cuanto: real) {
        contentX = Math.max(originX, Math.min(contentX + cuanto, originX + Math.max(0, contentWidth - width)))
    }

    // Dónde caería, según la mitad de pestaña sobre la que se está.
    function apuntar(en: real, cual: int) {
        dedoX = en
        suya = cual
        calcular()
    }
    function calcular() {
        const x = contentX + dedoX
        let i = 0
        for (; i < count; ++i) {
            const p = itemAtIndex(i)
            if (p ? x < p.x + p.width / 2 : x < contentX)
                break
        }
        hueco = i
    }
    function dejar() {
        hueco = -1
        suya = -1
    }
    function lineaX(): real {
        const p = itemAtIndex(Math.min(hueco, count - 1))
        if (!p)
            return 0
        return (hueco >= count ? p.x + p.width : p.x) - contentX - (hueco === 0 ? 0 : 2.5)
    }
    Timer {
        running: barra.hueco >= 0 && (barra.dedoX < 24 || barra.dedoX > barra.width - 24)
        interval: 30
        repeat: true
        onTriggered: { barra.correr(barra.dedoX < 24 ? -10 : 10); barra.calcular() }
    }

    delegate: Item {
        id: pestana

        required property int index
        required property string titulo
        required property string ruta
        required property bool sinGuardar
        required property bool problema
        required property bool activa
        required property bool externa

        width: Math.max(96, Math.min(210, nombre.implicitWidth + 48))
        height: barra.height
        Accessible.role: Accessible.PageTab
        Accessible.name: titulo + (problema ? ", con un problema al guardar" : sinGuardar ? ", sin guardar" : "")
        Accessible.selected: activa
        Accessible.onPressAction: barra.elegida(index)
        opacity: barra.cogida === index ? 0.45 : 1

        Rectangle {
            width: parent.width
            y: 4
            height: parent.height + 6 // redonda solo por arriba
            radius: 8
            color: pestana.activa ? (barra.apagada ? tema.cabecera : tema.vista) : raton.containsMouse ? tema.sobre : "transparent"
        }
        Text {
            id: nombre
            anchors { left: parent.left; leftMargin: 12; right: cierre.left; rightMargin: 4; verticalCenter: parent.verticalCenter; verticalCenterOffset: 2 }
            text: (pestana.externa ? "↗ " : "") + pestana.titulo
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            font.italic: pestana.externa
            color: pestana.problema ? tema.negativo : (pestana.activa && !barra.apagada) || raton.containsMouse ? tema.texto : tema.tenue
        }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            property bool dedo: false
            property bool movida: false
            property point inicio
            preventStealing: !dedo
            onPressed: e => {
                dedo = e.source !== undefined && e.source !== Qt.MouseEventNotSynthesized
                movida = false
                inicio = Qt.point(e.x, e.y)
            }
            onPressAndHold: if (dedo) barra.menuPedido(pestana.index, pestana)
            onPositionChanged: e => {
                if (!pressed || dedo || !(pressedButtons & Qt.LeftButton) || barra.count < 1)
                    return
                if (!movida && Math.abs(e.x - inicio.x) + Math.abs(e.y - inicio.y) < 10)
                    return
                movida = true
                barra.cogida = pestana.index
                const p = mapToItem(barra.parent.parent, e.x, e.y)
                barra.arrastrada(pestana.index, p.x, p.y)
            }
            onReleased: soltar(true)
            onCanceled: soltar(false)
            function soltar(vale: bool) {
                if (barra.cogida < 0)
                    return
                barra.cogida = -1
                barra.soltada(vale)
            }
            onClicked: e => {
                if (movida)
                    return
                if (e.button === Qt.MiddleButton)
                    barra.cerrarPedido(pestana.index)
                else if (e.button === Qt.RightButton)
                    barra.menuPedido(pestana.index, null)
                else
                    barra.elegida(pestana.index)
            }
            ToolTip.visible: containsMouse && !pressed && barra.cogida < 0
            ToolTip.delay: 800
            ToolTip.text: pestana.ruta.startsWith("content://") ? "Archivo de otra app" : pestana.ruta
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
            Accessible.role: Accessible.Button
            Accessible.name: "Cerrar " + pestana.titulo
            Accessible.onPressAction: barra.cerrarPedido(pestana.index)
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
}
