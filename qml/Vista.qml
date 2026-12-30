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
    property bool pideTexto: false
    readonly property bool tienePropia: agenda.es || procesos.es
    readonly property string clavePropia: agenda.es ? "agenda-texto" : "procesos-texto"
    onTienePropiaChanged: if (tienePropia) pideTexto = prefs.valor(clavePropia, false) // como la última vez
    function verTexto(si: bool) { pideTexto = si; prefs.poner(clavePropia, si) }
    property string diaDeAgenda: "" // por dónde iban, para volver
    property int deProcesos: -1
    readonly property bool enAgenda: agenda.es && !pideTexto
    readonly property var agendaVista: cargaAgenda.item
    readonly property alias procesos: procesos // y los procesos, igual
    readonly property bool enProcesos: procesos.es && !agenda.es && !pideTexto
    readonly property var procesosVista: cargaProcesos.item
    readonly property bool enPropia: enAgenda || enProcesos // no se ve el texto
    signal buscarPedido(string texto)
    signal filtroQuitado()
    signal aAgenda(string etiqueta, string texto) // una tarea nueva
    signal aviso(string texto, bool conDeshacer, bool grave)
    // Buscar en la nota: lo que se busca es común a todas; dónde se está buscando, no.
    property var busqueda: null
    property bool hallando: false
    readonly property var hallador: cargaHallador.item
    signal enlaceLeido(string enlace, bool nueva)
    signal editarPedido(int linea)
    signal menuPedido()
    signal enlacePulsado(int posicion)
    signal renombrar(string nombre)
    signal enfocada()

    clip: true

    // Lleva el cursor a esa línea, la deja a la vista y la señala un momento.
    function irALinea(linea: int) {
        if (enAgenda) {
            if (linea >= 0 && agendaVista && agenda.seVe(linea)) {
                agendaVista.mirarLn(linea)
                return
            }
            pideTexto = true
        } else if (enProcesos) {
            pideTexto = true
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
        if (!ajustar && (r.x < carril.contentX + 20 || r.x > carril.contentX + carril.width - 40))
            carril.contentX = Math.max(0, Math.min(r.x - carril.width / 2, carril.contentWidth - carril.width))
    }

    // ---------- Buscar en la nota ----------

    function abrirBuscar(reemplazar: bool) {
        if (enPropia)
            pideTexto = true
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
        if (!ajustar) {
            if (r.x - 20 < carril.contentX)
                carril.contentX = Math.max(0, r.x - 20)
            else if (r.x + 20 > carril.contentX + carril.width)
                carril.contentX = r.x + 20 - carril.width
        }
    }
    // El teclado, a lo que se vea.
    function enfocar() {
        if (enAgenda && agendaVista)
            agendaVista.enfocar()
        else if (enProcesos && procesosVista)
            procesosVista.enfocar()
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
            tema.letra += n
        return true
    }
    onAjustarChanged: carril.contentX = 0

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
        activa: raiz.visible && !raiz.pideTexto
    }
    Loader {
        id: cargaAgenda
        y: raiz.arriba
        width: raiz.width
        height: raiz.height - y
        active: raiz.enAgenda && raiz.visible // la que no se mira no ocupa memoria
        sourceComponent: Agenda {
            Component.onCompleted: { elegido = raiz.diaDeAgenda; empezar() }
            onElegidoChanged: raiz.diaDeAgenda = elegido
            modelo: agenda
            onFiltroQuitado: raiz.filtroQuitado()
            boveda: raiz.boveda
            onEnfocada: raiz.enfocada()
            onBuscarPedido: texto => raiz.buscarPedido(texto)
            onTextoPedido: linea => { raiz.pideTexto = true; Qt.callLater(() => { raiz.irALinea(linea); raiz.enfocar() }) }
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
    }

    VistaProcesos {
        id: procesos
        editor: raiz.texto
        documento: raiz.documento
        boveda: raiz.boveda
        activa: raiz.visible && !raiz.pideTexto && !agenda.es
    }
    Loader {
        id: cargaProcesos
        y: raiz.arriba
        width: raiz.width
        height: raiz.height - y
        active: raiz.enProcesos && raiz.visible
        sourceComponent: Procesos {
            entidad: raiz.deProcesos
            onEntidadChanged: raiz.deProcesos = entidad
            modelo: procesos
            onAAgenda: (etiqueta, texto) => raiz.aAgenda(etiqueta, texto)
            boveda: raiz.boveda
            onEnfocada: raiz.enfocada()
            onBuscarPedido: texto => raiz.buscarPedido(texto)
            onTextoPedido: linea => { raiz.pideTexto = true; Qt.callLater(() => { raiz.irALinea(linea); raiz.enfocar() }) }
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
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
        y: raiz.arriba
        width: raiz.puesto === 1 ? Math.floor(raiz.width / 2) : raiz.width // al leer no cambia: no hay que volver a medir el texto
        height: raiz.height - y
        visible: raiz.puesto !== 2 && !raiz.enPropia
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
            ScrollBar.horizontal: BarraLado { visible: !raiz.ajustar }
            function rodarDeLado(cuanto: real): bool { // Mayús + rueda
                if (raiz.ajustar)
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
                rightPadding: 16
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
                guias: !!raiz.opciones && raiz.opciones.guias
                numerar: !raiz.opciones || raiz.opciones.listas
                colorGuia: tema.borde
                colorRama: tema.acento
                onCambioPliegues: numeros.recolocar()
                onTocandoChanged: if (!tocando) raiz.seguirCursor()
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
                width: raiz.ajustar ? carril.width : Math.max(carril.width, largo + 40)
                height: Math.max(implicitHeight, carril.height - y)
                textFormat: TextEdit.PlainText
                readOnly: raiz.documento.soloLectura
                wrapMode: raiz.ajustar ? TextEdit.Wrap : TextEdit.NoWrap
                selectByMouse: true
                persistentSelection: true
                activeFocusOnPress: !tema.tactil // con el dedo, solo al tocar, no al desplazar: lo lleva Ayudas
                font.family: tema.letraEditor
                font.pixelSize: tema.letra
                color: tema.texto
                selectionColor: tema.seleccion
                selectedTextColor: tema.texto
                leftPadding: raiz.opciones && raiz.opciones.nivel === "izquierda" ? 22 : 16
                rightPadding: 16
                topPadding: 6
                bottomPadding: 40
                tabStopDistance: medida.advanceWidth * 4
                TextMetrics { id: medida; font: editor.font; text: " " }
                onActiveFocusChanged: if (activeFocus) raiz.enfocada()
                onCursorRectangleChanged: raiz.seguirCursor()
                onCursorPositionChanged: numeros.recolocar()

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
    Rectangle { x: edicion.width; width: 1; height: parent.height; z: 1; color: tema.borde; visible: raiz.puesto === 1 && !raiz.enPropia }

    Loader { // la lectura: solo mientras se ve
        id: carga
        x: raiz.puesto === 1 ? edicion.width + 1 : 0
        y: raiz.arriba
        width: raiz.width - x
        height: raiz.height - y
        active: raiz.puesto > 0 && raiz.visible && !raiz.enPropia
        sourceComponent: Leer {
            boveda: raiz.boveda
            documento: raiz.documento
            onMovida: raiz.seguirLectura()
            onCambiada: if (raiz.puesto === 1 && !raiz.mandaLectura) Qt.callLater(raiz.llevarLectura)
            onEnfocada: raiz.enfocada()
            onEnlace: (cual, nueva) => raiz.enlaceLeido(cual, nueva)
            onEditarEn: linea => raiz.editarPedido(linea)
        }
        onLoaded: { raiz.llevarLectura(); Qt.callLater(() => { if (!raiz.mandaLectura) raiz.llevarLectura() }) }
    }
}
