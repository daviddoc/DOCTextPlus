import QtQuick
import QtQuick.Controls.Basic

// Árbol de carpetas y notas, con ratón, dedo o teclado. Arrastrar una fila a una carpeta la mueve.
ListView {
    id: arbol

    required property var modelo
    property string rutaActual: ""
    property bool conPermiso: false
    property string marcada: ""     // la fila del teclado; no tiene por qué ser la nota abierta
    property int ultimaFila: 0      // dónde estaba, por si desaparece
    property string llevando: ""
    property string sobreCarpeta: "" // «/»: la raíz
    property string destello: ""    // lo que se acaba de crear o mover
    property bool quieto: false     // no desplazarse aunque cambie la nota abierta
    readonly property int alto: tema.tactil ? 42 : 30
    signal abrir(string ruta, bool nueva, bool escribir)
    signal menuPedido(string ruta, bool carpeta)
    signal mover(string ruta, string carpeta)
    signal renombrar(string ruta, bool carpeta)
    signal borrar(string ruta)
    signal deshacer()
    signal salir()

    clip: true
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    currentIndex: -1
    model: modelo
    ScrollBar.vertical: ScrollBar {}

    function nombreDe(ruta: string): string { return ruta.slice(ruta.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "") }

    // Que esa fila se vea, abriendo las carpetas que haga falta.
    function mostrar(ruta: string): int {
        const i = ruta === "" ? -1 : modelo.mostrar(ruta)
        if (i >= 0)
            Qt.callLater(() => positionViewAtIndex(i, ListView.Contain))
        return i
    }
    function revelar() { mostrar(rutaActual) }
    function marcar(ruta: string) {
        marcada = ruta
        ultimaFila = Math.max(0, mostrar(ruta))
    }
    function senalar(ruta: string) {
        marcar(ruta)
        destello = ruta
        apagar.restart()
    }
    Timer { id: apagar; interval: 1800; onTriggered: arbol.destello = "" }
    function enfocar() {
        if (modelo.filaDe(marcada) < 0)
            marcada = modelo.filaDe(rutaActual) >= 0 ? rutaActual : modelo.rutaEn(Math.min(ultimaFila, count - 1))
        forceActiveFocus()
    }
    onRutaActualChanged: {
        if (quieto)
            return
        if (rutaActual !== "")
            marcada = rutaActual
        revelar()
        otraVez.restart()
    }
    Timer { id: otraVez; interval: 150; onTriggered: arbol.revelar() } // al abrir, el panel aún está cogiendo su tamaño

    // ---------- Teclado ----------

    function irAFila(i: int) {
        const n = Math.max(0, Math.min(i, count - 1))
        marcada = modelo.rutaEn(n)
        ultimaFila = n
        positionViewAtIndex(n, ListView.Contain)
    }
    property string escrito: ""
    Timer { id: olvidar; interval: 900; onTriggered: arbol.escrito = "" }

    Keys.onShortcutOverride: e => {
        // Estas teclas son del árbol aunque también sean un atajo del programa.
        const sin = !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
        e.accepted = (sin && (e.key === Qt.Key_F2 || e.key === Qt.Key_Delete || e.key === Qt.Key_Menu)) || (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier)
    }
    Keys.onPressed: e => {
        if (count === 0)
            return
        let i = modelo.filaDe(marcada)
        const nueva = i < 0
        if (nueva)
            i = Math.min(ultimaFila, count - 1)
        const ruta = modelo.rutaEn(i), carpeta = modelo.esCarpetaEn(i), abierta = modelo.abiertaEn(i)
        const pagina = Math.max(1, Math.floor(height / alto) - 1)
        const mandos = e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)
        e.accepted = true
        if (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier) {
            deshacer()
        } else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !(mandos & ~Qt.ControlModifier)) {
            if (carpeta)
                modelo.alternar(ruta)
            else
                abrir(ruta, mandos !== 0, true)
        } else if (mandos) {
            e.accepted = false
        } else if (e.key === Qt.Key_Down) {
            irAFila(nueva ? i : i + 1)
        } else if (e.key === Qt.Key_Up) {
            irAFila(nueva ? i : i - 1)
        } else if (e.key === Qt.Key_PageDown) {
            irAFila(i + pagina)
        } else if (e.key === Qt.Key_PageUp) {
            irAFila(i - pagina)
        } else if (e.key === Qt.Key_Home) {
            irAFila(0)
        } else if (e.key === Qt.Key_End) {
            irAFila(count - 1)
        } else if (e.key === Qt.Key_Right) {
            if (carpeta && !abierta)
                modelo.alternar(ruta)
            else if (carpeta && modelo.rutaEn(i + 1).startsWith(ruta + "/"))
                irAFila(i + 1)
        } else if (e.key === Qt.Key_Left) {
            if (carpeta && abierta)
                modelo.alternar(ruta)
            else if (ruta.includes("/"))
                irAFila(modelo.filaDe(ruta.slice(0, ruta.lastIndexOf("/"))))
        } else if (e.key === Qt.Key_F2) {
            renombrar(ruta, carpeta)
        } else if (e.key === Qt.Key_Delete) {
            borrar(ruta)
        } else if (e.key === Qt.Key_Menu) {
            menuPedido(ruta, carpeta)
        } else if (e.key === Qt.Key_Escape) {
            salir()
        } else if (e.text !== "" && e.text >= " " && !(e.key === Qt.Key_Space && escrito === "")) {
            escrito += e.text
            olvidar.restart()
            const j = modelo.buscar(escrito, escrito.length === 1 ? i + 1 : i)
            if (j >= 0)
                irAFila(j)
        } else {
            e.accepted = false
        }
    }

    // ---------- Conservar el sitio cuando cambia la lista ----------

    property real previo: 0
    Connections {
        target: arbol.modelo
        function onAntes() { arbol.previo = arbol.contentY }
        function onCambio() {
            arbol.forceLayout()
            arbol.contentY = Math.max(arbol.originY, Math.min(arbol.previo, arbol.originY + arbol.contentHeight - arbol.height))
        }
    }

    // ---------- Arrastrar ----------

    // Una carpeta cerrada se abre si te quedas quieto encima.
    Timer {
        id: espera
        interval: 1100
        onTriggered: if (arbol.llevando !== "" && arbol.sobreCarpeta !== "/") arbol.modelo.desplegar(arbol.sobreCarpeta)
    }
    onSobreCarpetaChanged: espera.restart()
    Timer { // y se desplaza sola en los bordes
        running: arbol.llevando !== "" && (zona.dedoY < 24 || zona.dedoY > arbol.height - 24)
        interval: 30
        repeat: true
        onTriggered: {
            arbol.contentY = Math.max(arbol.originY, Math.min(arbol.contentY + (zona.dedoY < 24 ? -8 : 8), arbol.originY + Math.max(0, arbol.contentHeight - arbol.height)))
            zona.apuntar()
        }
    }

    // Un solo receptor para todas las filas: así no se corta al desplazarse ni al cambiar la lista.
    MouseArea {
        id: zona
        parent: arbol.contentItem
        y: arbol.contentY
        width: arbol.width
        height: arbol.height
        z: 2
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        preventStealing: !dedo

        property bool dedo: false
        property point inicio
        property string cogida: ""  // la ruta que hay donde se pulsó
        property bool soltada: false
        property real dedoX: 0
        property real dedoY: 0
        readonly property int sobre: containsMouse && arbol.llevando === "" ? filaEn(mouseY) : -1

        function filaEn(y: real): int {
            const i = Math.floor((arbol.contentY - arbol.originY + y) / arbol.alto)
            return i >= 0 && i < arbol.count ? i : -1
        }
        function apuntar() {
            if (dedoX < 0 || dedoX > width || dedoY < 0 || dedoY > height) {
                arbol.sobreCarpeta = ""
                return
            }
            const i = filaEn(dedoY), r = arbol.modelo.rutaEn(i)
            const donde = i < 0 ? "/" : arbol.modelo.esCarpetaEn(i) ? r : r.includes("/") ? r.slice(0, r.lastIndexOf("/")) : "/"
            // Solo se señala un sitio al que se pueda llevar.
            arbol.sobreCarpeta = donde === arbol.llevando || donde.startsWith(arbol.llevando + "/") || donde === suya() ? "" : donde
        }
        function suya(): string { return arbol.llevando.includes("/") ? arbol.llevando.slice(0, arbol.llevando.lastIndexOf("/")) : "/" }

        onPressed: e => {
            dedo = e.source !== undefined && e.source !== Qt.MouseEventNotSynthesized
            inicio = Qt.point(e.x, e.y)
            cogida = arbol.modelo.rutaEn(filaEn(e.y))
            soltada = false
            if (!dedo)
                arbol.forceActiveFocus()
            if (cogida !== "")
                arbol.marcada = cogida
        }
        onPressAndHold: if (dedo && cogida !== "") arbol.menuPedido(cogida, arbol.modelo.esCarpetaEn(arbol.modelo.filaDe(cogida)))
        onPositionChanged: e => {
            if (!pressed || dedo || cogida === "" || !(pressedButtons & Qt.LeftButton) || !arbol.conPermiso)
                return
            if (arbol.llevando === "" && Math.abs(e.x - inicio.x) + Math.abs(e.y - inicio.y) < 10)
                return
            dedoX = e.x
            dedoY = e.y
            arbol.llevando = cogida
            apuntar()
        }
        onReleased: soltar(true)
        onCanceled: soltar(false)
        function soltar(vale: bool) {
            const que = arbol.llevando, donde = arbol.sobreCarpeta
            arbol.llevando = ""
            arbol.sobreCarpeta = ""
            if (que === "")
                return
            soltada = true
            if (vale && donde !== "")
                arbol.mover(que, donde === "/" ? "" : donde)
        }
        onClicked: e => {
            if (soltada)
                return
            if (cogida === "") { // el hueco de abajo es la raíz de la bóveda
                if (e.button === Qt.RightButton)
                    arbol.menuPedido("", true)
                return
            }
            const i = arbol.modelo.filaDe(cogida), carpeta = arbol.modelo.esCarpetaEn(i)
            arbol.ultimaFila = Math.max(0, i)
            if (e.button === Qt.RightButton)
                arbol.menuPedido(cogida, carpeta)
            else if (carpeta)
                arbol.modelo.alternar(cogida)
            else
                arbol.abrir(cogida, e.button === Qt.MiddleButton || (e.modifiers & Qt.ControlModifier) !== 0, dedo)
        }
    }

    delegate: Item {
        id: fila

        required property int index
        required property string nombre
        required property string ruta
        required property bool esCarpeta
        required property int nivel
        required property bool abierta
        required property bool otro
        readonly property bool destino: arbol.sobreCarpeta !== "" && esCarpeta && arbol.sobreCarpeta === ruta
        readonly property bool actual: ruta === arbol.rutaActual

        // Lo que dice un lector de pantalla.
        Accessible.role: Accessible.TreeItem
        Accessible.name: nombre
        Accessible.description: esCarpeta ? (abierta ? "Carpeta abierta" : "Carpeta cerrada") : ""
        Accessible.selected: actual
        Accessible.onPressAction: if (esCarpeta) arbol.modelo.alternar(ruta); else arbol.abrir(ruta, false, false)

        width: arbol.width
        height: arbol.alto
        opacity: arbol.llevando !== "" && (arbol.llevando === ruta || ruta.startsWith(arbol.llevando + "/")) ? 0.45 : 1

        Rectangle {
            anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
            radius: 6
            color: fila.destino ? tema.pulsado : fila.actual ? tema.marcado : zona.sobre === fila.index ? tema.sobre : "transparent"
            border.width: fila.destino || arbol.destello === fila.ruta ? 2 : arbol.activeFocus && arbol.marcada === fila.ruta ? 1 : 0
            border.color: tema.acento
        }
        Icono {
            x: 12 + fila.nivel * 16
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: fila.esCarpeta
            nombre: "arrow-right"
            rotation: fila.abierta ? 90 : 0
            color: tema.tenue
        }
        Rectangle { // una nota: un punto
            x: (fila.otro ? 17 : 18) + fila.nivel * 16
            width: fila.otro ? 6 : 4
            height: width
            radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            visible: !fila.esCarpeta
            // Lo que no es una nota, con el punto hueco
            color: fila.otro ? "transparent" : fila.actual ? tema.acento : tema.tenue
            border.width: fila.otro ? 1 : 0
            border.color: fila.actual ? tema.acento : tema.tenue
        }
        Text {
            x: 34 + fila.nivel * 16
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - 14
            text: fila.nombre
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: tema.tactil ? 16 : 14
            font.weight: fila.esCarpeta ? Font.Medium : Font.Normal
            color: fila.esCarpeta || fila.actual || zona.sobre === fila.index ? tema.texto : tema.tenue
        }
    }

    Rectangle { // la raíz como destino
        parent: arbol
        anchors.fill: parent
        anchors.margins: 2
        visible: arbol.sobreCarpeta === "/"
        color: "transparent"
        radius: 6
        border.width: 2
        border.color: tema.acento
    }
    Rectangle { // lo que se lleva y adónde irá
        parent: arbol
        z: 10
        visible: arbol.llevando !== ""
        x: Math.max(4, Math.min(zona.dedoX + 14, arbol.width - width - 4))
        y: Math.min(zona.dedoY + 20, arbol.height - height - 4)
        width: Math.min(letrero.implicitWidth + 20, arbol.width - 8)
        height: letrero.implicitHeight + 10
        radius: 6
        color: tema.cabecera
        border.color: arbol.sobreCarpeta === "" ? tema.borde : tema.acento
        opacity: 0.95
        Text {
            id: letrero
            anchors { fill: parent; leftMargin: 10; rightMargin: 10; topMargin: 5 }
            text: arbol.nombreDe(arbol.llevando) + "\n" + (arbol.sobreCarpeta === "" ? "Llévala a otra carpeta" : "→ " + (arbol.sobreCarpeta === "/" ? "Raíz de la bóveda" : arbol.nombreDe(arbol.sobreCarpeta)))
            textFormat: Text.PlainText
            elide: Text.ElideRight
            maximumLineCount: 2
            font.pixelSize: 13
            color: tema.texto
        }
    }
}
