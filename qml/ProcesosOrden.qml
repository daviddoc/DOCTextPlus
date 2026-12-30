import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Organizar los procesos: las columnas y las filas de la tabla, en dos listas que se ordenan arrastrando.
// Cada cambio se hace al momento, y se deshace con Ctrl+Z.
Popup {
    id: orden
    property var raiz // Procesos
    property var poner // ProcesosPoner
    readonly property var modelo: raiz.modelo
    readonly property bool dos: width >= 760
    readonly property bool act: modelo.hoja === "act"
    readonly property string cosa: act ? "actividad" : "centro"
    property int cual: 0 // en estrecho, la lista que se ve: 0 columnas, 1 filas
    property string mensaje: ""
    property bool grave: false
    readonly property var columnas: { modelo.version; return visible ? modelo.columnasOrden() : [] }
    readonly property var filas: { modelo.version; return visible ? modelo.filasOrden() : [] }

    function abrir(que: string, n: int) {
        mensaje = ""
        cual = que === "fila" ? 1 : 0
        open()
        Qt.callLater(() => {
            const l = cual === 1 ? listaFilas : listaColumnas, d = cual === 1 ? filas : columnas
            const i = n < 0 ? 0 : d.findIndex(x => (cual === 1 ? x.fila : x.col) === n)
            l.ir(Math.max(0, i))
            l.lista.forceActiveFocus()
        })
    }
    function contar(r: var): bool {
        mensaje = r.mensaje || ""
        grave = !r.ok
        return r.ok
    }
    function volver() { (cual === 1 || (dos && listaFilas.ultima) ? listaFilas : listaColumnas).tomar() }
    function irAFila(f: int) { const i = filas.findIndex(x => x.fila === f); if (i >= 0) listaFilas.ir(i) }
    function deshacer() { modelo.deshacer(); mensaje = "Deshecho"; grave = false }

    parent: T.Overlay.overlay
    readonly property bool lleno: parent && parent.width < 760
    x: Math.round((parent.width - width) / 2)
    y: lleno ? 0 : Math.round((parent.height - height) / 2)
    width: lleno ? parent.width : Math.min(980, parent.width - 60)
    height: lleno ? parent.height : Math.min(760, parent.height - 50)
    padding: lleno ? 10 : 18
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { radius: orden.lleno ? 0 : 12; color: tema.ventana; border.color: orden.lleno ? "transparent" : tema.borde }
    onClosed: if (!tema.tactil) raiz.enfocar()

    // Una de las dos listas.
    component Lista: Item {
        id: parte
        property alias lista: vista
        property var datos: []
        property bool deFilas: false
        property string titulo: ""
        property string botonTexto: ""
        signal anadir()
        signal menuPedido(var d, var boton)
        signal cambiar(var d)
        signal quitar(var d)
        property int llevada: -1
        property bool ultima: false // la que ha tenido el teclado
        property int hueco: -1 // delante de la que caería
        function ir(i: int) { vista.currentIndex = i; vista.positionViewAtIndex(i, ListView.Contain) }
        function esMovible(d: var): bool { return !!d && !d.fijo }
        // Lleva la «i» delante de la «h» y sigue en ella.
        function mover(i: int, h: int) {
            const d = datos[i]
            if (!esMovible(d) || h < 0)
                return
            const r = deFilas ? orden.modelo.moverFila(d.fila, h < datos.length ? datos[h].fila : datos[datos.length - 1].fila + 1)
                              : orden.modelo.moverColumna(d.col, datos[Math.min(h, datos.length - 1)].col)
            if (!orden.contar(r))
                return
            const esta = x => x.clase === d.clase && x.nombre === d.nombre && x.codigo === d.codigo
            Qt.callLater(() => {
                let k = datos.findIndex(esta)
                if (!deFilas && d.clase === "hueco") // todas se llaman igual
                    k = h > i ? h - 1 : h
                if (k >= 0)
                    ir(k)
            })
        }
        function unPaso(p: int) { // Alt y las flechas
            const i = vista.currentIndex, d = datos[i]
            if (!esMovible(d))
                return
            if (!deFilas) {
                if (i + p >= 0 && i + p < datos.length - 1)
                    mover(i, p > 0 ? i + 2 : i - 1)
                return
            }
            // Un apartado salta al otro lado de su vecino; un paso, una fila.
            const nivel = x => x.clase === "proceso" ? 0 : x.clase === "sub" ? 1 : 2
            const n = nivel(d)
            if (p < 0) {
                let k = i - 1
                while (k > 0 && nivel(datos[k]) > n)
                    --k
                if (k >= 0)
                    mover(i, k)
            } else {
                let k = i + 1
                while (k < datos.length && nivel(datos[k]) > n) // lo suyo
                    ++k
                if (k >= datos.length)
                    return
                ++k
                while (n < 2 && k < datos.length && nivel(datos[k]) > n) // lo del siguiente
                    ++k
                mover(i, k)
            }
        }
        function sitioDe(y: real): int { // en la lista, delante de cuál
            const p = vista.contentY + y
            let i = vista.indexAt(10, p)
            if (i < 0)
                return p <= vista.originY ? 0 : datos.length
            const it = vista.itemAtIndex(i)
            if (it && p > it.y + it.height / 2)
                ++i
            if (!deFilas)
                return Math.min(i, datos.length - 1) // tras el final de la tabla no va nada
            const f = orden.modelo.dondeCae(datos[llevada].fila, i < datos.length ? datos[i].fila : datos[datos.length - 1].fila + 1)
            if (f < 0)
                return -1
            const k = datos.findIndex(x => x.fila >= f)
            return k < 0 ? datos.length : k
        }

        Item {
            id: cabeza
            width: parent.width
            height: tema.tactil ? 46 : 38
            Text { visible: orden.dos; anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter } text: parte.titulo; font.pixelSize: 15; font.weight: Font.DemiBold; color: tema.texto }
            Boton { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: parte.botonTexto; icono: "list-add"; onClicked: parte.anadir() }
        }
        Rectangle {
            anchors { top: cabeza.bottom; topMargin: 4; bottom: parent.bottom; left: parent.left; right: parent.right }
            radius: 8
            color: tema.vista
            border.color: tema.borde
            ListView {
                id: vista
                anchors { fill: parent; margins: 3 }
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: parte.llevada < 0
                onActiveFocusChanged: if (activeFocus) { listaColumnas.ultima = listaFilas.ultima = false; parte.ultima = true }
                keyNavigationEnabled: false
                highlightMoveDuration: 0
                model: parte.datos.length
                currentIndex: 0
                ScrollBar.vertical: ScrollBar {}
                Keys.onShortcutOverride: e => e.accepted = (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier) || (e.key === Qt.Key_F2 && !e.modifiers) || (e.modifiers === Qt.AltModifier && (e.key === Qt.Key_Up || e.key === Qt.Key_Down))
                Keys.onPressed: e => {
                    const d = parte.datos[currentIndex]
                    const a = { [Qt.Key_Down]: currentIndex + 1, [Qt.Key_Up]: currentIndex - 1, [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1, [Qt.Key_PageDown]: currentIndex + 10, [Qt.Key_PageUp]: currentIndex - 10 }[e.key]
                    e.accepted = true
                    if (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier)
                        orden.deshacer()
                    else if (e.modifiers === Qt.AltModifier && (e.key === Qt.Key_Up || e.key === Qt.Key_Down))
                        parte.unPaso(e.key === Qt.Key_Up ? -1 : 1)
                    else if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier))
                        e.accepted = false
                    else if (a !== undefined)
                        parte.ir(Math.max(0, Math.min(count - 1, a)))
                    else if (e.key === Qt.Key_Left || e.key === Qt.Key_Right)
                        (e.key === Qt.Key_Left ? listaColumnas : listaFilas).tomar()
                    else if (d && (e.key === Qt.Key_F2 || e.key === Qt.Key_Return || e.key === Qt.Key_Enter))
                        parte.cambiar(d)
                    else if (d && e.key === Qt.Key_Delete)
                        parte.quitar(d)
                    else if (e.text === "n")
                        parte.anadir()
                    else
                        e.accepted = false
                }
                delegate: Item {
                    id: fila
                    required property int index
                    readonly property var d: parte.datos[index] || ({ clase: "", nombre: "", codigo: "", detalle: "", ponentes: [], fijo: true })
                    readonly property bool raya: d.clase === "proceso" || d.clase === "sub"
                    readonly property bool sinNada: d.clase === "hueco"
                    width: ListView.view.width
                    height: (tema.tactil ? 48 : sinNada ? 28 : 38) + (d.ponentes && d.ponentes.length > 0 ? 16 : 0)
                    opacity: parte.llevada === index ? 0.4 : 1
                    Rectangle {
                        anchors { fill: parent; margins: 1 }
                        radius: 7
                        color: fila.ListView.isCurrentItem && fila.ListView.view.activeFocus ? tema.marcado : toque.containsMouse ? tema.sobre : fila.d.clase === "proceso" ? tema.cabecera : "transparent"
                    }
                    MouseArea {
                        id: toque
                        anchors.fill: parent
                        hoverEnabled: !tema.tactil
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: e => { vista.currentIndex = fila.index; vista.forceActiveFocus(); if (e.button === Qt.RightButton || tema.tactil) parte.menuPedido(fila.d, mas) }
                        onDoubleClicked: if (!tema.tactil) parte.cambiar(fila.d)
                    }
                    Item { // de aquí se arrastra
                        id: asa
                        width: tema.tactil ? 44 : 30
                        height: parent.height
                        visible: !fila.d.fijo
                        Icono { anchors.centerIn: parent; width: 14; height: 14; nombre: "application-menu"; color: tema.tenue }
                        MouseArea {
                            anchors.fill: parent
                            preventStealing: true
                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                            onPressed: { vista.currentIndex = fila.index; vista.forceActiveFocus(); parte.llevada = fila.index; parte.hueco = -1 }
                            onPositionChanged: e => { empuje.y = mapToItem(vista, 0, e.y).y; parte.hueco = parte.sitioDe(empuje.y) }
                            onReleased: { const i = parte.llevada, h = parte.hueco; parte.llevada = -1; parte.hueco = -1; if (h >= 0 && h !== i && h !== i + 1) Qt.callLater(parte.mover, i, h) }
                            onCanceled: { parte.llevada = -1; parte.hueco = -1 }
                        }
                    }
                    Column {
                        anchors { left: asa.right; leftMargin: fila.d.clase === "paso" ? 14 : fila.d.clase === "sub" ? 6 : 2; right: codigo.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        Text {
                            width: parent.width
                            text: fila.d.nombre || (fila.d.clase === "sub" ? "Subproceso sin nombre" : fila.d.clase === "proceso" ? "Proceso sin nombre" : fila.d.codigo)
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.pixelSize: tema.tactil ? 15 : 13
                            font.weight: fila.d.clase === "proceso" || fila.d.clase === "entidad" ? Font.DemiBold : Font.Normal
                            font.italic: fila.sinNada
                            color: fila.sinNada || fila.d.clase === "sub" ? tema.tenue : tema.texto
                        }
                        Text { visible: text !== ""; width: parent.width; text: (fila.d.ponentes || []).map(p => p.nombre).join(", "); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 12; color: tema.tenue }
                    }
                    Text { id: codigo; anchors { right: mas.left; rightMargin: 2; verticalCenter: parent.verticalCenter } text: parte.deFilas && !fila.raya ? fila.d.codigo : ""; textFormat: Text.PlainText; font.pixelSize: 11; font.family: "DejaVu Sans Mono"; color: tema.tenue }
                    Boton { id: mas; anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter } visible: !fila.d.fijo; text: "Qué hacer con ella"; icono: "view-more-horizontal"; soloIcono: true; implicitHeight: tema.tactil ? 44 : 28; onClicked: { vista.currentIndex = fila.index; parte.menuPedido(fila.d, mas) } }
                }
                Rectangle { // dónde caería
                    readonly property Item otra: parte.hueco < 0 ? null : vista.itemAtIndex(Math.min(parte.hueco, vista.count - 1))
                    parent: vista.contentItem
                    visible: parte.llevada >= 0 && otra !== null
                    z: 5
                    x: 4
                    y: otra ? otra.y + (parte.hueco >= vista.count ? otra.height : 0) - 1 : 0
                    width: vista.width - 8
                    height: 3
                    radius: 2
                    color: tema.acento
                }
                Timer { // cerca de un borde, avanza solo
                    id: empuje
                    property real y: 0
                    interval: 16
                    repeat: true
                    running: parte.llevada >= 0 && parte.hueco >= 0
                    onTriggered: {
                        const m = 36, v = y < m ? (y - m) / 4 : y > vista.height - m ? (y - vista.height + m) / 4 : 0
                        if (v === 0)
                            return
                        vista.contentY = Math.max(vista.originY, Math.min(vista.originY + Math.max(0, vista.contentHeight - vista.height), vista.contentY + v))
                        parte.hueco = parte.sitioDe(y)
                    }
                }
            }
        }
        function tomar() { if (visible) vista.forceActiveFocus() }
    }

    contentItem: Item {
        Item {
            id: arriba
            width: parent.width
            height: tema.tactil ? 48 : 40
            Text { anchors { left: parent.left; leftMargin: 4; right: enDerecha.left; verticalCenter: parent.verticalCenter } elide: Text.ElideRight; text: orden.act ? "Organizar las actividades" : "Organizar los centros"; font.pixelSize: 19; font.bold: true; color: tema.texto }
            Row {
                id: enDerecha
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 4
                Boton { text: "Reiniciar el año…"; visible: orden.dos; onClicked: orden.poner.reiniciar() }
                Boton { text: "Deshacer"; atajo: "Ctrl+Z"; icono: "edit-undo"; soloIcono: true; onClicked: orden.deshacer() }
                Boton { text: "Listo"; relleno: true; implicitWidth: 80; onClicked: orden.close() }
            }
        }
        Segmentos {
            id: cambio
            visible: !orden.dos
            anchors { top: arriba.bottom; topMargin: 6 }
            width: parent.width
            height: visible ? implicitHeight : 0
            opciones: [{ texto: orden.act ? "Actividades" : "Centros" }, { texto: "Pasos" }]
            actual: orden.cual
            onElegida: n => orden.cual = n
        }
        Lista {
            id: listaColumnas
            objectName: "ordenColumnas"
            visible: orden.dos || orden.cual === 0
            anchors { top: cambio.bottom; topMargin: 6; bottom: pie.top; left: parent.left }
            width: orden.dos ? Math.round(parent.width * 0.42) : parent.width
            titulo: orden.act ? "Actividades" : "Centros"
            botonTexto: orden.act ? "Actividad" : "Centro"
            datos: orden.columnas
            onAnadir: orden.poner.entidad(lista.activeFocus ? lista.currentIndex : -1)
            onCambiar: d => { if (d.clase === "entidad") orden.poner.nombre(d) }
            onQuitar: d => orden.poner.quitarColumna(d.col, d.nombre)
            onMenuPedido: (d, b) => { menuColumna.d = d; menuColumna.popup(b, 0, b.height) }
        }
        Lista {
            id: listaFilas
            objectName: "ordenFilas"
            visible: orden.dos || orden.cual === 1
            anchors { top: cambio.bottom; topMargin: 6; bottom: pie.top; right: parent.right }
            width: orden.dos ? parent.width - listaColumnas.width - 14 : parent.width
            titulo: "Pasos, de lo último a lo primero"
            botonTexto: "Paso"
            deFilas: true
            datos: orden.filas
            onAnadir: orden.poner.fila(datos[lista.currentIndex] || datos[datos.length - 1])
            onCambiar: d => orden.poner.cambiarFila(d)
            onQuitar: d => orden.poner.quitarFila(d)
            onMenuPedido: (d, b) => { menuFila.d = d; menuFila.popup(b, 0, b.height) }
        }
        Item {
            id: pie
            anchors.bottom: parent.bottom
            width: parent.width
            height: tema.tactil && !orden.dos ? 48 : 30
            Text {
                anchors { left: parent.left; leftMargin: 4; right: reinicio.visible ? reinicio.left : parent.right; verticalCenter: parent.verticalCenter }
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font.pixelSize: 13
                color: orden.grave ? tema.negativo : tema.tenue
                text: orden.mensaje !== "" ? orden.mensaje : tema.tactil ? "Arrastra desde las tres rayas para ordenar" : "Arrastra desde las tres rayas, o Alt+↑ y Alt+↓ · Intro cambia · Supr quita · N añade"
            }
            Boton { id: reinicio; visible: !orden.dos; anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: "Reiniciar el año…"; onClicked: orden.poner.reiniciar() }
        }
    }

    Menus {
        id: menuColumna
        property var d: ({ clase: "", ponentes: [] })
        readonly property bool suya: d.clase === "entidad"
        readonly property int i: orden.columnas.findIndex(x => x.col === d.col)
        Opcion { visible: menuColumna.suya; text: "Cambiar el nombre…"; atajo: "Intro"; onTriggered: Qt.callLater(orden.poner.nombre, menuColumna.d) }
        Opcion { visible: menuColumna.suya && orden.act; text: "Añadir un ponente…"; onTriggered: Qt.callLater(orden.poner.ponente, menuColumna.d.col, menuColumna.d.nombre) }
        Opcion { visible: (menuColumna.d.ponentes || []).some(p => p.extra); text: "Quitar un ponente…"; onTriggered: Qt.callLater(orden.poner.quitarPonente, menuColumna.d) }
        Opcion { visible: menuColumna.suya; text: orden.act ? "Añadir otra actividad detrás…" : "Añadir otro centro detrás…"; atajo: "N"; onTriggered: Qt.callLater(orden.poner.entidad, menuColumna.i) }
        Opcion { visible: menuColumna.suya; text: "Poner una separación detrás"; onTriggered: orden.contar(orden.modelo.ponerHueco(orden.columnas[menuColumna.i + 1].col)) }
        Opcion { text: menuColumna.suya ? "Quitar de la tabla…" : "Quitar la separación"; atajo: "Supr"; onTriggered: Qt.callLater(orden.poner.quitarColumna, menuColumna.d.col, menuColumna.d.nombre) }
    }
    Menus {
        id: menuFila
        property var d: ({ clase: "" })
        Opcion { text: menuFila.d.clase === "paso" ? "Cambiar el nombre o el código…" : "Cambiar el nombre…"; atajo: "Intro"; onTriggered: Qt.callLater(orden.poner.cambiarFila, menuFila.d) }
        Opcion { text: "Añadir debajo…"; atajo: "N"; onTriggered: Qt.callLater(orden.poner.fila, menuFila.d) }
        Opcion { text: menuFila.d.clase === "paso" ? "Quitar el paso…" : "Quitar el apartado, sin sus pasos…"; atajo: "Supr"; onTriggered: Qt.callLater(orden.poner.quitarFila, menuFila.d) }
    }
}
