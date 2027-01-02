import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Los procesos: en qué paso va cada centro y cada actividad. En una pantalla ancha, la tabla entera, con la ficha
// al lado; en una estrecha, la lista y la ficha de cada uno. La tabla también se puede ver en el móvil.
FocusScope {
    id: raiz

    required property var modelo // VistaProcesos
    property var boveda: null
    readonly property bool ancha: width >= 760
    property string vista: "" // tabla o lista; vacío, según el ancho
    readonly property bool enTabla: vista === "" ? ancha : vista === "tabla"
    property int entidad: -1 // la columna de la que se ve la ficha
    readonly property bool conTeclas: foco.activeFocus
    property bool acompana: false // al lado está el texto: la casilla señalada se ve siempre
    readonly property int fuente: tema.tactil ? 16 : 14
    readonly property int menor: tema.tactil ? 13 : 12
    readonly property color verde: Qt.rgba(tema.positivo.r, tema.positivo.g, tema.positivo.b, tema.claro ? 0.2 : 0.26) // hecho
    readonly property color naranja: Qt.rgba(tema.neutro.r, tema.neutro.g, tema.neutro.b, tema.claro ? 0.18 : 0.22) // no aplica
    readonly property color deProyecto: tema.claro ? "#8e44ad" : "#dcb3f0"
    signal enfocada()
    signal buscarPedido(string texto)
    signal textoPedido(int linea)
    signal aAgenda(string etiqueta, string texto)
    signal aviso(string texto, bool conDeshacer, bool grave)

    function enfocar() { foco.forceActiveFocus() }
    function contar(r: var): bool {
        if (r.mensaje)
            aviso(r.mensaje, r.ok, !r.ok)
        return r.ok
    }
    function abrir(col: int) {
        entidad = modelo.duena(col)
        enfocar()
    }
    function ponerHoja(h: string) {
        if (h === modelo.hoja)
            return
        soltar()
        fila = col = -1
        entidad = -1
        modelo.hoja = h
        lista.positionViewAtBeginning()
    }
    function verVista(v: string) { vista = v; prefs.poner("procesos-vista", v === (ancha ? "tabla" : "lista") ? "" : v); if (!ancha) entidad = -1; enfocar() }
    Component.onCompleted: vista = prefs.valor("procesos-vista", "")
    function irA(linea: int) { // tras buscarlo
        const h = modelo.hallado(linea)
        if (h.hoja === "")
            return
        ponerHoja(h.hoja)
        soltar()
        if (!enTabla || entidad >= 0) {
            entidad = modelo.duena(h.col)
            modelo.ficha(entidad)
        }
        modelo.descubrir(h.fila)
        senalar(h.fila, h.col)
    }
    property bool senal: false // la casilla a la que se acaba de llegar, aunque no se use el teclado
    Timer { id: apagar; interval: 4000; onTriggered: raiz.senal = false }
    function senalar(f: int, c: int) {
        fila = f
        col = c
        enfocar()
        senal = true
        apagar.restart()
        Qt.callLater(() => { if (enTabla) aLaVista(f, c); else if (fichaSola.item) fichaSola.item.verPaso() })
    }
    function seguir(c: var) { // el cursor del texto está en esa celda
        if (c.fila === fila && c.col === col && c.hoja === modelo.hoja)
            return
        ponerHoja(c.hoja)
        soltar()
        if (c.col >= 0 && (!enTabla || entidad >= 0)) {
            entidad = modelo.duena(c.col)
            modelo.ficha(entidad)
        }
        if (c.col >= 0)
            modelo.descubrir(c.fila)
        fila = c.fila
        col = c.col
        Qt.callLater(() => { if (enTabla) aLaVista(c.fila, c.col); else if (fichaSola.item) fichaSola.item.verPaso() })
    }
    function mostrarColumna(c: int) { if (enTabla) aLaVista(-1, c); else entidad = modelo.duena(c) }
    function conOrden(hacer: var) { soltarOrden.stop(); cargaOrden.active = true; hacer(cargaOrden.item) }
    function organizar(que: string, n: int) { conOrden(o => o.orden.abrir(que, n)) }
    // De la actividad «c», o de la que se está viendo.
    function ponente(c: int) {
        const suya = c >= 0 ? c : entidad >= 0 ? entidad : col >= 0 && conTeclas ? modelo.duena(col) : -1
        if (modelo.hoja !== "act")
            contar({ ok: false, mensaje: "Los ponentes son de las actividades: pasa a esa pestaña." })
        else if (suya < 0)
            contar({ ok: false, mensaje: "Abre antes la actividad a la que quieres añadirlo." })
        else
            conOrden(o => o.poner.ponente(suya, modelo.ficha(suya).nombre))
    }
    function anadir() { conOrden(o => o.poner.entidad(-1)) }
    function reiniciar() { conOrden(o => o.poner.reiniciar()) }
    function llevarAAgenda(f: int, c: int) {
        const d = modelo.ficha(modelo.duena(c)), p = modelo.celda(f, c)
        aAgenda(d.etiqueta, p.nombre)
    }

    // ---------- Casillas: la señalada y las elegidas ----------

    property int fila: -1 // de la tabla, no de la lista
    property int col: -1
    property var elegidas: ({}) // fila → { col: true }
    property int cambios: 0
    property int cuantas: 0
    property var ancla: null
    function soltar() { elegidas = {}; cuantas = 0; ancla = null; ++cambios }
    function contarElegidas() { let n = 0; for (const f in elegidas) n += Object.keys(elegidas[f]).length; cuantas = n; ++cambios }
    function marcasDe(f: int): string { // para dibujar la fila
        cambios
        const e = elegidas[f]
        if (!e)
            return ""
        let r = ""
        for (let i = 0; i < modelo.columnas.length; ++i)
            r += e[i] ? "1" : "0"
        return r
    }
    function dato(i: int, papel: string): var { return modelo.data(modelo.index(i, 0), papeles[papel]) }
    readonly property var papeles: ({ tipo: Qt.UserRole + 1, fila: Qt.UserRole + 2, celdas: Qt.UserRole + 8 })
    function hay(i: int, c: int): bool { return "pdnvht".includes(dato(i, "celdas")[c] || " ") }
    function elegirZona(f1: int, c1: int, f2: int, c2: int) {
        const a = Math.min(f1, f2), b = Math.max(f1, f2), x = Math.min(c1, c2), y = Math.max(c1, c2), e = {}
        for (let i = 0; i < lista.count; ++i) {
            const f = dato(i, "fila")
            if (dato(i, "tipo") !== "paso" || f < a || f > b)
                continue
            const s = dato(i, "celdas")
            for (let c = x; c <= y; ++c)
                if ("pdn".includes(s[c] || " ") && s[c] !== " ")
                    (e[f] = e[f] || {})[c] = true
        }
        elegidas = e
        contarElegidas()
    }
    function alternarElegida(f: int, c: int) {
        const e = elegidas
        e[f] = e[f] || {}
        if (e[f][c])
            delete e[f][c]
        else
            e[f][c] = true
        elegidas = e
        contarElegidas()
    }
    function aplicarElegidas(estado: string) {
        const l = []
        for (const f in elegidas)
            for (const c in elegidas[f])
                l.push({ fila: Number(f), col: Number(c) })
        const r = modelo.marcar(l, estado)
        if (estado === "" && r.ok) // dando la vuelta a los estados: siguen elegidas, y sin aviso encima
            return
        if (contar(r))
            soltar()
    }
    function tocar(f: int, c: int) { // un toque: vacía, hecha, no aplica y otra vez vacía; si lleva un valor, cambiarlo
        fila = f
        col = c
        const d = modelo.celda(f, c)
        if (d.clase === "casilla" && d.estado !== "v")
            contar(modelo.marcarUna(f, c, ""))
        else
            valor.abrir(f, c)
    }
    function marcarAqui(estado: string) {
        if (cuantas > 0)
            aplicarElegidas(estado)
        else if (fila >= 0 && col >= 0)
            contar(modelo.marcarUna(fila, col, estado))
    }
    function aLaVista(f: int, c: int) {
        const i = f >= 0 ? modelo.filaDe(f) : -1
        if (i >= 0)
            lista.positionViewAtIndex(i, ListView.Contain)
        if (c >= 0) {
            const x = medida.xDe(c), w = lista.width - nombres
            if (x < lista.contentX)
                lista.contentX = x
            else if (x + medida.ancho > lista.contentX + w)
                lista.contentX = Math.min(lista.contentWidth - lista.width, x + medida.ancho - w)
        }
    }
    function mover(dy: int, dx: int, conMayus: bool) {
        let i = modelo.filaDe(fila), c = col
        if (i < 0 || c < 0) {
            for (i = 0; i < lista.count && dato(i, "tipo") !== "paso"; ++i) { }
            c = 0
            while (i < lista.count && c < modelo.columnas.length && !hay(i, c))
                ++c
        } else if (dy !== 0) {
            let n = i + dy
            while (n >= 0 && n < lista.count && !(["paso", "dato"].includes(dato(n, "tipo")) && hay(n, c)))
                n += dy > 0 ? 1 : -1
            if (n >= 0 && n < lista.count)
                i = n
        } else {
            let n = c + dx
            while (n >= 0 && n < modelo.columnas.length && !hay(i, n))
                n += dx > 0 ? 1 : -1
            if (n >= 0 && n < modelo.columnas.length)
                c = n
        }
        if (i >= lista.count)
            return
        if (conMayus && !ancla)
            ancla = { fila: fila, col: col }
        fila = dato(i, "fila")
        col = c
        if (conMayus)
            elegirZona(ancla.fila, ancla.col, fila, col)
        else if (cuantas > 0 || ancla)
            soltar()
        aLaVista(fila, col)
    }

    Rectangle { anchors.fill: parent; color: tema.vista }

    Item {
        id: foco
        objectName: "tecladoProcesos"
        focus: true
        onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        Keys.onShortcutOverride: e => e.accepted = (!e.modifiers && e.text !== "" && "dpnh/12mao ".includes(e.text)) || (e.modifiers === Qt.ControlModifier && (e.key === Qt.Key_Z || e.key === Qt.Key_A))
        Keys.onPressed: e => {
            const mayus = !!(e.modifiers & Qt.ShiftModifier), enFicha = !raiz.enTabla && raiz.entidad >= 0, enLista = !raiz.enTabla && raiz.entidad < 0
            e.accepted = true
            if (e.modifiers === Qt.ControlModifier && e.key === Qt.Key_Z) {
                raiz.modelo.deshacer()
                raiz.aviso("", false, false)
            } else if (e.modifiers === Qt.ControlModifier && e.key === Qt.Key_A && raiz.enTabla) {
                raiz.elegirZona(0, 0, 100000, raiz.modelo.columnas.length)
            } else if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
                e.accepted = false
            } else if (e.key === Qt.Key_Escape) {
                if (raiz.cuantas > 0)
                    raiz.soltar()
                else if (raiz.entidad >= 0)
                    raiz.entidad = -1
                else
                    e.accepted = false
            } else if (e.text === "/") {
                raiz.buscarPedido("")
            } else if (e.text === "a") {
                raiz.anadir()
            } else if (e.text === "o") {
                raiz.organizar(raiz.fila >= 0 && raiz.conTeclas ? "fila" : "col", raiz.fila)
            } else if (e.text === "h") {
                raiz.modelo.ocultar = !raiz.modelo.ocultar
            } else if ((e.text === "1" || e.text === "2") && raiz.modelo.dosHojas) {
                raiz.ponerHoja(e.text === "1" ? "cen" : "act")
            } else if (enLista) {
                const n = laLista.item ? laLista.item.count : 0
                const i = laLista.item ? laLista.item.currentIndex : -1
                const a = { [Qt.Key_Down]: i + 1, [Qt.Key_Up]: i - 1, [Qt.Key_Home]: 0, [Qt.Key_End]: n - 1, [Qt.Key_PageDown]: i + 8, [Qt.Key_PageUp]: i - 8 }[e.key]
                if (a !== undefined)
                    laLista.item.currentIndex = Math.max(0, Math.min(n - 1, a))
                else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) && i >= 0)
                    raiz.abrir(laLista.item.model[i].col)
                else
                    e.accepted = false
            } else if (enFicha && (e.key === Qt.Key_Down || e.key === Qt.Key_Up)) {
                fichaSola.item.mover(e.key === Qt.Key_Down ? 1 : -1)
            } else if (enFicha && (e.key === Qt.Key_Left || e.key === Qt.Key_Right || e.key === Qt.Key_PageDown || e.key === Qt.Key_PageUp)) {
                raiz.entidad = raiz.modelo.vecina(raiz.entidad, e.key === Qt.Key_Right || e.key === Qt.Key_PageDown ? 1 : -1)
            } else if (e.key === Qt.Key_Down) {
                raiz.mover(1, 0, mayus)
            } else if (e.key === Qt.Key_Up) {
                raiz.mover(-1, 0, mayus)
            } else if (e.key === Qt.Key_PageDown) {
                raiz.mover(10, 0, mayus)
            } else if (e.key === Qt.Key_PageUp) {
                raiz.mover(-10, 0, mayus)
            } else if (e.key === Qt.Key_Right) {
                raiz.mover(0, 1, mayus)
            } else if (e.key === Qt.Key_Left) {
                raiz.mover(0, -1, mayus)
            } else if (e.key === Qt.Key_Home || e.key === Qt.Key_End) {
                raiz.col = e.key === Qt.Key_Home ? -1 : raiz.modelo.columnas.length
                raiz.moverAlBorde(e.key === Qt.Key_Home ? 1 : -1)
            } else if (e.text === "d" || e.text === "p" || e.text === "n") {
                raiz.marcarAqui(e.text)
            } else if (e.text === "m" && raiz.fila >= 0) {
                deUnPaso.abrir(raiz.fila)
            } else if (e.key === Qt.Key_Space || e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                if (raiz.cuantas > 0)
                    raiz.aplicarElegidas("")
                else if (raiz.fila >= 0 && raiz.col >= 0)
                    raiz.tocar(raiz.fila, raiz.col)
                else if (raiz.enTabla)
                    raiz.mover(1, 0, false)
            } else {
                e.accepted = false
            }
        }
    }
    function moverAlBorde(paso: int) { // desde fuera de la fila, la primera que haya
        const i = modelo.filaDe(fila)
        let c = col + paso
        while (i >= 0 && c >= 0 && c < modelo.columnas.length && !hay(i, c))
            c += paso
        col = i >= 0 && c >= 0 && c < modelo.columnas.length ? c : 0
        aLaVista(fila, col)
    }

    // ---------- Arriba ----------

    Column {
        id: cabecera
        width: raiz.width
        Item {
            width: parent.width
            height: tema.tactil ? 48 : 44
            Segmentos {
                id: hojas
                visible: raiz.modelo.dosHojas
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                width: Math.min(230, parent.width - botones.width - 28)
                implicitHeight: tema.tactil ? 38 : 30
                opciones: [{ texto: "Centros" }, { texto: "Actividades" }]
                actual: raiz.modelo.hoja === "act" ? 1 : 0
                onElegida: n => { raiz.ponerHoja(n ? "act" : "cen"); raiz.enfocar() }
            }
            Row {
                id: botones
                anchors { right: parent.right; rightMargin: raiz.ancha ? 12 : 4; verticalCenter: parent.verticalCenter }
                Boton { text: raiz.modelo.hoja === "act" ? "Añadir una actividad" : "Añadir un centro"; atajo: "A"; icono: "list-add"; soloIcono: true; onClicked: raiz.anadir() }
                Boton { visible: raiz.ancha; text: "Organizar: columnas y pasos"; atajo: "O"; icono: "exchange-positions"; soloIcono: true; onClicked: raiz.organizar("col", -1) }
                Boton { visible: raiz.enTabla && raiz.ancha; text: "Desplegar todo"; icono: "expand-all"; soloIcono: true; onClicked: raiz.modelo.plegarTodo(false) }
                Boton { visible: raiz.enTabla && raiz.ancha; text: "Plegar todo"; icono: "collapse-all"; soloIcono: true; onClicked: raiz.modelo.plegarTodo(true) }
                Boton { visible: raiz.ancha; text: raiz.modelo.ocultar ? "Enseñar los pasos hechos" : "Ocultar los pasos hechos"; atajo: "H"; icono: "view-hidden"; soloIcono: true; activo: raiz.modelo.ocultar; onClicked: raiz.modelo.ocultar = !raiz.modelo.ocultar }
                Boton { text: raiz.enTabla ? "Ver como lista" : "Ver la tabla entera"; icono: raiz.enTabla ? "view-list-text" : "table"; soloIcono: true; onClicked: raiz.verVista(raiz.enTabla ? "lista" : "tabla") }
                Boton { visible: raiz.ancha; text: "Ajustes de Procesos"; icono: "configure"; soloIcono: true; onClicked: raiz.ajustes() }
                Boton { text: "Buscar en todo"; atajo: "/"; icono: "edit-find"; soloIcono: true; onClicked: raiz.buscarPedido("") }
                Boton { id: botonMas; visible: !raiz.ancha; text: "Más"; icono: "view-more-horizontal"; soloIcono: true; onClicked: menuMas.popup(botonMas, 0, botonMas.height) }
            }
        }
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.5 }
        AbstractButton { // líneas que no se entienden
            readonly property var cuales: raiz.modelo.raras
            visible: cuales.length > 0
            width: parent.width
            height: visible ? (tema.tactil ? 40 : 28) : 0
            focusPolicy: Qt.NoFocus
            background: Rectangle { color: tema.cabecera }
            contentItem: Text {
                leftPadding: 14
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                textFormat: Text.StyledText
                font.pixelSize: 12
                color: tema.tenue
                text: "<font color=\"" + tema.negativo + "\">●</font>  " + (parent.cuales.length === 1 ? "1 celda descuadrada" : parent.cuales.length + " celdas descuadradas") + " · Ir a la primera"
            }
            onClicked: raiz.textoPedido(cuales[0].ln)
        }
    }

    // ---------- La tabla ----------

    readonly property int nombres: ancha ? 250 : 132
    FilaDeCasillas { id: medida; visible: false; columnas: raiz.modelo.columnas; ancho: tema.tactil ? 66 : 76 }
    Item {
        id: zona
        visible: raiz.enTabla && (raiz.ancha || raiz.entidad < 0)
        anchors { top: cabecera.bottom; bottom: parent.bottom; left: parent.left; right: lado.left }
        Item { // los nombres de las columnas, siempre a la vista
            id: letreros
            width: parent.width
            height: raiz.modelo.hoja === "act" ? 50 : 36
            clip: true
            z: 2
            Rectangle { anchors.fill: parent; color: tema.vista }
            Item {
                x: raiz.nombres - lista.contentX
                Repeater {
                    model: raiz.enTabla ? raiz.modelo.columnas.length : 0
                    AbstractButton {
                        id: letrero
                        required property int index
                        readonly property string clase: raiz.modelo.columnas[index] || "g"
                        readonly property bool suya: raiz.entidad >= 0 && raiz.modelo.duena(index) === raiz.entidad
                        visible: clase !== "g"
                        Accessible.name: [raiz.modelo.titulos[index], raiz.modelo.subtitulos[index]].filter(x => x).join(", ")
                        x: medida.xDe(index)
                        width: medida.ancho
                        height: letreros.height
                        focusPolicy: Qt.NoFocus
                        background: Rectangle { anchors { fill: parent; margins: 2 } radius: 7; color: letrero.suya ? tema.marcado : letrero.hovered ? tema.sobre : "transparent" }
                        contentItem: Column {
                            topPadding: raiz.modelo.hoja === "act" ? 0 : 3
                            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: raiz.modelo.titulos[letrero.index] || ""; textFormat: Text.PlainText; font.pixelSize: letrero.clase === "x" ? 11 : 12; font.weight: letrero.clase === "x" ? Font.Normal : Font.DemiBold; color: letrero.clase === "x" ? tema.tenue : tema.texto }
                            Text { width: parent.width; visible: text !== ""; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WrapAnywhere; maximumLineCount: 2; lineHeight: 0.9; text: (raiz.modelo.subtitulos[letrero.index] || "").replace("·", "\n"); textFormat: Text.PlainText; font.pixelSize: 11; color: raiz.deProyecto }
                        }
                        onClicked: if (raiz.entidad === raiz.modelo.duena(index)) raiz.entidad = -1; else raiz.abrir(index)
                        onPressAndHold: menuEntidad.abrir(raiz.modelo.duena(index))
                        TapHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; acceptedButtons: Qt.RightButton; onTapped: menuEntidad.abrir(raiz.modelo.duena(letrero.index)) }
                    }
                }
            }
            Rectangle { width: raiz.nombres; height: parent.height; color: tema.vista }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
        }
        ListView {
            id: lista
            objectName: "tablaProcesos"
            anchors { top: letreros.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
            clip: true
            model: raiz.enTabla ? raiz.modelo : null
            keyNavigationEnabled: false
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, raiz.nombres + medida.implicitWidth + 12)
            flickableDirection: Flickable.AutoFlickIfNeeded
            cacheBuffer: 200
            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: ScrollBar { policy: lista.contentWidth > lista.width && !tema.tactil ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
            footer: Item { width: 1; height: 80 }
            function rodarDeLado(cuanto: real): bool {
                if (contentWidth <= width)
                    return false
                contentX = Math.max(0, Math.min(contentX - cuanto, contentWidth - width))
                return true
            }
            delegate: Item {
                id: renglon
                required property int index
                required property string tipo
                required property int fila
                required property string nombre
                required property bool dep
                required property bool abierto
                required property string clave
                required property string celdas
                required property var textos
                required property int falta
                required property bool conDatos
                readonly property bool esProceso: tipo === "proceso"
                width: lista.contentWidth
                height: esProceso ? (tema.tactil ? 50 : 42) : tipo === "sub" ? (nombre === "" ? 9 : 28) : tema.tactil ? 46 : tipo === "dato" ? 26 : 34
                Rectangle { anchors.fill: parent; color: renglon.esProceso ? tema.ventana : raiz.fila === renglon.fila && (raiz.conTeclas || raiz.acompana) ? tema.lineaActiva : "transparent" }
                Rectangle { visible: renglon.tipo !== "sub" || renglon.nombre === ""; anchors.bottom: parent.bottom; anchors.bottomMargin: renglon.tipo === "sub" ? 4 : 0; width: parent.width; height: 1; color: tema.borde; opacity: renglon.tipo === "sub" ? 0.9 : 0.35 }
                Loader {
                    x: raiz.nombres
                    height: parent.height
                    active: renglon.tipo !== "sub"
                    sourceComponent: FilaDeCasillas {
                        id: casillas
                        height: renglon.height
                        width: implicitWidth
                        celdas: renglon.celdas
                        textos: renglon.textos
                        columnas: raiz.modelo.columnas
                        ancho: medida.ancho
                        dep: renglon.dep
                        oscuro: !tema.claro
                        elegidas: raiz.marcasDe(renglon.fila)
                        foco: ((raiz.conTeclas && !tema.tactil) || raiz.senal || raiz.acompana) && raiz.fila === renglon.fila ? raiz.col : -1
                        sobre: dedo.containsMouse ? dedo.cual : -1
                        MouseArea {
                            id: dedo
                            property int cual: -1
                            property var desde: null
                            property bool arrastra: false
                            anchors.fill: parent
                            hoverEnabled: !tema.tactil
                            preventStealing: !tema.tactil
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onPressed: e => { arrastra = false; desde = renglon.tipo === "paso" && casillas.columnaEn(e.x) >= 0 ? { fila: renglon.fila, col: casillas.columnaEn(e.x) } : null }
                            onPositionChanged: e => {
                                cual = casillas.columnaEn(e.x)
                                if (!(pressedButtons & Qt.LeftButton) || tema.tactil || !desde)
                                    return
                                const p = mapToItem(lista.contentItem, e.x, e.y), i = lista.indexAt(p.x, p.y)
                                if (i < 0)
                                    return
                                let c = 0 // la columna, aunque su casilla esté vacía
                                while (c < raiz.modelo.columnas.length - 1 && medida.xDe(c + 1) <= e.x)
                                    ++c
                                const f = raiz.dato(i, "fila")
                                if (!arrastra && f === desde.fila && c === desde.col)
                                    return
                                arrastra = true
                                raiz.enfocar()
                                raiz.elegirZona(desde.fila, desde.col, f, c)
                            }
                            onPressAndHold: e => { // con el dedo: empezar a elegir
                                const c = casillas.columnaEn(e.x)
                                if (tema.tactil && c >= 0 && renglon.tipo === "paso") {
                                    arrastra = true
                                    raiz.alternarElegida(renglon.fila, c)
                                }
                            }
                            onClicked: e => pulsar(e)
                            onDoubleClicked: e => pulsar(e) // dos toques seguidos son dos toques
                            function pulsar(e: var) {
                                if (arrastra)
                                    return
                                raiz.enfocar()
                                const c = casillas.columnaEn(e.x)
                                if (renglon.esProceso) {
                                    raiz.modelo.plegar(renglon.clave)
                                } else if (c < 0) {
                                    raiz.soltar()
                                } else if (e.button === Qt.RightButton) {
                                    raiz.fila = renglon.fila
                                    raiz.col = c
                                    menu.abrir(renglon.fila, c)
                                } else if (renglon.tipo === "paso" && (e.modifiers & Qt.ShiftModifier) && raiz.fila >= 0) {
                                    raiz.elegirZona(raiz.fila, raiz.col, renglon.fila, c)
                                } else if (renglon.tipo === "paso" && ((e.modifiers & Qt.ControlModifier) || (tema.tactil && raiz.cuantas > 0))) {
                                    raiz.alternarElegida(renglon.fila, c)
                                } else if (renglon.tipo === "dato") {
                                    valor.abrir(renglon.fila, c)
                                } else {
                                    raiz.soltar()
                                    raiz.tocar(renglon.fila, c)
                                }
                            }
                        }
                    }
                }
                Rectangle { // el nombre no se va al desplazar de lado
                    x: lista.contentX
                    width: raiz.nombres
                    height: parent.height - 1
                    color: renglon.esProceso ? tema.ventana : tema.vista
                    AbstractButton {
                        id: suNombre
                        Accessible.name: renglon.nombre
                        anchors.fill: parent
                        focusPolicy: Qt.NoFocus
                        enabled: renglon.tipo === "proceso" || renglon.tipo === "paso"
                        background: Rectangle { color: suNombre.hovered ? tema.sobre : "transparent" }
                        contentItem: Item {
                            Icono { id: lapiz; visible: renglon.conDatos; anchors { right: parent.right; rightMargin: 7; verticalCenter: parent.verticalCenter } width: 12; height: 12; nombre: "document-edit"; color: tema.tenue; opacity: 0.8 } // aquí se escribe
                            Icono { id: flecha; visible: renglon.esProceso; x: 8; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; nombre: renglon.abierto ? "go-down" : "go-next"; color: tema.tenue }
                            Text {
                                anchors { left: parent.left; leftMargin: renglon.esProceso ? 28 : 14; right: parent.right; rightMargin: lapiz.visible ? 24 : 6; verticalCenter: parent.verticalCenter }
                                text: renglon.nombre
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                wrapMode: Text.Wrap
                                maximumLineCount: raiz.ancha || renglon.tipo === "dato" ? 1 : 2
                                font.pixelSize: renglon.esProceso ? raiz.fuente - (raiz.ancha ? 0 : 2) : renglon.tipo === "paso" ? (raiz.ancha ? 13 : 12) : 12
                                font.weight: renglon.esProceso ? Font.DemiBold : Font.Normal
                                color: renglon.esProceso || (renglon.tipo === "paso" && renglon.falta > 0) ? tema.texto : tema.tenue
                            }
                        }
                        ToolTip.visible: hovered && renglon.tipo === "paso"
                        ToolTip.delay: 800
                        ToolTip.text: renglon.nombre + (renglon.dep ? " · depende de otros" : "") + (renglon.conDatos ? " · con valor: al pulsar una celda se escribe" : "") + "\nPulsa para verlo en todos"
                        onClicked: { raiz.enfocar(); if (renglon.esProceso) raiz.modelo.plegar(renglon.clave); else deUnPaso.abrir(renglon.fila) }
                        TapHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; acceptedButtons: Qt.RightButton; onTapped: raiz.organizar("fila", renglon.fila) }
                    }
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: tema.borde; opacity: 0.6 }
                }
            }
        }
        Item { // las separaciones entre grupos: una franja de arriba abajo
            x: raiz.nombres
            width: parent.width - x
            height: Math.min(parent.height, letreros.height + lista.contentHeight - 80 - Math.max(0, lista.contentY))
            clip: true
            z: 3
            Repeater {
                model: raiz.enTabla ? raiz.modelo.columnas.length : 0
                Rectangle {
                    required property int index
                    objectName: "separacion"
                    visible: raiz.modelo.columnas[index] === "g"
                    x: medida.xDe(index) + 8 - lista.contentX
                    y: 4
                    width: 8
                    height: parent.height - 4
                    radius: 4
                    color: Qt.tint(tema.borde, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, 0.45))
                }
            }
        }
        Rectangle { // con varias elegidas
            visible: raiz.cuantas > 0
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 18 }
            width: tandas.width + 16
            height: tandas.height + 10
            radius: 12
            color: tema.cabecera
            border.color: tema.acento
            Flow {
                id: tandas
                x: 8; y: 5
                width: Math.min(zona.width - 28, tema.tactil ? 400 : 350)
                spacing: 2
                Text { height: tema.tactil ? 46 : 32; verticalAlignment: Text.AlignVCenter; leftPadding: 6; rightPadding: 8; text: raiz.cuantas; font.pixelSize: 15; font.bold: true; color: tema.acento }
                Boton { text: "Hecho"; atajo: "D"; relleno: true; onClicked: raiz.aplicarElegidas("d") }
                Boton { text: "Vacío"; atajo: "P"; onClicked: raiz.aplicarElegidas("p") }
                Boton { text: "No aplica"; onClicked: raiz.aplicarElegidas("n") }
                Boton { text: "Dejarlo"; atajo: "Esc"; icono: "window-close"; soloIcono: true; onClicked: raiz.soltar() }
            }
        }
    }
    Item { // la ficha, al lado de la tabla
        id: lado
        anchors { top: cabecera.bottom; bottom: parent.bottom; right: parent.right }
        width: raiz.ancha && raiz.enTabla && raiz.entidad >= 0 ? Math.min(380, raiz.width * 0.42) : 0
        visible: width > 0
        Rectangle { width: 1; height: parent.height; color: tema.borde }
        Loader { anchors { fill: parent; leftMargin: 1 } active: lado.visible; sourceComponent: laFicha }
    }

    // ---------- La lista y la ficha ----------

    Loader {
        id: laLista
        anchors { top: cabecera.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
        active: !raiz.enTabla && raiz.entidad < 0
        sourceComponent: ListView {
            id: deTodos
            readonly property int margen: Math.max(raiz.ancha ? 16 : 10, (width - 780) / 2)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            model: { raiz.modelo.version; return raiz.modelo.entidades() }
            currentIndex: tema.tactil ? -1 : 0
            topMargin: 8
            bottomMargin: 20
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: uno
                required property int index
                required property var modelData
                width: ListView.view.width
                height: tema.tactil ? 78 : 66
                AbstractButton {
                    id: tarjeta
                    Accessible.name: [uno.modelData.nombre, uno.modelData.etapa].filter(x => x).join(", ")
                    x: deTodos.margen
                    width: parent.width - x * 2
                    height: parent.height - 6
                    focusPolicy: Qt.NoFocus
                    background: Rectangle { radius: 10; color: tarjeta.hovered || tarjeta.down ? tema.sobre : tema.ventana; border.width: uno.ListView.isCurrentItem && raiz.conTeclas && !tema.tactil ? 2 : 0; border.color: tema.acento }
                    contentItem: Item {
                        Text { id: suTitulo; anchors { left: parent.left; leftMargin: 14; top: parent.top; topMargin: 9 } width: Math.min(implicitWidth, parent.width * 0.55); elide: Text.ElideRight; text: uno.modelData.nombre; textFormat: Text.PlainText; font.pixelSize: raiz.fuente; font.weight: Font.DemiBold; color: tema.texto }
                        Text { anchors { left: suTitulo.right; leftMargin: 10; right: parent.right; rightMargin: 14; baseline: suTitulo.baseline } horizontalAlignment: Text.AlignRight; elide: Text.ElideRight; text: uno.modelData.etapa; textFormat: Text.PlainText; font.pixelSize: raiz.menor; color: uno.modelData.hechos === uno.modelData.total ? tema.positivo : tema.tenue }
                        Tramos { anchors { left: parent.left; leftMargin: 14; right: parent.right; rightMargin: 14; bottom: parent.bottom; bottomMargin: 12 } tramos: uno.modelData.tramos }
                    }
                    onClicked: raiz.abrir(uno.modelData.col)
                    onPressAndHold: menuEntidad.abrir(uno.modelData.col)
                    TapHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; acceptedButtons: Qt.RightButton; onTapped: menuEntidad.abrir(uno.modelData.col) }
                }
            }
        }
    }
    component Tramos: Row { // un trozo por proceso, del primero al último
        id: barra
        property var tramos: []
        readonly property int suma: barra.tramos.reduce((a, t) => a + t.n, 0)
        height: 6
        spacing: 3
        Repeater {
            model: barra.tramos
            Rectangle {
                required property var modelData
                width: Math.max(4, (barra.width - 3 * (barra.tramos.length - 1)) * modelData.n / Math.max(1, barra.suma))
                height: 6
                radius: 3
                color: tema.borde
                Rectangle { height: 6; radius: 3; width: parent.width * modelData.hecho; color: modelData.hecho >= 1 ? tema.positivo : tema.acento }
            }
        }
    }
    Loader {
        id: fichaSola
        anchors { top: cabecera.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
        active: raiz.entidad >= 0 && (!raiz.enTabla || !raiz.ancha)
        sourceComponent: laFicha
    }
    Component {
        id: laFicha
        Flickable {
            id: ficha
            readonly property var d: { raiz.modelo.version; return raiz.modelo.ficha(raiz.entidad) }
            readonly property int margen: Math.max(12, (width - 700) / 2)
            contentHeight: todo.height + 40
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            signal verElPaso()
            function verPaso() { Qt.callLater(verElPaso) }
            function mover(paso: int) { // con las flechas, de paso en paso
                const l = []
                for (const b of d.bloques)
                    for (const p of b.partes)
                        for (const x of p.pasos)
                            if (x.fila >= 0)
                                l.push(x)
                const i = l.findIndex(x => x.fila === raiz.fila && x.col === raiz.col)
                const x = l[i < 0 ? 0 : Math.max(0, Math.min(l.length - 1, i + paso))]
                if (x) {
                    raiz.fila = x.fila
                    raiz.col = x.col
                }
            }
            function enseñar(y: real, h: real) { if (y < contentY) contentY = y; else if (y + h > contentY + height) contentY = y + h - height }
            Column {
                id: todo
                x: ficha.margen
                width: ficha.width - x * 2
                spacing: 8
                Item {
                    width: parent.width
                    height: tema.tactil ? 56 : 50
                    Boton { id: volver; anchors.verticalCenter: parent.verticalCenter; text: raiz.enTabla && raiz.ancha ? "Cerrar" : "Volver"; atajo: "Esc"; icono: raiz.enTabla && raiz.ancha ? "window-close" : "go-previous"; soloIcono: true; onClicked: raiz.entidad = -1 }
                    Column {
                        anchors { left: volver.right; leftMargin: 6; right: pasar.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                        Text { width: parent.width; text: ficha.d.nombre || ""; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: raiz.fuente + 2; font.weight: Font.DemiBold; color: tema.texto }
                        Text { width: parent.width; text: (ficha.d.hechos || 0) + " de " + (ficha.d.total || 0) + (ficha.d.detalle ? " · " + ficha.d.detalle : ""); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: raiz.menor; color: tema.tenue }
                    }
                    Row {
                        id: pasar
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        Boton { text: "Buscar su etiqueta en todo"; icono: "edit-find"; soloIcono: true; onClicked: raiz.buscarPedido(ficha.d.etiqueta) }
                        Boton { text: "El anterior"; icono: "go-up"; soloIcono: true; onClicked: raiz.entidad = raiz.modelo.vecina(raiz.entidad, -1) }
                        Boton { text: "El siguiente"; icono: "go-down"; soloIcono: true; onClicked: raiz.entidad = raiz.modelo.vecina(raiz.entidad, 1) }
                    }
                }
                Tramos { width: parent.width; tramos: ficha.d.tramos || [] }
                Boton { visible: raiz.modelo.hoja === "act"; objectName: "masPonente"; text: "Añadir un ponente"; icono: "list-add"; onClicked: raiz.ponente(raiz.entidad) }
                Item { width: 1; height: 2 }
                Repeater {
                    model: (ficha.d.bloques || []).length
                    Rectangle {
                        id: bloque
                        required property int index
                        readonly property var b: ficha.d.bloques && ficha.d.bloques[index] ? ficha.d.bloques[index] : ({ nombre: "", clave: "", abierto: false, hechos: 0, total: 0, partes: [] })
                        width: todo.width
                        height: dentro.height
                        radius: 10
                        color: tema.ventana
                        clip: true
                        Column {
                            id: dentro
                            width: parent.width
                            AbstractButton {
                                id: cabeza
                                Accessible.name: bloque.b.nombre + ", " + cuanto.text + (bloque.b.abierto ? ", abierto" : ", cerrado")
                                width: parent.width
                                height: tema.tactil ? 48 : 38
                                focusPolicy: Qt.NoFocus
                                background: Rectangle { radius: 10; color: cabeza.hovered ? tema.sobre : "transparent" }
                                contentItem: Item {
                                    Icono { x: 12; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; nombre: bloque.b.abierto ? "go-down" : "go-next"; color: tema.tenue }
                                    Text { anchors { left: parent.left; leftMargin: 34; right: cuanto.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: bloque.b.nombre; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: raiz.fuente; font.weight: Font.Medium; color: tema.texto }
                                    Text { id: cuanto; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: bloque.b.total === 0 ? "No aplica" : bloque.b.hechos === bloque.b.total ? "Completo" : bloque.b.hechos + " de " + bloque.b.total; font.pixelSize: raiz.menor; color: bloque.b.hechos === bloque.b.total && bloque.b.total > 0 ? tema.positivo : tema.tenue }
                                }
                                onClicked: { raiz.enfocar(); raiz.modelo.plegarEnFicha(bloque.b.clave) }
                            }
                            Repeater {
                                model: bloque.b.partes.length
                                Column {
                                    id: parte
                                    required property int index
                                    readonly property var p: bloque.b.partes[index] || ({ ponente: "", pasos: [] })
                                    width: dentro.width
                                    bottomPadding: 6
                                    Text { visible: text !== ""; leftPadding: 16; topPadding: 8; bottomPadding: 4; text: parte.p.ponente; textFormat: Text.PlainText; font.pixelSize: raiz.menor + 1; font.weight: Font.DemiBold; color: tema.acento }
                                    Repeater {
                                        model: parte.p.pasos.length
                                        Item {
                                            id: paso
                                            required property int index
                                            readonly property var que: parte.p.pasos[index] || ({ tipo: "sub", nombre: "", fila: -1, col: -1, estado: "", valor: "", dep: false, casilla: false })
                                            readonly property bool esSub: que.tipo === "sub"
                                            readonly property bool senalado: raiz.fila === que.fila && raiz.col === que.col && ((raiz.conTeclas && !tema.tactil) || raiz.senal || raiz.acompana) && que.fila >= 0
                                            width: parte.width
                                            height: esSub ? (que.nombre === "" ? 9 : 28) : Math.max(tema.tactil ? 48 : 34, texto.height + 14)
                                            Accessible.role: esSub ? Accessible.StaticText : Accessible.CheckBox
                                            Accessible.name: que.nombre + (esSub ? "" : ", " + ({ p: "pendiente", d: "hecho", n: "no aplica", h: "falta el valor", v: "con valor" }[que.estado] || "vacío") + (que.valor !== "" ? ", " + que.valor : ""))
                                            Accessible.checked: que.estado === "d"
                                            Accessible.onPressAction: if (!esSub) raiz.tocar(que.fila, que.col)
                                            onSenaladoChanged: if (senalado) enseñar()
                                            function enseñar() { ficha.enseñar(mapToItem(ficha.contentItem, 0, 0).y, height) }
                                            Connections { target: ficha; function onVerElPaso() { if (paso.senalado) paso.enseñar() } }
                                            Rectangle { visible: paso.esSub && paso.que.nombre === ""; x: 16; y: 4; width: parent.width - 32; height: 1; color: tema.borde }
                                            Text { visible: paso.esSub && paso.que.nombre !== ""; x: 16; anchors.verticalCenter: parent.verticalCenter; text: paso.que.nombre; font.pixelSize: 12; color: tema.tenue }
                                            Rectangle { visible: !paso.esSub; anchors { fill: parent; leftMargin: 6; rightMargin: 6 } radius: 8; color: toque.containsMouse ? tema.sobre : "transparent"; border.width: paso.senalado ? 2 : 0; border.color: tema.acento }
                                            Rectangle {
                                                id: caja
                                                visible: !paso.esSub && "pdn".includes(paso.que.estado)
                                                x: 16
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 22; height: 22; radius: 6
                                                color: paso.que.estado === "d" ? raiz.verde : paso.que.estado === "n" ? raiz.naranja : "transparent"
                                                border.width: paso.que.estado === "p" ? 1.5 : 0
                                                border.color: tema.tenue
                                                Text { anchors.centerIn: parent; visible: paso.que.estado !== "p"; text: paso.que.estado === "d" ? "✓" : "–"; font.pixelSize: 15; font.bold: true; color: paso.que.estado === "d" ? tema.positivo : tema.neutro }
                                            }
                                            Rectangle { visible: !paso.esSub && !caja.visible; x: 21; anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 6; color: paso.que.estado === "v" ? tema.positivo : tema.tenue }
                                            Column {
                                                id: texto
                                                visible: !paso.esSub
                                                anchors { left: parent.left; leftMargin: 48; right: suValor.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                                                Text { width: parent.width; text: paso.que.nombre; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: tema.tactil ? 15 : 13; color: "ph".includes(paso.que.estado) ? tema.texto : tema.tenue }
                                                Text { visible: paso.que.dep && paso.que.estado === "p"; text: "Depende de otros"; font.pixelSize: 11; color: tema.tenue }
                                            }
                                            Text { id: suValor; anchors { right: enTodos.left; rightMargin: 4; verticalCenter: parent.verticalCenter } text: paso.que.valor; textFormat: Text.PlainText; font.pixelSize: 13; color: paso.que.estado === "h" ? tema.acento : tema.texto }
                                            MouseArea {
                                                id: toque
                                                anchors.fill: parent
                                                enabled: !paso.esSub
                                                hoverEnabled: !tema.tactil
                                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                onClicked: e => pulsar(e)
                                                onDoubleClicked: e => pulsar(e) // dos toques seguidos son dos toques
                                                function pulsar(e: var) { raiz.enfocar(); if (e.button === Qt.RightButton) menu.abrir(paso.que.fila, paso.que.col); else raiz.tocar(paso.que.fila, paso.que.col) }
                                                onPressAndHold: menu.abrir(paso.que.fila, paso.que.col)
                                            }
                                            Boton { id: enTodos; visible: !paso.esSub; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "Este paso en todos"; atajo: "M"; icono: "view-list-details"; soloIcono: true; opacity: tema.tactil || hovered || toque.containsMouse ? 1 : 0.4; onClicked: deUnPaso.abrir(paso.que.fila) }
                                        }
                                    }
                                }
                            }
                            Text { visible: bloque.b.abierto && bloque.b.partes.length === 0; leftPadding: 34; bottomPadding: 12; text: bloque.b.total === 0 ? "Nada que hacer aquí." : "Todo hecho."; font.pixelSize: raiz.menor + 1; color: tema.tenue }
                        }
                    }
                }
            }
        }
    }

    // ---------- Menú y paneles ----------

    Menus {
        id: menu
        property int fila: -1
        property int col: -1
        property var c: ({})
        function abrir(f: int, c1: int) { fila = f; col = c1; c = raiz.modelo.celda(f, c1); popup() }
        function poner(e: string) { const f = fila, c1 = col; Qt.callLater(() => raiz.contar(raiz.modelo.marcarUna(f, c1, e))) }
        onClosed: if (!tema.tactil) raiz.enfocar()
        Opcion { text: "Vacío"; atajo: "P"; visible: menu.c.clase !== "dato"; puesta: menu.c.estado === "p"; onTriggered: menu.poner("p") }
        Opcion { text: "Hecho"; atajo: "D"; visible: menu.c.clase !== "dato"; puesta: menu.c.estado === "d"; onTriggered: menu.poner("d") }
        Opcion { text: "No aplica"; atajo: "N"; visible: menu.c.clase !== "dato"; puesta: menu.c.estado === "n"; onTriggered: menu.poner("n") }
        Opcion { text: "Escribir un valor…"; onTriggered: Qt.callLater(valor.abrir, menu.fila, menu.col) }
        Opcion { text: "Este paso en todos…"; atajo: "M"; visible: menu.c.clase !== "dato"; onTriggered: Qt.callLater(deUnPaso.abrir, menu.fila) }
        Opcion { text: "Elegir varias"; visible: raiz.enTabla && menu.c.clase === "casilla"; onTriggered: { const f = menu.fila, c = menu.col; Qt.callLater(() => raiz.alternarElegida(f, c)) } }
        Opcion { text: "Llevar a la agenda…"; visible: menu.c.clase !== "dato"; onTriggered: Qt.callLater(raiz.llevarAAgenda, menu.fila, menu.col) }
        Opcion { text: "Ver en el texto"; onTriggered: Qt.callLater(raiz.textoPedido, raiz.modelo.lineaDe(menu.fila)) }
    }
    Menus { // el de un centro o una actividad, desde su nombre
        id: menuEntidad
        property var d: ({ col: -1, nombre: "", ponentes: [] })
        property var sigue: null // lo que va detrás
        function abrir(c: int) {
            const l = raiz.modelo.columnasOrden(), i = l.findIndex(x => x.col === c)
            d = l[i] || { col: c, nombre: "", ponentes: [] }
            sigue = l[i + 1] || null
            popup()
        }
        onClosed: if (!tema.tactil) raiz.enfocar()
        Opcion { text: "Abrir su ficha"; onTriggered: Qt.callLater(raiz.abrir, menuEntidad.d.col) }
        Opcion { visible: raiz.modelo.hoja === "act"; text: "Añadir un ponente…"; onTriggered: Qt.callLater(raiz.ponente, menuEntidad.d.col) }
        Opcion { visible: menuEntidad.d.ponentes.some(p => p.extra); text: "Quitar un ponente…"; onTriggered: { const d = menuEntidad.d; Qt.callLater(() => raiz.conOrden(o => o.poner.quitarPonente(d))) } }
        Opcion { visible: menuEntidad.sigue !== null && menuEntidad.sigue.clase === "entidad"; text: "Poner separación detrás"; onTriggered: raiz.contar(raiz.modelo.ponerHueco(menuEntidad.sigue.col)) }
        Opcion { visible: menuEntidad.sigue !== null && menuEntidad.sigue.clase === "hueco" && !menuEntidad.sigue.fijo; text: "Quitar separación"; onTriggered: raiz.contar(raiz.modelo.quitarColumna(menuEntidad.sigue.col)) }
        Opcion { text: "Cambiar el nombre…"; onTriggered: { const d = menuEntidad.d; Qt.callLater(() => raiz.conOrden(o => o.poner.nombre(d))) } }
        Opcion { text: "Organizar…"; onTriggered: Qt.callLater(raiz.organizar, "col", menuEntidad.d.col) }
    }
    Menus {
        id: menuMas
        Opcion { text: "Organizar…"; onTriggered: Qt.callLater(raiz.organizar, "col", -1) }
        Opcion { text: "Reiniciar el año…"; onTriggered: Qt.callLater(raiz.reiniciar) }
        Opcion { text: raiz.modelo.ocultar ? "Enseñar lo hecho" : "Ocultar lo hecho"; onTriggered: raiz.modelo.ocultar = !raiz.modelo.ocultar }
        Opcion { text: "Ajustes de Procesos…"; onTriggered: Qt.callLater(raiz.ajustes) }
    }
    Loader { // organizar: solo ocupa memoria mientras se usa
        id: cargaOrden
        active: false
        sourceComponent: Item {
            property alias orden: orden
            property alias poner: poner
            readonly property bool enUso: orden.visible || poner.abierto
            onEnUsoChanged: if (!enUso) soltarOrden.restart()
            ProcesosOrden { id: orden; raiz: raizDe.p; poner: poner }
            ProcesosPoner { id: poner; raiz: raizDe.p; orden: orden }
        }
    }
    Timer { id: soltarOrden; interval: 1500; onTriggered: if (cargaOrden.item && !cargaOrden.item.enUso) { cargaOrden.active = false; gc() } }
    ProcesosValor { id: valor; raiz: raizDe.p }
    ProcesosPaso { id: deUnPaso; raiz: raizDe.p; valor: valor }
    QtObject { id: raizDe; readonly property var p: raiz }
    function ajustes() { losAjustes.active = true; losAjustes.item.open() }
    Loader { id: losAjustes; active: false; sourceComponent: ProcesosAjustes { modelo: raiz.modelo; onClosed: { losAjustes.active = false; raiz.enfocar() } } }
}
