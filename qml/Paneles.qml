import QtQuick

// Los paneles de notas, los bordes que los separan y el arrastre de pestañas entre ellos.
Item {
    id: paneles

    required property var sesion
    required property var boveda
    property bool ancha: true
    property bool ajustar: true
    property bool numerar: true
    property var opciones: null
    property var comandos: null
    property var busqueda: null
    property bool izquierdaVista: false
    property bool derechaVista: false
    property bool menuAbierto: false
    readonly property bool varios: sesion.grupos.cuantos > 1

    signal alternarIzquierda()
    signal alternarDerecha()
    signal menuNota(var boton)
    signal menuPestana(int pestana, var debajo)
    signal menuTexto()
    signal cerrarPedido(int pestana)
    signal carpetaPulsada(string carpeta)
    signal enlacePulsado(int posicion)
    signal renombrar(string ruta, string nombre)
    signal enlaceLeido(string enlace, bool nueva, int linea)
    signal sitioPedido(string archivo, string ancla, string cita)
    signal anotacionesPedidas(string archivo)
    signal anotacionPulsada(string archivo, string id)
    signal anotarPdfPedido(string archivo, var datos)
    signal buscarPedido(string texto)
    signal filtroQuitado()
    signal aAgenda(string etiqueta, string texto)
    signal aviso(string texto, bool conDeshacer, bool grave)

    // En una ventana estrecha no caben las dos cosas a la vez.
    function modoDe(grupo: var): int { return !grupo ? 0 : grupo.modo === 1 && !ancha ? 0 : grupo.modo }
    function ponerModo(grupo: var, modo: int) {
        const v = vistaDe(grupo)
        if (v)
            v.enBlanco = false
        if (v && v.tienePropia) {
            v.ponerPropio(modo)
            return
        }
        if (grupo)
            grupo.modo = modo
    }

    function panelDe(grupo: var): var {
        for (let i = 0; i < celdas.count; ++i) {
            const p = celdas.itemAt(i)
            if (p && p.grupo === grupo)
                return p
        }
        return null
    }
    function vistaDe(grupo: var): var {
        for (let i = 0; i < vistas.count; ++i) {
            const v = vistas.itemAt(i)
            if (v && v.vista.grupo === grupo)
                return v
        }
        return null
    }
    // La vista del panel con el foco. «version» cambia cuando cambian de sitio.
    property int version: 0
    readonly property var vista: { version; vistas.count; return vistaDe(sesion.grupo) }
    readonly property var editor: vista ? vista.texto : null

    clip: true

    Repeater {
        id: celdas
        model: paneles.sesion.grupos
        PanelNotas {
            readonly property rect sitio: paneles.ancha ? grupo.zona : Qt.rect(0, 0, 1, 1) // estrecha: uno cada vez
            x: Math.round(sitio.x * paneles.width)
            y: Math.round(sitio.y * paneles.height)
            width: Math.round((sitio.x + sitio.width) * paneles.width) - x
            height: Math.round((sitio.y + sitio.height) * paneles.height) - y
            visible: paneles.ancha || grupo.enfocado
            sesion: paneles.sesion
            boveda: paneles.boveda
            vista: { paneles.version; vistas.count; return paneles.vistaDe(grupo) }
            ancha: paneles.ancha
            varios: paneles.varios
            modo: vista && vista.tienePropia ? vista.modoPropio : vista && vista.enBlanco ? 0 : paneles.modoDe(grupo)
            onModoPedido: m => paneles.ponerModo(grupo, m)
            conIzquierda: sitio.x < 0.001 && sitio.y < 0.001
            conDerecha: sitio.x + sitio.width > 0.999 && sitio.y < 0.001
            izquierdaVista: paneles.izquierdaVista
            derechaVista: paneles.derechaVista
            menuAbierto: paneles.menuAbierto
            onAlternarIzquierda: paneles.alternarIzquierda()
            onAlternarDerecha: paneles.alternarDerecha()
            onMenuPedido: boton => paneles.menuNota(boton)
            onMenuPestana: (i, debajo) => paneles.menuPestana(i, debajo)
            onCerrarPedido: i => paneles.cerrarPedido(i)
            onCarpetaPulsada: c => paneles.carpetaPulsada(c)
            onSeccionPulsada: linea => { if (vista) { vista.irALinea(linea); vista.enfocar() } }
            onArrastrada: (i, x, y) => arrastre.seguir(grupo, i, mapToItem(paneles, x, y))
            onSoltada: vale => arrastre.soltar(vale)
        }
    }

    Repeater {
        id: vistas
        model: paneles.sesion.vistas
        Vista {
            id: una
            readonly property var panel: { celdas.count; return vista.grupo ? paneles.panelDe(vista.grupo) : null }
            sesion: paneles.sesion
            visible: panel !== null && panel.visible
            // Sin panel se queda como estaba: no hay que volver a medirla.
            property rect ultima: Qt.rect(0, 0, 400, 300)
            readonly property rect sitio: panel ? Qt.rect(panel.x, panel.y + panel.arriba, panel.width, panel.height - panel.arriba) : ultima
            onSitioChanged: if (panel) ultima = sitio
            x: sitio.x
            y: sitio.y
            width: Math.max(1, sitio.width)
            height: Math.max(1, sitio.height)
            ajustar: paneles.ajustar
            numerar: paneles.numerar
            cabe: paneles.ancha && width > 560
            opciones: paneles.opciones
            comandos: paneles.comandos
            busqueda: paneles.busqueda
            boveda: paneles.boveda
            editable: paneles.boveda.escribible && !documento.soloLectura && !documento.externa
            // Una nota vacía se abre para escribir, aunque en este panel se esté leyendo.
            property bool enBlanco: false
            onVisibleChanged: mirarSiVacia()
            function mirarSiVacia() { enBlanco = visible && paneles.modoDe(vista.grupo) === 2 && documento.texto().trim() === "" }
            modo: ayudas.prosa && !tienePropia && !enBlanco ? paneles.modoDe(vista.grupo || ultimo) : 0
            property var ultimo: null // sin panel, como estaba
            Component.onCompleted: { ultimo = vista.grupo; mirarSiVacia() }
            onEnlaceLeido: (enlace, nueva, linea) => paneles.enlaceLeido(enlace, nueva, linea)
            onAnotacionPulsada: (archivo, id) => paneles.anotacionPulsada(archivo, id)
            onAnotarPdfPedido: (archivo, datos) => paneles.anotarPdfPedido(archivo, datos)
            onAnotacionesPedidas: archivo => paneles.anotacionesPedidas(archivo)
            onSitioPedido: (archivo, ancla, cita) => paneles.sitioPedido(archivo, ancla, cita)
            onEditarPedido: linea => { paneles.ponerModo(vista.grupo, 0); Qt.callLater(() => { irALinea(linea); enfocar() }) }
            onMenuPedido: paneles.menuTexto()
            onEnlacePulsado: posicion => paneles.enlacePulsado(posicion)
            onRenombrar: nombre => paneles.renombrar(documento.ruta, nombre)
            onEnfocada: if (vista.grupo) paneles.sesion.enfocar(vista.grupo)
            onBuscarPedido: texto => paneles.buscarPedido(texto)
            onFiltroQuitado: paneles.filtroQuitado()
            onAAgenda: (etiqueta, texto) => paneles.aAgenda(etiqueta, texto)
            onAviso: (texto, conDeshacer, grave) => paneles.aviso(texto, conDeshacer, grave)
            Connections {
                target: una.vista
                function onCambioGrupo() { if (una.vista.grupo) una.ultimo = una.vista.grupo; ++paneles.version }
            }
        }
    }

    // Panel sin ninguna nota.
    Text {
        anchors.centerIn: parent
        width: parent.width - 40
        visible: paneles.sesion.cuantas === 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: paneles.ancha ? "Elige una nota del árbol o pulsa Ctrl+O" : "Abre el panel de la izquierda para elegir una nota"
        font.pixelSize: 15
        color: tema.tenue
    }

    Repeater { // los bordes: se arrastran para cambiar el tamaño
        model: paneles.ancha ? paneles.sesion.separadores.length : 0
        Item {
            id: borde
            required property int index
            readonly property var dato: paneles.sesion.separadores[index] || { zona: Qt.rect(0, 0, 0, 0), vertical: true }
            readonly property bool vertical: dato.vertical
            z: 3
            x: Math.round(dato.zona.x * paneles.width)
            y: Math.round(dato.zona.y * paneles.height)
            width: vertical ? 1 : dato.zona.width * paneles.width
            height: vertical ? dato.zona.height * paneles.height : 1
            Rectangle { anchors.fill: parent; color: tema.borde }
            Rectangle {
                anchors.centerIn: parent
                width: borde.vertical ? 3 : parent.width
                height: borde.vertical ? parent.height : 3
                color: tema.acento
                visible: raton.containsMouse || raton.pressed
            }
            MouseArea {
                id: raton
                anchors { fill: parent; margins: -4 }
                hoverEnabled: true
                preventStealing: true
                cursorShape: borde.vertical ? Qt.SplitHCursor : Qt.SplitVCursor
                onPositionChanged: e => {
                    if (!pressed)
                        return
                    const p = mapToItem(paneles, e.x, e.y)
                    paneles.sesion.moverSeparador(borde.index, borde.vertical ? p.x / paneles.width : p.y / paneles.height)
                }
            }
        }
    }

    // ---------- Arrastrar una pestaña ----------

    Item {
        id: arrastre
        anchors.fill: parent
        z: 10
        property var de: null      // panel de origen
        property int cual: -1
        property string titulo: ""
        property var sobre: null   // panel sobre el que está
        property int lado: -1      // 0-3: partirlo; 4: dejarla ahí; -1: en su barra o en ningún sitio
        property real px: 0
        property real py: 0

        function seguir(grupo: var, i: int, p: point) {
            if (!de) {
                de = grupo
                cual = i
                titulo = grupo.data(grupo.index(i, 0), Qt.UserRole + 1)
            }
            px = p.x
            py = p.y
            let nuevo = null
            for (let k = 0; k < celdas.count; ++k) {
                const c = celdas.itemAt(k)
                if (c.visible && p.x >= c.x && p.x < c.x + c.width && p.y >= c.y && p.y < c.y + c.height)
                    nuevo = c
                else
                    c.barra.dejar()
            }
            sobre = nuevo
            lado = -1
            if (!nuevo)
                return
            if (p.y - nuevo.y < nuevo.arriba) {
                nuevo.barra.apuntar(nuevo.mapToItem(nuevo.barra, p.x - nuevo.x, 0).x, nuevo.grupo === de ? cual : -1)
                return
            }
            nuevo.barra.dejar()
            // Cerca de un borde lo parte por ahí; en medio, se queda en ese panel.
            const fx = (p.x - nuevo.x) / nuevo.width, fy = (p.y - nuevo.y - nuevo.arriba) / (nuevo.height - nuevo.arriba)
            const d = [fx, 1 - fx, fy, 1 - fy], menor = Math.min(...d)
            lado = menor < 0.28 ? d.indexOf(menor) : 4
            const mismo = nuevo.grupo === de
            if (mismo && (lado === 4 || de.cuantas < 2))
                lado = -1
        }
        function soltar(vale: bool) {
            const g = de, i = cual, a = sobre, l = lado
            const hueco = a ? a.barra.hueco : -1
            de = null
            cual = -1
            sobre = null
            lado = -1
            for (let k = 0; k < celdas.count; ++k)
                celdas.itemAt(k).barra.dejar()
            if (!vale || !g || !a)
                return
            const destino = a.grupo
            // Al acabar este gesto: las barras se rehacen.
            Qt.callLater(() => {
                if (l >= 0 && l < 4)
                    paneles.sesion.dividir(destino, l, g, i)
                else if (l === 4)
                    paneles.sesion.llevar(g, i, destino, destino.cuantas)
                else if (hueco >= 0)
                    paneles.sesion.llevar(g, i, destino, hueco)
            })
        }

        Rectangle { // dónde quedará
            readonly property var p: arrastre.sobre
            readonly property real alto: p ? p.height - p.arriba : 0
            visible: p !== null && arrastre.lado >= 0
            x: p ? p.x + 6 + (arrastre.lado === 1 ? p.width / 2 : 0) : 0
            y: p ? p.y + p.arriba + 6 + (arrastre.lado === 3 ? alto / 2 : 0) : 0
            width: p ? (arrastre.lado < 2 ? p.width / 2 : p.width) - 12 : 0
            height: (arrastre.lado === 2 || arrastre.lado === 3 ? alto / 2 : alto) - 12
            radius: 8
            color: Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, 0.18)
            border.width: 2
            border.color: tema.acento
        }
        Rectangle { // la que se lleva, bajo el ratón
            visible: arrastre.de !== null
            x: Math.max(0, Math.min(arrastre.px + 12, paneles.width - width))
            y: Math.max(0, Math.min(arrastre.py + 6, paneles.height - height))
            width: Math.min(letrero.implicitWidth + 20, 240)
            height: 26
            radius: 6
            color: tema.cabecera
            border.color: tema.acento
            opacity: 0.95
            Text {
                id: letrero
                anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                verticalAlignment: Text.AlignVCenter
                text: arrastre.titulo
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 13
                color: tema.texto
            }
        }
    }
}
