import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: ventana

    required property var boveda
    required property var sesion
    required property var selector
    required property var teclas
    required property var externos
    readonly property var nota: sesion.actual
    property bool eligiendo: false
    property bool saliendo: false
    property bool avisoLectura: true
    property var avisadas: [] // notas con una línea enorme: se dice una vez
    property var pendiente: null // lo que se iba a hacer cuando hubo que preguntar
    readonly property bool ancha: width >= 720
    // Un móvil tumbado es ancho pero muy bajo: los paneles de los lados se abren encima, como de pie.
    readonly property bool deMovil: tema.tactil && Math.min(Screen.width, Screen.height) < 520
    readonly property bool conPanel: ancha && !deMovil
    readonly property bool hayBoveda: boveda.estado === "lista" || boveda.suelta // o sin ella, pero listo para archivos sueltos
    readonly property bool abierta: nota.ruta !== ""

    width: 1280
    height: 800
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: abierta ? (nota.sinGuardar ? "• " : "") + nota.titulo + " - DOCText Plus" : "DOCText Plus"
    color: tema.vista
    palette.toolTipBase: tema.cabecera
    palette.toolTipText: tema.texto
    palette.dark: tema.borde

    // Los recuadros se crean al abrirlos y se borran al cerrarlos: casi nunca hacen falta.
    property var recuadros: ({})
    property string menuVisto: ""
    function dlg(cual: Component): var {
        const n = cual.toString()
        if (!recuadros[n]) {
            const d = cual.createObject(contentItem)
            recuadros[n] = d
            d.closed.connect(() => {
                Qt.callLater(() => {
                    if (d.opened || d.visible || recuadros[n] !== d)
                        return
                    delete recuadros[n]
                    d.destroy(2000) // por si algo suyo aún está a medias
                })
            })
        }
        return recuadros[n]
    }
    function cerrar(cual: Component) { if (visto(cual)) recuadros[cual.toString()].close() }
    function visto(cual: Component): bool { const d = recuadros[cual.toString()]; return !!d && d.visible }

    // La vista (editor) del panel que tiene el foco.
    readonly property var vista: paneles.vista
    readonly property var editor: paneles.editor
    readonly property alias ordenes: comandos
    readonly property bool leyendo: vista !== null && (vista.puesto === 2 || vista.enPropia) // no se ve el editor
    function otroModo() { // Ctrl+E: editar, las dos cosas y leer; en la agenda y los procesos, el texto o ellos
        const v = vista, suya = v !== null && v.tienePropia
        ponerModo((suya ? v.cabe : ancha) ? ((suya ? v.modoPropio : v ? v.puesto : 0) + 1) % 3 : leyendo ? 0 : 2)
        if (suya)
            Qt.callLater(enfocar)
    }
    readonly property int modoVisto: !vista ? 0 : vista.tienePropia ? vista.modoPropio : vista.puesto
    function verEditor() { if (vista && vista.tienePropia) vista.mostrarTexto(); else ponerModo(0) } // hace falta escribir
    function ponerModo(modo: int) { if (modo !== 1 || ancha) paneles.ponerModo(sesion.grupo, modo) }

    // Hace algo que obliga a dejar unas notas (o todas, sin «rutas»). Si alguna no se puede guardar, pregunta antes.
    function dejarYLuego(rutas: var, accion: var) {
        Qt.inputMethod.commit()
        const ruta = sesion.atascada(rutas)
        if (ruta === "") {
            accion()
            return
        }
        sesion.irA(ruta)
        pendiente = () => dejarYLuego(rutas, accion)
        decidir()
    }

    // Mensaje corto que se va solo; con «accion», un botón para deshacerlo.
    function avisar(texto: string, accion: var) { mostrarAviso(texto, accion || null, false, "") }
    function mostrarAviso(texto: string, accion: var, grave: bool, letrero: string) {
        nube.letrero = letrero || "Deshacer"
        nube.texto = texto
        nube.grave = grave
        nube.accion = accion
        nube.visible = texto !== ""
        apagar.restart()
    }

    function cerrarPestanas(cuales: var) {
        const rutas = sesion.rutasDe(cuales) // las que ya no quedarían en ninguna otra pestaña
        const cerrar = () => {
            for (const i of cuales.slice().sort((a, b) => b - a))
                sesion.cerrar(i)
        }
        if (rutas.length === 0)
            cerrar()
        else
            dejarYLuego(rutas, cerrar)
    }
    function todasMenos(i: int): var {
        return Array.from({ length: sesion.cuantas }, (_, k) => k).filter(k => k !== i)
    }

    // «escribir»: el teclado pasa a la nota; si no, se queda donde esté (en el árbol).
    function abrirRuta(ruta: string, nueva: bool, escribir: bool) {
        if (boveda.ruta !== "" && !/^(\/|content:|[A-Za-z]:\/)/.test(ruta) && boveda.claseDe(ruta) !== "nota") {
            abrirArchivo(boveda.ruta + "/" + ruta)
            return
        }
        cajon.close()
        desdeArbol = !escribir
        sesion.abrir(ruta, nueva)
        desdeArbol = false
        if (escribir)
            enfocar()
        if (nota.conflicto)
            decidir()
    }
    // Un archivo que no es una nota: el texto, en una pestaña; las imágenes, en el visor; lo demás, con el programa del sistema.
    function abrirArchivo(archivo: string) {
        const clase = boveda.claseDe(archivo)
        if (clase === "nota" || clase === "texto") {
            abrirExterna(archivo)
        } else if (clase === "pdf") {
            if (visorPdf.hay()) {
                abrirPdf(archivo)
            } else {
                avisar(visorPdf.falta())
                abrirFuera(archivo)
            }
        } else if (clase === "audio") {
            cajon.close()
            if (moduloAudio.hay()) {
                sonar(archivo, false)
            } else {
                avisar(moduloAudio.falta())
                abrirFuera(archivo)
            }
        } else if (clase === "imagen") {
            cajon.close()
            dlg(cVisor).ver(archivo, enBoveda(archivo))
        } else {
            abrirFuera(archivo)
        }
    }
    readonly property var reproductor: cargaAudio.item
    function sonar(archivo: string, desdeCero: bool) {
        cargaAudio.active = true
        if (cargaAudio.item)
            cargaAudio.item.reproducir(archivo, desdeCero)
    }
    // Las anotaciones de un documento: en el panel, al lado…
    function verAnotacionesDe(archivo: string) {
        if (!cabeDerecha)
            cajonDerecho.open()
        else if (!derechaVista)
            alternarDerecha()
        derecha.verAnotaciones(archivo)
    }
    function anotarPdf(archivo: string, datos: var) {
        const escribir = (titulo, texto, cat) => {
            const r = datos.esTexto ? boveda.anotarTexto(archivo, datos.donde, titulo, texto, cat) : boveda.anotarPdf(archivo, datos.donde, titulo, texto, cat)
            if (r.ok)
                datos.hecho()
            return r
        }
        if (datos.cat > 0) { // directamente, con esa categoría
            const r = escribir("", "", datos.cat)
            if (r.ok)
                anotado(archivo, datos.letrero)
            else
                fallo(r.mensaje)
            return
        }
        const d = dlg(cAnotar)
        d.preparar({ archivo: archivo, letrero: datos.letrero, cita: datos.cita, escribir: escribir })
        d.open()
    }
    function anotado(archivo: string, letrero: string) {
        derecha.mirarAnotaciones()
        mostrarAviso("Anotado en " + letrero, () => verAnotacionesDe(archivo), false, "Ver")
    }
    // … o en su pestaña. «linea»: el texto por ahí; -1, para estudiarlas.
    function abrirAnotacionesDe(archivo: string, linea: int) {
        cajonDerecho.close()
        abrirArchivo(boveda.rutaDeNotas(archivo))
        Qt.callLater(() => {
            if (!vista || !vista.anotaciones.es)
                return
            if (linea < 0) {
                vista.mostrarPropia()
            } else {
                vista.mostrarTexto()
                vista.irALinea(linea)
            }
            vista.enfocar()
        })
    }
    function abrirPdf(archivo: string) {
        const dentro = enBoveda(archivo)
        cajon.close()
        if (dentro !== "") {
            sesion.abrir(dentro, false)
            enfocar()
        } else {
            abrirExterna(archivo)
        }
    }
    function abrirFuera(archivo: string) { if (!externos.abrirFuera(archivo)) fallo("No se ha podido abrir «" + corto(archivo) + "»: no hay ningún programa para ese tipo de archivo.") }
    function enBoveda(archivo: string): string { return boveda.ruta !== "" && archivo.startsWith(boveda.ruta + "/") ? archivo.slice(boveda.ruta.length + 1) : "" }
    function copiarEnlace(ruta: string) {
        portapapeles.text = boveda.enlaceA(ruta)
        portapapeles.selectAll()
        portapapeles.copy()
        avisar("Copiado: " + portapapeles.text)
    }
    TextEdit { id: portapapeles; visible: false }

    // ---------- Adjuntar ----------

    property string adjuntando: "" // la nota a la que irán
    property string importandoEn: "" // el documento al que irán las notas
    function pedirImportar(archivo: string) {
        importandoEn = archivo
        if (externos.android)
            externos.elegirAdjuntos()
        else
            selector.pedirNotas("Importar notas", archivo.replace(/[^\/]*$/, "").replace(/(.)\/$/, "$1"))
    }
    function importar(archivo: string, de: string) {
        const r = boveda.mirarImportar(archivo, de)
        if (!r.ok) {
            fallo(r.mensaje)
            return
        }
        dlg(cImportar).pedir(archivo, de, r)
    }
    function pedirAdjuntos() {
        importandoEn = ""
        adjuntando = nota.ruta
        if (externos.android)
            externos.elegirAdjuntos()
        else
            selector.pedirVarios("Adjuntar a la nota")
    }
    function traer(archivos: var, soltados: bool) {
        // Una nota o un archivo de texto que se arrastra desde fuera se abre; para adjuntarlo está la orden.
        if (soltados && archivos.every(a => enBoveda(a) === "" && ["nota", "texto"].includes(boveda.claseDe(a))))
            archivos.forEach(a => abrirExterna(a))
        else
            adjuntado(boveda.adjuntar(archivos, nota.ruta))
    }
    function adjuntado(r: var) {
        if (r.texto !== "" && vista) {
            editor.forceActiveFocus()
            vista.ayudas.insertar(r.texto, 0)
        }
        if (r.error !== "")
            fallo(r.error)
        else
            avisar(r.cuantos === 1 ? "Adjuntado a la nota" : r.cuantos + " archivos adjuntados a la nota")
    }
    function adjuntarElegidos(archivos: var) {
        if (importandoEn !== "") {
            const a = importandoEn
            importandoEn = ""
            if (archivos.length > 0)
                importar(a, archivos[0])
            return
        }
        if (nota.ruta !== adjuntando || leyendo)
            fallo("Vuelve a la nota, en modo de edición, y adjúntalos otra vez.")
        else if (archivos.length > 0)
            adjuntado(boveda.adjuntar(archivos, nota.ruta))
    }

    function enfocar() {
        if (ancha && vista && !desdeArbol)
            vista.enfocar()
    }
    property bool desdeArbol: false // se está haciendo algo desde el árbol: el teclado vuelve allí
    function volverAlArbol() {
        if (!desdeArbol)
            return
        desdeArbol = false
        if (ancha)
            panel.arbol.enfocar()
    }
    function corto(ruta: string): string { return ruta.slice(ruta.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "") }

    function renombrarA(ruta: string, nombre: string) {
        const donde = ruta.includes("/") ? ruta.slice(0, ruta.lastIndexOf("/") + 1) : ""
        intentar(ruta, donde + nombre.replace(/\//g, " "))
    }
    function fallo(e: string) { if (e !== "") mostrarAviso(e, null, true, "") }
    function deshacerMudanza() { fallo(boveda.deshacerMudanza()) }

    // En otro panel a la derecha; si ya hay alguno a ese lado, también se parte este.
    function abrirAlLado(ruta: string) {
        const otro = boveda.claseDe(ruta) !== "nota", solo = sesion.cuantas === 0
        if (otro) {
            abrirRuta(ruta, true, true)
            if (!solo)
                sesion.dividir(sesion.grupo, 1, sesion.grupo, sesion.activa)
            return
        }
        if (sesion.cuantas === 0) {
            abrirRuta(ruta, false, true)
            return
        }
        sesion.abrir(ruta, true)
        sesion.dividir(sesion.grupo, 1, sesion.grupo, sesion.activa)
        enfocar()
    }

    // Mover o renombrar: si cambia enlaces de otras notas, lo enseña antes.
    function mover(ruta: string, carpeta: string) {
        const nombre = ruta.slice(ruta.lastIndexOf("/") + 1)
        const destino = carpeta === "" ? nombre : carpeta + "/" + nombre
        intentar(ruta, destino)
    }
    function intentar(ruta: string, destino: string) {
        const e = boveda.prepararMudanza(ruta, destino)
        if (e !== "")
            fallo(e)
        else if (boveda.afectadas.cuantas > 0)
            ventana.dlg(cMover).preguntar(ruta, destino)
        else
            fallo(boveda.mudar(ruta, destino)) // si va bien, lo cuenta onMudada
    }

    function decidir() {
        if (nota.conflicto) {
            nota.prepararConflicto()
            ventana.dlg(cConflicto).open()
        } else if (nota.borradaFuera) {
            ventana.dlg(cBorrada).open()
        } else if (nota.error !== "") {
            ventana.dlg(cError).open()
        } else {
            ventana.dlg(cPreguntar).open()
        }
    }

    function seguir() {
        const accion = pendiente
        pendiente = null
        if (accion)
            accion()
    }

    function abrirNota(n: int, linea: int, nueva: bool) {
        abrirRuta(boveda.rutaDe(n), nueva, true)
        if (linea >= 0 && vista && vista.documento.ruta === boveda.rutaDe(n))
            vista.irALinea(linea)
    }

    function abrirLaDe(ruta: string) {
        if (nota.ruta !== ruta) {
            if (sesion.abierta(ruta))
                sesion.irA(ruta)
            else if (/^(\/|content:|[A-Za-z]:\/)/.test(ruta))
                abrirExterna(ruta)
            else
                abrirRuta(ruta, sesion.cuantas > 0, false)
        }
    }
    // Las tarjetas del .csv que se está viendo; si no lo hay, se elige uno.
    function enTarjetas(hacer: var) {
        if (vista && vista.tarjetas.es) {
            vista.mostrarPropia()
            Qt.callLater(() => { if (vista.tarjetasVista) { vista.tarjetasVista.enfocar(); hacer(vista.tarjetasVista) } })
        } else {
            dlg(cMazos).open()
        }
    }
    // Los procesos, igual que la agenda.
    function enProcesos(hacer: var) {
        const ruta = boveda.procesos()
        if (ruta === "") {
            avisar("No hay ninguna nota de procesos: una con las tablas de centros o de actividades.")
            return
        }
        abrirLaDe(ruta)
        let veces = 0
        const probar = () => {
            const v = vista
            if (v && v.documento.ruta === ruta && v.procesos.es) {
                v.mostrarPropia()
                if (v.procesosVista) {
                    v.procesosVista.enfocar()
                    hacer(v.procesosVista)
                    return
                }
            }
            if (++veces < 40)
                esperaAgenda.luego(probar)
        }
        probar()
    }
    function verProcesos() {
        if (vista && vista.procesos.es && !vista.agenda.es) {
            ponerModo(vista.enPropia ? 0 : 2)
            Qt.callLater(enfocar)
        } else {
            enProcesos(p => p.enfocar())
        }
    }
    // La agenda, abierta y a la vista; «hacer» recibe su vista. Lo que no se ve en ella (lo ya hecho) se enseña en el texto.
    function enAgenda(hacer: var, linea: var) {
        const ruta = boveda.agenda()
        if (ruta === "") {
            avisar("No hay ninguna agenda: una nota con «proyectos:» en sus propiedades y los apartados «## Tareas» y «## Calendario».")
            return
        }
        abrirLaDe(ruta)
        let veces = 0
        const probar = () => {
            const v = vista
            if (v && v.documento.ruta === ruta && v.agenda.es) {
                v.mostrarPropia()
                if (v.agendaVista) {
                    if (linea !== undefined && !v.agenda.seVe(linea)) {
                        v.irALinea(linea)
                    } else if (hacer) {
                        v.agendaVista.enfocar()
                        hacer(v.agendaVista)
                    }
                    return
                }
            }
            if (++veces < 40)
                esperaAgenda.luego(probar)
        }
        probar()
    }
    Timer {
        id: esperaAgenda
        property var que: null
        interval: 40
        function luego(f: var) { que = f; start() }
        onTriggered: que()
    }
    function verAgenda() {
        if (vista && vista.agenda.es) {
            ponerModo(vista.enPropia ? 0 : 2)
            Qt.callLater(enfocar)
        } else {
            enAgenda(a => a.enfocar())
        }
    }

    Binding { // lo que se busca en el panel deja en la agenda solo lo que coincide; ella lo avisa y deja quitarlo
        target: ventana.vista ? ventana.vista.agenda : null
        property: "busca"
        value: panel.pestana === 1 && !panel.reemplazando ? panel.buscado.trim() : ""
        when: ventana.vista !== null
        restoreMode: Binding.RestoreNone
    }
    function buscar() {
        verIzquierda()
        if (panel.reemplazando)
            panel.ponerReemplazar(false)
        panel.irABuscar("")
    }
    function verIzquierda() {
        if (!conPanel)
            cajon.open()
        else if (!panelVisto)
            alternarIzquierda()
    }
    function reemplazarEnTodas() {
        const sel = editor && !leyendo ? editor.selectedText : ""
        verIzquierda()
        panel.irAReemplazar(sel.length < 200 && !/[\n\u2028\u2029]/.test(sel) ? sel : "")
    }
    function buscarEnNota(reemplazar: bool) {
        if (nota && nota.pdf) {
            if (vista.visor)
                vista.visor.buscar()
            return
        }
        if (reemplazar && leyendo)
            verEditor()
        vista.abrirBuscar(reemplazar)
    }
    function buscarOtro(paso: int) {
        if (vista.hallando)
            vista.hallar(paso, false)
        else
            buscarEnNota(false)
    }
    // ---------- Cursores, apartados y otras notas ----------

    function conCursores(hacer: var) {
        editor.forceActiveFocus()
        hacer()
        vista.centrar()
    }
    function abrirEmojis() {
        const r = editor.positionToRectangle(editor.cursorPosition), p = editor.mapToItem(contentItem, r.x, r.y)
        dlg(cEmojis).abrirEn(p.x, p.y, r.height)
    }
    // «que»: elegir, copiar, cortar, mover o enviar. La línea, del esquema; -1, la del cursor.
    function conSeccion(linea: int, que: string) {
        const a = vista.ayudas, s = a.seccion(linea)
        if (s.desde === undefined) {
            avisar("Pon el cursor en un apartado: un título o lo que va debajo.")
            return
        }
        if (leyendo && que !== "copiar" && que !== "enviar")
            verEditor()
        Qt.callLater(() => {
            a.elegirTrozo(s.desde, s.hasta)
            vista.enfocar()
            vista.irALinea(-1)
            const cuanto = "«" + s.titulo + "» (" + s.lineas + (s.lineas === 1 ? " línea)" : " líneas)")
            if (que === "copiar" || (que === "cortar" && nota.soloLectura)) {
                a.copiarElegido(false)
                avisar("Copiado " + cuanto)
            } else if (que === "cortar") {
                a.copiarElegido(true)
                avisar("Cortado " + cuanto, () => a.deshacer(false))
            } else if (que !== "elegir") {
                enviar(que === "mover")
            }
        })
    }
    function enviar(mover: bool) {
        const t = vista.ayudas.elegido()
        if (t.trim() === "") {
            avisar("Selecciona primero el texto.")
            return
        }
        dlg(cEnviar).pedir(t, nota.ruta, mover, !nota.soloLectura)
    }
    function enviado(texto: string, de: string, mover: bool, alFinal: bool, rutas: var, nuevas: var) {
        const r = boveda.enviar(texto, rutas, nuevas, alFinal), fallos = r.fallos
        let quitado = false
        // Solo se quita de aquí si ha llegado a todas, y si sigue siendo lo mismo.
        if (mover && fallos.length === 0) {
            if (nota.ruta === de && vista && vista.ayudas.elegido() === texto) {
                vista.ayudas.quitarElegido()
                quitado = true
            } else {
                fallos.push("lo de aquí ha cambiado y no se ha quitado")
            }
        }
        const donde = r.hechos + (r.hechos === 1 ? " nota" : " notas")
        if (fallos.length > 0)
            mostrarAviso((r.hechos > 0 ? "Copiado a " + donde + ". " : "") + fallos.join("; ") + (quitado ? "" : ". El original sigue como estaba."), null, true, "")
        else if (rutas.length + nuevas.length === 1)
            mostrarAviso((quitado ? "Movido a «" : "Copiado a «") + corto(rutas.concat(nuevas)[0]) + "»", rutas.length === 1 ? () => abrirRuta(rutas[0], true, true) : null, false, "Abrir")
        else
            avisar((quitado ? "Movido a " : "Copiado a ") + donde)
        enfocar()
    }
    property int alPegarPdf: prefs.valor("pegar-pdf", 0) // 0 ofrecer limpiarlo, 1 siempre, 2 nada
    function pegadoDePdf(desde: int, texto: string) {
        const a = vista.ayudas
        const limpiar = () => {
            const r = a.limpiarPdf(texto, true, {})
            if (r.dudas.length > 0)
                dlg(cPdf).pedir(desde, texto, false)
            else if (!a.ponerTrozo(desde, texto, r.texto, false))
                avisar("El texto ya ha cambiado: selecciónalo y usa «Texto: limpiar lo copiado de un PDF».")
        }
        if (alPegarPdf === 1)
            limpiar()
        else if (alPegarPdf === 0)
            mostrarAviso("Parece texto copiado de un PDF.", limpiar, false, "Limpiar")
    }
    function limpiarPdf() {
        const t = vista.ayudas.trozo()
        dlg(cPdf).pedir(t.desde, t.texto, true)
    }
    Connections {
        target: ventana.vista ? ventana.vista.ayudas : null
        function onPegadoDePdf(desde, texto) { ventana.pegadoDePdf(desde, texto) }
        function onTraidos(archivos, soltados) { ventana.traer(archivos, soltados) }
        function onTraidaImagen() { ventana.adjuntado(ventana.boveda.adjuntarImagen(ventana.nota.ruta)) }
        function onPedidoAdjunto() { Qt.callLater(ventana.pedirAdjuntos) }
    }

    function cambiarLetra(paso: int) {
        tema.letraPuesta = paso === 0 ? tema.letraNormal : tema.letraPuesta + paso
        avisar("Tamaño de letra: " + tema.letraPuesta)
    }

    onClosing: cierre => {
        if (saliendo)
            return
        cierre.accepted = false
        // En Android, esto es el botón Atrás: primero deshace el camino, y al final sale.
        if (externos.android) {
            if (cajon.opened || cajonDerecho.opened) {
                cajon.close()
                cajonDerecho.close()
                return
            }
            if (eligiendo && hayBoveda) {
                eligiendo = false
                return
            }
            if (sesion.puedeAtras) {
                sesion.navegar(-1)
                return
            }
        }
        dejarYLuego([], () => {
            boveda.terminarCambios()
            sesion.apuntar()
            saliendo = true
            close()
        })
    }
    onActiveChanged: if (active) boveda.refrescar()

    Connections {
        target: ventana.boveda
        function onAbierta() {
            ventana.eligiendo = false
            ventana.avisoLectura = true
        }
        function onNotaCreada(ruta) { ventana.abrirRuta(ruta, ventana.sesion.cuantas > 0, true) }
        function onExternaTraida(ruta, error) { ventana.externaAbierta(error) }
        function onAparecida(ruta) { panel.arbol.senalar(ruta) }
        function onMudada(desde, hasta, fallos) {
            ventana.cerrar(cMover)
            ventana.cerrar(cRenombrar)
            const carpeta = r => r.includes("/") ? r.slice(0, r.lastIndexOf("/")) : ""
            const a = carpeta(hasta)
            ventana.avisar((a === carpeta(desde) ? "Ahora se llama «" + ventana.corto(hasta) + "»"
                                                 : "Movido a «" + (a === "" ? "la raíz de la bóveda" : ventana.corto(a)) + "»")
                           + (fallos === "" ? "" : ". No se han podido cambiar los enlaces de: " + fallos), ventana.deshacerMudanza)
        }
        function onCambiosHechos(texto, sePuedeDeshacer, conFallos) { ventana.mostrarAviso(texto, sePuedeDeshacer ? () => ventana.fallo(ventana.boveda.deshacerCambios()) : null, conFallos, "") }
        function onSinAbrir(porque) { ventana.fallo(porque) }
        function onDeshecha(ruta) { ventana.avisar("«" + ventana.corto(ruta) + "» vuelve a estar como antes") }
    }
    Connections {
        target: ventana.sesion
        function onAparte(titulo) { ventana.fallo("«" + titulo + "» no se ha podido guardar: sigue abierta en su pestaña.") }
        function onCambioActual() {
            if (!panel.arbol.activeFocus)
                ventana.enfocar()
            if (ventana.nota.lineaEnorme && !ventana.avisadas.includes(ventana.nota.ruta)) {
                ventana.avisadas.push(ventana.nota.ruta)
                ventana.avisar("Tiene una línea larguísima: escribir dentro de ella irá lento.")
            }
        }
    }
    // ---------- Archivos de fuera de la bóveda ----------

    function abrirExterna(ruta: string) {
        if (!hayBoveda)
            boveda.abrirSinBoveda()
        eligiendo = false
        cajon.close()
        const e = boveda.abrirExterna(ruta)
        if (boveda.trayendo())
            avisar("Abriendo «" + externos.titulo(ruta) + "»…")
        else
            externaAbierta(e)
    }
    function externaAbierta(error: string) {
        fallo(error)
        if (error === "") {
            enfocar()
            if (nota.conflicto)
                decidir()
        }
    }
    // Lo pide otra copia del programa, que no llega a abrirse.
    function abrirDeFuera(ruta, esCarpeta) {
        if (esCarpeta)
            irABoveda(ruta)
        else
            abrirExterna(ruta)
    }
    // Compartido desde otra app. Una dirección sola con su título es un enlace.
    function textoRecibido(titulo: string, texto: string) {
        const t = texto.trim()
        notaSuelta(titulo !== "" && /^https?:\/\/\S+$/.test(t) ? "[" + titulo.replace(/[\[\]\n]/g, " ").trim() + "](" + t.replace(/\(/g, "%28").replace(/\)/g, "%29") + ")\n" : texto)
    }
    function pedirArchivo() {
        cajon.close()
        if (!externos.android) {
            selector.pedirArchivo("Abrir un archivo")
            return
        }
        const con = externos.hayDocfiles() ? prefs.valor("selector", 0) : 1
        if (con === 0)
            ventana.dlg(cSelector).open()
        else
            externos.elegirArchivo(con)
    }
    function pedirBoveda() {
        paraDatos = false
        cajon.close()
        if (!externos.android)
            eligiendo = true
        else if (externos.tienePermiso())
            externos.elegirCarpeta()
        else
            ventana.dlg(cPermisoArchivos).open()
    }
    function nombreDeCarpeta(ruta: string): string { return ruta.replace(/\/+$/, "").split("/").pop() || ruta }
    function irABoveda(ruta: string) {
        if (ruta !== boveda.ruta)
            dejarYLuego([], () => boveda.abrir(ruta))
    }
    property string guardandoComo: "" // la nota que se está guardando en otro sitio
    property string guardandoTexto: ""
    function guardarComo() {
        if (tema.tactil)
            Qt.inputMethod.commit()
        exportando = null
        guardandoComo = nota.ruta
        guardandoTexto = nota.texto()
        let nombre = nota.nombre
        if (boveda.esSuelta(nota.ruta) || /^Sin título( \d+)?\.md$/.test(nombre))
            nombre = (boveda.nombreSugerido(guardandoTexto) || "Sin título") + ".md"
        if (externos.android)
            externos.guardarComo(nombre, guardandoTexto)
        else
            selector.pedirDestino("Guardar como", nombre, nota.externa ? (boveda.esSuelta(nota.ruta) ? "" : nota.ruta.slice(0, nota.ruta.lastIndexOf("/"))) : boveda.ruta)
    }
    // ---------- Exportar ----------
    property var exportando: null // lo elegido en el cuadro, mientras se dice dónde
    function pedirExportar(ruta: string) {
        if (tema.tactil)
            Qt.inputMethod.commit()
        const esta = ventana.abierta && nota.ruta === ruta
        dlg(cExportar).pedir(ruta, esta ? nota.texto() : boveda.textoDeNota(ruta), corto(esta && (nota.externa || boveda.esSuelta(ruta)) ? externos.titulo(ruta) : ruta), false)
    }
    function pedirExportarCarpeta(ruta: string) { dlg(cExportar).pedir(ruta, "", ruta === "" ? nombreDeCarpeta(boveda.ruta) : ruta.slice(ruta.lastIndexOf("/") + 1), true) }
    function exportar(datos: var, compartir: bool) {
        exportando = datos
        exportando.compartir = compartir
        const nombre = exportador.nombre(datos.titulo, datos.formato)
        if (externos.android) {
            exportando.nombre = nombre
            avisar("Exportando…")
            exportador.exportar(datos, exportador.provisional(nombre))
            return
        }
        const suya = datos.ruta.startsWith("/") || /^[A-Za-z]:/.test(datos.ruta) ? datos.ruta.slice(0, datos.ruta.lastIndexOf("/")) : boveda.ruta
        selector.pedirDestino("Exportar", nombre, prefs.valor("exportar-carpeta", "") || (boveda.esEjemplo ? "" : suya))
    }
    function exportarEn(archivo: string) {
        const d = exportando
        if (!archivo.toLowerCase().endsWith("." + d.formato))
            archivo += "." + d.formato
        prefs.poner("exportar-carpeta", archivo.slice(0, archivo.lastIndexOf("/")))
        avisar("Exportando…")
        exportador.exportar(d, archivo)
    }
    Connections {
        target: progreso
        function onFallo(error) { ventana.fallo(error) }
    }
    Connections {
        target: exportador
        function onHecho(destino, error) {
            const d = ventana.exportando
            ventana.exportando = null
            if (error !== "")
                ventana.fallo("No se ha podido exportar: " + error)
            else if (!ventana.externos.android)
                ventana.mostrarAviso("Exportado: «" + destino.slice(destino.lastIndexOf("/") + 1) + "»", () => ventana.abrirFuera(destino), false, "Abrir")
            else if (d && d.compartir)
                ventana.externos.compartirArchivo(destino)
            else
                ventana.externos.guardarArchivo(destino, d ? d.nombre : destino.slice(destino.lastIndexOf("/") + 1))
        }
    }
    function destinoElegido(archivo: string) {
        if (exportando)
            exportarEn(archivo)
        else
            guardarEn(archivo)
    }
    function guardarEn(archivo: string) {
        if (!/\.[^/.]+$/.test(archivo))
            archivo += ".md"
        const e = boveda.escribirEn(archivo, guardandoTexto)
        if (e !== "")
            fallo("No se ha podido guardar: " + e)
        else
            guardadaEn(archivo)
    }
    // Lo escrito ya está en el archivo nuevo.
    function guardadaEn(ruta: string) {
        const s = sesion, de = guardandoComo
        guardandoComo = guardandoTexto = ""
        const seSigue = boveda.esSuelta(de) || de.startsWith("content:")
        if (boveda.esSuelta(de)) {
            boveda.quitarSuelta(de)
        } else if (seSigue && de !== ruta) {
            s.irA(de)
            if (nota.ruta === de) {
                nota.descartar()
                s.cerrar(s.activa)
            }
        }
        const nombre = externos.titulo(ruta)
        if (seSigue || de === ruta) {
            abrirExterna(ruta)
            avisar("Guardado como «" + nombre + "»")
        } else { // una nota de la bóveda sigue siendo la que era
            mostrarAviso("Guardado como «" + nombre + "»", () => abrirExterna(ruta), false, "Abrir")
        }
    }
    function guardar() {
        if (boveda.esSuelta(nota.ruta))
            guardarComo()
        else if (!nota.guardar())
            decidir()
    }
    function notaSuelta(texto) {
        if (!hayBoveda)
            boveda.abrirSinBoveda()
        eligiendo = false
        const r = boveda.nuevaSuelta(texto || "")
        fallo(r.error || "")
        if (r.error)
            return
        if (r.ruta)
            abrirExterna(r.ruta)
        Qt.callLater(() => { // se pide para escribir: el teclado del móvil sale ya
            if (!vista)
                return
            vista.enfocar()
            if (tema.tactil && !texto)
                Qt.inputMethod.show()
        })
    }
    function compartir() { dlg(cCompartir).popup(Math.max(8, width / 2 - 110), height / 4) }
    Connections {
        target: ventana.externos
        function onAbierta(ruta) {
            if (ventana.boveda.claseDe(ruta) !== "audio") {
                ventana.abrirExterna(ruta)
                return
            }
            if (!ventana.hayBoveda)
                ventana.boveda.abrirSinBoveda()
            ventana.eligiendo = false
            ventana.abrirArchivo(ruta)
        }
        function onFallo(texto) { ventana.fallo(texto) }
        function onPermiso(vale) { if (vale) ventana.externos.elegirCarpeta(); else ventana.fallo("Sin ese permiso no se puede tener la bóveda en una carpeta. Los archivos sueltos sí se pueden abrir.") }
        function onCarpeta(ruta) { ventana.carpetaElegida(ruta) }
        function onGuardada(ruta) { ventana.guardadaEn(ruta) }
        function onTexto(titulo, texto) { ventana.textoRecibido(titulo, texto) }
        function onEsperando(aviso) { ventana.avisar(aviso) }
        function onAdjuntos(rutas) { ventana.adjuntarElegidos(rutas) }
        function onExportada(nombre) { ventana.avisar("Exportado: «" + nombre + "»") }
    }
    Connections {
        target: ventana.selector
        function onElegidoArchivo(archivo) { ventana.abrirExterna(ventana.rutaDeUrl(archivo)) }
        function onElegida(carpeta) { ventana.carpetaElegida(ventana.rutaDeUrl(carpeta)) }
        function onElegidos(archivos) { ventana.adjuntarElegidos(archivos.map(a => ventana.rutaDeUrl(a))) }
        function onElegidasNotas(archivo) { ventana.adjuntarElegidos([ventana.rutaDeUrl(archivo)]) }
        function onElegidoDestino(archivo) { ventana.destinoElegido(ventana.rutaDeUrl(archivo)) }
        function onSinPortal(que, nombre, carpeta) { if (que === "carpeta") selectorQt.mostrar(); else archivoQt.mostrar(que, nombre, carpeta) }
    }

    Comandos {
        id: comandos
        teclas: ventana.teclas
        lista: {
            const b = ventana.boveda, s = ventana.sesion
            const hay = () => ventana.hayBoveda, abierta = () => ventana.abierta
            const escribe = () => ventana.hayBoveda && b.escribible
            const ay = () => ventana.vista && !ventana.leyendo ? ventana.vista.ayudas : null
            const escribiendo = () => ventana.abierta && ay() !== null
            const prosa = () => ventana.abierta && !ventana.nota.soloLectura && ay() !== null && ay().prosa
            const pliega = () => ventana.abierta && ay() !== null && ay().prosa && ay().puedePlegar
            const conSeccion = () => ventana.abierta && ventana.vista !== null && ventana.vista.ayudas.prosa
            const escribible = () => escribiendo() && !ventana.nota.soloLectura
            const tx = (id, nombre, orden) => ({ id: id, nombre: "Texto: " + nombre, atajo: "", cuando: escribible, hacer: () => { ventana.editor.forceActiveFocus(); const e = ay().transformar(orden); if (e !== "") ventana.avisar(e); ventana.vista.centrar() } })
            const enTabla = () => prosa() && ay().enTabla
            const deTabla = (id, nombre, orden, atajo) => ({ id: id, nombre: "Tabla: " + nombre, atajo: atajo || "", cuando: enTabla, hacer: () => ay().enTablaHacer(orden) })
            const f = (id, nombre, orden, atajo) => ({ id: id, nombre: nombre, atajo: atajo || "", cuando: prosa, hacer: () => { ventana.editor.forceActiveFocus(); ay().formato(orden) } })
            const editable = () => escribe() && ventana.abierta && !ventana.nota.soloLectura && !ventana.nota.externa
            return [
                { id: "abrir-rapido", nombre: "Abrir una nota", atajo: "Ctrl+O", cuando: hay, hacer: () => ventana.dlg(cRapida).open() },
                { id: "abrir-archivo", nombre: "Abrir un archivo de fuera de la bóveda", atajo: "Ctrl+Shift+O", hacer: () => ventana.pedirArchivo() },
                { id: "paleta", nombre: "Todas las órdenes y los ajustes", atajo: "Ctrl+K", otro: "Ctrl+P", hacer: () => ventana.dlg(cPaleta).open() },
                { id: "audio-alternar", nombre: "Audio: reproducir o pausar", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.alternar() },
                { id: "audio-atras", nombre: "Audio: saltar atrás", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.saltar(-ventana.reproductor.atras) },
                { id: "audio-adelante", nombre: "Audio: saltar adelante", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.saltar(ventana.reproductor.adelante) },
                { id: "audio-mas-rapido", nombre: "Audio: más rápido", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.cambiarVelocidad(1) },
                { id: "audio-mas-lento", nombre: "Audio: más lento", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.cambiarVelocidad(-1) },
                { id: "audio-siguiente", nombre: "Audio: siguiente de la carpeta", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.siguiente() },
                { id: "audio-anterior", nombre: "Audio: anterior", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.anterior() },
                { id: "audio-foco", nombre: "Audio: ir al reproductor (teclado)", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.forceActiveFocus() },
                { id: "audio-anotar", nombre: "Audio: anotar este momento", atajo: "Ctrl+Alt+G", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.anotar() },
                { id: "audio-notas", nombre: "Audio: ver sus anotaciones", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.verNotas() },
                { id: "anotar", nombre: "Anotar lo seleccionado (o la línea, o la página)", atajo: "Ctrl+Alt+U", cuando: () => !!ventana.vista && (ventana.vista.anotable || !!ventana.vista.visor), hacer: () => ventana.vista.anotar(0) },
                { id: "importar-notas", nombre: "Importar notas de otro archivo (DOCStudy, DOCPDF, DOCListen)", cuando: () => derecha.deLaPestana !== "", hacer: () => ventana.pedirImportar(derecha.deLaPestana) },
                { id: "pdf-notas", nombre: "Ver las anotaciones de este documento", cuando: () => ventana.abierta, hacer: () => ventana.verAnotacionesDe(ventana.nota.archivo) },
                { id: "audio-cerrar", nombre: "Audio: cerrar el reproductor", cuando: () => !!ventana.reproductor, hacer: () => ventana.reproductor.cerrar() },
                { id: "buscar-en-nota", nombre: "Buscar en la nota", atajo: "Ctrl+F", cuando: abierta, hacer: () => ventana.buscarEnNota(false) },
                { id: "reemplazar-en-nota", nombre: "Buscar y reemplazar en la nota", atajo: "Ctrl+H", cuando: () => ventana.abierta && !ventana.nota.soloLectura, hacer: () => ventana.buscarEnNota(true) },
                { id: "buscar-siguiente", nombre: "Buscar el siguiente", atajo: "F3", cuando: abierta, hacer: () => ventana.buscarOtro(1) },
                { id: "buscar-anterior", nombre: "Buscar el anterior", atajo: "Shift+F3", cuando: abierta, hacer: () => ventana.buscarOtro(-1) },
                { id: "reemplazar-global", nombre: "Buscar y reemplazar en todas las notas", atajo: "Ctrl+Shift+H", cuando: hay, hacer: () => ventana.reemplazarEnTodas() },
                { id: "deshacer-reemplazo", nombre: "Deshacer el último cambio en varias notas", cuando: () => escribe() && b.puedeDeshacerCambios, hacer: () => ventana.fallo(b.deshacerCambios()) },
                { id: "renombrar-etiqueta", nombre: "Renombrar una etiqueta en todas las notas", cuando: escribe, hacer: () => ventana.verDerecha(2) },
                { id: "letra-mayor", nombre: "Letra más grande", atajo: "Ctrl++", hacer: () => ventana.cambiarLetra(1) },
                { id: "letra-menor", nombre: "Letra más pequeña", atajo: "Ctrl+-", hacer: () => ventana.cambiarLetra(-1) },
                { id: "letra-normal", nombre: "Letra de tamaño normal", atajo: "Ctrl+0", hacer: () => ventana.cambiarLetra(0) },
                { id: "buscar-global", nombre: "Buscar en todo: notas, agenda y procesos", atajo: "Ctrl+Shift+F", cuando: hay, hacer: () => ventana.buscar() },
                { id: "mostrar-archivos", nombre: "Ir al árbol de notas", atajo: "Ctrl+Shift+E", cuando: hay, hacer: () => { ventana.panelVisto = true; if (!ventana.conPanel) cajon.open(); panel.irANotas() } },
                { id: "explorador", nombre: "Mostrar u ocultar el panel izquierdo", atajo: "Ctrl+Alt+B", cuando: hay, hacer: () => ventana.alternarIzquierda() },
                { id: "panel-derecho", nombre: "Mostrar u ocultar el panel derecho", atajo: "Ctrl+Alt+R", cuando: hay, hacer: () => ventana.alternarDerecha() },
                { id: "ver-enlaces", nombre: "Ver los enlaces de la nota", cuando: abierta, hacer: () => ventana.verDerecha(0) },
                { id: "ver-esquema", nombre: "Ver el esquema de la nota", cuando: abierta, hacer: () => ventana.verDerecha(1) },
                { id: "ver-etiquetas", nombre: "Ver las etiquetas", cuando: hay, hacer: () => ventana.verDerecha(2) },
                { id: "plegar-arbol", nombre: "Plegar todas las carpetas del árbol", cuando: hay, hacer: () => b.arbol.plegarTodo() },
                { id: "nueva-nota", nombre: "Nueva nota", atajo: "Ctrl+N", cuando: escribe, hacer: () => ventana.dlg(cNueva).pedir("", false) },
                { id: "nueva-carpeta", nombre: "Nueva carpeta", cuando: escribe, hacer: () => ventana.dlg(cNueva).pedir("", true) },
                { id: "guardar", nombre: "Guardar", atajo: "Ctrl+S", cuando: abierta, hacer: () => ventana.guardar() },
                { id: "exportar", nombre: "Exportar la nota (PDF, Word, EPUB, HTML)", cuando: () => ventana.abierta && !ventana.nota.pdf && !exportador.ocupado, hacer: () => ventana.pedirExportar(ventana.nota.ruta) },
                { id: "exportar-carpeta", nombre: "Exportar a un libro (EPUB) la carpeta de esta nota", cuando: () => hay() && ventana.abierta && !ventana.nota.externa && !exportador.ocupado, hacer: () => { const r = ventana.nota.ruta; ventana.pedirExportarCarpeta(r.includes("/") ? r.slice(0, r.lastIndexOf("/")) : "") } },
                { id: "guardar-como", nombre: "Guardar como (en otro sitio)", atajo: "Ctrl+Shift+S", cuando: abierta, hacer: () => ventana.guardarComo() },
                { id: "nota-suelta", nombre: "Nota suelta nueva (borrador)", atajo: "Ctrl+Alt+N", hacer: () => ventana.notaSuelta() },
                { id: "notas-sueltas", nombre: "Notas sueltas guardadas en el programa", hacer: () => ventana.dlg(cSueltas).open() },
                { id: "agenda", nombre: "Agenda: abrirla, o cambiar entre agenda y texto", atajo: "Ctrl+Alt+A", cuando: hay, hacer: () => ventana.verAgenda() },
                { id: "agenda-lista", nombre: "Agenda: lista por días", cuando: hay, hacer: () => ventana.enAgenda(a => a.ver("lista")) },
                { id: "agenda-semana", nombre: "Agenda: semana", cuando: hay, hacer: () => ventana.enAgenda(a => a.ver("semana")) },
                { id: "agenda-mes", nombre: "Agenda: mes", cuando: hay, hacer: () => ventana.enAgenda(a => a.ver("mes")) },
                { id: "agenda-ano", nombre: "Agenda: año", cuando: hay, hacer: () => ventana.enAgenda(a => a.ver("ano")) },
                { id: "agenda-tablero", nombre: "Agenda: tablero", cuando: hay, hacer: () => ventana.enAgenda(a => a.ver("tablero")) },
                { id: "agenda-categorias", nombre: "Agenda: categorías", cuando: hay, hacer: () => ventana.enAgenda(a => a.abrirCategorias("")) },
                { id: "procesos", nombre: "Procesos: abrirlos, o cambiar entre procesos y texto", atajo: "Ctrl+Alt+P", cuando: hay, hacer: () => ventana.verProcesos() },
                { id: "procesos-anadir", nombre: "Procesos: añadir un centro o una actividad", cuando: hay, hacer: () => ventana.enProcesos(p => p.anadir()) },
                { id: "procesos-ponente", nombre: "Procesos: añadir un ponente a la actividad", cuando: hay, hacer: () => ventana.enProcesos(p => p.ponente(-1)) },
                { id: "procesos-organizar", nombre: "Procesos: organizar las columnas y los pasos", cuando: hay, hacer: () => ventana.enProcesos(p => p.organizar("col", -1)) },
                { id: "procesos-reiniciar", nombre: "Procesos: reiniciar el año", cuando: hay, hacer: () => ventana.enProcesos(p => p.reiniciar()) },
                { id: "procesos-ajustes", nombre: "Procesos: ajustes, bloques plegados y desplegados", cuando: hay, hacer: () => ventana.enProcesos(p => p.ajustes()) },
                { id: "tarjetas", nombre: "Tarjetas: abrir un mazo", cuando: hay, hacer: () => ventana.dlg(cMazos).open() },
                { id: "tarjetas-estudiar", nombre: "Tarjetas: estudiar", cuando: () => ventana.abierta, hacer: () => ventana.enTarjetas(t => t.estudiar(false)) },
                { id: "tarjetas-test", nombre: "Tarjetas: hacer un test", cuando: () => ventana.abierta, hacer: () => ventana.enTarjetas(t => t.prepararTest()) },
                { id: "tarjetas-editar", nombre: "Tarjetas: editarlas", cuando: () => ventana.abierta, hacer: () => ventana.enTarjetas(t => t.editar("")) },
                { id: "agenda-anadir", nombre: "Agenda: añadir una tarea o un evento", atajo: "Ctrl+Alt+Q", cuando: hay, hacer: () => ventana.enAgenda(a => a.anadir("")) },
                { id: "adjuntar", nombre: "Adjuntar archivos a la nota", atajo: "Ctrl+Alt+F", cuando: () => prosa() && !ventana.nota.externa, hacer: () => ventana.pedirAdjuntos() },
                { id: "copiar-enlace", nombre: "Copiar el enlace a esta nota", cuando: () => ventana.abierta && !ventana.nota.externa, hacer: () => ventana.copiarEnlace(ventana.nota.ruta) },
                { id: "abrir-fuera", nombre: "Abrir la nota con otro programa", cuando: () => ventana.abierta && !ventana.nota.direccion && !b.esEjemplo, hacer: () => ventana.abrirFuera(ventana.nota.externa ? ventana.nota.ruta : b.ruta + "/" + ventana.nota.ruta) },
                { id: "compartir", nombre: "Compartir la nota con otra app", cuando: () => ventana.abierta && ventana.externos.android, hacer: () => ventana.compartir() },
                { id: "ver-adjuntos", nombre: "Mostrar u ocultar los adjuntos en el árbol", cuando: hay, hacer: () => ventana.ponerAdjuntos(!b.arbol.verAdjuntos) },
                { id: "renombrar", nombre: "Renombrar la nota", atajo: "F2", cuando: editable, hacer: () => ventana.dlg(cRenombrar).pedir(ventana.nota.ruta, false) },
                { id: "mover-a", nombre: "Mover la nota a otra carpeta", cuando: editable, hacer: () => ventana.dlg(cMoverA).pedir(ventana.nota.ruta) },
                { id: "deshacer-mudanza", nombre: "Deshacer el último cambio de nombre o de carpeta", cuando: () => escribe() && b.puedeDeshacer, hacer: () => ventana.deshacerMudanza() },
                { id: "leer", nombre: "Editar, las dos cosas o leer", atajo: "Ctrl+E", cuando: () => ventana.abierta && ventana.vista !== null && (ventana.vista.ayudas.prosa || ventana.vista.tienePropia), hacer: () => ventana.otroModo() },
                { id: "editar-y-leer", nombre: "Editar y leer a la vez", cuando: () => ventana.ancha && ventana.abierta && ventana.vista !== null && ventana.vista.ayudas.prosa, hacer: () => ventana.ponerModo(ventana.modoVisto === 1 ? 0 : 1) },
                { id: "ajuste-linea", nombre: "Partir o no las líneas largas", atajo: "Alt+Z", hacer: () => ventana.ponerAjuste(!ventana.ajustar) },
                { id: "numeros-linea", nombre: "Mostrar u ocultar los números de línea", hacer: () => ventana.ponerNumeros(!ventana.numerar) },
                f("negrita", "Negrita", "negrita", "Ctrl+B"),
                f("cursiva", "Cursiva", "cursiva", "Ctrl+I"),
                f("tachado", "Tachado", "tachado"),
                f("resaltar", "Resaltado (==texto==)", "resaltar", "Ctrl+Alt+J"),
                f("codigo", "Código en línea", "codigo"),
                f("encabezado-1", "Encabezado 1", "titulo1"),
                f("encabezado-2", "Encabezado 2", "titulo2"),
                f("encabezado-3", "Encabezado 3", "titulo3"),
                f("casilla", "Poner o marcar una casilla", "casilla", "Ctrl+L"),
                f("lista-vinetas", "Lista con viñetas", "vinetas"),
                f("lista-numerada", "Lista numerada", "numerada"),
                f("cita", "Cita", "cita"),
                f("insertar-llamada", "Insertar una llamada (elegir tipo)", "llamada", "Ctrl+Alt+K"),
                f("insertar-enlace", "Insertar un enlace", "enlace", "Alt+K"),
                f("insertar-wikilink", "Enlazar una nota [[ ]]", "wikilink"),
                f("insertar-etiqueta", "Insertar una etiqueta (#)", "etiqueta"),
                f("insertar-arroba", "Insertar una persona o una fecha (@)", "arroba"),
                { id: "insertar-contador", nombre: "Insertar un contador de caracteres", atajo: "Ctrl+Alt+I", cuando: escribiendo, hacer: () => ventana.dlg(cContador).open() },
                f("menu-barra", "Insertar un bloque o un snippet (/)", "barra"),
                { id: "sugerir", nombre: "Mostrar qué se puede poner aquí", atajo: "Ctrl+Space", cuando: prosa, hacer: () => ay().mirarSugerencias(true) },
                f("seleccionar-linea", "Seleccionar el párrafo o la línea entera", "seleccionar-linea", "Alt+L"),
                { id: "seleccionar-arriba", nombre: "Seleccionar hasta el principio del párrafo", atajo: "Ctrl+Shift+Up", cuando: escribiendo, hacer: () => ay().seleccionarParrafo(false) },
                { id: "seleccionar-abajo", nombre: "Seleccionar hasta el final del párrafo", atajo: "Ctrl+Shift+Down", cuando: escribiendo, hacer: () => ay().seleccionarParrafo(true) },
                f("duplicar-linea", "Duplicar la línea", "duplicar-linea", "Alt+Shift+Down"),
                f("borrar-linea", "Borrar la línea", "borrar-linea", "Ctrl+Shift+K"),
                f("a-mayusculas", "Texto a MAYÚSCULAS", "mayusculas"),
                f("a-minusculas", "Texto a minúsculas", "minusculas"),
                f("a-oracion", "Texto a Tipo oración", "oracion"),
                f("a-camel", "Texto a camelCase", "camel"),
                { id: "deshacer", nombre: "Deshacer", cuando: escribible, hacer: () => ay().deshacer(false) },
                { id: "rehacer", nombre: "Rehacer", cuando: escribible, hacer: () => ay().deshacer(true) },
                { id: "cursor-izq", nombre: "Cursor a la izquierda", cuando: escribiendo, hacer: () => ay().moverCursor(-1) },
                { id: "cursor-der", nombre: "Cursor a la derecha", cuando: escribiendo, hacer: () => ay().moverCursor(1) },
                { id: "ocultar-teclado", nombre: "Ocultar el teclado de la pantalla", cuando: () => tema.tactil, hacer: () => Qt.inputMethod.hide() },
                { id: "ver-snippets", nombre: "Ver los snippets", cuando: hay, hacer: () => ventana.verDerecha(3) },
                { id: "ver-personas", nombre: "Ver las personas", cuando: hay, hacer: () => ventana.verDerecha(4) },
                { id: "ver-anotaciones", nombre: "Ver las anotaciones en el panel", cuando: hay, hacer: () => ventana.verDerecha(5) },
                { id: "nuevo-snippet", nombre: "Nuevo snippet (con el texto seleccionado)", cuando: hay, hacer: () => ventana.dlg(cFicha).pedir(0, -1) },
                { id: "nueva-persona", nombre: "Nueva persona", cuando: hay, hacer: () => ventana.dlg(cFicha).pedir(1, -1) },
                { id: "datos-carpeta", nombre: "Datos: elegir la carpeta de snippets, etiquetas y personas", hacer: () => ventana.dlg(cDatos).open() },
                { id: "datos-etiquetas", nombre: "Datos: abrir la lista base de etiquetas", cuando: hay, hacer: () => ventana.fallo(b.abrirDatos("etiquetas.md")) },
                { id: "barra-botones", nombre: "Barra de botones: elegir cuáles y cuándo", hacer: () => ventana.dlg(cBarra).open() },
                { id: "emojis", nombre: "Insertar un emoji o un símbolo", atajo: "Ctrl+Alt+.", cuando: escribible, hacer: () => ventana.abrirEmojis() },
                { id: "cursor-arriba", nombre: "Otro cursor en la línea de arriba", atajo: "Ctrl+Alt+Up", cuando: escribible, hacer: () => ventana.conCursores(() => ay().anadirCursor(-1)) },
                { id: "cursor-abajo", nombre: "Otro cursor en la línea de abajo", atajo: "Ctrl+Alt+Down", cuando: escribible, hacer: () => ventana.conCursores(() => ay().anadirCursor(1)) },
                { id: "seleccionar-siguiente", nombre: "Elegir también la siguiente aparición", atajo: "Ctrl+D", cuando: escribiendo, hacer: () => ventana.conCursores(() => ay().siguienteAparicion()) },
                { id: "seleccionar-todas", nombre: "Elegir todas las apariciones", atajo: "Ctrl+Shift+L", cuando: escribiendo, hacer: () => ventana.conCursores(() => ay().todasLasApariciones()) },
                tx("texto-unir-lineas", "unir líneas (todo en una)", "unir"),
                tx("texto-unir-parrafos", "unir párrafos (cada uno en una línea)", "unir-parrafos"),
                tx("texto-ordenar-az", "ordenar líneas A→Z", "az"),
                tx("texto-ordenar-za", "ordenar líneas Z→A", "za"),
                tx("texto-ordenar-fecha", "ordenar líneas por fecha, las antiguas primero", "fecha"),
                tx("texto-ordenar-fecha-desc", "ordenar líneas por fecha, las recientes primero", "fecha-desc"),
                tx("texto-quitar-vacias", "quitar las líneas en blanco", "vacias"),
                tx("texto-comillas-es", "comillas españolas «»", "comillas"),
                tx("texto-comillas-rectas", "comillas rectas \"\"", "rectas"),
                { id: "texto-limpiar-pdf", nombre: "Texto: limpiar lo copiado de un PDF", cuando: escribible, hacer: () => ventana.limpiarPdf() },
                { id: "seleccionar-seccion", nombre: "Apartado: elegirlo entero", atajo: "Ctrl+Alt+S", cuando: conSeccion, hacer: () => ventana.conSeccion(-1, "elegir") },
                { id: "copiar-seccion", nombre: "Apartado: copiarlo", atajo: "Ctrl+Alt+C", cuando: conSeccion, hacer: () => ventana.conSeccion(-1, "copiar") },
                { id: "cortar-seccion", nombre: "Apartado: cortarlo", atajo: "Ctrl+Alt+X", cuando: conSeccion, hacer: () => ventana.conSeccion(-1, "cortar") },
                { id: "mover-seccion", nombre: "Apartado: moverlo a otra nota", cuando: conSeccion, hacer: () => ventana.conSeccion(-1, "mover") },
                { id: "copiar-seccion-a", nombre: "Apartado: copiarlo a otra nota", cuando: conSeccion, hacer: () => ventana.conSeccion(-1, "enviar") },
                { id: "copiar-a-notas", nombre: "Copiar lo elegido a otras notas", cuando: () => escribiendo() && ventana.boveda.escribible, hacer: () => ventana.enviar(false) },
                { id: "mover-a-notas", nombre: "Mover lo elegido a otras notas", cuando: () => escribible() && ventana.boveda.escribible, hacer: () => ventana.enviar(true) },
                { id: "comparar-con-nota", nombre: "Comparar con otra nota", cuando: abierta, hacer: () => ventana.dlg(cComparar).pedir() },
                { id: "comparar-portapapeles", nombre: "Comparar con el portapapeles", cuando: abierta, hacer: () => ventana.dlg(cComparar).conPortapapeles() },
                { id: "insertar-tabla", nombre: "Insertar una tabla", cuando: prosa, hacer: () => { ay().insertarTabla(); ventana.enfocar() } },
                { id: "alinear-tabla", nombre: "Alinear las columnas de la tabla", atajo: "Ctrl+Alt+T", cuando: prosa, hacer: () => { if (!ay().enTablaHacer("align")) ventana.avisar("Pon el cursor dentro de una tabla.") } },
                deTabla("tabla-fila-arriba", "Insertar fila arriba", "rowAbove", "Ctrl+Shift+Return"),
                deTabla("tabla-fila-abajo", "Insertar fila abajo", "rowBelow", "Ctrl+Return"),
                deTabla("tabla-col-izq", "Insertar columna a la izquierda", "colLeft"),
                deTabla("tabla-col-der", "Insertar columna a la derecha", "colRight"),
                deTabla("tabla-duplicar-fila", "Duplicar fila", "duplicateRow"),
                deTabla("tabla-borrar-fila", "Eliminar fila", "deleteRow"),
                deTabla("tabla-borrar-col", "Eliminar columna", "deleteCol"),
                deTabla("tabla-ordenar", "Ordenar por esta columna", "sortToggle"),
                { id: "tabla-filtrar", nombre: "Tabla: Filtrar filas", cuando: () => enTabla() && ay().puedePlegar, hacer: () => ventana.vista.barra.abrirFiltro() },
                deTabla("tabla-mover-fila-arriba", "Mover fila arriba", "moveRowUp"),
                deTabla("tabla-mover-fila-abajo", "Mover fila abajo", "moveRowDown"),
                deTabla("tabla-mover-col-izq", "Mover columna a la izquierda", "moveColLeft", "Alt+Shift+Left"),
                deTabla("tabla-mover-col-der", "Mover columna a la derecha", "moveColRight", "Alt+Shift+Right"),
                deTabla("tabla-ordenar-asc", "Ordenar A→Z", "sortAsc"),
                deTabla("tabla-ordenar-desc", "Ordenar Z→A", "sortDesc"),
                deTabla("tabla-transponer", "Transponer (filas ↔ columnas)", "transpose"),
                deTabla("tabla-alinear-izq", "Alinear columna a la izquierda", "alignLeft"),
                deTabla("tabla-alinear-centro", "Centrar columna", "alignCenter"),
                deTabla("tabla-alinear-der", "Alinear columna a la derecha", "alignRight"),
                deTabla("tabla-alinear-quitar", "Quitar alineación de la columna", "alignNone"),
                { id: "tabla-copiar-excel", nombre: "Tabla: Copiar para Excel", cuando: () => ventana.abierta && ay() !== null && ay().tablaElegida(), hacer: () => { if (ay().copiarTabla()) ventana.avisar("Copiado: ya se puede pegar en Excel.") } },
                { id: "csv-a-tabla", nombre: "Tabla: Convertir el CSV seleccionado en tabla", cuando: () => prosa() && ventana.editor.selectedText !== "", hacer: () => { if (!ay().csvEnTabla()) ventana.fallo("Eso no parece CSV: hacen falta dos o más líneas con el mismo número de separadores.") } },
                { id: "pegar-plano", nombre: "Pegar sin convertir en tabla", atajo: "Ctrl+Shift+V", cuando: escribible, hacer: () => ay().pegar(true) },
                { id: "mover-linea-arriba", nombre: "Mover la línea o el elemento de lista arriba", atajo: "Alt+Up", cuando: prosa, hacer: () => ay().moverLineas(-1) },
                { id: "mover-linea-abajo", nombre: "Mover la línea o el elemento de lista abajo", atajo: "Alt+Down", cuando: prosa, hacer: () => ay().moverLineas(1) },
                { id: "sangrar", nombre: "Sangrar", cuando: prosa, hacer: () => ay().sangrar(true) },
                { id: "desangrar", nombre: "Quitar sangría", cuando: prosa, hacer: () => ay().sangrar(false) },
                { id: "plegar", nombre: "Plegar o desplegar el bloque actual", atajo: "Ctrl+Alt+[", cuando: pliega, hacer: () => ay().plegar(-1) },
                { id: "plegar-todo", nombre: "Plegar todos los títulos y listas", cuando: pliega, hacer: () => ay().plegarTodo(true) },
                { id: "desplegar-todo", nombre: "Desplegar todo", cuando: pliega, hacer: () => ay().plegarTodo(false) },
                { id: "flechas-plegado", nombre: "Mostrar u ocultar las flechas de plegar", hacer: () => escritura.poner("flechas", !escritura.flechas) },
                { id: "guias-lista", nombre: "Mostrar u ocultar las guías de las listas", hacer: () => escritura.poner("guias", !escritura.guias) },
                { id: "nivel-encabezado", nombre: "Cambiar el nivel de los títulos: no, a la izquierda, al final", hacer: () => escritura.poner("nivel", ({ no: "izquierda", izquierda: "final", final: "no" })[escritura.nivel]) },
                { id: "eliminar", nombre: "Borrar la nota", cuando: () => escribe() && ventana.abierta && !ventana.nota.externa, hacer: () => ventana.dlg(cBorrar).pedir(ventana.nota.ruta) },
                { id: "historial-nota", nombre: "Versiones anteriores de la nota", cuando: () => ventana.abierta && !b.esEjemplo, hacer: () => ventana.dlg(cVersiones).open() },
                { id: "notas-borradas", nombre: "Recuperar una nota borrada", cuando: () => ventana.hayBoveda && !b.esEjemplo, hacer: () => ventana.dlg(cBorradas).open() },
                { id: "abrir-enlace", nombre: "Abrir el enlace que hay bajo el cursor", atajo: "Alt+Return", cuando: escribiendo, hacer: () => ventana.seguirEnlace(ventana.editor.cursorPosition, false) },
                { id: "cerrar-pestana", nombre: "Cerrar la pestaña", atajo: "Ctrl+W", cuando: () => s.cuantas > 0, hacer: () => ventana.cerrarPestanas([s.activa]) },
                { id: "reabrir-pestana", nombre: "Reabrir la última pestaña cerrada", atajo: "Ctrl+Shift+T", cuando: () => s.puedeReabrir, hacer: () => s.reabrir() },
                { id: "duplicar-pestana", nombre: "Duplicar la pestaña", atajo: "Ctrl+Alt+Shift+D", cuando: abierta, hacer: () => s.duplicar() },
                { id: "cerrar-otras", nombre: "Cerrar las demás pestañas", cuando: () => s.cuantas > 1, hacer: () => ventana.cerrarPestanas(ventana.todasMenos(s.activa)) },
                { id: "cerrar-derecha", nombre: "Cerrar las pestañas de la derecha", cuando: () => s.activa < s.cuantas - 1, hacer: () => ventana.cerrarPestanas(ventana.todasMenos(-1).filter(i => i > s.activa)) },
                { id: "cerrar-guardadas", nombre: "Cerrar las pestañas guardadas", cuando: () => s.cuantas > 0, hacer: () => ventana.cerrarGuardadas() },
                { id: "pestana-siguiente", nombre: "Pestaña siguiente", atajo: "Ctrl+Tab", cuando: () => s.cuantas > 1, hacer: () => s.siguiente(1) },
                { id: "pestana-anterior", nombre: "Pestaña anterior", atajo: "Ctrl+Shift+Tab", cuando: () => s.cuantas > 1, hacer: () => s.siguiente(-1) },
                { id: "atras", nombre: "Atrás: nota anterior en esta pestaña", atajo: "Ctrl+Alt+Left", cuando: () => s.puedeAtras, hacer: () => s.navegar(-1) },
                { id: "adelante", nombre: "Adelante: nota siguiente en esta pestaña", atajo: "Ctrl+Alt+Right", cuando: () => s.puedeAdelante, hacer: () => s.navegar(1) },
                { id: "dividir-derecha", nombre: "Dividir a la derecha", atajo: "Ctrl+Alt+V", cuando: () => ventana.abierta && ventana.ancha, hacer: () => s.dividir(s.grupo, 1) },
                { id: "dividir-abajo", nombre: "Dividir abajo", atajo: "Ctrl+Alt+H", cuando: () => ventana.abierta && ventana.ancha, hacer: () => s.dividir(s.grupo, 3) },
                { id: "panel-siguiente", nombre: "Ir al panel siguiente", atajo: "Ctrl+Alt+PgDown", cuando: () => s.grupos.cuantos > 1, hacer: () => s.enfocarSiguiente(1) },
                { id: "panel-anterior", nombre: "Ir al panel anterior", atajo: "Ctrl+Alt+PgUp", cuando: () => s.grupos.cuantos > 1, hacer: () => s.enfocarSiguiente(-1) },
                { id: "mover-pestana-panel", nombre: "Mover la pestaña al panel siguiente", atajo: "Ctrl+Alt+M", cuando: () => ventana.abierta && ventana.ancha, hacer: () => s.llevarAlSiguiente() },
                { id: "cerrar-panel", nombre: "Cerrar este panel", cuando: () => s.grupos.cuantos > 1, hacer: () => ventana.cerrarPestanas(ventana.todasMenos(-1)) },
                { id: "juntar-paneles", nombre: "Juntar todos los paneles", cuando: () => s.grupos.cuantos > 1, hacer: () => s.juntar() },
                { id: "cambiar-boveda", nombre: "Cambiar de bóveda", atajo: "Ctrl+Alt+O", cuando: hay, hacer: () => ventana.dlg(cBovedas).open() },
                { id: "anadir-boveda", nombre: "Abrir otra carpeta como bóveda", cuando: hay, hacer: () => ventana.pedirBoveda() },
                { id: "cerrar-boveda", nombre: "Cerrar la bóveda (siguen los archivos sueltos)", cuando: () => hay() && !b.suelta, hacer: () => ventana.cerrarBoveda() },
                { id: "recargar", nombre: "Volver a mirar los archivos de la bóveda", cuando: hay, hacer: () => b.refrescar() },
                { id: "ajustes", nombre: "Ajustes", atajo: "Ctrl+,", hacer: () => ventana.dlg(cAjustes).open() },
                { id: "ajustes-escritura", nombre: "Ajustes de escritura: tablas, listas y títulos", hacer: () => ventana.dlg(cAjustes).pedir("Escritura") },
                { id: "fuente", nombre: "Letra de las notas: elegir otra", hacer: () => ventana.dlg(cFuentes).open() },
                { id: "tema", nombre: "Cambiar entre tema claro y oscuro", hacer: () => tema.claro = !tema.claro },
                { id: "licencias", nombre: "Acerca de DOCText Plus y licencias", hacer: () => ventana.dlg(cLicencias).open() },
                { id: "atajos", nombre: "Atajos de teclado", hacer: () => ventana.dlg(cAtajos).open() }
            ].map(ventana.conEstado).concat(ventana.losAjustes.filter(a => !a.orden).map(a => ({
                id: "ajuste-" + a.id, nombre: "Ajuste: " + a.nombre, atajo: "", cuando: a.cuando, estado: () => ventana.comoEsta(a), hacer: () => ventana.usarAjuste(a)
            })))
        }
    }
    // Los ajustes, para su cuadro y para la paleta. Cada uno es de sí o no, salvo que lleve «opciones», «max» o «abrir».
    // «orden»: ya hay una orden que lo cambia, y en la paleta sale esa.
    readonly property var losAjustes: {
        const b = ventana.boveda
        return [
            { grupo: "Guardar", id: "automatico", nombre: "Guardado automático", nota: "Si lo quitas, guarda con Ctrl+S. Al cambiar de nota o cerrar con cambios, te preguntará.", valor: () => ventana.sesion.automatico, poner: v => ventana.sesion.automatico = v },
            { grupo: "Guardar", id: "permitir", nombre: "Permitir guardar en esta bóveda", cuando: () => !b.esEjemplo && !b.suelta, valor: () => b.escribible, poner: v => { if (v) ventana.dlg(cPermiso).open(); else b.permitirEscribir(false) } },
            { grupo: "Aspecto", id: "claro", orden: "tema", nombre: "Tema claro", valor: () => tema.claro, poner: v => tema.claro = v },
            { grupo: "Aspecto", id: "letra", orden: "letra-mayor", nombre: "Tamaño de letra de las notas", min: 10, max: 32, normal: tema.letraNormal, valor: () => tema.letraPuesta, poner: v => tema.letraPuesta = v },
            { grupo: "Aspecto", id: "fuente", orden: "fuente", nombre: "Letra de las notas", nota: "Ahora, " + tema.letraEditor + ".", abrir: () => ventana.dlg(cFuentes).open() },
            { grupo: "Aspecto", id: "ancho", nombre: "Ancho del texto", nota: "Con un máximo, unas 80 letras por línea, al escribir y al leer.", opciones: ["Todo", "Máximo", "Centrado"], valor: () => tema.anchoTexto, poner: v => tema.anchoTexto = v },
            { grupo: "Aspecto", id: "escala", nombre: "Tamaño de la interfaz (%)", nota: "Menús, paneles y botones. Las notas llevan el suyo aparte. Vale desde la próxima vez que lo abras.", min: 80, max: 160, normal: 100, salto: 10, valor: () => prefs.valor("escala", 100), poner: v => prefs.poner("escala", v) },
            { grupo: "Aspecto", id: "partir", orden: "ajuste-linea", nombre: "Partir las líneas largas", valor: () => ventana.ajustar, poner: v => ventana.ponerAjuste(v) },
            { grupo: "Aspecto", id: "numeros", orden: "numeros-linea", nombre: "Números de línea", valor: () => ventana.numerar, poner: v => ventana.ponerNumeros(v) },
            { grupo: "Aspecto", id: "adjuntos", orden: "ver-adjuntos", nombre: "Ver los adjuntos en el árbol", valor: () => b.arbol.verAdjuntos, poner: v => ventana.ponerAdjuntos(v) },
            { grupo: "Aspecto", id: "grafica", nombre: "Dibujar con la tarjeta gráfica", nota: "Gasta más memoria. Vale desde la próxima vez que lo abras.", cuando: () => Qt.platform.os === "linux", valor: () => prefs.valor("con-grafica", false), poner: v => prefs.poner("con-grafica", v) },
            { grupo: "Cursor", id: "cursor-forma", nombre: "Forma del cursor", opciones: ["Barra", "Bloque", "Subrayado"], valor: () => tema.cursorForma, poner: v => tema.cursorForma = v },
            { grupo: "Cursor", id: "cursor-color", nombre: "Color del cursor", nota: "El del texto, uno de estos o el tuyo.", colores: ["", "#3daee9", "#2fd4a0", "#f5a524", "#ff5d8f", "#33ff66"], valor: () => tema.cursorColor, poner: v => tema.cursorColor = v },
            { grupo: "Cursor", id: "cursor-parpadeo", nombre: "El cursor parpadea", valor: () => tema.cursorParpadeo, poner: v => tema.cursorParpadeo = v },
            { grupo: "Escritura", id: "nivel", orden: "nivel-encabezado", nombre: "Nivel de los títulos (H1, H2…)", opciones: ["No", "A la izquierda", "Al final"], valor: () => ["no", "izquierda", "final"].indexOf(escritura.nivel), poner: v => escritura.poner("nivel", ["no", "izquierda", "final"][v]) },
            { grupo: "Escritura", id: "flechas", orden: "flechas-plegado", nombre: "Flechas para plegar títulos y listas", cuando: () => !ventana.vista || ventana.vista.ayudas.puedePlegar, valor: () => escritura.flechas, poner: v => escritura.poner("flechas", v) },
            { grupo: "Escritura", id: "listas", nombre: "Numerar solas las listas numeradas", valor: () => escritura.listas, poner: v => escritura.poner("listas", v) },
            { grupo: "Escritura", id: "guias", orden: "guias-lista", nombre: "Guías verticales en las listas", valor: () => escritura.guias, poner: v => escritura.poner("guias", v) },
            { grupo: "Escritura", id: "sangria", nombre: "Al pulsar Tab", opciones: ["2 espacios", "4 espacios", "Tabulador"], valor: () => ["2", "4", "tab"].indexOf(escritura.sangria), poner: v => escritura.poner("sangria", ["2", "4", "tab"][v]) },
            { grupo: "Escritura", id: "pdf", nombre: "Al pegar texto que parece de un PDF", opciones: ["Preguntar", "Limpiarlo", "Nada"], valor: () => ventana.alPegarPdf, poner: v => { ventana.alPegarPdf = v; prefs.poner("pegar-pdf", v) } },
            { grupo: "Escritura", id: "fecha", nombre: "Cómo se escriben las fechas", nota: "Con / y @. En la agenda y los procesos, siempre 2026-12-31.", opciones: ventana.formatos.map((f, i) => ventana.boveda.fechaDeHoy(i < 3 ? f : "d 'de' MMM")), valor: () => Math.max(0, ventana.formatos.indexOf(escritura.fecha)), poner: v => escritura.poner("fecha", ventana.formatos[v]) },
            { grupo: "Escritura", id: "exceso", nombre: "Contador: marcar lo que se pasa del máximo", valor: () => escritura.exceso, poner: v => { escritura.exceso = v; prefs.poner("contador-exceso", v) } },
            { grupo: "Escritura", id: "barra", orden: "barra-botones", nombre: "Barra de botones", nota: "Cuáles salen, cuándo y su tamaño.", abrir: () => ventana.dlg(cBarra).open() },
            { grupo: "Agenda y procesos", id: "bloques", orden: "procesos-ajustes", nombre: "Bloques de Procesos plegados o desplegados", cuando: () => ventana.vista !== null && b.procesos() !== "", abrir: () => ventana.enProcesos(p => p.ajustes()) },
            { grupo: "Bóvedas y datos", id: "bovedas", orden: "cambiar-boveda", nombre: "Bóvedas", nota: "Cambiar de una a otra, añadir u olvidar.", abrir: () => ventana.dlg(cBovedas).open() },
            { grupo: "Bóvedas y datos", id: "nuevas", nombre: "Dónde se crean las notas nuevas", nota: "Lo puedes cambiar al escribir el nombre.", opciones: ["Bóveda", "Junto a la abierta", "Una carpeta"], valor: () => ventana.nuevas, poner: v => { ventana.nuevas = v; prefs.poner("nuevas", v) } },
            { grupo: "Bóvedas y datos", id: "nuevas-carpeta", nombre: "Carpeta de las notas nuevas", nota: ventana.nuevasCarpeta === "" ? "Aún no has elegido ninguna." : "Ahora, " + ventana.nuevasCarpeta + ".", cuando: () => ventana.nuevas === 2, abrir: () => ventana.dlg(cNuevasEn).open() },
            { grupo: "Bóvedas y datos", id: "viajan", nombre: "Llevar los ajustes con la bóveda", nota: "Tema, letra, cursor, escritura y atajos, en «.doctext/ajustes-plus.json». Al abrirla en otro equipo se ponen los mismos. Los de DOCText no se tocan.", cuando: () => b.escribible && !b.esEjemplo && !b.suelta, valor: () => viaje.activo, poner: v => ventana.fallo(viaje.llevar(v)) },
            { grupo: "Bóvedas y datos", id: "datos", orden: "datos-carpeta", nombre: "Snippets, etiquetas y personas", nota: "De qué carpeta se leen.", abrir: () => ventana.dlg(cDatos).open() },
            { grupo: "Bóvedas y datos", id: "selector", nombre: "Abrir archivos con", opciones: ["Preguntar", "Android", "DOCFiles+"], cuando: () => ventana.externos.android && ventana.externos.hayDocfiles(), valor: () => prefs.valor("selector", 0), poner: v => prefs.poner("selector", v) },
            { grupo: "Teclado y programa", id: "atajos", orden: "atajos", nombre: "Atajos de teclado", abrir: () => ventana.dlg(cAtajos).open() },
            { grupo: "Teclado y programa", id: "acerca", orden: "licencias", nombre: "Acerca de DOCText Plus y licencias", abrir: () => ventana.dlg(cLicencias).open() }
        ]
    }
    function comoEsta(a: var): string { return a.abrir ? "" : a.colores ? a.valor() || "el del texto" : a.opciones ? a.opciones[a.valor()] : a.max !== undefined ? String(a.valor()) : a.valor() ? "Sí" : "No" }
    // Desde la paleta: los de sí o no cambian ahí mismo; los demás, en su sitio.
    function usarAjuste(a: var) {
        if (a.abrir) {
            a.abrir()
        } else if (a.opciones || a.colores || a.max !== undefined) {
            dlg(cAjustes).pedir(a.nombre)
        } else {
            a.poner(!a.valor())
            if (a.id !== "permitir")
                avisar(a.nombre + ": " + comoEsta(a).toLowerCase())
        }
    }
    function conEstado(c: var): var {
        const a = losAjustes.find(x => x.orden === c.id && !x.abrir)
        return a ? Object.assign(c, { estado: () => comoEsta(a) }) : c
    }
    QtObject { // lo que se busca en las notas; las opciones valen también para toda la bóveda
        id: loBuscado
        property string texto: ""
        property string pone: ""
        property bool conPone: false
        property bool caso: prefs.valor("buscar-caso", false)
        property bool palabra: prefs.valor("buscar-palabra", false)
        property bool regex: prefs.valor("buscar-regex", false)
        function poner(cual: string, valor: bool) { loBuscado[cual] = valor; prefs.poner("buscar-" + cual, valor) }
    }
    QtObject { // cómo se escribe
        id: escritura
        property string sangria: prefs.valor("sangria", "2")
        property string nivel: prefs.valor("nivel", "no")
        property bool guias: prefs.valor("guias", false)
        property bool listas: prefs.valor("listas", true)
        property bool flechas: prefs.valor("flechas", !tema.tactil)
        property string fecha: prefs.valor("fecha", "")
        property bool exceso: prefs.valor("contador-exceso", true)
        function poner(cual: string, valor: var) { escritura[cual] = valor; prefs.poner(cual, valor) }
        function releer() {
            sangria = prefs.valor("sangria", "2"); nivel = prefs.valor("nivel", "no"); guias = prefs.valor("guias", false); listas = prefs.valor("listas", true)
            flechas = prefs.valor("flechas", !tema.tactil); fecha = prefs.valor("fecha", ""); exceso = prefs.valor("contador-exceso", true)
        }
    }
    readonly property var formatos: ["", "dd/MM/yyyy", "dd-MM-yyyy", "d 'de' MMMM 'de' yyyy"]
    property int nuevas: prefs.valor("nuevas", 0) // 0 en la bóveda, 1 junto a la abierta, 2 en una carpeta
    property string nuevasCarpeta: prefs.valor("nuevas-carpeta", "")
    Connections { // los ajustes han venido con la bóveda
        target: viaje
        function onTraidos() {
            escritura.releer()
            ventana.nuevas = prefs.valor("nuevas", 0)
            ventana.nuevasCarpeta = prefs.valor("nuevas-carpeta", "")
            ventana.ajustar = prefs.valor("ajustar", true)
            ventana.alPegarPdf = prefs.valor("pegar-pdf", 0)
            ventana.boveda.arbol.verAdjuntos = prefs.valor("ver-adjuntos", true)
            loBuscado.caso = prefs.valor("buscar-caso", false)
            loBuscado.palabra = prefs.valor("buscar-palabra", false)
            loBuscado.regex = prefs.valor("buscar-regex", false)
        }
    }
    function dondeNuevas(): string {
        const r = nuevas === 2 ? nuevasCarpeta : nuevas === 1 && abierta && !nota.externa ? nota.ruta.split("/").slice(0, -1).join("/") : ""
        return r.replace(/^\/+|\/+$/g, "")
    }
    function cerrarBoveda() { dejarYLuego([], () => { cajon.close(); boveda.abrirSinBoveda() }) }
    function cerrarGuardadas() {
        const l = Array.from({ length: sesion.cuantas }, (_, k) => k).filter(k => !sesion.sinGuardar(k))
        cerrarPestanas(l)
        if (sesion.cuantas > 0)
            avisar(sesion.cuantas === 1 ? "Queda 1 sin guardar" : "Quedan " + sesion.cuantas + " sin guardar")
    }
    property bool panelVisto: prefs.valor("izquierda-vista", true)
    property bool derechaVista: prefs.valor("derecha-vista", true)
    property bool ajustar: prefs.valor("ajustar", true)
    property bool numerar: prefs.valor("numerar", true)
    readonly property bool cabeDerecha: width >= 980 && !deMovil
    function ponerAjuste(si: bool) { ajustar = si; prefs.poner("ajustar", si) }
    function ponerAdjuntos(si: bool) { boveda.arbol.verAdjuntos = si; prefs.poner("ver-adjuntos", si) }
    Component.onCompleted: boveda.arbol.verAdjuntos = prefs.valor("ver-adjuntos", true)
    function ponerNumeros(si: bool) { numerar = si; prefs.poner("numerar", si) }

    function alternarIzquierda() {
        if (!conPanel) {
            cajon.open()
            return
        }
        panelVisto = !panelVisto
        prefs.poner("izquierda-vista", panelVisto)
        if (!panelVisto)
            enfocar()
    }
    function alternarDerecha() {
        if (!cabeDerecha) {
            cajonDerecho.open()
            return
        }
        derechaVista = !derechaVista
        prefs.poner("derecha-vista", derechaVista)
    }
    function verDerecha(cual: int) {
        if (!cabeDerecha)
            cajonDerecho.open()
        else if (!derechaVista)
            alternarDerecha()
        derecha.verYFiltrar(cual)
    }
    // Un snippet o una persona, donde está el cursor.
    function insertar(texto: string, atras: int) {
        cajonDerecho.close()
        if (!abierta || nota.soloLectura) {
            fallo("Abre una nota en la que se pueda escribir.")
            return
        }
        const poner = () => { editor.forceActiveFocus(); vista.ayudas.insertar(texto, atras) }
        if (leyendo) {
            verEditor()
            Qt.callLater(poner)
        } else {
            poner()
        }
    }
    // El sitio dentro de un texto: «L42», o donde haya ido a parar la cita.
    function irALineaDe(ancla: string, cita: string) {
        const r = boveda.lineaDe(editor.text, ancla, cita)
        vista.irALinea(r.linea)
        if (!r.hallada)
            avisar("La cita ya no aparece en el texto.")
    }
    // Un enlace con ancla a un archivo: página, minuto o línea.
    function irASitio(archivo: string, ancla: string, cita: string) {
        const pagina = /^page=(\d+)/i.exec(ancla), tiempo = /^t=(\d+)/i.exec(ancla)
        if (pagina && visorPdf.hay()) {
            const rect = /&rect=([\d.,-]+)/i.exec(ancla)
            visorPdf.pedir(archivo, parseInt(pagina[1]), rect ? rect[1] : "", cita)
        }
        if (/^xp=/i.test(ancla))
            avisar("Dentro de un EPUB no se puede ir al punto: se abre el libro.")
        abrirArchivo(archivo)
        if (tiempo && reproductor)
            reproductor.irA(parseInt(tiempo[1]))
        else if (/^L\d/i.test(ancla))
            Qt.callLater(() => irALineaDe(ancla, cita))
    }
    // Desde la vista de las anotaciones: el documento anotado, por ese punto.
    function abrirAnotado(fuente: string, ancla: string, cita: string) {
        const d = boveda.destinoDe(fuente + "#" + ancla, nota.ruta)
        if (d.archivo !== undefined)
            irASitio(d.archivo, ancla, cita)
        else if (d.nota !== undefined && d.nota >= 0) {
            abrirNota(d.nota, d.linea, false)
            if (d.ancla)
                Qt.callLater(() => irALineaDe(d.ancla, cita))
        } else
            avisar("«" + fuente + "» no existe.")
    }
    // Un enlace de la vista de lectura o del editor. «linea»: en cuál está, para saber qué cita lleva.
    function seguirLeido(enlace: string, nueva: bool, linea: int) {
        const dos = enlace.indexOf(":"), clase = enlace.slice(0, dos), resto = enlace.slice(dos + 1)
        const fuera = archivo => abrirArchivo(archivo)
        if (clase === "etiqueta") {
            panelVisto = true
            if (!conPanel)
                cajon.open()
            panel.irABuscar(resto)
        } else if (clase === "archivo") {
            fuera(resto)
        } else if (clase === "nota") {
            const d = boveda.destinoDe(resto, nota.ruta), cita = boveda.citaDe(editor.text, resto, linea)
            if (d.archivo !== undefined)
                irASitio(d.archivo, d.ancla, cita)
            else if (d.nota === undefined)
                avisar("«" + resto + "» no existe.")
            else if (d.nota >= 0) {
                abrirNota(d.nota, d.linea, nueva)
                if (d.ancla)
                    Qt.callLater(() => irALineaDe(d.ancla, cita))
            } else if (d.ancla)
                irALineaDe(d.ancla, cita)
            else if (d.linea >= 0)
                vista.irALinea(d.linea)
        } else if (/^(https?|mailto|tel)$/i.test(clase)) {
            Qt.openUrlExternally(enlace)
        } else {
            avisar("Este tipo de enlace no se abre desde aquí: " + enlace)
        }
    }
    property bool paraDatos: false // la carpeta que se está eligiendo es la de los datos
    function carpetaElegida(ruta: string) {
        if (paraDatos)
            boveda.datos.elegir(ruta)
        else
            dejarYLuego([], () => boveda.abrir(ruta))
        paraDatos = false
    }
    function seguirEnlace(posicion: int, callado: bool) {
        const enlace = boveda.enlaceEscrito(editor.text, posicion)
        if (enlace !== "")
            seguirLeido(enlace, false, boveda.lineaEn(editor.text, posicion))
        else if (!callado)
            avisar("Aquí no hay ningún enlace.")
    }

    // Avisos que se quedan hasta resolverse.
    component Franja: Rectangle {
        id: franja
        property string texto: ""
        property string accion: ""
        property string otra: ""
        property bool grave: false
        signal pulsada()
        signal otraPulsada()
        width: parent.width
        height: visible ? Math.max(48, letrero.height + 16) : 0
        color: grave ? tema.fondoNegativo : tema.marcado
        Text {
            id: letrero
            anchors { left: parent.left; leftMargin: 14; right: botones.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: franja.texto
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 14
            color: tema.texto
        }
        Row {
            id: botones
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            Boton { visible: franja.accion !== ""; text: franja.accion; onClicked: franja.pulsada() }
            Boton { visible: franja.otra !== ""; text: franja.otra; onClicked: franja.otraPulsada() }
        }
    }

    // ---------- Paneles ----------

    Item {
        id: hueco
        width: ventana.conPanel && ventana.hayBoveda && ventana.panelVisto ? Math.min(tiradorIzquierdo.medida, ventana.width * 0.5) : 0
        height: parent.height
        clip: true
    }
    Tirador { id: tiradorIzquierdo; clave: "ancho-izquierda"; defecto: 264; anchors.left: hueco.right; height: parent.height; visible: hueco.width > 0 }
    Item {
        id: huecoDerecho
        anchors.right: parent.right
        width: ventana.cabeDerecha && ventana.hayBoveda && ventana.derechaVista ? Math.min(tiradorDerecho.medida, ventana.width * 0.4) : 0
        height: parent.height
        clip: true
    }
    Tirador { id: tiradorDerecho; clave: "ancho-derecha"; defecto: 270; sentido: -1; anchors.right: huecoDerecho.left; height: parent.height; visible: huecoDerecho.width > 0 }
    Drawer {
        id: cajon
        width: Math.min(ventana.width * 0.88, 400)
        height: ventana.height
        interactive: !ventana.conPanel && ventana.hayBoveda
        padding: 0
        background: Rectangle { color: tema.ventana }
        contentItem: Item { id: huecoCajon }
    }
    Drawer {
        id: cajonDerecho
        edge: Qt.RightEdge
        width: Math.min(ventana.width * 0.88, 340)
        height: ventana.height
        interactive: !ventana.cabeDerecha && ventana.hayBoveda
        padding: 0
        background: Rectangle { color: tema.ventana }
        contentItem: Item { id: huecoCajonDerecho }
    }
    Panel {
        id: panel
        parent: ventana.conPanel ? hueco : huecoCajon
        anchors.fill: parent
        visible: ventana.hayBoveda
        boveda: ventana.boveda
        rutaActual: ventana.enBoveda(ventana.nota.ruta) || ventana.nota.ruta
        menuAbierto: ventana.menuVisto === "boveda"
        onAbrirNota: (n, linea, nueva) => ventana.abrirNota(n, linea, nueva)
        busqueda: loBuscado
        onAbrirEn: (ruta, linea, nueva) => { const n = ventana.boveda.notaDe(ruta); if (n >= 0) ventana.abrirNota(n, linea, nueva) }
        onAplicarPedido: ventana.dlg(cReemplazar).open()
        onDeshacerPedido: ventana.fallo(ventana.boveda.deshacerCambios())
        onAbrirArchivo: ventana.pedirArchivo()
        onAbrirProceso: linea => { cajon.close(); ventana.enProcesos(p => p.irA(linea)) }
        onAbrirAgenda: linea => { cajon.close(); ventana.enAgenda(a => a.mirarLn(linea), linea) }
        onElegirBoveda: ventana.pedirBoveda()
        onPaletaPedida: ventana.dlg(cPaleta).open()
        onSalir: ventana.enfocar()
        onMenuBoveda: ventana.dlg(cMenuBoveda).popup(panel, 8, tema.tactil ? 54 : 42)
        onCrear: carpeta => ventana.dlg(cNueva).pedir("", carpeta)
        Connections {
            target: panel.arbol
            function onAbrir(ruta, nueva, escribir) { ventana.abrirRuta(ruta, nueva, escribir) }
            function onMenuPedido(ruta, carpeta) {
                ventana.dlg(cMenuArbol).ruta = ruta
                ventana.dlg(cMenuArbol).esCarpeta = carpeta
                ventana.dlg(cMenuArbol).aqui()
            }
            function onMover(ruta, carpeta) { ventana.desdeArbol = true; ventana.mover(ruta, carpeta); if (!ventana.visto(cMover)) ventana.volverAlArbol() }
            function onRenombrar(ruta, carpeta) { if (ventana.boveda.escribible) { ventana.desdeArbol = true; ventana.dlg(cRenombrar).pedir(ruta, carpeta) } }
            function onBorrar(ruta) { if (ventana.boveda.escribible) { ventana.desdeArbol = true; ventana.dlg(cBorrar).pedir(ruta) } }
            function onDeshacer() { ventana.deshacerMudanza() }
            function onSalir() { ventana.enfocar() }
        }
    }
    Derecha {
        id: derecha
        parent: ventana.cabeDerecha ? huecoDerecho : huecoCajonDerecho
        anchors.fill: parent
        visible: ventana.hayBoveda
        boveda: ventana.boveda
        deLaPestana: ventana.abierta ? ventana.boveda.originalDe(ventana.nota.archivo) : ""
        delAudio: ventana.reproductor ? ventana.reproductor.archivo : ""
        onAnotarPedido: que => {
            cajonDerecho.close()
            if (que === 1 && ventana.reproductor)
                ventana.reproductor.anotar()
            else if (ventana.vista)
                ventana.vista.anotar(0)
        }
        anotable: !!ventana.vista && (ventana.vista.anotable || !!ventana.vista.visor)
        onImportarPedido: archivo => ventana.pedirImportar(archivo)
        onCompartirPedido: archivo => ventana.externos.compartirArchivo(ventana.boveda.rutaDeNotas(archivo))
        onGuardarPedido: archivo => { const r = ventana.boveda.rutaDeNotas(archivo); ventana.externos.guardarArchivo(r, r.slice(r.lastIndexOf("/") + 1)) }
        onSitioPedido: (archivo, ancla, cita) => { cajonDerecho.close(); ventana.irASitio(archivo, ancla, cita) }
        onPestanaPedida: (archivo, linea) => ventana.abrirAnotacionesDe(archivo, linea)
        onEnlacePedido: enlace => { cajonDerecho.close(); ventana.seguirLeido(/^[a-z]+:/i.test(enlace) ? enlace : "nota:" + decodeURI(enlace), false, -1) }
        onAviso: (texto, deshacer, grave) => ventana.mostrarAviso(texto, deshacer, grave, "")
        onAbrirNota: (n, linea, nueva) => { cajonDerecho.close(); ventana.abrirNota(n, linea, nueva) }
        onInsertarSnippet: i => { const x = ventana.boveda.snippet(i); ventana.insertar(x.texto, x.atras) }
        onInsertarPersona: i => ventana.insertar(ventana.boveda.persona(i), 0)
        onEditar: (tipo, i) => ventana.dlg(cFicha).pedir(tipo, i)
        onMenuTitulo: linea => { ventana.dlg(cMenuTitulo).linea = linea; ventana.dlg(cMenuTitulo).aqui() }
        onRenombrarEtiqueta: etiqueta => ventana.dlg(cEtiqueta).pedir(etiqueta.replace(/^#/, ""))
        onAbrirArchivo: nombre => { cajonDerecho.close(); ventana.fallo(ventana.boveda.abrirDatos(nombre)) }
        onSalir: { cajonDerecho.close(); ventana.enfocar() }
        onIrALinea: linea => { cajonDerecho.close(); if (ventana.vista) ventana.vista.irALinea(linea); ventana.enfocar() }
        onBuscarEtiqueta: etiqueta => { cajonDerecho.close(); ventana.panelVisto = true; if (!ventana.conPanel) cajon.open(); panel.irABuscar(etiqueta) }
    }
    onCabeDerechaChanged: if (cabeDerecha) cajonDerecho.close()
    onConPanelChanged: if (conPanel) cajon.close()

    Component {
        id: cMazos
        AbrirMazo { boveda: ventana.boveda; onElegido: ruta => ventana.abrirRuta(ruta, ventana.sesion.cuantas > 0, false); onClosed: Qt.callLater(ventana.enfocar) }
    }
    Component {
        id: cMoverA
        MoverA {
            boveda: ventana.boveda
            onElegida: (ruta, carpeta) => ventana.mover(ruta, carpeta)
            onClosed: Qt.callLater(() => { if (!ventana.visto(cMover)) ventana.volverAlArbol() })
        }
    }

    Component {
        id: cRapida
        Rapida {
            id: rapida
            boveda: ventana.boveda
            onAbrirNota: (n, linea, nueva) => ventana.abrirNota(n, linea, nueva)
            onAbrirCarpeta: ruta => {
                if (!ventana.conPanel)
                    cajon.open()
                else if (!ventana.panelVisto)
                    ventana.alternarIzquierda()
                Qt.callLater(panel.irACarpeta, ruta)
            }
        }
    }

    Component {
        id: cPaleta
        Paleta { comandos: ventana.ordenes; boveda: ventana.boveda }
    }

    // ---------- Centro ----------

    Column { // avisos que se quedan
        id: cabecera
        anchors { left: tiradorIzquierdo.right; right: tiradorDerecho.left; top: parent.top }
        visible: ventana.hayBoveda
        Franja {
            visible: ventana.nota.conflicto || ventana.nota.borradaFuera
            grave: true
            texto: ventana.nota.borradaFuera && ventana.nota.direccion ? "Lo que escribiste está a salvo, pero Android ya no deja abrir el archivo original." : ventana.nota.borradaFuera ? "Esta nota se ha borrado o movido fuera del programa."
                                             : "Esta nota tiene cambios aquí y otros distintos en el disco. No se guarda hasta que elijas."
            accion: "Resolver"
            onPulsada: ventana.decidir()
        }
        Franja {
            visible: ventana.nota.error !== "" && ventana.nota.sinGuardar && !ventana.nota.conflicto && !ventana.nota.borradaFuera
            grave: true
            texto: "No se ha podido guardar: " + ventana.nota.error
            accion: "Reintentar"
            onPulsada: ventana.nota.guardar()
        }
        Franja {
            visible: ventana.boveda.aviso !== ""
            grave: true
            texto: ventana.boveda.aviso
            accion: "Mirar otra vez"
            onPulsada: ventana.boveda.refrescar()
        }
        Franja {
            visible: ventana.boveda.pendientes.length > 0
            texto: ventana.boveda.pendientes.length === 1
                ? "Quedó texto sin guardar en «" + ventana.externos.titulo(ventana.boveda.pendientes[0]) + "»."
                : "Quedó texto sin guardar en " + ventana.boveda.pendientes.length + " notas. La primera: «" + ventana.externos.titulo(ventana.boveda.pendientes[0]) + "»."
            accion: "Ver"
            onPulsada: ventana.abrirRuta(ventana.boveda.pendientes[0], ventana.sesion.cuantas > 0, true)
        }
        Franja {
            visible: ventana.avisoLectura && !ventana.boveda.escribible && !ventana.boveda.esEjemplo && !ventana.boveda.suelta
            texto: "Bóveda abierta en solo lectura."
            accion: "Permitir guardar…"
            otra: "Ocultar"
            onPulsada: ventana.dlg(cPermiso).open()
            onOtraPulsada: ventana.avisoLectura = false
        }
    }
    MouseArea { // los botones de atrás y adelante del ratón, como en un navegador
        anchors.fill: parent
        z: 900
        enabled: !tema.tactil
        visible: enabled
        acceptedButtons: Qt.BackButton | Qt.ForwardButton
        onPressed: e => ventana.sesion.navegar(e.button === Qt.BackButton ? -1 : 1)
        onDoubleClicked: e => ventana.sesion.navegar(e.button === Qt.BackButton ? -1 : 1)
    }
    Paneles {
        id: paneles
        onAAgenda: (etiqueta, texto) => ventana.enAgenda(a => a.anadirEn({ clase: "dia", dia: "", texto: texto, proyectos: [etiqueta] }))
        onFiltroQuitado: { panel.olvidar(); ventana.enfocar() }
        onBuscarPedido: texto => { ventana.verIzquierda(); if (panel.reemplazando) panel.ponerReemplazar(false); panel.irABuscar(texto) }
        onAviso: (texto, conDeshacer, grave) => ventana.mostrarAviso(texto, conDeshacer ? () => { const v = ventana.vista; if (v && (v.enAgenda || v.enProcesos || v.enTarjetas || v.enAnotaciones)) (v.enAgenda ? v.agenda : v.enProcesos ? v.procesos : v.enAnotaciones ? v.anotaciones : v.tarjetas).deshacer() } : null, grave, "")
        anchors { left: tiradorIzquierdo.right; right: tiradorDerecho.left; top: cabecera.bottom; bottom: barraMovil.top }
        visible: ventana.hayBoveda
        sesion: ventana.sesion
        boveda: ventana.boveda
        ancha: ventana.ancha
        ajustar: ventana.ajustar
        numerar: ventana.numerar
        opciones: escritura
        comandos: ventana.ordenes
        busqueda: loBuscado
        izquierdaVista: ventana.conPanel && ventana.panelVisto
        derechaVista: ventana.cabeDerecha && ventana.derechaVista
        menuAbierto: ventana.menuVisto === "nota"
        onAlternarIzquierda: ventana.alternarIzquierda()
        onAlternarDerecha: ventana.alternarDerecha()
        onMenuNota: boton => ventana.dlg(cMenuNota).popup(boton, 0, boton.height + 2)
        onMenuPestana: (i, debajo) => {
            const m = ventana.dlg(cMenuPestana)
            m.pestana = i
            if (debajo) // con el dedo: bajo su pestaña
                m.popup(debajo, 0, debajo.height + 2)
            else
                m.popup()
        }
        onMenuTexto: ventana.dlg(cMenu).aqui()
        onCerrarPedido: i => ventana.cerrarPestanas([i])
        onCarpetaPulsada: ruta => {
            ventana.panelVisto = true
            if (!ventana.conPanel)
                cajon.open()
            panel.pestana = 0
            panel.arbol.senalar(ruta)
        }
        onEnlacePulsado: posicion => ventana.seguirEnlace(posicion, true)
        onRenombrar: (ruta, nombre) => ventana.renombrarA(ruta, nombre)
        onEnlaceLeido: (enlace, nueva, linea) => ventana.seguirLeido(enlace, nueva, linea)
        onAnotacionesPedidas: archivo => ventana.verAnotacionesDe(archivo)
        onAnotacionPulsada: (archivo, id) => { ventana.verAnotacionesDe(archivo); derecha.senalarAnotacion(id) }
        onAnotarPdfPedido: (archivo, datos) => ventana.anotarPdf(archivo, datos)
        onSitioPedido: (archivo, ancla, cita) => ventana.abrirAnotado(archivo, ancla, cita)
    }
    property int cuandoBarra: prefs.valor("barra", 0) // 0: en pantallas táctiles, 1: siempre, 2: nunca
    property string botonesBarra: prefs.valor("barra-botones", "")
    property int altoBarra: prefs.valor("barra-alto", 50)
    property bool filasBarra: prefs.valor("barra-filas", false)
    Loader { // el reproductor, mientras haya algo puesto
        id: cargaAudio
        anchors { left: tiradorIzquierdo.right; right: tiradorDerecho.left; bottom: pie.top }
        height: item ? item.implicitHeight : 0
        active: false
        source: active ? "Reproductor.qml" : ""
        Connections {
            target: cargaAudio.item
            function onSalir() { ventana.enfocar() }
            function onCerrado() { cargaAudio.active = false; ventana.enfocar() }
            function onAviso(texto) { ventana.avisar(texto) }
            function onAnotacionesPedidas(archivo) { ventana.verAnotacionesDe(archivo) }
            function onAnotarPedido(datos) {
                const d = ventana.dlg(cAnotar)
                d.preparar({ archivo: datos.archivo, letrero: datos.momento, alCerrar: datos.seguir,
                             escribir: (titulo, texto, cat) => ventana.boveda.anotarAudio(datos.archivo, datos.ms, datos.duracion, titulo, texto, cat) })
                d.open()
            }
        }
    }
    Component {
        id: cImportar
        Dialogo {
            id: dlgImportar
            property string archivo: ""
            property string de: ""
            property var r: ({})
            function pedir(a: string, d: string, que: var) { archivo = a; de = d; r = que; problema = ""; open() }
            function cuantas(n: int, una: string, varias: string): string { return n + " " + (n === 1 ? una : varias) }
            function hacer(sustituir: bool) {
                const h = ventana.boveda.importarNotas(archivo, de, sustituir)
                if (!h.ok) {
                    problema = h.mensaje
                    return
                }
                close()
                derecha.mirarAnotaciones()
                ventana.mostrarAviso(sustituir ? "Notas sustituidas" : "Notas importadas", h.deshacer ? () => {
                    const d = ventana.boveda.deshacerImportar()
                    if (!d.ok)
                        ventana.fallo(d.mensaje)
                    derecha.mirarAnotaciones()
                } : () => ventana.verAnotacionesDe(dlgImportar.archivo), false, h.deshacer ? "" : "Ver")
            }
            titulo: "Importar notas"
            principal: botonJuntar
            mensaje: !r.ok ? "" : "«" + r.nombre + "» trae " + cuantas(r.traen, "nota", "notas") + ". "
                + (r.habia === 0 ? "Este documento no tiene ninguna." : "Aquí hay " + cuantas(r.habia, "nota", "notas") + ".")
            Text {
                width: parent.width
                visible: !!dlgImportar.r.duda
                text: "Ojo: esas notas dicen ser de «" + (dlgImportar.r.duda || "") + "», no de este documento."
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.pixelSize: 14
                color: tema.negativo
            }
            Text {
                width: parent.width
                visible: dlgImportar.r.habia > 0
                text: "Juntar: " + dlgImportar.cuantas(dlgImportar.r.nuevas || 0, "nueva", "nuevas") + ", " + dlgImportar.cuantas(dlgImportar.r.cambian || 0, "cambia", "cambian")
                    + (dlgImportar.r.quitan > 0 ? " y " + dlgImportar.cuantas(dlgImportar.r.quitan, "se quita, porque allí se borró", "se quitan, porque allí se borraron") : "") + "."
                    + "\nSustituir: quedan solo las del archivo" + (dlgImportar.r.sobran > 0 ? "; se " + (dlgImportar.r.sobran === 1 ? "pierde 1 que solo está aquí" : "pierden " + dlgImportar.r.sobran + " que solo están aquí") : "") + "."
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.pixelSize: 14
                lineHeight: 1.2
                color: tema.texto
            }
            botones: [
                Boton { id: botonJuntar; relleno: true; text: dlgImportar.r.habia > 0 ? "Juntar" : "Importar"; onClicked: dlgImportar.hacer(false) },
                Boton { visible: dlgImportar.r.habia > 0; text: "Sustituir"; onClicked: dlgImportar.hacer(true) },
                Boton { text: "Cancelar"; onClicked: dlgImportar.close() }
            ]
        }
    }
    Component {
        id: cAnotar
        Anotar {
            boveda: ventana.boveda
            onGuardado: (destino, letrero) => ventana.anotado(archivo, letrero)
        }
    }
    BarraMovil {
        id: barraMovil
        anchors { left: tiradorIzquierdo.right; right: tiradorDerecho.left; bottom: cargaAudio.top }
        comandos: ventana.ordenes
        alto: ventana.altoBarra
        enFilas: ventana.filasBarra
        ids: (ventana.botonesBarra === "" ? deSiempre : ventana.botonesBarra).split(" ")
        visible: ventana.abierta && !ventana.leyendo && !ventana.nota.soloLectura && !!ventana.editor && ventana.editor.activeFocus
                 && (ventana.cuandoBarra === 1 || (ventana.cuandoBarra === 0 && tema.tactil))
        height: visible ? implicitHeight : 0
    }
    Rectangle { // lo que se sabe de la nota
        id: pie
        anchors { left: tiradorIzquierdo.right; right: tiradorDerecho.left; bottom: parent.bottom }
        visible: ventana.hayBoveda && ventana.abierta && !ventana.nota.pdf && !(tema.tactil && (barraMovil.visible || (ventana.vista && ventana.vista.enPropia))) // con el teclado abierto, sitio para la nota; en la agenda, para sus vistas
        height: visible ? (tema.tactil ? 34 : 26) : 0
        color: tema.ventana
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
        Text {
            anchors { left: parent.left; leftMargin: 12; right: cuentas.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            visible: ventana.ancha
            text: ventana.nota.nombre
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 12
            color: tema.tenue
        }
        Cuenta { // el contador en el que se está, o el más cercano
            readonly property var suya: ventana.vista ? ventana.vista.contador.actual : null
            visible: !!suya && suya.texto !== undefined
            anchors { right: cuentas.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            opacity: suya && suya.dentro ? 1 : 0.6
            texto: visible ? suya.texto : ""
            nivel: visible ? suya.nivel : 0
        }
        Text {
            id: cuentas
            anchors { right: luz.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
            function miles(n: int): string { return n.toLocaleString(Qt.locale("es_ES"), "f", 0) }
            text: miles(ventana.nota.palabras) + (ventana.nota.palabras === 1 ? " palabra · " : " palabras · ") + miles(ventana.nota.caracteres) + (ventana.nota.caracteres === 1 ? " carácter" : " caracteres")
            font.pixelSize: 12
            color: tema.tenue
        }
        Rectangle {
            id: luz
            anchors { right: estado.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
            width: 8
            height: 8
            radius: 4
            color: ventana.nota.error !== "" || ventana.nota.conflicto || ventana.nota.borradaFuera ? tema.negativo : ventana.nota.sinGuardar ? tema.neutro : ventana.nota.soloLectura ? tema.tenue : tema.positivo
        }
        Text {
            id: estado
            objectName: "estado"
            anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, pie.width * 0.5)
            text: ventana.nota.estado
            Accessible.name: text
            Accessible.role: Accessible.StaticText
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 12
            color: tema.tenue
        }
        MouseArea { // tocar el estado guarda ya
            anchors { left: luz.left; leftMargin: -8; right: parent.right; top: parent.top; bottom: parent.bottom }
            enabled: ventana.nota.sinGuardar
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: if (!ventana.nota.guardar()) ventana.decidir()
        }
    }

    // ---------- Menús ----------

    function teclasDe(id: string): string {
        const c = comandos.lista.find(x => x.id === id)
        return c ? teclas.bonito(comandos.atajoDe(c)) : ""
    }
    Component {
        id: cMenuBoveda
        Menus {
            id: menuBoveda
            onVisibleChanged: ventana.menuVisto = visible ? "boveda" : ""
            tope: ventana.width
            Opcion { text: ventana.boveda.resumen; enabled: false }
            Repeater { // las otras, a un toque
                model: ventana.boveda.bovedas.filter(r => r !== ventana.boveda.ruta).slice(0, 5)
                Opcion { required property string modelData; text: "Ir a «" + ventana.nombreDeCarpeta(modelData) + "»"; onTriggered: ventana.irABoveda(modelData) }
            }
            Opcion { text: "Bóvedas…"; atajo: ventana.teclasDe("cambiar-boveda"); onTriggered: ventana.dlg(cBovedas).open() }
            Opcion { text: "Volver a mirar los archivos"; onTriggered: ventana.boveda.refrescar() }
            Opcion { text: "Plegar todas las carpetas"; onTriggered: ventana.boveda.arbol.plegarTodo() }
            Opcion { text: "Cerrar la bóveda"; visible: ventana.hayBoveda && !ventana.boveda.suelta; onTriggered: ventana.cerrarBoveda() }
            Opcion { text: "Recuperar una nota borrada…"; enabled: !ventana.boveda.esEjemplo; onTriggered: ventana.dlg(cBorradas).open() }
            Opcion { text: "Ajustes…"; atajo: ventana.teclasDe("ajustes"); onTriggered: ventana.dlg(cAjustes).open() }
        }
    }
    Component {
        id: cMenuNota
        Menus {
            id: menuNota
            onVisibleChanged: ventana.menuVisto = visible ? "nota" : ""
            tope: ventana.width
            Opcion { text: "Guardar"; atajo: ventana.teclasDe("guardar"); enabled: ventana.nota.sinGuardar || ventana.boveda.esSuelta(ventana.nota.ruta); onTriggered: ventana.guardar() }
            Opcion { text: "Guardar como…"; atajo: ventana.teclasDe("guardar-como"); enabled: ventana.abierta; onTriggered: ventana.guardarComo() }
            Opcion { text: "Exportar…"; enabled: ventana.abierta && !ventana.nota.pdf && !exportador.ocupado; onTriggered: ventana.pedirExportar(ventana.nota.ruta) }
            Opcion { text: "Compartir…"; visible: ventana.externos.android; enabled: ventana.abierta; onTriggered: Qt.callLater(ventana.compartir) }
            Opcion { text: "Adjuntar archivos…"; atajo: ventana.teclasDe("adjuntar"); visible: !ventana.nota.externa; enabled: ventana.abierta && !ventana.nota.soloLectura && !ventana.leyendo; onTriggered: ventana.pedirAdjuntos() }
            Opcion { text: "Nota suelta nueva"; atajo: ventana.teclasDe("nota-suelta"); onTriggered: ventana.notaSuelta() }
            Opcion { text: "Guardar una copia en la bóveda"; visible: ventana.nota.externa; enabled: ventana.boveda.escribible; onTriggered: {
                const de = ventana.nota.ruta, t = ventana.nota.texto(), suelta = ventana.boveda.esSuelta(de)
                const e = ventana.boveda.guardarEnBoveda(suelta ? ventana.boveda.nombreSugerido(t) || "Sin título" : ventana.nota.nombre, t)
                ventana.fallo(e)
                if (e === "" && suelta)
                    ventana.boveda.quitarSuelta(de)
            } }
            Opcion { text: "Anotar…"; atajo: ventana.teclasDe("anotar"); visible: !!ventana.vista && (ventana.vista.anotable || !!ventana.vista.visor); onTriggered: Qt.callLater(ventana.vista.anotar, 0) }
            Opcion { text: "Buscar en la nota…"; atajo: ventana.teclasDe("buscar-en-nota"); enabled: ventana.abierta; onTriggered: ventana.buscarEnNota(false) }
            Opcion { text: "Abrir un archivo…"; atajo: ventana.teclasDe("abrir-archivo"); onTriggered: ventana.pedirArchivo() }
            Opcion { text: "Todas las órdenes…"; atajo: ventana.teclasDe("paleta"); onTriggered: ventana.dlg(cPaleta).open() }
            Opcion { text: "Nueva nota…"; atajo: ventana.teclasDe("nueva-nota"); enabled: ventana.boveda.escribible; onTriggered: ventana.dlg(cNueva).pedir("", false) }
            Opcion { text: "Renombrar…"; atajo: ventana.teclasDe("renombrar"); enabled: ventana.abierta && ventana.boveda.escribible && !ventana.nota.soloLectura && !ventana.nota.externa; onTriggered: ventana.dlg(cRenombrar).pedir(ventana.nota.ruta, false) }
            Opcion { text: "Mover a…"; enabled: ventana.abierta && ventana.boveda.escribible && !ventana.nota.soloLectura && !ventana.nota.externa; onTriggered: ventana.dlg(cMoverA).pedir(ventana.nota.ruta) }
            Opcion { text: "Versiones anteriores…"; enabled: ventana.abierta && !ventana.boveda.esEjemplo; onTriggered: ventana.dlg(cVersiones).open() }
            Opcion { text: "Borrar la nota…"; enabled: ventana.abierta && ventana.boveda.escribible && !ventana.nota.externa; onTriggered: ventana.dlg(cBorrar).pedir(ventana.nota.ruta) }
            Opcion { text: "Dividir a la derecha"; visible: ventana.ancha; atajo: ventana.teclasDe("dividir-derecha"); enabled: ventana.abierta && ventana.ancha; onTriggered: ventana.sesion.dividir(ventana.sesion.grupo, 1) }
            Opcion { text: "Dividir abajo"; visible: ventana.ancha; atajo: ventana.teclasDe("dividir-abajo"); enabled: ventana.abierta && ventana.ancha; onTriggered: ventana.sesion.dividir(ventana.sesion.grupo, 3) }
            Opcion { text: "Cerrar este panel"; visible: paneles.varios; enabled: paneles.varios; onTriggered: ventana.cerrarPestanas(ventana.todasMenos(-1)) }
            Opcion { text: "Juntar todos los paneles"; visible: paneles.varios; enabled: paneles.varios; onTriggered: ventana.sesion.juntar() }
            Opcion { visible: ventana.ancha; text: ventana.modoVisto === 1 ? "Solo editar" : "Editar y leer a la vez"; onTriggered: ventana.ponerModo(ventana.modoVisto === 1 ? 0 : 1) }
            Opcion { text: ventana.vista && ventana.vista.tienePropia ? (ventana.vista.enPropia ? "Ver el texto" : ventana.vista.agenda.es ? "Ver la agenda" : ventana.vista.procesos.es ? "Ver los procesos" : ventana.vista.anotaciones.es ? "Ver las anotaciones" : "Ver las tarjetas") : ventana.leyendo ? "Editar" : "Leer"; atajo: ventana.teclasDe("leer"); onTriggered: ventana.ponerModo(ventana.leyendo ? 0 : 2) }
            Opcion { text: ventana.ajustar ? "No partir las líneas largas" : "Partir las líneas largas"; atajo: ventana.teclasDe("ajuste-linea"); onTriggered: ventana.ponerAjuste(!ventana.ajustar) }
            Opcion { visible: ventana.ancha; text: ventana.numerar ? "Ocultar los números de línea" : "Mostrar los números de línea"; onTriggered: ventana.ponerNumeros(!ventana.numerar) }
            Opcion { text: "Ajustes…"; atajo: ventana.teclasDe("ajustes"); onTriggered: ventana.dlg(cAjustes).open() }
        }
    }
    Component {
        id: cMenu
        Menus {
            id: menu
            objectName: "menu"
            tope: ventana.width
            Opcion { text: "Cortar"; atajo: "Ctrl+X"; enabled: !!ventana.editor && ventana.editor.selectedText !== "" && !ventana.editor.readOnly; onTriggered: ventana.editor.cut() }
            Opcion { text: "Copiar"; atajo: "Ctrl+C"; enabled: !!ventana.editor && ventana.editor.selectedText !== ""; onTriggered: ventana.editor.copy() }
            Opcion {
                readonly property bool hay: !!ventana.vista && ventana.vista.ayudas.tablaElegida()
                visible: hay
                text: "Copiar para Excel"
                onTriggered: if (ventana.vista.ayudas.copiarTabla()) ventana.avisar("Copiado: ya se puede pegar en Excel.")
            }
            Opcion { text: "Pegar"; atajo: "Ctrl+V"; enabled: !!ventana.editor && ventana.editor.canPaste; onTriggered: ventana.vista.ayudas.pegar() }
            Opcion { text: "Seleccionar todo"; atajo: "Ctrl+A"; onTriggered: ventana.editor.selectAll() }
            Opcion { visible: !!ventana.vista && ventana.vista.anotable; text: "Anotar…"; atajo: ventana.teclasDe("anotar"); onTriggered: Qt.callLater(ventana.vista.anotar, 0) }
            Opcion { visible: !!ventana.editor && ventana.editor.selectedText !== ""; text: "Copiar a otras notas…"; onTriggered: ventana.enviar(false) }
            Opcion { visible: !!ventana.editor && ventana.editor.selectedText !== "" && !ventana.editor.readOnly; text: "Mover a otras notas…"; onTriggered: ventana.enviar(true) }
        }
    }
    Component {
        id: cMenuTitulo
        Menus {
            id: menuTitulo
            property int linea: -1
            tope: ventana.width
            Opcion { text: "Elegir el apartado"; atajo: ventana.teclasDe("seleccionar-seccion"); onTriggered: ventana.conSeccion(menuTitulo.linea, "elegir") }
            Opcion { text: "Copiarlo"; atajo: ventana.teclasDe("copiar-seccion"); onTriggered: ventana.conSeccion(menuTitulo.linea, "copiar") }
            Opcion { text: "Cortarlo"; atajo: ventana.teclasDe("cortar-seccion"); enabled: !ventana.nota.soloLectura; onTriggered: ventana.conSeccion(menuTitulo.linea, "cortar") }
            Opcion { text: "Copiarlo a otra nota…"; enabled: ventana.boveda.escribible; onTriggered: ventana.conSeccion(menuTitulo.linea, "enviar") }
            Opcion { text: "Moverlo a otra nota…"; enabled: ventana.boveda.escribible && !ventana.nota.soloLectura; onTriggered: ventana.conSeccion(menuTitulo.linea, "mover") }
        }
    }
    Component {
        id: cEmojis
        Emojis {
            onElegido: signo => ventana.vista.ayudas.insertar(signo, 0)
            onClosed: ventana.enfocar()
        }
    }
    Component {
        id: cEnviar
        Enviar {
            boveda: ventana.boveda
            onEnviado: (mover, alFinal, rutas, nuevas) => ventana.enviado(texto, salvo, mover, alFinal, rutas, nuevas)
        }
    }
    Component {
        id: cPdf
        Dialogo {
            id: dlgPdf
            anchura: 720
            property int desde: 0
            property string original: ""
            property bool elegirlo: true
            property var decisiones: ({})
            property bool paginas: true
            property bool verOriginal: false
            readonly property var limpio: ventana.vista ? ventana.vista.ayudas.limpiarPdf(original, paginas, decisiones) : { texto: "", dudas: [] }
            titulo: "Limpiar texto copiado de un PDF"
            principal: botonPdf
            function pedir(donde: int, texto: string, queElegido: bool) { decisiones = {}; paginas = true; verOriginal = false; desde = donde; original = texto; elegirlo = queElegido; problema = ""; open() }
            Interruptor { text: "Quitar los números de página sueltos"; checked: dlgPdf.paginas; onToggled: { dlgPdf.decisiones = {}; dlgPdf.paginas = checked } }
            Interruptor { text: "Ver el original"; checked: dlgPdf.verOriginal; onToggled: dlgPdf.verOriginal = checked }
            Text { width: parent.width; visible: dlgPdf.limpio.dudas.length > 0; wrapMode: Text.Wrap; text: "Estas palabras partidas también podrían llevar guion. Marcadas, se unen sin él."; font.pixelSize: 13; color: tema.tenue }
            ListView {
                width: parent.width
                height: Math.min(contentHeight, 130)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dlgPdf.limpio.dudas.length
                ScrollBar.vertical: ScrollBar {}
                delegate: Interruptor {
                    required property int index
                    readonly property var duda: dlgPdf.limpio.dudas[index] || { sin: "", con: "", unir: true }
                    width: ListView.view.width
                    height: 32
                    text: duda.unir ? duda.sin + "   (o «" + duda.con + "»)" : duda.con + "   (o «" + duda.sin + "»)"
                    checked: duda.unir
                    onToggled: { const d = Object.assign({}, dlgPdf.decisiones); d[index] = checked; dlgPdf.decisiones = d }
                }
            }
            Muestra { text: dlgPdf.verOriginal ? dlgPdf.original : dlgPdf.limpio.texto }
            botones: [
                Boton {
                    id: botonPdf
                    text: "Aplicar"
                    relleno: true
                    enabled: dlgPdf.limpio.texto !== dlgPdf.original
                    onClicked: { if (ventana.vista.ayudas.ponerTrozo(dlgPdf.desde, dlgPdf.original, dlgPdf.limpio.texto, dlgPdf.elegirlo)) { dlgPdf.close(); ventana.enfocar() } else dlgPdf.problema = "La nota ha cambiado mientras tanto: no se ha tocado." }
                },
                Boton { text: "Cancelar"; onClicked: dlgPdf.close() }
            ]
        }
    }
    Component {
        id: cComparar
        Dialogo {
            id: dlgComparar
            anchura: 860
            property string otra: "" // con qué se compara
            property int distintas: 0
            titulo: otra === "" ? "Comparar «" + ventana.nota.titulo + "» con…" : "«" + otra + "» y «" + ventana.nota.titulo + "»"
            mensaje: otra === "" ? "" : distintas === 0 ? "Son iguales." : "Rojo: solo en «" + otra + "». Verde: solo en «" + ventana.nota.titulo + "». " + (distintas === 1 ? "1 línea distinta." : distintas + " líneas distintas.")
            function pedir() { otra = ""; open(); conQue.clear(); filtrar(); conQue.forceActiveFocus() }
            function conPortapapeles() { ver("Portapapeles", ventana.vista.ayudas.portapapeles()); open() }
            function filtrar() { ventana.boveda.filtrarDestinos(conQue.displayText, ventana.nota.ruta, false); notasComparar.primera() }
            function ver(nombre: string, texto: string) { distintas = ventana.boveda.comparar(texto, ventana.nota.texto()); otra = nombre; if (opened) dif.forceActiveFocus() }
            onOpened: if (otra !== "") dif.forceActiveFocus()
            onClosed: { ventana.boveda.comparar("", ""); ventana.enfocar() }
            Campo {
                id: conQue
                objectName: "compararCon"
                visible: dlgComparar.otra === ""
                width: parent.width
                busca: true
                placeholderText: "Buscar una nota"
                resultados: notasComparar
                onDisplayTextChanged: dlgComparar.filtrar()
                onSalir: dlgComparar.close()
            }
            Filas {
                id: notasComparar
                visible: dlgComparar.otra === ""
                width: parent.width
                height: ventana.height * 0.45
                buscador: conQue
                model: ventana.boveda.destinos
                onElegida: (tipo, titulo, n) => dlgComparar.ver(titulo, ventana.boveda.textoDeNota(ventana.boveda.rutaDe(n)))
            }
            Diferencias {
                id: dif
                visible: dlgComparar.otra !== "" && dlgComparar.distintas > 0
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.6)
                model: ventana.boveda.comparacion
            }
            botones: [
                Boton { text: "Cerrar"; relleno: true; onClicked: dlgComparar.close() },
                Boton { visible: dlgComparar.otra !== ""; text: "Con otra nota…"; onClicked: { dlgComparar.otra = ""; conQue.clear(); dlgComparar.filtrar(); conQue.forceActiveFocus() } }
            ]
        }
    }
    Component {
        id: cMenuArbol
        Menus {
            id: menuArbol
            tope: ventana.width
            property string ruta: ""
            property bool esCarpeta: false
            readonly property string dentro: esCarpeta ? ruta : ruta.includes("/") ? ruta.slice(0, ruta.lastIndexOf("/")) : ""
            // Al cerrar lo que se abra desde aquí, el teclado vuelve al árbol.
            onAboutToShow: ventana.desdeArbol = true
            onClosed: Qt.callLater(() => { if (!ventana.visto(cNueva) && !ventana.visto(cRenombrar) && !ventana.visto(cBorrar) && !ventana.visto(cMoverA) && !ventana.visto(cExportar)) ventana.volverAlArbol() })
            readonly property string clase: esCarpeta ? "carpeta" : ventana.boveda.claseDe(ruta)
            readonly property string entera: ventana.boveda.ruta + "/" + ruta
            Opcion { text: "Abrir"; visible: menuArbol.clase !== "nota" && menuArbol.clase !== "texto" && !menuArbol.esCarpeta; onTriggered: { ventana.desdeArbol = false; ventana.abrirRuta(menuArbol.ruta, true, true) } }
            Opcion { text: "Editar como texto"; visible: /\.svg$/i.test(menuArbol.ruta); onTriggered: { ventana.desdeArbol = false; ventana.abrirExterna(menuArbol.entera) } }
            Opcion { text: "Abrir en otra pestaña"; atajo: "Ctrl+Intro"; visible: menuArbol.esCarpeta || menuArbol.clase === "nota" || menuArbol.clase === "texto"; enabled: !menuArbol.esCarpeta; onTriggered: { ventana.desdeArbol = false; ventana.abrirRuta(menuArbol.ruta, true, true) } }
            Opcion { text: "Abrir en un panel a la derecha"; visible: menuArbol.esCarpeta || menuArbol.clase === "nota" || menuArbol.clase === "texto"; enabled: !menuArbol.esCarpeta && ventana.ancha; onTriggered: { ventana.desdeArbol = false; ventana.abrirAlLado(menuArbol.ruta) } }
            Opcion { text: "Abrir con otro programa"; visible: !menuArbol.esCarpeta && !ventana.boveda.esEjemplo; onTriggered: ventana.abrirFuera(menuArbol.entera) }
            Opcion { text: "Copiar el enlace"; visible: !menuArbol.esCarpeta; onTriggered: ventana.copiarEnlace(menuArbol.ruta) }
            Opcion { text: "Compartir…"; visible: !menuArbol.esCarpeta && ventana.externos.android && !ventana.boveda.esEjemplo; onTriggered: ventana.externos.compartirArchivo(menuArbol.entera) }
            Opcion { text: "Exportar a un libro (EPUB)…"; visible: menuArbol.esCarpeta; enabled: !exportador.ocupado; onTriggered: ventana.pedirExportarCarpeta(menuArbol.ruta) }
            Opcion { text: "Exportar…"; visible: menuArbol.clase === "nota"; enabled: !exportador.ocupado; onTriggered: ventana.pedirExportar(menuArbol.ruta) }
            Opcion { text: "Nueva nota aquí…"; enabled: ventana.boveda.escribible; onTriggered: ventana.dlg(cNueva).pedir(menuArbol.dentro, false) }
            Opcion { text: "Nueva carpeta aquí…"; enabled: ventana.boveda.escribible; onTriggered: ventana.dlg(cNueva).pedir(menuArbol.dentro, true) }
            Opcion { text: "Renombrar…"; atajo: "F2"; enabled: ventana.boveda.escribible && menuArbol.ruta !== ""; onTriggered: ventana.dlg(cRenombrar).pedir(menuArbol.ruta, menuArbol.esCarpeta) }
            Opcion { text: "Mover a…"; enabled: ventana.boveda.escribible && menuArbol.ruta !== ""; onTriggered: ventana.dlg(cMoverA).pedir(menuArbol.ruta) }
            Opcion { text: "Borrar…"; atajo: "Supr"; enabled: ventana.boveda.escribible && menuArbol.ruta !== ""; onTriggered: ventana.dlg(cBorrar).pedir(menuArbol.ruta) }
        }
    }
    Component {
        id: cMenuPestana
        Menus {
            id: menuPestana
            tope: ventana.width
            property int pestana: -1
            Opcion { text: "Cerrar"; atajo: ventana.teclasDe("cerrar-pestana"); onTriggered: ventana.cerrarPestanas([menuPestana.pestana]) }
            Opcion { text: "Cerrar las demás"; enabled: ventana.sesion.cuantas > 1; onTriggered: ventana.cerrarPestanas(ventana.todasMenos(menuPestana.pestana)) }
            Opcion { text: "Cerrar las de la derecha"; enabled: menuPestana.pestana < ventana.sesion.cuantas - 1; onTriggered: ventana.cerrarPestanas(ventana.todasMenos(-1).filter(i => i > menuPestana.pestana)) }
            Opcion { text: "Dividir a la derecha"; atajo: ventana.teclasDe("dividir-derecha"); enabled: ventana.ancha; onTriggered: { ventana.sesion.activar(menuPestana.pestana); ventana.sesion.dividir(ventana.sesion.grupo, 1) } }
            Opcion { text: "Dividir abajo"; atajo: ventana.teclasDe("dividir-abajo"); enabled: ventana.ancha; onTriggered: { ventana.sesion.activar(menuPestana.pestana); ventana.sesion.dividir(ventana.sesion.grupo, 3) } }
            Opcion { text: "Mover al panel siguiente"; atajo: ventana.teclasDe("mover-pestana-panel"); enabled: ventana.ancha; onTriggered: { ventana.sesion.activar(menuPestana.pestana); ventana.sesion.llevarAlSiguiente() } }
            Opcion { text: "Duplicar"; onTriggered: { ventana.sesion.activar(menuPestana.pestana); ventana.sesion.duplicar() } }
            Opcion { text: "Reabrir la última cerrada"; atajo: ventana.teclasDe("reabrir-pestana"); enabled: ventana.sesion.puedeReabrir; onTriggered: ventana.sesion.reabrir() }
        }
    }

    // Mensajes cortos que se van solos.
    Rectangle {
        id: nube
        property string texto: ""
        property string letrero: "Deshacer"
        property var accion: null
        property bool grave: false
        readonly property color letra: grave ? "#ffffff" : "#141618"
        z: 50
        visible: false
        anchors { bottom: parent.bottom; bottomMargin: 40; horizontalCenter: paneles.horizontalCenter }
        width: contenidoNube.width + 32
        height: Math.max(46, mensaje.height + 24)
        radius: 8
        color: grave ? tema.negativo : tema.acento
        MouseArea { anchors.fill: parent; onClicked: nube.visible = false }
        Row {
            id: contenidoNube
            anchors.centerIn: parent
            spacing: 10
            Text {
                id: mensaje
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, Math.max(120, paneles.width - 60 - (botonNube.visible ? botonNube.width : 0)))
                text: nube.texto
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.pixelSize: 15
                font.weight: Font.Medium
                color: nube.letra
            }
            Rectangle {
                id: botonNube
                anchors.verticalCenter: parent.verticalCenter
                visible: nube.accion !== null
                width: letraNube.implicitWidth + 28
                height: tema.tactil ? 40 : 30
                radius: 6
                color: sobreNube.containsMouse ? "#2a2e32" : "#141618"
                Text { id: letraNube; anchors.centerIn: parent; text: nube.letrero; font.pixelSize: 14; font.bold: true; color: "#fcfcfc" }
                MouseArea { id: sobreNube; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { nube.visible = false; nube.accion() } }
            }
        }
        Timer { id: apagar; interval: nube.accion ? 10000 : 5000; onTriggered: nube.visible = false }
    }

    // Pantalla de inicio: elegir la carpeta.
    Rectangle {
        id: inicio
        anchors.fill: parent
        color: ventana.color
        visible: !ventana.hayBoveda || ventana.eligiendo
        z: 20

        MouseArea { anchors.fill: parent; hoverEnabled: true }
        Column {
            anchors.centerIn: parent
            width: Math.min(parent.width - 32, 480)
            spacing: 14
            Text { text: "Abrir una bóveda"; font.pixelSize: 24; font.bold: true; color: tema.texto }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: "Se abre en solo lectura. Luego puedes permitir que guarde cambios; para las primeras pruebas, usa una copia de tu bóveda."
                font.pixelSize: 15
                color: tema.tenue
            }
            Text {
                width: parent.width
                visible: text !== ""
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: ventana.boveda.estado === "cargando" ? ventana.boveda.resumen : ventana.boveda.error
                font.pixelSize: 15
                color: ventana.boveda.estado === "cargando" ? tema.acento : tema.negativo
            }
            Campo {
                id: rutaEscrita
                visible: !ventana.externos.android
                width: parent.width
                placeholderText: "Ruta de la carpeta"
                onAccepted: ventana.dejarYLuego([], () => ventana.boveda.abrir(text))
            }
            Flow {
                width: parent.width
                spacing: 8
                enabled: ventana.boveda.estado !== "cargando" || ventana.boveda.sinRed // si no contesta, se puede ir a otra cosa
                Boton { text: "Elegir carpeta…"; relleno: true; visible: selectorQt.status !== Loader.Error; onClicked: if (ventana.externos.android) ventana.pedirBoveda(); else ventana.selector.pedirCarpeta("Elige la carpeta de tu bóveda") }
                Boton { text: "Abrir un archivo…"; onClicked: ventana.pedirArchivo() }
                Boton { text: "Abrir ruta"; visible: !ventana.externos.android; enabled: rutaEscrita.text !== ""; onClicked: ventana.dejarYLuego([], () => ventana.boveda.abrir(rutaEscrita.text)) }
                Boton { text: "Ejemplo"; onClicked: ventana.dejarYLuego([], () => ventana.boveda.abrirEjemplo()) }
                Boton { text: "Volver"; visible: ventana.eligiendo && ventana.hayBoveda; onClicked: ventana.eligiendo = false }
            }
        }
    }

    function rutaDeUrl(u: url): string { return decodeURIComponent(u.toString().replace(/^file:\/\/(\/(?=[A-Za-z]:))?/, "")) }
    Loader {
        id: archivoQt
        active: false
        source: "ElegirArchivo.qml"
        function mostrar(que: string, nombre: string, carpeta: string) {
            active = true
            if (item)
                item.pedir(que, nombre, carpeta)
        }
        Connections {
            target: archivoQt.item
            function onAccepted() {
                const d = archivoQt.item
                if (d.que === "varios")
                    ventana.adjuntarElegidos(d.selectedFiles.map(a => ventana.rutaDeUrl(a)))
                else if (d.que === "notas")
                    ventana.adjuntarElegidos([ventana.rutaDeUrl(d.selectedFile)])
                else if (d.que === "destino")
                    ventana.destinoElegido(ventana.rutaDeUrl(d.selectedFile))
                else
                    ventana.abrirExterna(ventana.rutaDeUrl(d.selectedFile))
            }
        }
    }
    // El selector de carpetas solo se carga si hace falta (y si el sistema lo tiene).
    Loader {
        id: selectorQt
        active: false
        source: "Elegir.qml"
        function mostrar() {
            active = true
            if (item)
                item.open()
        }
        Connections {
            target: selectorQt.item
            function onAccepted() { ventana.carpetaElegida(ventana.rutaDeUrl(selectorQt.item.selectedFolder)) }
        }
    }

    // ---------- Diálogos ----------

    Component {
        id: cPermiso
        Dialogo {
            id: dlgPermiso
            titulo: "Permitir guardar en esta bóveda"
            mensaje: "El programa podrá cambiar, crear, renombrar y borrar notas en:\n" + ventana.boveda.ruta + "\n\nEs una versión de prueba: hazlo primero con una copia. Se recuerda para esta carpeta y se puede quitar en Ajustes."
            botones: [
                Boton { text: "Permitir"; relleno: true; onClicked: { dlgPermiso.close(); ventana.boveda.permitirEscribir(true) } },
                Boton { text: "Cancelar"; onClicked: dlgPermiso.close() }
            ]
        }
    }

    Component {
        id: cPermisoArchivos
        Dialogo {
            id: dlgPermisoArchivos
            titulo: "Permiso para la bóveda"
            mensaje: "Para trabajar con una carpeta entera, Android pide que le des a DOCText Plus «Acceso a todos los archivos».\n\nSe abrirá esa pantalla: actívalo y vuelve atrás. Después elegirás la carpeta. El programa no usa internet."
            principal: botonPermiso
            botones: [
                Boton { id: botonPermiso; text: "Dar permiso"; relleno: true; onClicked: { dlgPermisoArchivos.close(); ventana.externos.pedirPermiso() } },
                Boton { text: "Cancelar"; onClicked: dlgPermisoArchivos.close() }
            ]
        }
    }

    Component {
        id: cSelector
        Dialogo {
            id: dlgSelector
            titulo: "Abrir un archivo con…"
            mensaje: "Android: su selector, con OneDrive si tienes la app.\n\nDOCFiles+: se abre la app; toca allí el archivo y elige DOCText Plus."
            onAboutToShow: siempreEste.checked = false
            function con(n: int) {
                if (siempreEste.checked)
                    prefs.poner("selector", n)
                close()
                ventana.externos.elegirArchivo(n)
            }
            Interruptor { id: siempreEste; text: "Usar siempre el que elija" }
            botones: [
                Boton { text: "Android"; relleno: true; onClicked: dlgSelector.con(1) },
                Boton { text: "DOCFiles+"; relleno: true; onClicked: dlgSelector.con(2) },
                Boton { text: "Cancelar"; onClicked: dlgSelector.close() }
            ]
        }
    }

    Component {
        id: cAjustes
        Ajustes { boveda: ventana.boveda; lista: ventana.losAjustes }
    }

    Component {
        id: cDatos
        Dialogo {
            id: dlgDatos
            titulo: "Snippets, etiquetas y personas"
            mensaje: "Se leen de una carpeta «.doctext», la misma que usa DOCText. Se busca en la bóveda, junto al programa, en la carpeta que elijas y en este equipo: vale la primera que tenga algo.\n\nAhora: " + ventana.boveda.datos.donde + "\n" + ventana.boveda.datos.carpeta
                     + (ventana.boveda.datos.elegida !== "" ? "\n\nCarpeta elegida: " + ventana.boveda.datos.elegida : "")
            botones: [
                Boton { text: "Elegir una carpeta…"; onClicked: { ventana.paraDatos = true; if (!ventana.externos.android) ventana.selector.pedirCarpeta("Elige la carpeta de los datos"); else if (ventana.externos.tienePermiso()) ventana.externos.elegirCarpeta(); else { dlgDatos.close(); ventana.dlg(cPermisoArchivos).open() } } },
                Boton { visible: ventana.boveda.datos.elegida !== ""; text: "Olvidar la elegida"; onClicked: ventana.boveda.datos.elegir("") },
                Boton { text: "Cerrar"; relleno: true; onClicked: dlgDatos.close() }
            ]
        }
    }

    Component {
        id: cReemplazar
        Dialogo {
            id: dlgReemplazar
            readonly property var m: ventana.boveda.reemplazos
            readonly property string cuanto: (m.marcados === 1 ? "1 vez" : m.marcados + " veces") + " en " + (m.notas === 1 ? "1 nota" : m.notas + " notas")
            titulo: panel.sinPoner ? "Quitar «" + panel.buscado + "»" : "Reemplazar «" + panel.buscado + "»"
            mensaje: (panel.sinPoner ? "No has escrito con qué: se quitará " : "Se cambiará ") + cuanto + ".\n\nAntes se guarda la versión de cada nota, y podrás deshacerlo todo de una vez."
            principal: botonReemplazar
            botones: [
                Boton { id: botonReemplazar; text: panel.sinPoner ? "Quitar" : "Reemplazar"; relleno: true; onClicked: { dlgReemplazar.close(); ventana.fallo(ventana.boveda.aplicarCambios()) } },
                Boton { text: "Cancelar"; onClicked: dlgReemplazar.close() }
            ]
        }
    }

    Component {
        id: cEtiqueta
        Dialogo {
            id: dlgEtiqueta
            anchura: 640
            property string vieja: ""
            readonly property var m: ventana.boveda.renombres
            readonly property bool enBase: { ventana.boveda.datos.carpeta; return ventana.boveda.etiquetaEnBase(vieja) }
            readonly property bool puede: problema === "" && nuevo.displayText.trim() !== "" && nuevo.displayText.replace(/^#/, "") !== vieja && !m.buscando && !esperaNombre.running && !m.demasiados && (m.marcados > 0 || (enBase && m.total === 0))
            titulo: "Renombrar #" + vieja
            mensaje: "Cambia también las de dentro (#" + vieja + "/…) y las de las propiedades. El código no se toca."
            function pedir(etiqueta: string) { vieja = etiqueta; problema = ""; open(); nuevo.text = etiqueta; nuevo.enfocarTodo(); mirar() }
            function mirar() { esperaNombre.stop(); problema = ventana.boveda.buscarEtiqueta(vieja, nuevo.displayText) }
            onClosed: ventana.boveda.buscarEtiqueta("", "")
            Campo {
                id: nuevo
                objectName: "nuevaEtiqueta"
                width: parent.width
                placeholderText: "Nombre nuevo"
                resultados: listaEtiqueta
                conIntro: false
                onDisplayTextChanged: esperaNombre.restart()
                onAccepted: { if (esperaNombre.running) dlgEtiqueta.mirar(); if (dlgEtiqueta.puede) botonEtiqueta.clicked() }
                onSalir: dlgEtiqueta.close()
                Timer { id: esperaNombre; interval: 250; onTriggered: dlgEtiqueta.mirar() }
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                visible: text !== ""
                font.pixelSize: 14
                color: tema.tenue
                text: {
                    const n = nuevo.displayText.trim().replace(/^#/, "")
                    if (n === "" || n === dlgEtiqueta.vieja || dlgEtiqueta.problema !== "")
                        return ""
                    if (dlgEtiqueta.m.buscando)
                        return "Buscando…"
                    return (dlgEtiqueta.m.total === 0 ? "No está en ninguna nota." : "")
                        + (dlgEtiqueta.enBase ? (dlgEtiqueta.m.total === 0 ? " " : "") + "También se cambiará en la lista base." : "")
                        + (n.toLowerCase() !== dlgEtiqueta.vieja.toLowerCase() && ventana.boveda.hayEtiqueta(n) ? " #" + n + " ya existe: quedarán unidas." : "")
                }
            }
            Cambios {
                id: listaEtiqueta
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.4)
                buscador: nuevo
                model: dlgEtiqueta.m
                onElegido: (ruta, linea, otra) => { const n = ventana.boveda.notaDe(ruta); dlgEtiqueta.close(); if (n >= 0) ventana.abrirNota(n, linea, otra) }
            }
            botones: [
                Boton {
                    id: botonEtiqueta
                    objectName: "renombrarEtiqueta"
                    text: dlgEtiqueta.m.marcados > 0 ? "Renombrar en " + (dlgEtiqueta.m.notas === 1 ? "1 nota" : dlgEtiqueta.m.notas + " notas") : "Renombrar"
                    relleno: true
                    enabled: dlgEtiqueta.puede
                    onClicked: { const e = ventana.boveda.renombrarEtiqueta(dlgEtiqueta.vieja, nuevo.displayText); if (e === "") dlgEtiqueta.close(); else dlgEtiqueta.problema = e }
                },
                Boton { text: "Cancelar"; onClicked: dlgEtiqueta.close() }
            ]
        }
    }

    Component {
        id: cBovedas
        Dialogo {
            id: dlgBovedas
            titulo: "Bóvedas"
            mensaje: "Cada una recuerda sus pestañas y si se puede guardar en ella. Solo se carga una a la vez."
            property var todas: ventana.boveda.bovedas
            readonly property var vistas: {
                const q = filtroBovedas.displayText.trim()
                const l = todas.map(r => ({ ruta: r, n: q === "" ? 0 : Math.max(ventana.boveda.puntos(q, ventana.nombreDeCarpeta(r)) + 1000, ventana.boveda.puntos(q, r)) }))
                return q === "" ? l : l.filter(x => ventana.boveda.puntos(q, x.ruta) >= 0).sort((a, b) => b.n - a.n)
            }
            onOpened: { filtroBovedas.clear(); if (!tema.tactil) filtroBovedas.forceActiveFocus(); listaBovedas.primera() }
            function ir(ruta: string) { close(); ventana.irABoveda(ruta) }
            Campo {
                id: filtroBovedas
                width: parent.width
                busca: true
                visible: dlgBovedas.todas.length > 1
                placeholderText: "Buscar una bóveda"
                resultados: listaBovedas
                onDisplayTextChanged: Qt.callLater(listaBovedas.primera)
                onSalir: dlgBovedas.close()
            }
            ListaBuscada {
                id: listaBovedas
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.4)
                buscador: filtroBovedas
                model: dlgBovedas.vistas
                onElegidaFila: i => dlgBovedas.ir(dlgBovedas.vistas[i].ruta)
                delegate: Rectangle {
                    id: filaBoveda
                    required property int index
                    required property var modelData
                    readonly property bool esta: modelData.ruta === ventana.boveda.ruta
                    Accessible.role: Accessible.ListItem
                    Accessible.name: ventana.nombreDeCarpeta(modelData.ruta) + (esta ? ", abierta" : "")
                    Accessible.onPressAction: dlgBovedas.ir(modelData.ruta)
                    width: listaBovedas.width
                    height: tema.tactil ? 56 : 46
                    radius: 6
                    color: listaBovedas.senalada === index ? (listaBovedas.activeFocus ? tema.pulsado : tema.marcado) : ratonBoveda.containsMouse ? tema.sobre : "transparent"
                    MouseArea { id: ratonBoveda; anchors.fill: parent; hoverEnabled: true; onClicked: dlgBovedas.ir(filaBoveda.modelData.ruta) }
                    Text { x: 12; y: 6; width: parent.width - 60; text: ventana.nombreDeCarpeta(filaBoveda.modelData.ruta) + (filaBoveda.esta ? "  · abierta" : ""); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 15; font.bold: filaBoveda.esta; color: tema.texto }
                    Text { x: 12; anchors { bottom: parent.bottom; bottomMargin: 6 } width: parent.width - 60; text: filaBoveda.modelData.ruta; textFormat: Text.PlainText; elide: Text.ElideMiddle; font.pixelSize: 12; color: tema.tenue }
                    Boton { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } visible: !filaBoveda.esta; text: "Quitar de la lista (la carpeta no se borra)"; icono: "window-close"; soloIcono: true; onClicked: ventana.boveda.olvidarBoveda(filaBoveda.modelData.ruta) }
                }
            }
            botones: [
                Boton { text: "Abrir otra carpeta…"; onClicked: { dlgBovedas.close(); ventana.pedirBoveda() } },
                Boton { text: "Cerrar"; onClicked: dlgBovedas.close() }
            ]
        }
    }

    Component {
        id: cFuentes
        Fuentes { boveda: ventana.boveda }
    }
    Component {
        id: cExportar
        Exportar { onExportado: (datos, compartir) => ventana.exportar(datos, compartir); onClosed: ventana.volverAlArbol(); android: ventana.externos.android }
    }
    Component {
        id: cContador
        Dialogo {
            id: dlgContador
            titulo: "Contador de caracteres"
            mensaje: ventana.editor && ventana.editor.selectedText !== "" ? "Las líneas elegidas quedarán dentro." : "Pone un bloque que cuenta lo que escribas en él."
            function poner() {
                const n = parseInt(maximo.displayText.replace(/\D/g, ""), 10)
                if (!(n > 0)) {
                    problema = "Escribe un número mayor que 0."
                    return
                }
                prefs.poner("contador-maximo", n)
                close()
                Qt.callLater(() => { ventana.vista.ayudas.insertarContador(n); ventana.enfocar() })
            }
            onAboutToShow: { problema = ""; maximo.text = prefs.valor("contador-maximo", 280) }
            onOpened: { maximo.forceActiveFocus(); maximo.selectAll() }
            Campo { id: maximo; width: parent.width; placeholderText: "Máximo de caracteres"; inputMethodHints: Qt.ImhDigitsOnly; onAccepted: dlgContador.poner() }
            botones: [
                Boton { text: "Insertar"; relleno: true; onClicked: dlgContador.poner() },
                Boton { text: "Cancelar"; onClicked: dlgContador.close() }
            ]
        }
    }
    Component {
        id: cNuevasEn
        Dialogo {
            id: dlgNuevasEn
            titulo: "Carpeta de las notas nuevas"
            mensaje: "Una de la bóveda, por ejemplo «01 INBOX» o «Notas/Entrada». Si no existe, se crea con la primera nota."
            function poner() {
                ventana.nuevasCarpeta = dondeVan.displayText.trim().replace(/^\/+|\/+$/g, "")
                prefs.poner("nuevas-carpeta", ventana.nuevasCarpeta)
                close()
            }
            onAboutToShow: dondeVan.text = ventana.nuevasCarpeta
            onOpened: dondeVan.forceActiveFocus()
            Campo { id: dondeVan; width: parent.width; placeholderText: "Carpeta dentro de la bóveda"; onAccepted: dlgNuevasEn.poner() }
            botones: [
                Boton { text: "Guardar"; relleno: true; onClicked: dlgNuevasEn.poner() },
                Boton { text: "Cancelar"; onClicked: dlgNuevasEn.close() }
            ]
        }
    }
    Component {
        id: cBarra
        Dialogo {
            id: dlgBarra
            titulo: "Barra de botones"
            property var puestos: []
            property var filas: []
            function poner(lista: var) {
                puestos = lista
                ventana.botonesBarra = lista.join(" ")
                prefs.poner("barra-botones", ventana.botonesBarra)
            }
            function repasar() { // los puestos, en su orden, y luego los demás
                filas = puestos.concat(barraMovil.posibles.map(p => p.id).filter(i => !puestos.includes(i))).filter(i => comandos.buscar(i))
            }
            function mover(id: string, paso: int) {
                const l = puestos.slice(), i = l.indexOf(id), j = i + paso
                if (i < 0 || j < 0 || j >= l.length)
                    return
                l[i] = l[j]
                l[j] = id
                poner(l)
                const y = listaBarra.contentY
                repasar()
                listaBarra.contentY = y
            }
            onAboutToShow: { puestos = barraMovil.ids.slice(); repasar() }
            Segmentos {
                width: parent.width
                opciones: [{ texto: "En el móvil" }, { texto: "Siempre" }, { texto: "Nunca" }]
                actual: ventana.cuandoBarra
                onElegida: n => { ventana.cuandoBarra = n; prefs.poner("barra", n) }
            }
            Item {
                width: parent.width
                height: 38
                Text { anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter } text: "Tamaño"; font.pixelSize: 15; color: tema.texto }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    function poner(n: int) { ventana.altoBarra = Math.max(36, Math.min(72, n)); prefs.poner("barra-alto", ventana.altoBarra) }
                    Boton { visible: ventana.altoBarra !== 50; text: "Normal"; onClicked: parent.poner(50) }
                    Boton { text: "−"; enabled: ventana.altoBarra > 36; onClicked: parent.poner(ventana.altoBarra - 4) }
                    Text { anchors.verticalCenter: parent.verticalCenter; width: 28; horizontalAlignment: Text.AlignHCenter; text: ventana.altoBarra; font.pixelSize: 15; font.bold: true; color: tema.texto }
                    Boton { text: "+"; enabled: ventana.altoBarra < 72; onClicked: parent.poner(ventana.altoBarra + 4) }
                }
            }
            Interruptor { width: parent.width; text: "Todos a la vista, en varias filas"; checked: ventana.filasBarra; onToggled: { ventana.filasBarra = checked; prefs.poner("barra-filas", checked) } }
            ListView {
                id: listaBarra
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.5)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dlgBarra.filas
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: filaBarra
                    required property string modelData
                    readonly property bool puesto: dlgBarra.puestos.includes(modelData)
                    width: ListView.view.width
                    height: tema.tactil ? 48 : 38
                    Interruptor {
                        anchors { left: parent.left; right: mandos.left; verticalCenter: parent.verticalCenter }
                        text: comandos.buscar(filaBarra.modelData).nombre
                        checked: filaBarra.puesto
                        onToggled: { dlgBarra.poner(checked ? dlgBarra.puestos.concat([filaBarra.modelData]) : dlgBarra.puestos.filter(i => i !== filaBarra.modelData)); checked = Qt.binding(() => filaBarra.puesto) }
                    }
                    Row {
                        id: mandos
                        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                        visible: filaBarra.puesto
                        Boton { text: "Antes"; icono: "go-up"; soloIcono: true; onClicked: dlgBarra.mover(filaBarra.modelData, -1) }
                        Boton { text: "Después"; icono: "go-down"; soloIcono: true; onClicked: dlgBarra.mover(filaBarra.modelData, 1) }
                    }
                }
            }
            botones: [
                Boton { text: "Cerrar"; relleno: true; onClicked: dlgBarra.close() },
                Boton { text: "Los de siempre"; onClicked: { dlgBarra.poner(barraMovil.deSiempre.split(" ")); dlgBarra.repasar() } }
            ]
        }
    }

    Component {
        id: cFicha
        Dialogo {
            id: dlgFicha // un snippet o una persona
            property int tipo: 0
            property int cual: -1
            property bool borrando: false
            property var campos: []
            titulo: (tipo === 0 ? (cual < 0 ? "Nuevo snippet" : "Snippet") : cual < 0 ? "Nueva persona" : "Persona")
            function pedir(que: int, indice: int) {
                tipo = que
                cual = indice
                problema = ""
                borrando = false
                campos = [] // siempre campos nuevos
                const c = ventana.boveda.datos.ficha(que, indice)
                if (que === 0 && indice < 0 && ventana.editor)
                    c[1].valor = ventana.editor.selectedText
                campos = c
                open()
            }
            function guardar() {
                const v = []
                for (let i = 0; i < camposFicha.count; ++i)
                    v.push(camposFicha.itemAt(i).valor)
                problema = ventana.boveda.datos.guardar(tipo, cual, v)
                if (problema === "")
                    close()
            }
            onOpened: if (camposFicha.count > 0) camposFicha.itemAt(0).enfocar()
            Flickable {
                width: parent.width
                height: Math.min(columnaFicha.height, ventana.height * 0.5)
                contentHeight: columnaFicha.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Column {
                    id: columnaFicha
                    width: parent.width
                    spacing: 8
                    Repeater {
                        id: camposFicha
                        model: dlgFicha.campos
                        Column {
                            id: uno
                            required property int index
                            required property var modelData
                            readonly property string valor: modelData.largo ? largo.text : corto.text
                            function enfocar() { if (modelData.largo) largo.editor.forceActiveFocus(); else corto.forceActiveFocus() }
                            width: columnaFicha.width
                            spacing: 3
                            Text { text: uno.modelData.nombre; font.pixelSize: 13; color: tema.tenue }
                            Campo { id: corto; visible: !uno.modelData.largo; width: parent.width; text: uno.modelData.valor; onAccepted: dlgFicha.guardar() }
                            CampoLargo { id: largo; visible: uno.modelData.largo; width: parent.width; text: uno.modelData.valor }
                        }
                    }
                }
            }
            Text {
                visible: dlgFicha.tipo === 0
                width: parent.width
                wrapMode: Text.Wrap
                text: "{{cursor}} marca dónde queda el cursor al insertarlo, y {{date}} pone la fecha de hoy."
                font.pixelSize: 13
                color: tema.tenue
            }
            botones: [
                Boton { text: "Guardar"; relleno: true; onClicked: dlgFicha.guardar() },
                Boton {
                    visible: dlgFicha.cual >= 0
                    text: dlgFicha.borrando ? "Sí, borrar" : "Borrar"
                    onClicked: {
                        if (!dlgFicha.borrando) {
                            dlgFicha.borrando = true
                            return
                        }
                        dlgFicha.problema = ventana.boveda.datos.borrar(dlgFicha.tipo, dlgFicha.cual)
                        if (dlgFicha.problema === "")
                            dlgFicha.close()
                    }
                },
                Boton { text: "Cancelar"; onClicked: dlgFicha.close() }
            ]
        }
    }

    Component {
        id: cNueva
        Dialogo {
            id: dlgNueva
            property bool carpeta: false
            titulo: carpeta ? "Nueva carpeta" : "Nueva nota"
            function pedir(donde: string, esCarpeta: bool) {
                carpeta = esCarpeta
                problema = ""
                if (donde === "" && !esCarpeta)
                    donde = ventana.dondeNuevas()
                nombreNueva.text = donde === "" ? "" : donde + "/"
                open()
            }
            function crear() {
                problema = carpeta ? ventana.boveda.crearCarpeta(nombreNueva.text) : ventana.boveda.crear(nombreNueva.text)
                if (problema === "")
                    close()
            }
            onClosed: ventana.volverAlArbol()
            onOpened: { nombreNueva.forceActiveFocus(); nombreNueva.cursorPosition = nombreNueva.length }
            Campo { id: nombreNueva; width: parent.width; placeholderText: "Nombre, o Carpeta/Nombre"; onAccepted: dlgNueva.crear() }
            botones: [
                Boton { text: "Crear"; relleno: true; onClicked: dlgNueva.crear() },
                Boton { text: "Cancelar"; onClicked: dlgNueva.close() }
            ]
        }
    }

    // Lo que cambiará al mover algo.
    component Afectadas: Column {
        id: afectadas
        width: parent ? parent.width : 0
        spacing: 8
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: ventana.boveda.afectadas.cuantas === 0 ? "No hay enlaces que cambiar." : "Se actualizarán los enlaces de estas notas:"
            font.pixelSize: 14
            color: tema.tenue
        }
        Filas {
            width: parent.width
            height: Math.min(contentHeight, 200)
            visible: count > 0
            model: ventana.boveda.afectadas
        }
    }

    Component {
        id: cMover
        Dialogo {
            id: dlgMover
            property string ruta: ""
            property string destino: ""
            function preguntar(que: string, donde: string) {
                ruta = que
                destino = donde
                problema = ""
                open()
            }
            titulo: "Cambiar también los enlaces"
            onClosed: ventana.volverAlArbol()
            mensaje: "De: " + ruta + "\nA: " + destino
            principal: botonMover
            Afectadas {}
            botones: [
                Boton { id: botonMover; text: "Adelante"; relleno: true; onClicked: dlgMover.problema = ventana.boveda.mudar(dlgMover.ruta, dlgMover.destino) },
                Boton { text: "Cancelar"; onClicked: dlgMover.close() }
            ]
        }
    }

    Component {
        id: cRenombrar
        Dialogo {
            id: dlgRenombrar
            property bool visto: false
            property string ruta: ""
            property bool carpeta: false
            titulo: carpeta ? "Renombrar la carpeta" : "Renombrar"
            function pedir(que: string, esCarpeta: bool) {
                ruta = que
                carpeta = esCarpeta
                problema = ""
                const nombre = que.slice(que.lastIndexOf("/") + 1)
                nombreNuevo.text = esCarpeta ? nombre : nombre.replace(/\.(md|markdown)$/i, "")
                visto = false
                open()
            }
            function hacer() {
                if (nombreNuevo.text.includes("/")) {
                    problema = "Es solo el nombre. Para cambiar de carpeta, usa «Mover a…»."
                    return
                }
                const destino = ruta.slice(0, ruta.lastIndexOf("/") + 1) + nombreNuevo.text
                if (!visto) {
                    problema = ventana.boveda.prepararMudanza(ruta, destino)
                    visto = problema === ""
                    if (!visto || ventana.boveda.afectadas.cuantas > 0)
                        return // enseña a qué notas afecta
                }
                problema = ventana.boveda.mudar(ruta, destino)
            }
            onClosed: ventana.volverAlArbol()
            onOpened: {
                nombreNuevo.forceActiveFocus()
                const punto = nombreNuevo.text.lastIndexOf(".")
                nombreNuevo.select(0, !dlgRenombrar.carpeta && ventana.boveda.claseDe(dlgRenombrar.ruta) !== "nota" && punto > 0 ? punto : nombreNuevo.text.length)
            }
            Campo { id: nombreNuevo; width: parent.width; onTextChanged: dlgRenombrar.visto = false; onAccepted: dlgRenombrar.hacer() }
            Afectadas { visible: dlgRenombrar.visto }
            botones: [
                Boton { text: dlgRenombrar.visto ? "Renombrar y cambiar enlaces" : "Renombrar"; relleno: true; onClicked: dlgRenombrar.hacer() },
                Boton { text: "Cancelar"; onClicked: dlgRenombrar.close() }
            ]
        }
    }

    Component {
        id: cBorrar
        Dialogo {
            id: dlgBorrar
            property bool sinPapelera: false
            property string ruta: ""
            property var datos: ({})
            function pedir(que: string) {
                ruta = que
                datos = ventana.boveda.resumenDe(que)
                sinPapelera = false
                problema = ""
                open()
            }
            function cuantos(n: int, uno: string, varios: string): string { return n + " " + (n === 1 ? uno : varios) }
            onClosed: ventana.volverAlArbol()
            titulo: "Borrar «" + ruta.slice(ruta.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "") + "»"
            mensaje: (sinPapelera ? "Aquí no hay papelera. ¿Lo borro para siempre?" : "Irá a la papelera.")
                + (datos.carpeta ? "\nDentro hay " + cuantos(datos.notas, "nota", "notas") + (datos.otros > 0 ? " y " + cuantos(datos.otros, "archivo más", "archivos más") : "") + "." : "")
                + (datos.enlazan > 0 ? "\n" + cuantos(datos.enlazan, "nota enlaza aquí.", "notas enlazan aquí.") : "")
            botones: [
                Boton {
                    id: botonBorrar
                    text: dlgBorrar.sinPapelera ? "Borrar para siempre" : "Borrar"
                    relleno: true
                    onClicked: {
                        // El árbol se queda donde está, con la fila siguiente marcada.
                        const arbol = panel.arbol, vecina = ventana.boveda.arbol.vecina(dlgBorrar.ruta)
                        arbol.quieto = true
                        const e = ventana.boveda.borrar(dlgBorrar.ruta, dlgBorrar.sinPapelera)
                        arbol.quieto = false
                        if (e === "")
                            arbol.marcada = vecina
                        if (e === "sin papelera")
                            dlgBorrar.sinPapelera = true
                        else if (e !== "")
                            dlgBorrar.problema = e
                        else
                            dlgBorrar.close()
                    }
                },
                Boton { text: "Cancelar"; onClicked: dlgBorrar.close() }
            ]
            principal: botonBorrar
        }
    }

    Component {
        id: cAtajos
        Dialogo {
            id: dlgAtajos
            anchura: 640
            property string eligiendo: "" // orden que espera un atajo
            property var filas: []
            titulo: "Atajos de teclado"
            mensaje: "Pulsa en un atajo y luego las teclas nuevas. Supr lo quita y Esc lo deja como estaba."
            closePolicy: eligiendo === "" ? Popup.CloseOnEscape : Popup.NoAutoClose
            function filtrar() {
                const q = filtroAtajos.displayText.trim()
                filas = q === "" ? comandos.lista : comandos.lista.map(c => ({ c, n: ventana.boveda.puntos(q, c.nombre) })).filter(x => x.n >= 0).sort((a, b) => b.n - a.n).map(x => x.c)
                listaAtajos.primera()
            }
            function tecla(e: var) {
                e.accepted = eligiendo !== ""
                if (eligiendo === "")
                    return
                if (e.key === Qt.Key_Escape) {
                    eligiendo = ""
                    return
                }
                if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) {
                    ventana.teclas.poner(eligiendo, "")
                    eligiendo = ""
                    return
                }
                const a = ventana.teclas.deTecla(e.key, e.modifiers)
                if (a === "")
                    return
                const otra = comandos.duenaDe(a, eligiendo)
                if (otra) {
                    problema = ventana.teclas.bonito(a) + " ya es de «" + otra.nombre + "». Cámbialo o quítalo antes."
                    return
                }
                problema = ""
                ventana.teclas.poner(eligiendo, a)
                eligiendo = ""
            }
            onEligiendoChanged: {
                comandos.enPausa = eligiendo !== ""
                if (eligiendo !== "")
                    captura.forceActiveFocus()
                else if (visible)
                    listaAtajos.entrar()
            }
            onAboutToShow: { problema = ""; filtroAtajos.clear(); filtrar() }
            onOpened: if (!tema.tactil) filtroAtajos.forceActiveFocus()
            onClosed: eligiendo = ""
            Item {
                id: captura
                Keys.onShortcutOverride: e => e.accepted = dlgAtajos.eligiendo !== ""
                Keys.onPressed: e => dlgAtajos.tecla(e)
            }
            Campo { id: filtroAtajos; busca: true; resultados: listaAtajos; width: parent.width; placeholderText: "Buscar una orden"; onDisplayTextChanged: dlgAtajos.filtrar(); onSalir: dlgAtajos.close() }
            ListaBuscada {
                id: listaAtajos
                buscador: filtroAtajos
                onElegidaFila: i => { dlgAtajos.problema = ""; dlgAtajos.eligiendo = dlgAtajos.filas[i].id }
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.45)
                model: dlgAtajos.filas
                delegate: Rectangle {
                    id: filaAtajo
                    required property int index
                    radius: 6
                    color: listaAtajos.senalada === index ? (listaAtajos.activeFocus ? tema.pulsado : tema.marcado) : "transparent"
                    required property var modelData
                    readonly property bool esperando: dlgAtajos.eligiendo === modelData.id
                    width: ListView.view.width
                    height: 40
                    Text {
                        anchors { left: parent.left; leftMargin: 8; right: boton.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        text: filaAtajo.modelData.nombre
                        elide: Text.ElideRight
                        font.pixelSize: 14
                        color: tema.texto
                    }
                    Boton {
                        id: boton
                        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        height: 34
                        activo: filaAtajo.esperando
                        text: filaAtajo.esperando ? "Pulsa las teclas…" : ventana.teclas.bonito(comandos.atajoDe(filaAtajo.modelData)) || "Sin atajo"
                        onClicked: { dlgAtajos.problema = ""; dlgAtajos.eligiendo = filaAtajo.esperando ? "" : filaAtajo.modelData.id }
                    }
                }
            }
            botones: [
                Boton { text: "Cerrar"; relleno: true; onClicked: dlgAtajos.close() },
                Boton { text: "Dejar los de siempre"; onClicked: { dlgAtajos.eligiendo = ""; ventana.teclas.restablecerTodo() } }
            ]
        }
    }

    Component {
        id: cLicencias
        Dialogo {
            id: dlgLicencias
            anchura: 640
            titulo: "DOCText Plus " + Qt.application.version
            mensaje: "Hecho con Qt (LGPL 3); en este equipo, la versión " + prefs.versionQt() + ".\n\nIconos y colores: Breeze, © 2014 Uri Herrera y otros, de KDE. LGPL 3 o posterior. Los iconos se tiñen con el color del tema.\n\nLetra del editor: DejaVu Sans Mono, © Bitstream, Inc. y Tavmjong Bah; los cambios de DejaVu son de dominio público.\n\nVista de lectura: md4c, © Martin Mitáš. Licencia MIT."
            botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlgLicencias.close() }
        }
    }

    Component {
        id: cVisor
        Visor {
            compartible: ventana.externos.android
            onFuera: archivo => ventana.abrirFuera(archivo)
            onCopiar: ruta => { close(); ventana.copiarEnlace(ruta) }
            onCompartir: archivo => ventana.externos.compartirArchivo(archivo)
            onComoTexto: archivo => ventana.abrirExterna(archivo)
            onClosed: ventana.enfocar()
        }
    }
    Component {
        id: cCompartir
        Menus {
            tope: ventana.width
            Opcion {
                text: "Como texto"
                onTriggered: {
                    const t = ventana.nota.texto()
                    if (t.trim() === "")
                        ventana.avisar("La nota está vacía: no hay nada que compartir.")
                    else if (t.length > 100000)
                        ventana.avisar("Es demasiado larga para enviarla como texto. Compártela como archivo.")
                    else
                        ventana.externos.compartirTexto(ventana.nota.titulo, t)
                }
            }
            Opcion { text: "Como archivo"; onTriggered: ventana.externos.compartirCopia(ventana.nota.nombre, ventana.nota.texto()) }
        }
    }
    Component {
        id: cSueltas
        Dialogo {
            id: dlgSueltas
            titulo: "Notas sueltas"
            mensaje: todas.length === 0 ? "No hay ninguna. Las notas sueltas las guarda el programa hasta que las pongas donde quieras con «Guardar como»." : "Las guarda el programa. Con «Guardar como» pasan a ser un archivo donde elijas."
            property var todas: []
            onAboutToShow: todas = ventana.boveda.sueltas()
            onOpened: if (todas.length > 0) { listaSueltas.primera(); listaSueltas.forceActiveFocus() }
            function ir(i: int) { const r = todas[i].ruta; close(); ventana.abrirExterna(r) }
            ListaBuscada {
                id: listaSueltas
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.5)
                model: dlgSueltas.todas
                onElegidaFila: i => dlgSueltas.ir(i)
                delegate: Rectangle {
                    id: filaSuelta
                    required property int index
                    required property var modelData
                    width: listaSueltas.width
                    height: tema.tactil ? 56 : 46
                    radius: 6
                    color: listaSueltas.senalada === index ? tema.pulsado : ratonSuelta.containsMouse ? tema.sobre : "transparent"
                    MouseArea { id: ratonSuelta; anchors.fill: parent; hoverEnabled: true; onClicked: dlgSueltas.ir(filaSuelta.index) }
                    Text { x: 12; y: 6; width: parent.width - 60; text: filaSuelta.modelData.titulo; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 15; color: tema.texto }
                    Text { x: 12; anchors { bottom: parent.bottom; bottomMargin: 6 } text: filaSuelta.modelData.fecha; font.pixelSize: 12; color: tema.tenue }
                }
            }
            botones: [
                Boton { text: "Nota suelta nueva"; onClicked: { dlgSueltas.close(); ventana.notaSuelta() } },
                Boton { text: "Cerrar"; onClicked: dlgSueltas.close() }
            ]
        }
    }
    Component {
        id: cBorradas
        Dialogo {
            id: dlgBorradas
            anchura: 760
            property int elegida: -1
            titulo: "Recuperar una nota borrada"
            mensaje: ventana.boveda.borradas.cuantas === 0 ? "No hay ninguna. Aquí salen las notas con versiones guardadas en este equipo que ya no están en la bóveda." : "Se recupera la última versión guardada en este equipo."
            onAboutToShow: { elegida = -1; problema = ""; ventana.boveda.cargarBorradas() }
            ListView {
                width: parent.width
                height: Math.min(contentHeight, 200)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: ventana.boveda.borradas
                ScrollBar.vertical: ScrollBar {}
                delegate: Boton {
                    required property int index
                    required property string titulo
                    required property string detalle
                    width: ListView.view.width
                    height: 38
                    text: titulo + "  ·  " + detalle
                    activo: dlgBorradas.elegida === index
                    onClicked: { dlgBorradas.elegida = index; muestraBorrada.text = ventana.boveda.textoDeBorrada(index) }
                }
            }
            Muestra { id: muestraBorrada; visible: dlgBorradas.elegida >= 0 }
            botones: [
                Boton {
                    text: "Recuperar"
                    relleno: true
                    enabled: dlgBorradas.elegida >= 0 && ventana.boveda.escribible
                    onClicked: { dlgBorradas.problema = ventana.boveda.recuperarBorrada(dlgBorradas.elegida); if (dlgBorradas.problema === "") dlgBorradas.close() }
                },
                Boton { text: "Cerrar"; onClicked: dlgBorradas.close() }
            ]
        }
    }

    component Muestra: Flickable {
        property alias text: contenidoMuestra.text
        width: parent ? parent.width : 0
        height: ventana.height * 0.32
        clip: true
        contentHeight: contenidoMuestra.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Rectangle { anchors.fill: contenidoMuestra; color: tema.vista }
        TextEdit {
            id: contenidoMuestra
            width: parent.width
            padding: 10
            readOnly: true
            selectByMouse: true
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            font.pixelSize: 14
            color: tema.tenue
        }
    }

    // Al decidir algo se sigue con lo que se iba a hacer (cambiar de nota, cerrar…).
    component Decision: Dialogo {
        property bool resuelto: false
        onAboutToShow: { problema = ""; resuelto = false }
        onClosed: if (resuelto) ventana.seguir(); else ventana.pendiente = null
        function listo() { resuelto = true; close() }
    }

    Component {
        id: cPreguntar
        Decision {
            id: dlgPreguntar
            titulo: "Hay cambios sin guardar"
            mensaje: "¿Guardo los cambios de «" + ventana.nota.titulo + "»?"
            principal: botonGuardar
            botones: [
                Boton { id: botonGuardar; text: "Guardar"; relleno: true; onClicked: { if (ventana.nota.guardar()) dlgPreguntar.listo(); else { const p = ventana.pendiente; dlgPreguntar.close(); ventana.pendiente = p; ventana.decidir() } } },
                Boton { text: "No guardar"; onClicked: { ventana.nota.descartar(); dlgPreguntar.listo() } },
                Boton { text: "Volver"; onClicked: dlgPreguntar.close() }
            ]
        }
    }

    Component {
        id: cError
        Decision {
            id: dlgError
            titulo: "No se ha podido guardar"
            mensaje: ventana.nota.error + "\n\nEl texto está a salvo en este equipo: puedes seguir y te lo ofreceré al volver a abrir la nota."
            botones: [
                Boton { text: "Reintentar"; relleno: true; onClicked: if (ventana.nota.guardar()) dlgError.listo(); else dlgError.problema = "Sigue sin poderse guardar." },
                Boton { text: "Guardar como…"; visible: ventana.nota.direccion; onClicked: { dlgError.close(); ventana.guardarComo() } },
                Boton { text: "Seguir y decidir luego"; visible: ventana.pendiente !== null; onClicked: if (ventana.nota.aparcar()) dlgError.listo(); else dlgError.problema = "Tampoco se puede guardar la copia. Copia el texto a mano." },
                Boton { text: "Volver"; onClicked: dlgError.close() }
            ]
        }
    }

    Component {
        id: cBorrada
        Decision {
            id: dlgBorrada
            titulo: "La nota ya no está"
            mensaje: ventana.nota.direccion ? "Android ya no deja abrir el archivo original de «" + ventana.nota.titulo + "», pero lo que escribiste está aquí. Guárdalo en un archivo, o copia el texto."
                   : "«" + ventana.nota.titulo + "» se ha borrado o movido fuera del programa. Aquí sigue su texto."
            botones: [
                Boton { text: "Guardar como…"; relleno: true; visible: ventana.nota.direccion; onClicked: { dlgBorrada.close(); ventana.guardarComo() } },
                Boton { text: "Volver a crearla"; relleno: true; visible: !ventana.nota.direccion; enabled: ventana.boveda.escribible || ventana.nota.externa; onClicked: if (ventana.nota.quedarseLaMia()) dlgBorrada.listo(); else dlgBorrada.problema = ventana.nota.error },
                Boton { text: "Cerrarla"; onClicked: { ventana.nota.descartar(); if (!ventana.pendiente) ventana.pendiente = () => ventana.sesion.cerrar(ventana.sesion.activa); dlgBorrada.listo() } },
                Boton { text: "Volver"; onClicked: dlgBorrada.close() }
            ]
        }
    }

    Component {
        id: cConflicto
        Decision {
            id: dlgConflicto
            anchura: 720
            titulo: "Dos versiones de «" + ventana.nota.titulo + "»"
            mensaje: "Rojo: lo que tienes aquí. Verde: lo que hay en el disco. Elijas lo que elijas, la otra queda en «Versiones anteriores»."
            Diferencias {
                width: parent.width
                height: Math.min(contentHeight, ventana.height * 0.42)
                model: ventana.nota.diferencias
            }
            botones: [
                Boton { text: "Quedarme con la mía"; relleno: true; onClicked: if (ventana.nota.quedarseLaMia()) dlgConflicto.listo(); else dlgConflicto.problema = ventana.nota.error },
                Boton { text: "Quedarme con la del disco"; onClicked: { ventana.nota.quedarseLaDelDisco(); dlgConflicto.listo() } },
                Boton { text: "Guardar la mía como otra nota"; visible: !ventana.nota.direccion; onClicked: if (ventana.nota.guardarAparte() !== "") dlgConflicto.listo(); else dlgConflicto.problema = ventana.nota.error },
                Boton { text: "Decidir luego"; onClicked: { if (ventana.pendiente === null) dlgConflicto.close(); else if (ventana.nota.aparcar()) dlgConflicto.listo(); else dlgConflicto.problema = "No se puede guardar la copia de recuperación." } }
            ]
        }
    }

    Component {
        id: cVersiones
        Dialogo {
            id: dlgVersiones
            anchura: 760
            property int elegida: -1
            titulo: "Versiones anteriores"
            mensaje: ventana.nota.versiones.cuantas === 0 ? "Aún no hay ninguna. Se guardan en este equipo al ir cambiando la nota." : "Se guardan en este equipo, fuera de la bóveda."
            onAboutToShow: { elegida = -1; ventana.nota.cargarVersiones() }
            ListView {
                id: listaVersiones
                width: parent.width
                height: Math.min(contentHeight, 170)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: ventana.nota.versiones
                ScrollBar.vertical: ScrollBar {}
                delegate: Boton {
                    required property int index
                    required property string titulo
                    required property string detalle
                    width: ListView.view.width
                    height: 38
                    text: titulo + "  ·  " + detalle
                    activo: dlgVersiones.elegida === index
                    onClicked: { dlgVersiones.elegida = index; muestra.text = ventana.nota.textoDeVersion(index) }
                }
            }
            Muestra { id: muestra; visible: dlgVersiones.elegida >= 0 }
            botones: [
                Boton {
                    text: "Volver a esta versión"
                    relleno: true
                    enabled: dlgVersiones.elegida >= 0 && !ventana.nota.soloLectura && !ventana.nota.conflicto && !ventana.nota.borradaFuera
                    onClicked: { ventana.nota.restaurarVersion(dlgVersiones.elegida); dlgVersiones.close() }
                },
                Boton { text: "Cerrar"; onClicked: dlgVersiones.close() }
            ]
        }
    }
}
