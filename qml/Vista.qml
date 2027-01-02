import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Una nota en pantalla. Hay una por nota abierta, y otra más por cada panel en que se vea a la vez.
Item {
    id: raiz

    required property var vista
    readonly property var documento: vista.documento
    required property var sesion
    property bool ajustar: true // partir las líneas largas
    property bool numerar: true
    property var opciones: null  // las de escribir: { sangria, nivel, guias, listas, flechas }
    property var comandos: null
    property var boveda: null
    property bool editable: true // se puede renombrar desde el título
    readonly property alias texto: editor
    readonly property int linea: puesto === 2 && lectura ? lectura.primera : numeros.linea // por dónde se va
    readonly property alias ayudas: ayudas
    readonly property var barra: cargaBarra.item
    readonly property bool margenVisto: numerar || numeros.flechas
    // 0 editar, 1 las dos cosas, 2 leer.
    property int modo: 0
    property int puesto: 0 // el que se ve ya
    readonly property var lectura: carga.item
    // La agenda se ve como agenda mientras no se pida el texto.
    readonly property alias agenda: agenda
    // Se ven como las demás notas: 0 el texto, 1 los dos a la par, 2 solo ella (o los procesos).
    readonly property bool tienePropia: agenda.es || procesos.es || tarjetas.es || anotaciones.es
    readonly property string clavePropia: agenda.es ? "agenda-modo" : procesos.es ? "procesos-modo" : anotaciones.es ? "anotaciones-modo" : "tarjetas-modo"
    property int pedido: 2
    property bool cabe: true // las dos cosas
    readonly property int modoPropio: !tienePropia ? 0 : pedido === 1 && !cabe ? 2 : pedido
    readonly property bool juntas: tienePropia && modoPropio === 1
    onTienePropiaChanged: if (tienePropia) pedido = Math.max(0, Math.min(2, prefs.valor(clavePropia, (agenda.es || procesos.es) && prefs.valor(agenda.es ? "agenda-texto" : "procesos-texto", false) ? 0 : 2))) // como la última vez
    function ponerPropio(m: int) { enElTexto = m === 0 || (m === 1 && pedido === 0); pedido = m; // del texto a los dos, se sigue en el texto
        prefs.poner(clavePropia, m) }
    function mostrarTexto() { if (enPropia) pedido = 0; enElTexto = true }
    function mostrarPropia() { if (tienePropia && modoPropio === 0) pedido = 2; enElTexto = false }
    property bool enElTexto: false // de las dos, la que se estaba usando
    property string diaDeAgenda: "" // por dónde iban, para volver
    property int deProcesos: -1
    readonly property bool enAgenda: agenda.es && modoPropio > 0
    readonly property var agendaVista: cargaAgenda.item
    readonly property alias procesos: procesos // y los procesos, igual
    readonly property bool enProcesos: procesos.es && !agenda.es && modoPropio > 0
    readonly property var procesosVista: cargaProcesos.item
    readonly property alias tarjetas: tarjetas // y las tarjetas de un .csv
    readonly property bool enTarjetas: tarjetas.es && !agenda.es && !procesos.es && modoPropio > 0
    readonly property var tarjetasVista: cargaTarjetas.item
    property var sesionTarjetas: ({ modo: "inicio" }) // por dónde iban
    readonly property alias anotaciones: anotaciones // y las anotaciones de un documento
    readonly property bool enAnotaciones: anotaciones.es && !agenda.es && !procesos.es && !tarjetas.es && modoPropio > 0
    readonly property var anotacionesVista: cargaAnotaciones.item
    signal sitioPedido(string archivo, string ancla, string cita)
    signal anotacionesPedidas(string archivo)
    signal anotacionPulsada(string archivo, string id)
    signal anotarPdfPedido(string archivo, var datos)

    // ---------- Anotar un texto ----------

    // Agenda, procesos y demás tienen su propia vista; las anotaciones no se anotan.
    readonly property bool anotable: documento.ruta !== "" && !documento.pdf && !anotaciones.es
    readonly property var coloresNotas: ["#8a9199", "#ffd43b", "#51cf66", "#ff6b6b", "#4dabf7", "#ffa94d", "#b197fc", "#3bc9db", "#a9b665"]
    FuenteDeAnotaciones { id: fuenteNotas; boveda: raiz.boveda; archivo: raiz.visible && raiz.anotable ? raiz.documento.archivo : "" }
    VistaAnotaciones { id: notasDelTexto; suelta: true; documento: fuenteNotas.documento; boveda: raiz.boveda; activa: true }
    // Lo seleccionado; sin selección, la línea en la que se está.
    function anotar(cat: int) {
        if (visor) {
            visor.anotar(cat)
            return
        }
        if (!anotable)
            return
        const d = { contenido: documento.texto() }
        let cita = "", linea = 0
        if (lectura && (puesto === 2 || lectura.seleccion() !== "")) {
            const s = lectura.porAnotar()
            d.linea = linea = s.linea
            d.cita = cita = s.cita
        } else {
            d.desde = editor.selectionStart
            d.hasta = editor.selectionEnd
            cita = editor.selectedText.replace(/\s+/g, " ").trim()
            linea = boveda.lineaEn(d.contenido, d.desde)
        }
        anotarPdfPedido(documento.archivo, { letrero: "la línea " + (linea + 1), cita: cita, donde: d, cat: cita === "" ? 0 : cat, esTexto: true,
                                             hecho: () => { fuenteNotas.mirar(); if (lectura) lectura.deseleccionar() } })
    }
    readonly property bool enPdf: documento.pdf
    readonly property var visor: cargaPdf.item
    onDocumentoChanged: { // otra nota en la misma pestaña
        if (cargaPdf.item && documento.pdf)
            cargaPdf.cargar()
        sesionTarjetas = { modo: "inicio" }
        if (tarjetasVista)
            tarjetasVista.retomar(sesionTarjetas)
    }
    readonly property bool enPropia: tienePropia && modoPropio === 2 // no se ve el texto
    // Una fila de los procesos partida en varios renglones no se entiende.
    readonly property bool partir: ajustar && !(juntas && enProcesos)
    signal buscarPedido(string texto)
    signal filtroQuitado()
    signal aAgenda(string etiqueta, string texto) // una tarea nueva
    signal aviso(string texto, bool conDeshacer, bool grave)
    // Buscar en la nota: lo que se busca es común a todas; dónde se está buscando, no.
    property var busqueda: null
    property bool hallando: false
    readonly property var hallador: cargaHallador.item
    signal enlaceLeido(string enlace, bool nueva, int linea)
    signal editarPedido(int linea)
    signal menuPedido()
    signal enlacePulsado(int posicion)
    signal renombrar(string nombre)
    signal enfocada()

    clip: true

    // Lleva el cursor a esa línea, la deja a la vista y la señala un momento.
    function irALinea(linea: int) {
        if (enPropia && enAgenda) {
            if (linea >= 0 && agendaVista && agenda.seVe(linea)) {
                agendaVista.mirarLn(linea)
                return
            }
            mostrarTexto()
        } else if (enPropia) {
            mostrarTexto()
        }
        vista.sueltaLugar()
        ++turno
        if (linea < 0) { // a lo que está elegido, por arriba
            const r = editor.positionToRectangle(editor.selectionStart), y = editor.y + r.y
            if (y < carril.contentY || y > carril.contentY + carril.height - 80)
                carril.contentY = Math.max(0, Math.min(y - 40, carril.contentHeight - carril.height))
            return
        }
        ayudas.unCursor()
        editor.cursorPosition = numeros.posicionDe(linea)
        if (puesto === 2 && lectura) {
            lectura.irA(linea)
            seguirLectura()
            return
        }
        centrar()
        Qt.callLater(() => { // recién abierta, aún puede estar cogiendo su tamaño
            centrar()
            if (lectura)
                lectura.senalar(linea)
        })
        senal.restart()
    }
    function centrar() {
        const r = editor.positionToRectangle(editor.cursorPosition), y = editor.y + r.y
        if (y < carril.contentY + 20 || y + r.height > carril.contentY + carril.height - 40)
            carril.contentY = Math.max(0, Math.min(y - carril.height / 3, carril.contentHeight - carril.height))
        if (!partir && (r.x < carril.contentX + 20 || r.x > carril.contentX + carril.width - 40))
            carril.contentX = Math.max(0, Math.min(r.x - carril.width / 2, carril.contentWidth - carril.width))
    }

    // ---------- Buscar en la nota ----------

    function abrirBuscar(reemplazar: bool) {
        mostrarTexto()
        const sel = editor.selectedText
        if (puesto !== 2 && sel !== "" && sel.length < 200 && !/[\n\u2028\u2029]/.test(sel))
            busqueda.texto = sel
        if (reemplazar)
            busqueda.conPone = true
        hallando = true
        cargaBuscar.item.empezar(reemplazar && busqueda.texto !== "")
    }
    function cerrarBuscar() {
        hallando = false
        enfocar()
    }
    // Al siguiente (1) o al anterior (-1).
    function hallar(paso: int, aqui: bool) {
        if (!hallador)
            return
        vista.sueltaLugar()
        ayudas.unCursor()
        verHallado(hallador.ir(paso, aqui))
    }
    function verHallado(linea: int) {
        if (linea < 0)
            return
        if (puesto === 2 && lectura) {
            lectura.irA(linea)
            seguirLectura()
            return
        }
        centrar()
        if (lectura)
            Qt.callLater(() => { if (lectura) lectura.senalar(linea) })
    }

    // Mantiene a la vista el cursor al escribir y cuando el teclado encoge la ventana.
    function seguirCursor() {
        if (!editor.activeFocus || puesto === 2 || ayudas.tocando) // con el dedo puesto no se mueve nada
            return
        const r = editor.cursorRectangle, y = editor.y + r.y
        if (y - 8 < carril.contentY)
            carril.contentY = r.y <= editor.topPadding ? 0 : Math.max(0, y - 8) // en la primera línea, también el título
        else if (y + r.height + 8 > carril.contentY + carril.height)
            carril.contentY = y + r.height + 8 - carril.height
        if (!partir) {
            if (r.x - 20 < carril.contentX)
                carril.contentX = Math.max(0, r.x - 20)
            else if (r.x + 20 > carril.contentX + carril.width)
                carril.contentX = r.x + 20 - carril.width
        }
    }
    // El teclado, a lo que se vea.
    function enfocar() {
        if (enAgenda && agendaVista && !(juntas && enElTexto))
            agendaVista.enfocar()
        else if (enProcesos && procesosVista && !(juntas && enElTexto))
            procesosVista.enfocar()
        else if (enTarjetas && tarjetasVista && !(juntas && enElTexto))
            tarjetasVista.enfocar()
        else if (enAnotaciones && anotacionesVista && !(juntas && enElTexto))
            anotacionesVista.enfocar()
        else if (enPdf && visor)
            visor.enfocar()
        else if (puesto === 2 && lectura)
            lectura.enfocar()
        else
            editor.forceActiveFocus()
    }

    // ---------- Editar y leer, a la par ----------

    property bool llevando: false // el editor se mueve porque se ha movido la lectura
    property bool mandaLectura: false
    property int turno: 0
    readonly property real recorrido: Math.max(0, carril.contentHeight - carril.height)
    function avance(): real { return recorrido < 1 || carril.contentY <= 0 ? 0 : recorrido - carril.contentY < 45 ? 1 : Math.max(0, carril.contentY / recorrido) }
    // Deja esa línea a esa altura de la ventana (de 0 a 1), como en la lectura.
    function ponerEditor(linea: real, parte: real) {
        llevando = true
        carril.contentY = parte <= 0 ? 0 : Math.max(0, Math.min(editor.y + numeros.alturaDe(linea) - parte * carril.height, recorrido))
        llevando = false
    }
    function seguirLectura() {
        mandaLectura = true
        if (lectura)
            ponerEditor(lectura.arriba, lectura.avance)
    }
    function llevarLectura() {
        if (!lectura || llevando)
            return
        mandaLectura = false
        const p = avance()
        lectura.ponerArriba(numeros.lineaExacta(p * carril.height), p)
    }
    onModoChanged: ponerModo()
    function ponerModo() {
        if (modo === puesto)
            return
        const p = avance(), l = numeros.lineaExacta(p * carril.height), tenia = editor.activeFocus || (lectura && lectura.activeFocus)
        const mio = ++turno
        puesto = modo // el editor puede quedar con otro ancho
        Qt.callLater(() => {
            if (mio === turno) { // si no, ya se ha ido a otra línea
                ponerEditor(l, p)
                if (lectura)
                    lectura.ponerArriba(l, p)
            }
            if (tenia && !tema.tactil)
                enfocar()
        })
    }
    onHeightChanged: seguirCursor()

    // Al cambiar el tamaño de letra se sigue viendo lo mismo.
    property var lugarLetra: null
    Connections {
        target: tema
        enabled: raiz.visible
        function onAntesDeLetra() {
            if (!raiz.lugarLetra)
                raiz.lugarLetra = { linea: numeros.lineaExacta(0), arriba: carril.contentY <= 0 }
        }
        function onCambioLetra() {
            Qt.callLater(raiz.asentarLetra)
            asentada.restart()
        }
    }
    function asentarLetra() {
        const l = lugarLetra
        if (l && puesto !== 2)
            carril.contentY = l.arriba ? 0 : Math.max(0, Math.min(editor.y + numeros.alturaDe(l.linea), recorrido))
    }
    Timer { id: asentada; interval: 150; onTriggered: { raiz.asentarLetra(); raiz.lugarLetra = null } } // Qt vuelve a medir la nota por partes
    property real giro: 0
    function rodarLetra(cuanto: real): bool { // Ctrl + rueda
        giro += cuanto / 120
        const n = giro > 0 ? Math.floor(giro) : Math.ceil(giro)
        giro -= n
        if (n !== 0)
            tema.letraPuesta += n
        return true
    }
    onPartirChanged: carril.contentX = 0

    // Con un ancho máximo (unas ochenta letras), lo que queda libre a los lados. Al medio de una tabla o de un código no se le quita.
    readonly property real sobra: tema.anchoTexto > 0 && partir && ayudas.prosa && !tienePropia ? Math.max(0, carril.width - tema.letra * 49 - 32) : 0
    readonly property alias contador: contador
    Contador {
        id: contador
        editor: raiz.texto
        exceso: !raiz.opciones || raiz.opciones.exceso !== false
    }
    Connections {
        target: editor
        function onContentSizeChanged() { Qt.callLater(contador.recolocar) }
        function onLeftPaddingChanged() { Qt.callLater(contador.recolocar) }
    }

    // ---------- El texto y la agenda o los procesos, a la par ----------

    property string sitioTexto: "" // «ROBLE › Informe final»: en una tabla ancha no se ve dónde se está
    // El texto que no se ve no puede quedarse con el teclado.
    onEnPropiaChanged: {
        if (enPropia && editor.activeFocus && !tema.tactil)
            Qt.callLater(enfocar)
        else if (enPropia && editor.activeFocus)
            editor.focus = false
    }
    onJuntasChanged: { sitioTexto = ""; if (juntas) Qt.callLater(seguirTexto) }
    // Lo que se toca en un lado, a la vista en el otro. Manda el que tiene el teclado.
    function seguirTexto() {
        if (!juntas || !editor.activeFocus)
            return
        if (enAnotaciones && anotacionesVista) {
            anotacionesVista.seguir(numeros.linea)
            return
        }
        if (enAgenda && agendaVista) {
            const ln = agenda.duena(numeros.linea)
            if (ln >= 0)
                agendaVista.seguir(ln)
        } else if (enProcesos && procesosVista) {
            const c = procesos.celdaEn(editor.cursorPosition)
            sitioTexto = procesos.sitio(c.hoja, c.fila, c.col)
            if (c.fila >= 0)
                procesosVista.seguir(c)
        } else if (enTarjetas && tarjetasVista) {
            const cual = tarjetas.claveDe(editor.cursorPosition) // al leer el texto puede dejar de ser un mazo
            if (enTarjetas && tarjetasVista)
                tarjetasVista.seguir(cual)
        }
    }
    function seguirPropia() {
        if (!juntas || editor.activeFocus)
            return
        if (enAnotaciones && anotacionesVista) {
            if (anotacionesVista.lineaMarcada >= 0)
                verZona(numeros.posicionDe(anotacionesVista.lineaMarcada), 0, false)
            return
        }
        if (enAgenda && agendaVista && agendaVista.marcada >= 0) {
            const p = numeros.posicionDe(agendaVista.marcada)
            verZona(p, 0, false)
        } else if (enProcesos && procesosVista && procesosVista.fila >= 0) {
            const z = procesos.zonaDe(procesosVista.fila, procesosVista.col)
            sitioTexto = procesos.sitio(procesos.hoja, procesosVista.fila, procesosVista.col)
            if (z.desde >= 0)
                verZona(z.desde, procesosVista.col >= 0 ? z.largo : 0, false)
        } else if (enTarjetas && tarjetasVista && tarjetasVista.clave !== "" && (tarjetasVista.modo === "editar" || tarjetasVista.modo === "estudiar" && tarjetasVista.s.vista)) { // antes de responder, no: se vería la respuesta
            const z = tarjetas.zonaDe(tarjetasVista.clave)
            if (z.desde >= 0)
                verZona(z.desde, z.largo, false)
        }
    }
    // Enseña ese trozo del texto y lo marca, sin mover el cursor. Sin largo, la línea entera.
    function verZona(desde: int, largo: int, cambiada: bool) {
        const a = editor.positionToRectangle(desde), b = editor.positionToRectangle(desde + largo)
        const y = editor.y + a.y, alto = b.y - a.y + a.height
        if (y < carril.contentY + 10 || y + alto > carril.contentY + carril.height - 30)
            carril.contentY = Math.max(0, Math.min(y - carril.height / 3, carril.contentHeight - carril.height))
        const enUna = largo > 0 && a.y === b.y
        if (!partir && enUna && (a.x < carril.contentX + 10 || b.x > carril.contentX + carril.width - 20))
            carril.contentX = Math.max(0, Math.min((a.x + b.x) / 2 - carril.width / 2, carril.contentWidth - carril.width))
        zona.x = enUna ? a.x : 0
        zona.y = y
        zona.width = enUna ? b.x - a.x : editor.width
        zona.height = alto
        zona.fuerte = cambiada
        verse.restart()
    }
    Timer { id: sigueTexto; interval: 120; onTriggered: raiz.seguirTexto() }
    Timer { id: siguePropia; interval: 30; onTriggered: raiz.seguirPropia() }
    Connections {
        target: raiz.documento
        enabled: raiz.juntas && raiz.visible
        function onCambiadoEn(posicion) { // desde la agenda o los procesos
            if (editor.activeFocus)
                return
            siguePropia.stop()
            const c = raiz.enProcesos ? procesos.celdaEn(posicion) : null, z = c && c.fila >= 0 && c.col >= 0 && c.hoja === procesos.hoja ? procesos.zonaDe(c.fila, c.col) : null
            if (z && z.desde >= 0)
                raiz.verZona(z.desde, z.largo, true)
            else
                raiz.verZona(posicion, 0, true)
            if (c && c.fila >= 0)
                raiz.sitioTexto = procesos.sitio(c.hoja, c.fila, c.col)
        }
    }
    Connections {
        target: raiz.agendaVista
        enabled: raiz.juntas
        function onMarcadaChanged() { siguePropia.restart() }
    }
    Connections {
        target: raiz.procesosVista
        enabled: raiz.juntas
        function onFilaChanged() { siguePropia.restart() }
        function onColChanged() { siguePropia.restart() }
    }
    Connections {
        target: raiz.anotacionesVista
        enabled: raiz.juntas
        function onLineaMarcadaChanged() { siguePropia.restart() }
    }
    Connections {
        target: raiz.tarjetasVista
        enabled: raiz.juntas
        function onSChanged() { siguePropia.restart() }
    }
    // Lo que se lleva el texto; lo demás, para la lectura, la agenda o los procesos.
    property real reparto: prefs ? prefs.valor("reparto", 0.5) : 0.5
    readonly property bool enDos: puesto === 1 || juntas
    readonly property int corte: enDos ? Math.floor(width * reparto) : width

    Connections {
        target: raiz.vista
        function onVerCursor() { raiz.centrar(); Qt.callLater(raiz.centrar) }
    }
    Component.onCompleted: { puesto = modo; sesion.conectar(vista, editor, carril) }

    VistaAgenda {
        id: agenda
        editor: raiz.texto
        documento: raiz.documento
        boveda: raiz.boveda
        activa: raiz.visible && raiz.modoPropio > 0
    }
    Loader {
        id: cargaAgenda
        x: raiz.juntas ? raiz.corte + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.enAgenda && raiz.visible // la que no se mira no ocupa memoria
        sourceComponent: Agenda {
            Component.onCompleted: { elegido = raiz.diaDeAgenda; empezar() }
            onElegidoChanged: raiz.diaDeAgenda = elegido
            modelo: agenda
            acompana: raiz.juntas
            onFiltroQuitado: raiz.filtroQuitado()
            boveda: raiz.boveda
            onEnfocada: { raiz.enElTexto = false; raiz.enfocada() }
            onBuscarPedido: texto => raiz.buscarPedido(texto)
            onTextoPedido: linea => { raiz.mostrarTexto(); Qt.callLater(() => { raiz.irALinea(linea); raiz.enfocar() }) }
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
    }

    VistaProcesos {
        id: procesos
        editor: raiz.texto
        documento: raiz.documento
        boveda: raiz.boveda
        activa: raiz.visible && raiz.modoPropio > 0 && !agenda.es
    }
    Loader {
        id: cargaProcesos
        x: raiz.juntas ? raiz.corte + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.enProcesos && raiz.visible
        sourceComponent: Procesos {
            entidad: raiz.deProcesos
            onEntidadChanged: raiz.deProcesos = entidad
            modelo: procesos
            acompana: raiz.juntas
            onAAgenda: (etiqueta, texto) => raiz.aAgenda(etiqueta, texto)
            boveda: raiz.boveda
            onEnfocada: { raiz.enElTexto = false; raiz.enfocada() }
            onBuscarPedido: texto => raiz.buscarPedido(texto)
            onTextoPedido: linea => { raiz.mostrarTexto(); Qt.callLater(() => { raiz.irALinea(linea); raiz.enfocar() }) }
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
    }

    VistaTarjetas {
        id: tarjetas
        editor: raiz.texto
        documento: raiz.documento
        activa: raiz.visible && raiz.modoPropio > 0
    }
    Loader {
        id: cargaTarjetas
        x: raiz.juntas ? raiz.corte + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.enTarjetas && raiz.visible
        sourceComponent: Tarjetas {
            onSesion: que => raiz.sesionTarjetas = que
            Component.onCompleted: retomar(raiz.sesionTarjetas)
            modelo: tarjetas
            titulo: raiz.documento.nombre.replace(/\.[^.]*$/, "")
            acompana: raiz.juntas
            onEnfocada: { raiz.enElTexto = false; raiz.enfocada() }
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
    }

    VistaAnotaciones {
        id: anotaciones
        editor: raiz.texto
        documento: raiz.documento
        boveda: raiz.boveda
        activa: raiz.visible && raiz.modoPropio > 0
    }
    Loader {
        id: cargaAnotaciones
        x: raiz.juntas ? raiz.corte + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.enAnotaciones && raiz.visible
        sourceComponent: Anotaciones {
            modelo: anotaciones
            onEnfocada: { raiz.enElTexto = false; raiz.enfocada() }
            onAbrirPedido: (archivo, ancla, cita) => raiz.sitioPedido(archivo, ancla, cita)
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
            onEnlacePedido: enlace => raiz.enlaceLeido(/^[a-z]+:/i.test(enlace) ? enlace : "nota:" + decodeURI(enlace), false, -1)
            onTextoPedido: linea => { raiz.mostrarTexto(); Qt.callLater(() => { raiz.irALinea(linea); raiz.enfocar() }) }
        }
    }

    Loader {
        id: cargaPdf
        y: raiz.arriba
        width: raiz.width
        height: raiz.height - y
        z: 2 // tapa el editor, que de un PDF no tiene nada
        active: raiz.enPdf && raiz.visible && visorPdf.hay()
        function cargar() {
            if (active && item) {
                item.archivo = raiz.documento.archivo
                return
            }
            if (active)
                setSource("VisorPdf.qml", { archivo: raiz.documento.archivo, boveda: raiz.boveda })
            else
                source = ""
        }
        onActiveChanged: cargar()
        Component.onCompleted: cargar()
        Connections {
            target: raiz.documento
            function onCambioNota() { if (raiz.enPdf) cargaPdf.cargar() }
        }
        Connections {
            target: cargaPdf.item
            function onEnfocada() { raiz.enElTexto = false; raiz.enfocada() }
            function onAnotacionPulsada(id) { raiz.anotacionPulsada(raiz.documento.archivo, id) }
            function onAnotarPedido(datos) { raiz.anotarPdfPedido(raiz.documento.archivo, datos) }
            function onAnotacionesPedidas() { raiz.anotacionesPedidas(raiz.documento.archivo) }
            function onAviso(texto, conDeshacer, grave) { raiz.aviso(texto, conDeshacer, grave) }
        }
    }
    Text {
        visible: raiz.enPdf && raiz.visible && cargaPdf.status !== Loader.Ready
        z: 2
        anchors.centerIn: parent
        width: parent.width - 40
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        text: visible ? visorPdf.falta() : ""
        font.pixelSize: 15
        color: tema.texto
    }

    readonly property real arriba: cargaBuscar.height // lo que ocupa el buscador
    Loader {
        id: cargaBuscar
        width: raiz.width
        height: raiz.hallando && item ? item.implicitHeight : 0
        z: 6
        active: raiz.hallando && raiz.visible
        sourceComponent: BarraBuscar {
            busqueda: raiz.busqueda
            hallador: raiz.hallador
            editable: !raiz.documento.soloLectura && raiz.puesto !== 2
            onIr: (paso, aqui) => raiz.hallar(paso, aqui)
            onEste: raiz.verHallado(raiz.hallador.reemplazarEste())
            onSalir: raiz.cerrarBuscar()
            onEnfocada: raiz.enfocada()
        }
    }
    Item {
        id: edicion
        y: raiz.arriba + letrero.height
        width: raiz.corte // al leer no cambia: no hay que volver a medir el texto
        height: raiz.height - y
        visible: raiz.puesto !== 2 && !raiz.enPropia
        onVisibleChanged: if (!visible && raiz.enPropia && editor.focus) Qt.callLater(raiz.enfocar)
        clip: true

        Rectangle { // la línea del cursor
            x: margen.width
            width: edicion.width - x
            y: editor.y + numeros.lineaY - carril.contentY
            height: numeros.lineaAlto
            color: tema.lineaActiva
            Rectangle { // «es aquí»
                id: aqui
                anchors.fill: parent
                color: tema.acento
                opacity: 0
                SequentialAnimation {
                    id: senal
                    PropertyAction { target: aqui; property: "opacity"; value: 0.45 }
                    PauseAnimation { duration: 700 }
                    NumberAnimation { target: aqui; property: "opacity"; to: 0; duration: 900 }
                }
            }
        }
        Rectangle {
            id: margen
            width: raiz.margenVisto ? numeros.ancho : 0
            height: parent.height
            color: tema.ventana
            visible: raiz.margenVisto
        }
        Numeros {
            id: numeros
            width: margen.width
            height: parent.height
            visible: raiz.margenVisto
            cifras: raiz.numerar
            flechas: ayudas.prosa && ayudas.puedePlegar && !!raiz.opciones && raiz.opciones.flechas
            editor: editor
            arriba: editor.y - carril.contentY
            color: tema.tenue
            colorActual: tema.texto
        }
        MouseArea { // clic en un número: su línea; arrastrando, varias. En la flecha, pliega
            anchors.fill: margen
            property int primera: 0
            property bool flecha: false
            preventStealing: true
            onPressed: e => {
                flecha = numeros.enFlecha(e.x, e.y)
                if (flecha) {
                    ayudas.plegar(numeros.lineaEn(e.y))
                    return
                }
                primera = numeros.lineaEn(e.y); editor.forceActiveFocus(); numeros.seleccionar(primera, primera)
            }
            onPositionChanged: e => { if (pressed && !flecha) numeros.seleccionar(primera, numeros.lineaEn(e.y)) }
        }

        Flickable {
            id: carril
            anchors { fill: parent; leftMargin: margen.width }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ScrollBar.horizontal: BarraLado { visible: !raiz.partir }
            function rodarDeLado(cuanto: real): bool { // Mayús + rueda
                if (raiz.partir)
                    return false
                contentX = Math.max(0, Math.min(contentX - cuanto, contentWidth - width))
                return true
            }
            contentWidth: editor.width
            contentHeight: editor.y + editor.height
            onContentYChanged: if (raiz.lectura) raiz.llevarLectura()
            onContentHeightChanged: {
                if (!raiz.lugarLetra)
                    return
                Qt.callLater(raiz.asentarLetra)
                asentada.restart() // en un equipo lento, medirla entera tarda más
            }
            onMovementStarted: raiz.lugarLetra = null // si ya la mueve quien lee, manda él

            // El nombre del archivo, como título. No forma parte del texto: al cambiarlo se renombra.
            TextEdit {
                id: titulo
                Accessible.name: "Título"
                x: 0
                width: carril.width
                height: visible ? implicitHeight : 0
                leftPadding: editor.leftPadding
                rightPadding: editor.rightPadding
                topPadding: 18
                bottomPadding: 6
                text: raiz.documento.titulo
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                readOnly: !raiz.editable
                selectByMouse: true
                activeFocusOnPress: !tema.tactil
                TapHandler {
                    enabled: tema.tactil
                    onTapped: { titulo.forceActiveFocus(); if (!titulo.readOnly) Qt.inputMethod.show() }
                }
                font.family: tema.letraEditor
                font.pixelSize: Math.round(tema.letra * (tema.tactil ? 1.42 : 1.73))
                font.bold: true
                color: tema.texto
                selectionColor: tema.seleccion
                selectedTextColor: tema.texto
                function dejar(vale: bool) {
                    const nuevo = text.replace(/\s*\n\s*/g, " ").trim()
                    text = Qt.binding(() => raiz.documento.titulo)
                    if (vale && !readOnly && nuevo !== "" && nuevo !== raiz.documento.titulo)
                        raiz.renombrar(nuevo)
                }
                onActiveFocusChanged: if (activeFocus) raiz.enfocada(); else dejar(true)
                Keys.onPressed: e => {
                    if (e.key === Qt.Key_Escape)
                        dejar(false)
                    else if (e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter && !(e.key === Qt.Key_Down && cursorPosition === length))
                        return
                    e.accepted = true
                    editor.forceActiveFocus()
                }
            }

            Rectangle { // lo que se acaba de tocar o de cambiar en el otro lado
                id: zona
                property bool fuerte: false
                radius: 3
                color: fuerte ? tema.positivo : tema.acento
                opacity: 0
                SequentialAnimation {
                    id: verse
                    PropertyAction { target: zona; property: "opacity"; value: 0.45 }
                    PauseAnimation { duration: 1400 }
                    NumberAnimation { target: zona; property: "opacity"; to: 0; duration: 900 }
                }
            }

            Ayudas { // lo que va detrás del texto, y lo que pasa al escribir
                id: ayudas
                y: editor.y
                width: editor.width
                height: editor.height
                editor: raiz.texto
                documento: raiz.documento
                fuente: raiz.boveda
                desde: carril.contentY - editor.y
                alto: carril.height
                sangria: raiz.opciones ? raiz.opciones.sangria : "2"
                nivel: raiz.opciones ? raiz.opciones.nivel : "no"
                fecha: raiz.opciones && !raiz.tienePropia ? (raiz.opciones.fecha || "") : "" // la agenda y los procesos necesitan la de siempre
                guias: !!raiz.opciones && raiz.opciones.guias
                numerar: !raiz.opciones || raiz.opciones.listas
                colorGuia: tema.borde
                colorRama: tema.acento
                onCambioPliegues: numeros.recolocar()
                onTocandoChanged: if (!tocando) raiz.seguirCursor()
            }

            Repeater { // lo que pasa del máximo de un contador
                model: contador.sobra
                Rectangle { required property rect modelData; x: modelData.x; y: editor.y + modelData.y; width: modelData.width; height: modelData.height; color: tema.negativo; opacity: 0.35 }
            }

            MarcasNotas { // lo anotado, detrás del texto
                id: marcasNotas
                y: editor.y
                width: editor.width
                height: editor.height
                editor: raiz.texto
                filas: notasDelTexto.filas
                colores: raiz.coloresNotas
                desde: carril.contentY - editor.y
                alto: carril.height
            }

            Loader { // marca lo que se busca, detrás del texto
                id: cargaHallador
                y: editor.y
                width: editor.width
                height: editor.height
                active: raiz.hallando && raiz.visible
                sourceComponent: Hallador {
                    editor: raiz.texto
                    documento: raiz.documento
                    texto: raiz.busqueda.texto
                    pone: raiz.busqueda.pone
                    caso: raiz.busqueda.caso
                    palabra: raiz.busqueda.palabra
                    regex: raiz.busqueda.regex
                    desde: carril.contentY - editor.y
                    alto: carril.height
                    color: tema.hallado
                }
            }

            // TextEdit y no TextArea: en Android, TextArea pierde la palabra
            // seleccionada al levantar el dedo (QTBUG-111504).
            TextEdit {
                id: editor
                Accessible.name: "Texto de la nota"
                y: titulo.height
                property real largo: 0 // la línea más larga
                function medirLargo() { largo = contentWidth }
                onContentWidthChanged: Qt.callLater(medirLargo) // si no, Qt ve que el ancho depende de sí mismo y se queda con el viejo
                width: raiz.partir ? carril.width : Math.max(carril.width, largo + 40)
                height: Math.max(implicitHeight, carril.height - y)
                textFormat: TextEdit.PlainText
                readOnly: raiz.documento.soloLectura
                wrapMode: raiz.partir ? TextEdit.Wrap : TextEdit.NoWrap
                selectByMouse: true
                persistentSelection: true
                // Con varios cursores, el teclado de la pantalla ha de escribir letra a letra: sin palabras a medias ni correcciones.
                inputMethodHints: tema.tactil && ayudas.cursores > 1 ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase : Qt.ImhNone
                onInputMethodHintsChanged: if (tema.tactil && activeFocus && Qt.inputMethod.visible) Qt.inputMethod.show() // que se entere
                activeFocusOnPress: !tema.tactil // con el dedo, solo al tocar, no al desplazar: lo lleva Ayudas
                font.family: tema.letraEditor
                font.pixelSize: tema.letra
                color: tema.texto
                selectionColor: tema.seleccion
                selectedTextColor: tema.texto
                leftPadding: (raiz.opciones && raiz.opciones.nivel === "izquierda" ? 22 : 16) + (tema.anchoTexto === 2 ? Math.floor(raiz.sobra / 2) : 0)
                rightPadding: 16 + (tema.anchoTexto === 2 ? Math.ceil(raiz.sobra / 2) : raiz.sobra)
                cursorDelegate: tema.tactil || tema.cursorForma !== 0 || tema.cursorColor !== "" || !tema.cursorParpadeo || ayudas.cursores > 1 ? elCursor : null
                topPadding: 6
                bottomPadding: 40
                tabStopDistance: medida.advanceWidth * 4
                Component { id: elCursor; Cursor { editor: raiz.texto; comparte: ayudas } }
                Repeater { // los demás cursores, con la misma forma y color
                    model: ayudas.otros
                    Rectangle {
                        required property var modelData
                        objectName: "otroCursor"
                        visible: editor.cursorVisible && ayudas.encendido
                        x: modelData.x
                        y: modelData.y + (tema.cursorForma === 2 ? modelData.alto - 3 : 0)
                        width: tema.cursorForma === 0 ? 2 : modelData.ancho
                        height: tema.cursorForma === 2 ? 3 : modelData.alto
                        color: tema.cursorColor !== "" ? tema.cursorColor : tema.texto
                        opacity: tema.cursorForma === 1 ? 0.55 : 1
                    }
                }
                TextMetrics { id: medida; font: editor.font; text: " " }
                onActiveFocusChanged: if (activeFocus) { raiz.enElTexto = true; raiz.enfocada(); if (raiz.juntas) sigueTexto.restart() }
                onCursorRectangleChanged: raiz.seguirCursor()
                onCursorPositionChanged: { numeros.recolocar(); if (raiz.juntas && activeFocus) sigueTexto.restart() }

                // Ctrl + clic en un enlace [[ ]] abre la nota.
                TapHandler {
                    acceptedModifiers: Qt.ControlModifier
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onTapped: punto => { raiz.enfocada(); raiz.enlacePulsado(editor.positionAt(punto.position.x, punto.position.y)) }
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onTapped: { raiz.enfocada(); editor.forceActiveFocus(); raiz.menuPedido() }
                }
            }

            Repeater { // «120/280»
                model: contador.etiquetas
                Row {
                    required property int index
                    required property var modelData
                    x: modelData.x
                    y: editor.y + modelData.y + (modelData.alto - height) / 2
                    spacing: 6
                    Cuenta { texto: modelData.texto; nivel: modelData.nivel; anchors.verticalCenter: parent.verticalCenter }
                    Boton { text: "Copiar el texto"; icono: "edit-copy"; soloIcono: true; implicitHeight: 24; implicitWidth: 28; anchors.verticalCenter: parent.verticalCenter; onClicked: { contador.copiar(index); raiz.aviso("Copiado", false, false) } }
                }
            }

            Repeater { // nivel de los títulos y «…» de lo plegado
                model: ayudas.marcas
                Text {
                    required property var modelData
                    x: modelData.x
                    y: editor.y + modelData.y
                    height: modelData.alto
                    verticalAlignment: Text.AlignVCenter
                    text: modelData.texto
                    font.pixelSize: modelData.plegado ? tema.letra : raiz.opciones && raiz.opciones.nivel === "izquierda" ? 9 : 11
                    font.bold: modelData.plegado
                    color: modelData.plegado ? tema.acento : tema.tenue
                    Rectangle { visible: modelData.plegado; z: -1; anchors.centerIn: parent; width: parent.width + 8; height: 16; radius: 4; color: tema.marcado }
                    TapHandler { enabled: modelData.plegado; onTapped: ayudas.plegar(modelData.linea) }
                }
            }
        }

        DropArea { // archivos arrastrados desde otro programa
            id: suelta
            anchors { fill: parent; leftMargin: margen.width }
            keys: ["text/uri-list"]
            onEntered: e => { e.accepted = e.hasUrls && !raiz.documento.soloLectura }
            onDropped: e => {
                const p = mapToItem(editor, e.x, e.y)
                e.accept(Qt.CopyAction)
                raiz.enfocada()
                ayudas.soltar(e.urls, editor.positionAt(p.x, p.y))
            }
            Rectangle { anchors { fill: parent; margins: 2 } visible: suelta.containsDrag; color: "transparent"; radius: 6; border.width: 2; border.color: tema.acento }
        }

        Loader { // solo cuando haga falta: son muchos botones
            property bool usada: false
            readonly property bool toca: ayudas.enTabla
            onTocaChanged: if (toca) usada = true
            id: cargaBarra
            z: 4
            active: usada
            sourceComponent: BarraTabla {
                id: barra
                ayudas: raiz.ayudas
                comandos: raiz.comandos
                tope: edicion.width - margen.width - 12
                visible: ayudas.enTabla && !ayudas.sugiriendo && raiz.comandos !== null && (editor.activeFocus || filtro || ratonEncima || menuVisto)
                x: margen.width + Math.max(4, Math.min(editor.leftPadding - carril.contentX, edicion.width - margen.width - width - 8))
                y: {
                    const alli = editor.y - carril.contentY + ayudas.tabla.y
                    const arriba = alli - height - 4
                    // En una tabla larga se queda arriba, sin salirse de ella.
                    return arriba >= 4 ? arriba : Math.min(4, alli + ayudas.tabla.height - height)
                }
                // Si tapa texto de la nota, casi transparente hasta que se acerca el ratón.
                opacity: tema.tactil || menuVisto || filtro || ratonEncima || (!ayudas.tapa && y > 4) ? 1 : 0.35
                onHecho: editor.forceActiveFocus()
            }
        }

        Loader {
            property bool usada: false
            readonly property bool toca: raiz.ayudas.sugiriendo
            onTocaChanged: if (toca) usada = true
            z: 5
            active: usada
            sourceComponent: Sugeridas {
                tope: edicion.width
                ayudas: raiz.ayudas
                visible: raiz.ayudas.sugiriendo
                readonly property real linea: editor.y - carril.contentY + raiz.ayudas.lugar.y
                readonly property bool debajo: linea + raiz.ayudas.lugar.height + height + 6 <= edicion.height || linea < edicion.height / 2
                x: Math.max(8, Math.min(margen.width + raiz.ayudas.lugar.x - carril.contentX - 10, edicion.width - width - 8))
                y: debajo ? linea + raiz.ayudas.lugar.height + 4 : linea - height - 4
            }
        }
    }
    Rectangle { // dónde se está, en una tabla que no cabe
        id: letrero
        y: raiz.arriba
        width: raiz.corte
        height: raiz.juntas && raiz.enProcesos ? 26 : 0
        visible: height > 0
        color: tema.ventana
        Text {
            objectName: "sitioTexto"
            anchors { fill: parent; leftMargin: 12; rightMargin: 12 }
            verticalAlignment: Text.AlignVCenter
            text: raiz.sitioTexto === "" ? "Toca una casilla o una celda" : raiz.sitioTexto
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 12
            color: raiz.sitioTexto === "" ? tema.tenue : tema.texto
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
    }
    Rectangle { // entre las dos cosas: se arrastra; con dos toques, por la mitad
        x: raiz.corte
        width: 1
        height: parent.height
        z: 5
        color: tema.borde
        visible: raiz.enDos
        Rectangle { anchors.centerIn: parent; width: 3; height: parent.height; color: tema.acento; visible: asa.containsMouse || asa.pressed }
        MouseArea {
            id: asa
            objectName: "asaReparto"
            anchors { fill: parent; leftMargin: tema.tactil ? -9 : -4; rightMargin: anchors.leftMargin }
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SplitHCursor
            onPositionChanged: e => { if (pressed) raiz.reparto = Math.max(0.2, Math.min(0.8, mapToItem(raiz, e.x, 0).x / raiz.width)) }
            onReleased: prefs.poner("reparto", raiz.reparto)
            onDoubleClicked: { raiz.reparto = 0.5; prefs.poner("reparto", 0.5) }
        }
    }

    Loader { // la lectura: solo mientras se ve
        id: carga
        x: raiz.puesto === 1 ? raiz.corte + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.puesto > 0 && raiz.visible && !raiz.tienePropia
        sourceComponent: Leer {
            boveda: raiz.boveda
            documento: raiz.documento
            tramos: marcasNotas.tramos
            coloresNotas: raiz.coloresNotas
            onNotaPulsada: id => raiz.anotacionPulsada(raiz.documento.archivo, id)
            onAnotarPedido: cat => raiz.anotar(cat)
            onMovida: raiz.seguirLectura()
            onCambiada: if (raiz.puesto === 1 && !raiz.mandaLectura) Qt.callLater(raiz.llevarLectura)
            onEnfocada: raiz.enfocada()
            onEnlace: (cual, nueva, linea) => raiz.enlaceLeido(cual, nueva, linea)
            onEditarEn: linea => raiz.editarPedido(linea)
        }
        onLoaded: { raiz.llevarLectura(); Qt.callLater(() => { if (!raiz.mandaLectura) raiz.llevarLectura() }) }
    }
}
