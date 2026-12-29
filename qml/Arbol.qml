import QtQuick
import QtQuick.Controls.Basic

// Árbol de carpetas y notas. Arrastrar una fila a una carpeta la mueve.
ListView {
    id: arbol

    required property var modelo
    property string rutaActual: ""
    property bool conPermiso: false
    property string llevando: ""
    property string sobreCarpeta: "" // «/»: la raíz
    signal abrir(string ruta, bool nueva)
    signal menuPedido(string ruta, bool carpeta)
    signal mover(string ruta, string carpeta)

    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    highlightMoveDuration: 0
    model: modelo
    ScrollBar.vertical: ScrollBar {}

    // Que la nota abierta se vea en el árbol.
    function revelar() {
        if (rutaActual === "")
            return
        const i = modelo.mostrar(rutaActual)
        if (i >= 0)
            Qt.callLater(() => positionViewAtIndex(i, ListView.Contain))
    }
    onRutaActualChanged: { revelar(); otraVez.restart() }
    Timer { id: otraVez; interval: 150; onTriggered: arbol.revelar() } // al abrir, el panel aún está cogiendo su tamaño

    property real previo: 0
    Connections {
        target: arbol.modelo
        function onAntes() { arbol.previo = arbol.contentY }
        function onCambio() {
            arbol.forceLayout()
            arbol.contentY = Math.max(arbol.originY, Math.min(arbol.previo, arbol.originY + arbol.contentHeight - arbol.height))
        }
    }

    // Una carpeta cerrada se abre si te quedas encima mientras arrastras.
    Timer {
        id: espera
        interval: 700
        onTriggered: if (arbol.llevando !== "" && arbol.sobreCarpeta !== "/") arbol.modelo.desplegar(arbol.sobreCarpeta)
    }
    onSobreCarpetaChanged: espera.restart()
    Timer { // y se desplaza sola en los bordes
        running: arbol.llevando !== "" && (rotulo.y < 30 || rotulo.y > arbol.height - 40)
        interval: 40
        repeat: true
        onTriggered: arbol.contentY = Math.max(arbol.originY, Math.min(arbol.contentY + (rotulo.y < 30 ? -12 : 12), arbol.originY + Math.max(0, arbol.contentHeight - arbol.height)))
    }

    delegate: Rectangle {
        id: fila

        required property int index
        required property string nombre
        required property string ruta
        required property bool esCarpeta
        required property int nivel
        required property bool abierta

        width: arbol.width
        height: 32
        color: arbol.sobreCarpeta === ruta && esCarpeta ? tema.pulsado
             : ruta === arbol.rutaActual ? tema.marcado
             : raton.containsMouse && arbol.llevando === "" ? tema.sobre : "transparent"
        opacity: arbol.llevando === ruta ? 0.5 : 1

        Icono {
            x: 6 + fila.nivel * 14
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: fila.esCarpeta
            nombre: "arrow-right"
            rotation: fila.abierta ? 90 : 0
            color: tema.tenue
        }
        Icono {
            x: 24 + fila.nivel * 14
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: fila.esCarpeta
            nombre: fila.abierta ? "folder-open" : "folder"
            color: tema.acento
        }
        Text {
            x: (fila.esCarpeta ? 46 : 28) + fila.nivel * 14
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 10
            text: fila.nombre
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 14
            font.bold: fila.esCarpeta
            color: fila.esCarpeta ? tema.texto : tema.texto
        }
        MouseArea {
            id: raton
            property point inicio
            property bool dedo: false
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
            preventStealing: arbol.llevando !== ""
            onPressed: e => {
                inicio = Qt.point(e.x, e.y)
                dedo = e.source !== Qt.MouseEventNotSynthesized
            }
            onPressAndHold: if (dedo) arbol.menuPedido(fila.ruta, fila.esCarpeta)
            onPositionChanged: e => {
                if (!pressed || dedo || !(pressedButtons & Qt.LeftButton) || !arbol.conPermiso)
                    return
                if (arbol.llevando === "" && Math.abs(e.x - inicio.x) + Math.abs(e.y - inicio.y) < 12)
                    return
                arbol.llevando = fila.ruta
                const p = mapToItem(arbol, e.x, e.y)
                rotulo.x = p.x + 12
                rotulo.y = p.y + 4
                const i = p.x >= 0 && p.x < arbol.width && p.y >= 0 && p.y < arbol.height ? arbol.indexAt(p.x, p.y + arbol.contentY) : -2
                const it = i >= 0 ? arbol.itemAtIndex(i) : null
                arbol.sobreCarpeta = i === -2 ? "" : !it ? "/" : it.esCarpeta ? it.ruta : it.ruta.includes("/") ? it.ruta.slice(0, it.ruta.lastIndexOf("/")) : "/"
            }
            onReleased: soltar(true)
            onCanceled: soltar(false)
            function soltar(vale: bool) {
                const que = arbol.llevando, donde = arbol.sobreCarpeta
                arbol.llevando = ""
                arbol.sobreCarpeta = ""
                if (que === "")
                    return
                raton.arrastrada = true
                const carpeta = donde === "/" ? "" : donde
                const suya = que.includes("/") ? que.slice(0, que.lastIndexOf("/")) : ""
                if (vale && donde !== "" && carpeta !== suya && carpeta !== que && !carpeta.startsWith(que + "/"))
                    arbol.mover(que, carpeta)
            }
            property bool arrastrada: false
            onClicked: e => {
                if (arrastrada) {
                    arrastrada = false
                    return
                }
                if (e.button === Qt.RightButton)
                    arbol.menuPedido(fila.ruta, fila.esCarpeta)
                else if (fila.esCarpeta)
                    arbol.modelo.alternar(fila.ruta)
                else
                    arbol.abrir(fila.ruta, e.button === Qt.MiddleButton || (e.modifiers & Qt.ControlModifier) !== 0)
            }
        }
    }

    // El hueco de abajo es la raíz de la bóveda.
    footer: MouseArea {
        width: arbol.width
        height: 60
        acceptedButtons: Qt.RightButton
        onClicked: arbol.menuPedido("", true)
    }

    Rectangle {
        id: rotulo
        parent: arbol
        z: 10
        visible: arbol.llevando !== ""
        width: Math.min(letrero.implicitWidth + 20, 260)
        height: 28
        radius: 4
        color: tema.seleccion
        Text {
            id: letrero
            anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
            verticalAlignment: Text.AlignVCenter
            text: arbol.llevando.slice(arbol.llevando.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "")
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 13
            color: tema.texto
        }
    }
}
