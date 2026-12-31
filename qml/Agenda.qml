import QtQuick
import QtQuick.Controls.Basic
import DOCText

// La agenda: tareas y eventos juntos, en una lista por días, la semana, el mes, el curso o un tablero. En una pantalla
// estrecha, con la tira de la semana arriba y las vistas abajo, al alcance del pulgar; en una ancha, todo en su cabecera.
FocusScope {
    id: raiz

    required property var modelo // VistaAgenda
    property var boveda: null
    readonly property bool ancha: width >= 800
    property string elegido: "" // día señalado; vacío: hoy
    readonly property string dia: elegido !== "" ? elegido : modelo.hoy
    readonly property string vista: modelo.vista
    readonly property var vistas: ["lista", "semana", "mes", "ano", "tablero"]
    readonly property var nombres: [{ texto: "Lista", icono: "view-list-text" }, { texto: "Semana", icono: "view-calendar-week" }, { texto: "Mes", icono: "view-calendar-month" }, { texto: "Año", icono: "view-calendar-timeline" }, { texto: "Tablero", icono: "object-columns" }]
    readonly property bool conTeclas: foco.activeFocus
    property bool acompana: false // al lado está el texto: lo señalado se ve siempre
    readonly property bool conMarca: conTeclas || acompana
    property bool mesAbierto: false
    property string mesDe: "" // el que se ve; vacío: el del día señalado
    readonly property bool conPasos: vista !== "tablero"
    property int marcada: -1  // la línea de la fila con el teclado
    signal enfocada()
    signal buscarPedido(string texto)
    signal textoPedido(int linea) // verlo en el .md
    signal filtroQuitado()
    readonly property bool filtrada: modelo.busca !== ""
    onFiltradaChanged: marcada = -1
    readonly property string busca: modelo.busca
    onBuscaChanged: if (vista === "lista") Qt.callLater(situar)
    function situar() { // con lo buscado, lo primero que viene, con lo pasado encima; sin ello, donde estaba
        if (!filtrada) {
            empezar()
            if (elegido === "")
                lista.positionViewAtBeginning()
            return
        }
        const i = modelo.filaDeDia(modelo.hoy)
        if (i >= 0 && modelo.halladosAntes() > 6)
            lista.positionViewAtIndex(i, ListView.Beginning)
        else
            lista.positionViewAtBeginning()
    }
    function irAOtro(paso: int) {
        const ln = modelo.otroHallado(marcada, dia, paso)
        if (ln >= 0)
            mirarLn(ln)
    }
    signal aviso(string texto, bool conDeshacer, bool grave)

    // Un color por clase; el de los periodos y eventos es el del tema.
    readonly property var colores: tema.claro ? ({ tarea: "#c98500", evento: "#2980b9", espera: "#7b5cd6", difusion: "#1a8f61", proyecto: "#8e44ad" })
                                              : ({ tarea: "#fdbc4b", evento: "#5cbdf0", espera: "#b3a4ff", difusion: "#3ddc97", proyecto: "#dcb3f0" })
    readonly property var iconos: ({ tarea: "view-task", evento: "view-calendar", espera: "chronometer", difusion: "document-share" })
    readonly property color fondoEvento: Qt.tint(tema.vista, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, tema.claro ? 0.13 : 0.2))
    readonly property color fondoFila: tema.ventana
    readonly property int fuente: tema.tactil ? 16 : 14
    readonly property int menor: tema.tactil ? 13 : 12

    function enfocar() { foco.forceActiveFocus() }
    function contar(r: var) {
        if (r.ln >= 0)
            marcada = r.ln
        if (r.mensaje !== "")
            aviso(r.mensaje, r.ok, !r.ok)
    }
    function anadir(texto: string) { anadirEn({ dia: elegido > modelo.hoy || (elegido !== "" && vista !== "lista") ? elegido : "", clase: "dia", texto: texto }) }
    function anadirEn(c: var) { // en una columna o un día
        const d = { dia: c.dia || "", texto: c.texto || "", proyectos: c.proyectos || [] }
        if (c.clase === "evento" || c.clase === "espera" || c.clase === "difusion")
            d.clase = c.clase
        else if (c.clase.startsWith("cat:"))
            d.categoria = c.clase.slice(4)
        ficha.abrir(-1, d)
    }
    function ver(v: string) {
        modelo.vista = v
        mesDe = ""
        mesAbierto = false
        empezar()
        if (v === "lista" && filtrada)
            Qt.callLater(situar)
        enfocar()
        limpieza.restart()
    }
    Timer { id: limpieza; interval: 300; onTriggered: gc() } // lo de la vista anterior
    function verMes(d: string) { elegido = d; ver("mes") }
    function empezar() { // la lista, por hoy o por el día que se estuviera mirando
        if (vista !== "lista")
            return
        if (elegido < modelo.hoy)
            elegido = ""
        modelo.desde = elegido
        if (elegido !== "")
            Qt.callLater(irADia, elegido)
    }
    function pasar(n: int) {
        if (vista === "tablero")
            return
        if (vista === "lista") { // al otro mes: el día 1 u hoy; llevando algo, solo cambia el calendario
            const m = modelo.mas((mesDe !== "" ? mesDe : dia).slice(0, 8) + "01", n > 0 ? 32 : -1).slice(0, 8) + "01"
            if (llevada !== null)
                mesDe = m
            else
                irADia(m.slice(0, 7) === modelo.hoy.slice(0, 7) ? modelo.hoy : m)
            return
        }
        elegido = modelo.mover(vista, dia, n)
        mesDe = ""
    }
    function editar(ln: int) { marcada = ln; ficha.abrir(ln, null) }
    function convertir(ln: int) { contar(modelo.convertir(ln)) }
    function borrar(ln: int) {
        const i = modelo.filaDe(ln)
        contar(modelo.accion(ln, "eliminar"))
        marcarFila(i, 1)
    }
    function irADia(d: string) {
        elegido = d
        mesDe = ""
        if (vista === "semana" && centro.item && centro.item.irADia)
            centro.item.irADia(d)
        if (vista !== "lista")
            return
        modelo.desde = d === modelo.hoy ? "" : d
        const i = modelo.filaDeDia(d)
        if (i >= 0)
            lista.positionViewAtIndex(i, ListView.Beginning)
        else
            lista.positionViewAtEnd()
    }
    function marcarFila(desde: int, paso: int) {
        for (let i = desde; i >= 0 && i < lista.count; i += paso) {
            const ln = modelo.data(modelo.index(i, 0), lista.rolLn)
            if (ln >= 0) {
                marcada = ln
                lista.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }
    function mirarLn(ln: int) { // tras buscarla: a la vista y señalada
        marcada = ln
        const f = modelo.datosDe(ln)
        if (modelo.filtro !== "todo" && modelo.filtro !== (f.clase === "evento" ? "evento" : "tarea"))
            modelo.filtro = "todo"
        const fecha = f.fin !== "" ? f.fin : f.dia
        if (vista === "tablero" ? f.clase === "evento" && fecha < modelo.hoy : f.dia === "" || f.clase === "espera") // ahí no sale
            ver("lista")
        if (f.dia !== "" && vista !== "tablero" && (vista !== "lista" || modelo.filaDe(ln) < 0))
            irADia(f.dia)
        if (vista === "lista") {
            const i = modelo.filaDe(ln)
            if (i >= 0)
                lista.positionViewAtIndex(i, ListView.Center)
        }
    }
    function seguir(ln: int) { // el cursor del texto está en ella: a la vista, sin cambiar de vista ni quitarle el teclado
        marcada = ln
        const d = modelo.datosDe(ln).dia
        if (d && vista !== "tablero" && (vista !== "lista" || modelo.filaDe(ln) < 0) && (d !== dia || vista === "semana"))
            irADia(d)
        const i = vista === "lista" ? modelo.filaDe(ln) : -1
        if (i >= 0)
            lista.positionViewAtIndex(i, ListView.Contain)
    }
    function abrirCategorias(cual: string) { categorias.abrir(cual) }
    function abrirMenu(f: var) { marcada = f.ln; menu.f = f; menu.popup() }

    // Con las flechas, por las columnas de la semana y del tablero.
    function moverMarca(dx: int, dy: int) {
        const t = centro.item, cols = t ? t.columnas : null
        if (!cols)
            return
        let c = -1, i = -1
        cols.forEach((x, n) => { const k = x.filas.findIndex(f => f.ln === marcada); if (k >= 0 && c < 0) { c = n; i = k } })
        if (c < 0) {
            c = Math.max(0, cols.findIndex(x => x.hoy && x.filas.length > 0))
            if (cols[c].filas.length === 0)
                c = cols.findIndex(x => x.filas.length > 0)
            i = 0
        } else if (dx !== 0) {
            let n = c + dx
            while (n >= 0 && n < cols.length && cols[n].filas.length === 0)
                n += dx
            if (n < 0 || n >= cols.length)
                return
            c = n
            i = Math.min(i, cols[c].filas.length - 1)
        } else {
            i = Math.max(0, Math.min(cols[c].filas.length - 1, i + dy))
        }
        if (c < 0)
            return
        marcada = cols[c].filas[i].ln
        t.aLaVista(c, i)
    }

    // ---------- Varias a la vez ----------

    property var elegidas: ({}) // línea → true
    readonly property int cuantas: Object.keys(elegidas).length
    function alternar(ln: int) {
        const e = Object.assign({}, elegidas)
        if (e[ln])
            delete e[ln]
        else
            e[ln] = true
        elegidas = e
    }
    function enVarias(que: string, valor: var) {
        const l = Object.keys(elegidas).map(Number)
        elegidas = {}
        contar(modelo.enVarias(l, que, valor || ""))
    }
    Connections { target: raiz.modelo; function onCambioFiltro() { raiz.elegidas = {} } }
    readonly property int texto: modelo.version
    onTextoChanged: if (cuantas > 0) elegidas = {} // las líneas ya son otras

    // ---------- Arrastrar ----------

    property var llevada: null // lo que se lleva
    property bool movida: false
    property string sobre: "" // el grupo de la lista en el que caería
    function coger(f: var) {
        movida = false
        fantasma.situar(cristal.punto)
        llevada = f
        marcada = f.ln
    }
    function soltarla() {
        const d = fantasma.Drag.target, f = llevada, donde = movida && d ? d.destino : ""
        llevada = null
        if (!movida && tema.tactil)
            Qt.callLater(abrirMenu, f) // mantenerla pulsada sin moverla
        else if (donde !== "")
            Qt.callLater(() => { // si es una de las elegidas, van todas
                if (!elegidas[f.ln] || cuantas < 2)
                    contar(modelo.soltar(f.ln, donde))
                else if (donde.startsWith("dia:") || donde === "hoy")
                    enVarias("fecha", donde === "hoy" ? modelo.hoy : donde.slice(4))
                else
                    enVarias("tipo", donde)
            })
    }
    Item { // por encima de todo: sigue al puntero aunque se rehaga lo de debajo
        id: cristal
        readonly property point punto: Qt.point(seguidor.point.position.x, seguidor.point.position.y)
        anchors.fill: parent
        z: 100
        PointHandler {
            id: seguidor
            acceptedButtons: Qt.LeftButton
            onActiveChanged: if (!active && raiz.llevada !== null) raiz.soltarla()
            onPointChanged: {
                if (!active || raiz.llevada === null)
                    return
                if (Math.abs(point.position.x - point.pressPosition.x) + Math.abs(point.position.y - point.pressPosition.y) > 12)
                    raiz.movida = true
                fantasma.situar(point.position)
            }
        }
        Rectangle {
            id: fantasma
            readonly property color tinte: raiz.llevada ? raiz.colores[raiz.llevada.clase] || tema.acento : tema.acento
            function situar(p: point) { x = p.x - 24; y = p.y - height / 2 }
            visible: raiz.llevada !== null
            width: Math.min(230, letreroLlevada.implicitWidth + 30)
            height: 38
            radius: 10
            rotation: 1.5
            color: tema.cabecera
            border.color: tinte
            border.width: 2
            opacity: 0.94
            Drag.active: raiz.llevada !== null
            Drag.keys: ["agenda"]
            Drag.hotSpot: Qt.point(24, height / 2)
            Text { id: letreroLlevada; anchors { fill: parent; leftMargin: 15; rightMargin: 10 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.StyledText; maximumLineCount: 1; text: raiz.llevada ? raiz.llevada.texto : ""; font.pixelSize: raiz.menor + 1; color: tema.texto }
        }
        Timer { // cerca de un borde, avanza solo
            interval: 16
            repeat: true
            running: raiz.llevada !== null && raiz.movida
            onTriggered: {
                const d = fantasma.Drag.target, p = cristal.punto
                raiz.sobre = d && d.enLista ? d.destino : ""
                const mover = (que, eje, largo, tope, origen) => {
                    if (!que)
                        return
                    const q = que.mapFromItem(cristal, p.x, p.y)[eje === "contentY" ? "y" : "x"], m = 44
                    const v = q < 0 || q > que[largo] ? 0 : q < m ? -(m - q) / 4 : q > que[largo] - m ? (q - que[largo] + m) / 4 : 0
                    if (v !== 0)
                        que[eje] = Math.max(que[origen], Math.min(que[origen] + Math.max(0, que[tope] - que[largo]), que[eje] + v))
                }
                mover(d && d.rueda ? d.rueda : raiz.vista === "lista" ? lista : centro.item && centro.item.rueda ? centro.item.rueda : null, "contentY", "height", "contentHeight", "originY")
                mover(d && d.ruedaX ? d.ruedaX : null, "contentX", "width", "contentWidth", "originX")
                fantasma.x += fantasma.x % 1 === 0 ? 0.01 : -0.01 // lo de debajo se ha movido
            }
        }
    }
    component Paso: DropArea { // llevarla a otra semana o a otro mes
        id: paso
        property int cuanto: 1
        readonly property string destino: ""
        keys: ["agenda"]
        Rectangle { anchors.fill: parent; radius: 8; color: tema.acento; opacity: paso.containsDrag ? 0.35 : 0 }
        Timer { interval: 600; repeat: true; running: paso.containsDrag; onTriggered: paso.dar() }
        function dar() { raiz.pasar(cuanto) }
    }

    Rectangle { anchors.fill: parent; color: tema.vista }

    // ---------- Arriba ----------

    Column {
        id: cabecera
        width: raiz.width
        Item {
            width: parent.width
            height: tema.tactil ? 48 : 44
            Boton { // qué se está viendo; en la lista del móvil abre el mes
                id: botonMes
                TextMetrics { id: medida; text: botonMes.text; font.pixelSize: raiz.fuente; font.weight: Font.DemiBold }
                visible: !raiz.ancha
                anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
                text: { raiz.modelo.version; return raiz.modelo.tituloDe(raiz.vista, raiz.mesDe !== "" ? raiz.mesDe : raiz.dia) }
                width: Math.ceil(medida.advanceWidth) + 2 + (raiz.vista === "lista" ? 45 : 24)
                contentItem: Item {
                    Text { id: suTitulo; x: 8; text: botonMes.text; font.pixelSize: raiz.fuente; font.weight: Font.DemiBold; color: tema.texto; height: parent.height; verticalAlignment: Text.AlignVCenter }
                    Icono { x: suTitulo.x + suTitulo.width + 5; visible: raiz.vista === "lista"; nombre: raiz.mesAbierto ? "go-up" : "go-down"; width: 14; height: 14; color: tema.tenue; anchors.verticalCenter: parent.verticalCenter }
                }
                onClicked: { if (raiz.vista === "lista") raiz.mesAbierto = !raiz.mesAbierto; else raiz.irADia(raiz.modelo.hoy); raiz.mesDe = "" }
            }
            Row {
                visible: raiz.ancha
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 4
                Boton { text: "Añadir"; atajo: "N"; icono: "list-add"; relleno: true; soloIcono: raiz.width < 1000; implicitWidth: soloIcono ? 32 : 104; onClicked: raiz.anadir("") }
                Item { width: 6; height: 1 }
                Boton { text: "Hoy"; visible: raiz.vista !== "tablero"; enabled: raiz.dia !== raiz.modelo.hoy; onClicked: raiz.irADia(raiz.modelo.hoy) }
                Boton { visible: raiz.conPasos; text: raiz.vista === "lista" ? "Mes anterior" : "Anterior"; atajo: raiz.vista === "lista" ? "" : "RePág"; icono: "go-previous"; soloIcono: true; onClicked: raiz.pasar(-1); Paso { anchors.fill: parent; cuanto: -1 } }
                Boton { visible: raiz.conPasos; text: raiz.vista === "lista" ? "Mes siguiente" : "Siguiente"; atajo: raiz.vista === "lista" ? "" : "AvPág"; icono: "go-next"; soloIcono: true; onClicked: raiz.pasar(1); Paso { anchors.fill: parent } }
                Text { visible: raiz.conPasos; height: 32; leftPadding: 6; verticalAlignment: Text.AlignVCenter; text: { raiz.modelo.version; return raiz.modelo.tituloDe(raiz.vista, raiz.mesDe !== "" ? raiz.mesDe : raiz.dia) } font.pixelSize: 15; font.weight: Font.DemiBold; color: tema.texto }
            }
            Boton {
                id: botonBuscar
                anchors { right: parent.right; rightMargin: raiz.ancha ? 12 : 4; verticalCenter: parent.verticalCenter }
                text: "Buscar en todo"
                atajo: "/"
                icono: "edit-find"
                soloIcono: true
                onClicked: raiz.buscarPedido("")
            }
            Segmentos {
                id: filtro
                readonly property bool soloDibujos: raiz.ancha && cabecera.width < 1080
                anchors { right: botonBuscar.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
                width: soloDibujos ? 108 : Math.min(raiz.ancha ? 220 : 220, parent.width - botonMes.width - botonBuscar.width - 20)
                implicitHeight: tema.tactil ? 38 : 30
                opciones: soloDibujos ? [{ texto: "Todo", icono: "view-calendar-list", solo: true }, { texto: "Solo tareas", icono: "view-task", solo: true }, { texto: "Solo eventos", icono: "view-calendar", solo: true }] : [{ texto: "Todo" }, { texto: "Tareas" }, { texto: "Eventos" }]
                actual: ["todo", "tarea", "evento"].indexOf(raiz.modelo.filtro)
                onElegida: n => raiz.modelo.filtro = ["todo", "tarea", "evento"][n]
            }
            Segmentos {
                visible: raiz.ancha
                anchors { right: filtro.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                width: cabecera.width < 700 ? 190 : 330
                implicitHeight: 30
                opciones: width < 300 ? raiz.nombres.map(n => ({ texto: n.texto, icono: n.icono, solo: true })) : raiz.nombres.map(n => ({ texto: n.texto }))
                actual: raiz.vistas.indexOf(raiz.vista)
                onElegida: n => raiz.ver(raiz.vistas[n])
            }
        }
        Rectangle { // se está buscando: aquí solo se ve lo que coincide
            id: franjaBusca
            readonly property int todos: { raiz.modelo.version; return raiz.filtrada ? raiz.modelo.hallados().length : 0 }
            readonly property int vistos: { raiz.modelo.version; return raiz.filtrada ? raiz.modelo.halladosEn(raiz.vista, raiz.dia) : 0 }
            readonly property string sitio: ({ semana: " en esta semana", mes: " en este mes", ano: " en este curso", tablero: " en el tablero" })[raiz.vista] || ""
            visible: raiz.filtrada
            width: parent.width
            height: visible ? (tema.tactil ? 46 : 36) : 0
            color: tema.marcado
            Icono { id: suLupa; x: 14; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; nombre: "edit-find"; color: tema.acento }
            Text {
                anchors { left: suLupa.right; leftMargin: 8; right: saltos.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font.pixelSize: raiz.menor + 1
                color: tema.texto
                text: "«" + raiz.modelo.busca.trim() + "» · " + (franjaBusca.todos === 0 ? "nada en la agenda" : franjaBusca.todos + " en la agenda" + (raiz.vista === "lista" && raiz.modelo.halladosAntes() > 0 ? ", " + raiz.modelo.halladosAntes() + " de antes de hoy" : franjaBusca.sitio === "" || franjaBusca.vistos === franjaBusca.todos ? "" : ", " + (franjaBusca.vistos === 0 ? "ninguno" : franjaBusca.vistos) + franjaBusca.sitio))
            }
            Row {
                id: saltos
                anchors { right: parent.right; rightMargin: raiz.ancha ? 12 : 4; verticalCenter: parent.verticalCenter }
                Boton { visible: franjaBusca.todos > 0; text: "El resultado anterior"; icono: "go-up"; soloIcono: true; onClicked: raiz.irAOtro(-1) }
                Boton { visible: franjaBusca.todos > 0; text: "El resultado siguiente"; icono: "go-down"; soloIcono: true; onClicked: raiz.irAOtro(1) }
                Boton { text: "Quitar el filtro"; atajo: "Esc"; icono: "window-close"; soloIcono: true; onClicked: raiz.filtroQuitado() }
            }
        }
        Loader { // la semana, o el mes entero
            width: parent.width
            active: !raiz.ancha && (raiz.vista === "lista" || raiz.vista === "semana")
            visible: active
            sourceComponent: raiz.mesAbierto && raiz.vista === "lista" ? mes : semanas
        }
        Item { // el curso, en el móvil: el anterior y el siguiente
            visible: !raiz.ancha && raiz.vista === "ano"
            width: parent.width
            height: tema.tactil ? 44 : 34
            Boton { anchors { left: parent.left; leftMargin: 6 } text: "Curso anterior"; icono: "go-previous"; onClicked: raiz.pasar(-1) }
            Boton { anchors { right: parent.right; rightMargin: 6 } text: "Curso siguiente"; icono: "go-next"; onClicked: raiz.pasar(1) }
        }
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.5 }
        Rectangle { // líneas que no se entienden
            id: franjaRaras
            property bool abierta: false
            readonly property var cuales: raiz.modelo.raras
            visible: cuales.length > 0
            width: parent.width
            height: contenidoRaras.height
            color: tema.cabecera
            Column {
                id: contenidoRaras
                x: 14
                width: parent.width - 28
                AbstractButton {
                    width: parent.width
                    height: tema.tactil ? 40 : 28
                    focusPolicy: Qt.NoFocus
                    contentItem: Text {
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: tema.tenue
                        textFormat: Text.StyledText
                        text: "<font color=\"" + tema.negativo + "\">●</font>  " + (franjaRaras.cuales.length === 1 ? "1 línea que no entiendo bien" : franjaRaras.cuales.length + " líneas que no entiendo bien") + (franjaRaras.abierta ? "" : " · Ver")
                    }
                    onClicked: franjaRaras.abierta = !franjaRaras.abierta
                }
                Repeater {
                    model: franjaRaras.abierta ? franjaRaras.cuales.slice(0, 8) : []
                    Boton {
                        required property var modelData
                        width: contenidoRaras.width
                        implicitHeight: 44
                        contentItem: Column {
                            Text { width: parent.width; text: modelData.texto; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; color: tema.texto }
                            Text { width: parent.width; text: modelData.motivo; elide: Text.ElideRight; font.pixelSize: 12; color: tema.tenue }
                        }
                        onClicked: raiz.textoPedido(modelData.ln)
                    }
                }
            }
        }
    }

    // ---------- Días ----------

    component Dia: Item {
        id: casilla
        property var dato
        property bool apagado: false
        property bool conLetra: true
        readonly property bool esta: dato.dia === raiz.dia
        Accessible.role: Accessible.Button
        Accessible.name: dato.letra + " " + dato.numero + (dato.hoy ? ", hoy" : "") + (dato.festivo ? ", festivo" : "") + (dato.clases.length > 0 ? ", con cosas" : "")
        Accessible.checked: esta
        Accessible.onPressAction: { raiz.enfocada(); raiz.irADia(dato.dia) }
        DropArea { id: caeAqui; readonly property string destino: "dia:" + casilla.dato.dia; anchors.fill: parent; keys: ["agenda"] }
        Rectangle { anchors { fill: parent; margins: 1 } radius: 12; border.width: caeAqui.containsDrag ? 2 : 0; border.color: tema.acento; color: casilla.esta || caeAqui.containsDrag ? tema.marcado : sobre.containsMouse ? tema.sobre : "transparent" }
        Column {
            anchors.centerIn: parent
            spacing: 1
            opacity: casilla.apagado ? 0.35 : 1
            Text { visible: casilla.conLetra; anchors.horizontalCenter: parent.horizontalCenter; text: casilla.dato.letra; font.pixelSize: 11; color: tema.tenue }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 28; height: 26; radius: 13
                color: casilla.dato.hoy ? tema.acento : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: casilla.dato.numero
                    font.pixelSize: tema.tactil ? 16 : 14
                    font.weight: casilla.dato.hoy ? Font.Bold : Font.Normal
                    color: casilla.dato.hoy ? tema.sobreAcento : casilla.dato.festivo ? tema.negativo : casilla.dato.finde ? tema.tenue : tema.texto
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                height: 5
                spacing: 3
                Repeater { model: casilla.dato.clases; Rectangle { required property string modelData; width: 5; height: 5; radius: 3; color: raiz.colores[modelData] } }
            }
        }
        MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: !tema.tactil; onClicked: { raiz.enfocada(); raiz.irADia(casilla.dato.dia) } }
    }

    Component {
        id: semanas
        ListView {
            id: tira
            height: 62
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: 150
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            model: 62 // desde hace ocho semanas, un año
            interactive: raiz.llevada === null
            readonly property string primero: raiz.modelo.mas(raiz.modelo.lunes(raiz.modelo.hoy), -56)
            currentIndex: 8
            Component.onCompleted: positionViewAtIndex(poner(), ListView.SnapPosition)
            function poner(): int { return currentIndex = Math.max(0, Math.min(count - 1, Math.floor(raiz.modelo.entre(primero, raiz.dia) / 7))) }
            Connections { target: raiz; function onDiaChanged() { tira.poner() } }
            onMovementEnded: {
                const l = raiz.modelo.mas(primero, currentIndex * 7)
                if (raiz.vista === "semana")
                    raiz.elegido = raiz.modelo.lunes(raiz.modelo.hoy) === l ? raiz.modelo.hoy : l
                else
                    raiz.mesDe = raiz.modelo.mas(l, 3)
            }
            component Orilla: DropArea { // llevándola al borde, la semana siguiente
                id: orilla
                property int cuanto: 1
                readonly property string destino: ""
                keys: ["agenda"]
                width: 16
                height: tira.height
                parent: tira
                Timer { interval: 600; repeat: true; running: orilla.containsDrag; onTriggered: tira.currentIndex = Math.max(0, Math.min(tira.count - 1, tira.currentIndex + orilla.cuanto)) }
            }
            Orilla { cuanto: -1 }
            Orilla { x: tira.width - width }
            delegate: Row {
                id: semana
                required property int index
                width: tira.width
                height: tira.height
                leftPadding: 6
                Repeater {
                    model: { raiz.modelo.version; return raiz.modelo.dias(raiz.modelo.mas(tira.primero, semana.index * 7), 7) }
                    Dia { required property var modelData; dato: modelData; width: (tira.width - 12) / 7; height: 58 }
                }
            }
        }
    }
    Component {
        id: mes
        Column {
            id: elMes
            readonly property string de: raiz.mesDe !== "" ? raiz.mesDe : raiz.dia
            readonly property string primero: de.slice(0, 8) + "01"
            bottomPadding: 6
            function pasar(n: int) { raiz.mesDe = raiz.modelo.mas(primero, n > 0 ? 32 : -1).slice(0, 8) + "01"; if (raiz.vista === "mes") raiz.elegido = raiz.mesDe }
            Item {
                width: parent.width
                height: 40
                visible: !raiz.ancha && tema.tactil // si no, está en la cabecera
                Row {
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    Boton { visible: elMes.de.slice(0, 7) !== raiz.modelo.hoy.slice(0, 7); text: "Hoy"; onClicked: raiz.irADia(raiz.modelo.hoy) }
                    Boton { text: "Mes anterior"; icono: "go-previous"; soloIcono: true; onClicked: elMes.pasar(-1); Paso { anchors.fill: parent; cuanto: -1; function dar() { elMes.pasar(-1) } } }
                    Boton { text: "Mes siguiente"; icono: "go-next"; soloIcono: true; onClicked: elMes.pasar(1); Paso { anchors.fill: parent; function dar() { elMes.pasar(1) } } }
                }
            }
            Row {
                leftPadding: 6
                Repeater { model: ["L", "M", "X", "J", "V", "S", "D"]; Text { required property string modelData; width: (elMes.width - 12) / 7; horizontalAlignment: Text.AlignHCenter; text: modelData; font.pixelSize: 11; color: tema.tenue } }
            }
            Grid {
                columns: 7
                leftPadding: 6
                Repeater {
                    model: { raiz.modelo.version; return raiz.modelo.dias(raiz.modelo.lunes(elMes.primero), 42) }
                    Dia { required property var modelData; dato: modelData; conLetra: false; apagado: modelData.mes !== Number(elMes.primero.slice(5, 7)); width: (elMes.width - 12) / 7; height: tema.tactil ? 42 : 38 }
                }
            }
        }
    }

    Item { // al lado: el mes o, en el mes, lo del día elegido
        id: lado
        readonly property bool hay: raiz.ancha && (raiz.vista === "lista" || raiz.vista === "mes")
        anchors { right: parent.right; top: cabecera.bottom; bottom: parent.bottom }
        width: hay ? 290 : 0
        visible: hay
        Rectangle { width: 1; height: parent.height; color: tema.borde }
        Loader { x: 4; y: 10; width: parent.width - 4; active: lado.hay && raiz.vista === "lista"; sourceComponent: mes }
        Loader { anchors { fill: parent; leftMargin: 1 } active: lado.hay && raiz.vista === "mes"; sourceComponent: unDia }
    }
    Component { // lo de un día, en el mes
        id: unDia
        ListView {
            id: suyas
            readonly property var columna: ({ dia: raiz.dia, clase: "dia" })
            readonly property var rueda: suyas
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: raiz.llevada === null
            model: { raiz.modelo.version; return raiz.modelo.delDia(raiz.dia) }
            header: Item {
                width: suyas.width
                height: 46
                Text { anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter } text: raiz.modelo.nombreDia(raiz.dia); font.pixelSize: raiz.fuente + 1; font.weight: Font.DemiBold; color: raiz.dia === raiz.modelo.hoy ? tema.acento : tema.texto }
                Boton { visible: raiz.ancha; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: "Añadir aquí"; icono: "list-add"; soloIcono: true; onClicked: raiz.anadirEn(suyas.columna) }
            }
            footer: Text { leftPadding: 14; bottomPadding: raiz.ancha ? 20 : 96; text: suyas.count === 0 ? "Nada previsto." : ""; font.pixelSize: raiz.fuente; color: tema.tenue }
            delegate: Item {
                id: una
                required property var modelData
                readonly property var ag: raizDe.ag
                width: suyas.width
                height: laUna.height
                Loader { id: laUna; x: 10; width: suyas.width - 20; sourceComponent: una.modelData.tipo === "periodo" ? suPeriodo : suTarjeta }
                Component { id: suPeriodo; AgendaPeriodo { raiz: una.ag; f: una.modelData } }
                Component { id: suTarjeta; AgendaTarjeta { raiz: una.ag; f: una.modelData } }
            }
        }
    }

    // ---------- Semana, mes, año y tablero ----------

    Loader {
        id: centro
        anchors { top: cabecera.bottom; bottom: abajo.top; left: parent.left; right: lado.left }
        active: raiz.vista !== "lista"
        sourceComponent: raiz.vista === "semana" ? (raiz.ancha ? enSemana : enDias) : raiz.vista === "mes" ? (raiz.ancha ? enMes : enMesEstrecho) : raiz.vista === "ano" ? enAno : enTablero
    }
    Component {
        id: enSemana
        Item {
            readonly property var columnas: tabla.columnas
            function aLaVista(c: int, i: int) { tabla.aLaVista(c, i) }
            Grid { // los periodos de la semana, una vez
                id: losPeriodos
                x: 12
                topPadding: visible ? 6 : 0
                width: parent.width - 24
                columns: Math.max(1, Math.min(suyos.count, Math.floor(width / 330)))
                visible: suyos.count > 0
                height: visible ? implicitHeight : 0
                columnSpacing: 10
                Repeater { id: suyos; model: { raizDe.ag.modelo.version; return raizDe.ag.modelo.periodos(raizDe.ag.modelo.lunes(raizDe.ag.dia), 7) } AgendaPeriodo { required property var modelData; raiz: raizDe.ag; f: modelData; width: (losPeriodos.width - 10 * (losPeriodos.columns - 1)) / losPeriodos.columns } }
            }
            AgendaColumnas {
                id: tabla
                anchors { top: losPeriodos.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
                raiz: raizDe.ag
                dias: true
                columnas: { raizDe.ag.modelo.version; return raizDe.ag.modelo.semana(raizDe.ag.modelo.lunes(raizDe.ag.dia)) }
            }
        }
    }
    Component {
        id: enTablero
        AgendaColumnas { raiz: raizDe.ag; conNueva: true; minima: 230; deUnaEnUna: !raiz.ancha; columnas: { raiz.modelo.version; return raiz.modelo.tablero() } }
    }
    Component { id: enMes; AgendaMes { raiz: raizDe.ag; dia: raizDe.ag.dia } }
    Component { id: enAno; AgendaAno { raiz: raizDe.ag; dia: raizDe.ag.dia } }
    QtObject { id: raizDe; readonly property var ag: raiz } // dentro de esas vistas «raiz» es la suya
    Component {
        id: enMesEstrecho
        Item {
            readonly property var rueda: delDia.item
            Loader { id: elMes; width: parent.width; sourceComponent: mes }
            Rectangle { id: linea; anchors.top: elMes.bottom; width: parent.width; height: 1; color: tema.borde; opacity: 0.5 }
            Loader { id: delDia; anchors { top: linea.bottom; bottom: parent.bottom; left: parent.left; right: parent.right } sourceComponent: unDia }
        }
    }
    Component { // la semana en el móvil: un día debajo de otro
        id: enDias
        Flickable {
            id: seguidos
            readonly property var columnas: { raiz.modelo.version; return raiz.modelo.semana(raiz.modelo.lunes(raiz.dia)) }
            readonly property var rueda: seguidos
            contentHeight: pila.height + 96
            boundsBehavior: Flickable.StopAtBounds
            interactive: raiz.llevada === null
            clip: true
            ScrollBar.vertical: ScrollBar {}
            function irADia(d: string) { Qt.callLater(() => { const h = losDias.itemAt((raiz.modelo.entre(raiz.modelo.lunes(d), d))); if (h) contentY = Math.max(0, Math.min(h.y, contentHeight - height)) }) }
            function aLaVista(c: int, i: int) { const h = losDias.itemAt(c); if (h && (h.y < contentY || h.y + h.height > contentY + height)) contentY = h.y }
            Component.onCompleted: irADia(raiz.dia)
            Column {
                id: pila
                width: parent.width
                Repeater { model: { raizDe.ag.modelo.version; return raizDe.ag.modelo.periodos(raizDe.ag.modelo.lunes(raizDe.ag.dia), 7) } AgendaPeriodo { required property var modelData; raiz: raizDe.ag; f: modelData; x: 10; width: pila.width - 20 } }
                Repeater {
                    id: losDias
                    model: 7
                    Item {
                        id: undia
                        required property int index
                        readonly property var c: seguidos.columnas[index]
                        width: pila.width
                        height: contenido.height
                        Rectangle { anchors { fill: parent; leftMargin: 4; rightMargin: 4 } radius: 10; color: caeEnDia.containsDrag ? tema.marcado : "transparent" }
                        Column {
                            id: contenido
                            x: 10
                            width: parent.width - 20
                            Item {
                                width: parent.width
                                height: 44
                                Text { id: suNombre; anchors { left: parent.left; leftMargin: 4; bottom: parent.bottom; bottomMargin: 7 } text: undia.c.titulo; font.pixelSize: raiz.fuente + 1; font.weight: Font.DemiBold; color: undia.c.hoy ? tema.acento : undia.c.finde ? tema.tenue : tema.texto }
                                Text { anchors { left: suNombre.right; leftMargin: 8; baseline: suNombre.baseline } text: undia.c.detalle + (undia.c.festivo ? " · festivo" : ""); font.pixelSize: raiz.menor + 1; color: undia.c.festivo ? tema.negativo : tema.tenue }
                                Boton { anchors { right: parent.right; bottom: parent.bottom } text: "Añadir aquí"; icono: "list-add"; soloIcono: true; onClicked: raiz.anadirEn(undia.c) }
                            }
                            Repeater {
                                model: undia.c.filas
                                Loader {
                                    id: cosa
                                    required property var modelData
                                    readonly property var ag: raizDe.ag
                                    width: contenido.width
                                    sourceComponent: modelData.tipo === "periodo" ? cosaPeriodo : cosaTarjeta
                                    Component { id: cosaPeriodo; AgendaPeriodo { raiz: cosa.ag; f: cosa.modelData } }
                                    Component { id: cosaTarjeta; AgendaTarjeta { raiz: cosa.ag; f: cosa.modelData } }
                                }
                            }
                        }
                        DropArea { id: caeEnDia; readonly property string destino: undia.c.destino; anchors.fill: parent; keys: ["agenda"] }
                    }
                }
            }
        }
    }

    Item { // el teclado, en todas las vistas
        id: foco
        objectName: "tecladoAgenda"
        focus: true
        onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        Keys.onShortcutOverride: e => e.accepted = (!e.modifiers && (e.key === Qt.Key_Delete || e.key === Qt.Key_F2 || (e.text !== "" && "ne/t12345".includes(e.text)))) || (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier)
        Keys.onPressed: e => {
            const enLista = raiz.vista === "lista", i = enLista ? raiz.modelo.filaDe(raiz.marcada) : -1, hay = raiz.marcada >= 0 && (enLista ? i >= 0 : raiz.modelo.datosDe(raiz.marcada).ln >= 0)
            const dias = raiz.vista === "mes" ? 1 : raiz.vista === "ano" ? 1 : 0
            e.accepted = true
            if (e.key === Qt.Key_Escape && raiz.cuantas > 0) {
                raiz.elegidas = {}
            } else if (e.key === Qt.Key_Escape && raiz.filtrada) {
                raiz.filtroQuitado()
            } else if (e.key === Qt.Key_Delete && raiz.cuantas > 0) {
                raiz.enVarias("eliminar")
            } else if (e.key === Qt.Key_Space && hay) {
                raiz.alternar(raiz.marcada)
            } else if (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier) {
                raiz.modelo.deshacer()
                raiz.aviso("", false, false) // el aviso con su «Deshacer» ya no vale
            } else if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
                e.accepted = false
            } else if (e.key === Qt.Key_Down || e.key === Qt.Key_Up) {
                const p = e.key === Qt.Key_Down ? 1 : -1
                if (enLista)
                    raiz.marcarFila(i + p, p)
                else if (dias)
                    raiz.irADia(raiz.modelo.mas(raiz.dia, 7 * p))
                else
                    raiz.moverMarca(0, p)
            } else if ((e.key === Qt.Key_Left || e.key === Qt.Key_Right) && !enLista) {
                const p = e.key === Qt.Key_Right ? 1 : -1
                if (dias)
                    raiz.irADia(raiz.modelo.mas(raiz.dia, p))
                else
                    raiz.moverMarca(p, 0)
            } else if (e.key === Qt.Key_PageDown) {
                if (enLista)
                    raiz.marcarFila(Math.min(lista.count - 1, Math.max(0, i) + 10), i + 10 < lista.count ? 1 : -1)
                else
                    raiz.pasar(1)
            } else if (e.key === Qt.Key_PageUp) {
                if (enLista)
                    raiz.marcarFila(Math.max(0, i - 10), i > 10 ? -1 : 1)
                else
                    raiz.pasar(-1)
            } else if (e.key === Qt.Key_Home) {
                if (enLista) {
                    raiz.marcarFila(0, 1)
                    lista.positionViewAtBeginning()
                } else {
                    raiz.irADia(raiz.modelo.hoy)
                }
            } else if (e.key === Qt.Key_End && enLista) {
                raiz.marcarFila(lista.count - 1, -1)
            } else if (raiz.vista === "ano" && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter)) {
                raiz.ver("mes")
            } else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_F2) && hay) {
                raiz.editar(raiz.marcada)
            } else if ((e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) && hay) {
                raiz.borrar(raiz.marcada)
            } else if (e.text === "e" && hay) {
                raiz.convertir(raiz.marcada)
            } else if (e.text === "n") {
                raiz.anadir("")
            } else if (e.text === "t") {
                raiz.irADia(raiz.modelo.hoy)
            } else if (e.text === "/") {
                raiz.buscarPedido("")
            } else if (e.text >= "1" && e.text <= "5" && e.text.length === 1) {
                raiz.ver(raiz.vistas[Number(e.text) - 1])
            } else {
                e.accepted = false
            }
        }
    }

    // ---------- La lista ----------

    Text { visible: raiz.vista === "lista" && lista.count === 0; anchors.centerIn: lista; text: raiz.filtrada ? "Nada coincide en la agenda." : "Nada previsto."; font.pixelSize: raiz.fuente; color: tema.tenue }

    ListView {
        id: lista
        readonly property int rolLn: Qt.UserRole + 5
        objectName: "listaAgenda"
        visible: raiz.vista === "lista"
        interactive: raiz.llevada === null
        anchors { top: cabecera.bottom; bottom: abajo.top; left: parent.left; right: lado.left }
        readonly property int margen: Math.max(raiz.ancha ? 16 : 10, (width - 780) / 2)
        clip: true
        model: raiz.modelo
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        cacheBuffer: 400
        ScrollBar.vertical: ScrollBar {}
        footer: Item { width: 1; height: raiz.ancha ? 30 : 96 }
        displaced: Transition { NumberAnimation { properties: "y"; duration: 140; easing.type: Easing.OutQuad } }
        add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }

        TapHandler { onPressedChanged: if (pressed) { raiz.enfocada(); if (!ficha.opened) raiz.enfocar() } }
        header: Loader { // las cuentas atrás; en el escritorio están bajo el árbol
            width: lista.width
            active: !raiz.ancha && raiz.modelo.cuentas.length > 0 && !raiz.filtrada
            sourceComponent: cuentas
            height: active ? 74 : 0
            onHeightChanged: if (!lista.moving && lista.contentY <= 1) Qt.callLater(lista.positionViewAtBeginning)
        }

        delegate: Item {
            id: hueco
            required property int index
            required property string tipo
            required property string titulo
            required property string detalle
            required property string dia
            required property int ln
            required property string clase
            required property string hora
            required property string horaFin
            required property string texto
            required property string proyecto
            required property string personas
            required property string fecha
            required property bool tarde
            required property string subtareas
            required property real avance
            required property string grupo
            width: ListView.view ? ListView.view.width : 0
            height: dentro.height
            Rectangle { visible: raiz.llevada !== null && raiz.sobre !== "" && raiz.sobre === hueco.grupo; x: lista.margen - 6; width: parent.width - x * 2; height: parent.height; color: tema.marcado; opacity: 0.6 }
            DropArea { id: caeEnFila; readonly property bool enLista: true; readonly property string destino: hueco.grupo; anchors.fill: parent; keys: ["agenda"] }
            Loader {
                id: dentro
                readonly property var fila: hueco
                x: lista.margen
                width: hueco.width - lista.margen * 2
                sourceComponent: hueco.tipo === "elemento" ? unElemento : hueco.tipo === "grupo" ? unGrupo : hueco.tipo === "periodo" ? unPeriodo : hueco.tipo === "ahora" ? laHora : unaNada
            }
        }
    }

    Component {
        id: unGrupo
        Item {
            readonly property var f: parent ? parent.fila : null
            implicitHeight: 44
            Rectangle { visible: !!f && f.clase === "dia" && f.dia === raiz.elegido; anchors { fill: parent; topMargin: 12; bottomMargin: 2 } radius: 8; color: tema.marcado; opacity: 0.6 }
            Row {
                anchors { left: parent.left; leftMargin: 8; bottom: parent.bottom; bottomMargin: 7 }
                spacing: 8
                Text { id: nombreGrupo; text: f ? f.titulo : ""; textFormat: Text.PlainText; font.pixelSize: raiz.fuente + 1; font.weight: Font.DemiBold; color: f && f.clase === "dia" && f.dia === raiz.modelo.hoy ? tema.acento : tema.texto }
                Text { anchors.baseline: nombreGrupo.baseline; text: f ? f.detalle : ""; font.pixelSize: raiz.menor + 1; color: tema.tenue }
            }
            Boton {
                visible: !!f && f.clase.startsWith("cat:")
                anchors { right: parent.right; bottom: parent.bottom }
                text: "Cambiar la categoría"
                icono: "view-more-horizontal"
                soloIcono: true
                onClicked: raiz.abrirCategorias(f.titulo)
            }
            Boton {
                visible: !!f && f.clase === "atrasadas"
                anchors { right: parent.right; bottom: parent.bottom }
                text: "Pasar a hoy"
                onClicked: raiz.contar(raiz.modelo.atrasadasAHoy())
            }
        }
    }
    Component {
        id: unaNada
        Text { readonly property var f: parent ? parent.fila : null; text: f ? f.titulo : ""; leftPadding: 4; topPadding: 2; bottomPadding: 6; font.pixelSize: raiz.fuente; color: tema.tenue }
    }
    Component {
        id: laHora
        Item {
            readonly property var f: parent ? parent.fila : null
            implicitHeight: 20
            Text { id: laHoraTexto; anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter; verticalCenterOffset: -2 } text: f ? f.titulo : ""; font.pixelSize: 12; font.weight: Font.DemiBold; color: tema.negativo }
            Rectangle { anchors { left: laHoraTexto.right; leftMargin: 8; right: parent.right; verticalCenter: laHoraTexto.verticalCenter } height: 2; radius: 1; color: tema.negativo }
        }
    }
    Component { id: unPeriodo; AgendaPeriodo { raiz: raizDe.ag; f: parent ? parent.fila : null } }
    Component { id: unElemento; AgendaTarjeta { raiz: raizDe.ag; f: parent ? parent.fila : null } }

    Component { // lo que se acerca
        id: cuentas
        Item {
            ListView {
                y: 10
                width: parent.width
                height: 58
                orientation: ListView.Horizontal
                leftMargin: lista.margen
                rightMargin: lista.margen
                spacing: 8
                model: raiz.modelo.cuentas
                boundsBehavior: Flickable.StopAtBounds
                delegate: AgendaCuenta { required property var modelData; c: modelData; width: Math.min(230, implicitWidth); height: 58; onClicked: raiz.editar(modelData.ln) }
            }
        }
    }

    AbstractButton { // añadir, al alcance del pulgar
        id: mas
        objectName: "masAgenda"
        Accessible.name: "Añadir"
        visible: !raiz.ancha && raiz.cuantas === 0
        anchors { right: parent.right; rightMargin: 18; bottom: abajo.top; bottomMargin: 18 }
        width: 58
        height: 58
        focusPolicy: Qt.NoFocus
        background: Rectangle { radius: 18; color: mas.down ? tema.pulsado : tema.acento }
        contentItem: Item { Icono { anchors.centerIn: parent; width: 26; height: 26; nombre: "list-add"; color: tema.sobreAcento } }
        onClicked: raiz.anadir("")
    }

    Rectangle { // las vistas, abajo
        id: abajo
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: raiz.ancha ? 0 : tema.tactil ? 56 : 48
        visible: !raiz.ancha
        color: tema.ventana
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
        Row {
            anchors.fill: parent
            Repeater {
                model: raiz.nombres
                AbstractButton {
                    id: boton
                    required property int index
                    required property var modelData
                    readonly property bool esta: raiz.vistas[index] === raiz.vista
                    objectName: "vista-" + raiz.vistas[index]
                    Accessible.name: modelData.texto
                    Accessible.checked: esta
                    width: abajo.width / 5
                    height: abajo.height
                    focusPolicy: Qt.NoFocus
                    background: Item { Rectangle { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: tema.tactil ? 6 : 4 } width: 52; height: 26; radius: 13; color: boton.esta ? tema.marcado : boton.hovered || boton.down ? tema.sobre : "transparent" } }
                    contentItem: Item {
                        Icono { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: tema.tactil ? 9 : 7 } width: 20; height: 20; nombre: boton.modelData.icono; color: boton.esta ? tema.acento : tema.tenue }
                        Text { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: tema.tactil ? 5 : 2 } text: boton.modelData.texto; font.pixelSize: 11; font.weight: boton.esta ? Font.DemiBold : Font.Normal; color: boton.esta ? tema.texto : tema.tenue }
                    }
                    onClicked: raiz.ver(raiz.vistas[index])
                }
            }
        }
    }

    Rectangle { // con varias elegidas
        visible: raiz.cuantas > 0
        anchors { horizontalCenter: parent.horizontalCenter; bottom: abajo.top; bottomMargin: 14 }
        width: tandas.width + 16
        height: tandas.height + 10
        z: 5
        radius: 12
        color: tema.cabecera
        border.color: tema.acento
        Flow {
            id: tandas
            x: 8; y: 5
            width: Math.min(raiz.width - 40, tema.tactil ? 600 : 520)
            spacing: 2
            Text { height: tema.tactil ? 46 : 32; verticalAlignment: Text.AlignVCenter; leftPadding: 6; rightPadding: 8; text: raiz.cuantas; font.pixelSize: 15; font.bold: true; color: tema.acento }
            Boton { text: "Hoy"; onClicked: raiz.enVarias("hoy") }
            Boton { text: "Mañana"; onClicked: raiz.enVarias("manana") }
            Boton { text: "Lunes"; onClicked: raiz.enVarias("lunes") }
            Boton { text: "Una semana más"; onClicked: raiz.enVarias("semana") }
            Boton { text: "Sin fecha"; onClicked: raiz.enVarias("sinfecha") }
            Boton { text: "Borrar"; icono: "edit-delete"; soloIcono: true; onClicked: raiz.enVarias("eliminar") }
            Boton { text: "Dejarlo"; atajo: "Esc"; icono: "window-close"; soloIcono: true; onClicked: raiz.elegidas = ({}) }
        }
    }

    Menus { // de una tarjeta: botón derecho, o mantenerla pulsada
        id: menu
        property var f: null
        readonly property bool evento: f !== null && f.clase === "evento"
        function hacer(que: string, valor: var) { const ln = f.ln; Qt.callLater(() => raiz.contar(raiz.modelo.accion(ln, que, valor || ""))) }
        onClosed: if (!tema.tactil) raiz.enfocar()
        Opcion { text: "Editar"; atajo: "Intro"; onTriggered: Qt.callLater(raiz.editar, menu.f.ln) }
        Opcion { text: menu.evento ? "Pasar a tarea" : "Pasar a evento"; atajo: "E"; onTriggered: Qt.callLater(raiz.convertir, menu.f.ln) }
        Opcion { text: "Para hoy"; visible: !!menu.f && menu.f.dia !== raiz.modelo.hoy; onTriggered: menu.hacer("hoy") }
        Opcion { text: "Para mañana"; onTriggered: menu.hacer("manana") }
        Opcion { text: "Para el lunes"; onTriggered: menu.hacer("lunes") }
        Opcion { text: "Una semana más tarde"; onTriggered: menu.hacer("semana") }
        Opcion { text: "Sin fecha"; visible: !!menu.f && !menu.evento && menu.f.dia !== ""; onTriggered: menu.hacer("sinfecha") }
        Opcion { text: menu.conCuenta ? "Quitar la cuenta atrás" : "Cuenta atrás"; visible: !!menu.f && menu.f.dia !== ""; onTriggered: { const ln = menu.f.ln, si = !menu.conCuenta; Qt.callLater(() => raiz.contar(raiz.modelo.ponerCuenta(ln, si))) } }
        Opcion { text: "Duplicar"; onTriggered: menu.hacer("duplicar") }
        Opcion { text: "Elegir varias"; onTriggered: raiz.alternar(menu.f.ln) }
        Opcion { text: "Hecha"; visible: !menu.evento; onTriggered: menu.hacer("hecha") }
        Opcion { text: "Ver en el texto"; onTriggered: Qt.callLater(raiz.textoPedido, menu.f.ln) }
        Opcion { text: "Borrar"; atajo: "Supr"; onTriggered: Qt.callLater(raiz.borrar, menu.f.ln) }
        property bool conCuenta: false
        onAboutToShow: conCuenta = raiz.modelo.datosDe(f.ln).cuenta === true
    }
    AgendaCategorias {
        id: categorias
        modelo: raiz.modelo
        onHecho: r => raiz.contar(r)
        onClosed: if (!tema.tactil) raiz.enfocar()
    }

    AgendaFicha {
        id: ficha
        modelo: raiz.modelo
        colores: raiz.colores
        iconos: raiz.iconos
        onHecho: r => raiz.contar(r)
        onBorrado: ln => raiz.borrar(ln)
        onVerTexto: ln => raiz.textoPedido(ln)
        onClosed: if (!tema.tactil) raiz.enfocar()
    }
}
