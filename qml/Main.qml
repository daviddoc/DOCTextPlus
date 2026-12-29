import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: ventana

    required property var boveda
    required property var sesion
    required property var selector
    required property var teclas
    readonly property var nota: sesion.actual
    property bool eligiendo: false
    property bool saliendo: false
    property bool avisoLectura: true
    property var pendiente: null // lo que se iba a hacer cuando hubo que preguntar
    readonly property bool ancha: width >= 720
    readonly property bool hayBoveda: boveda.estado === "lista"
    readonly property bool abierta: nota.ruta !== ""

    width: 1100
    height: 720
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: abierta ? (nota.sinGuardar ? "• " : "") + nota.titulo + " - DOCText Plus" : "DOCText Plus"
    color: tema.vista

    // La vista (editor) de la pestaña activa.
    readonly property var vista: {
        const n = vistas.count
        for (let i = 0; i < n; ++i) {
            const v = vistas.itemAt(i)
            if (v && v.documento === nota)
                return v
        }
        return null
    }
    readonly property var editor: vista ? vista.texto : null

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

    function avisar(texto: string) {
        nube.texto = texto
        nube.visible = texto !== ""
        apagar.restart()
    }

    function cerrarPestanas(cuales: var) {
        const rutas = sesion.rutasDe(cuales)
        dejarYLuego(rutas, () => {
            for (const i of cuales.slice().sort((a, b) => b - a))
                sesion.cerrar(i)
        })
    }
    function todasMenos(i: int): var {
        return Array.from({ length: sesion.cuantas }, (_, k) => k).filter(k => k !== i)
    }

    function abrirRuta(ruta: string, nueva: bool) {
        cajon.close()
        sesion.abrir(ruta, nueva)
        enfocar()
        if (nota.conflicto)
            decidir()
    }
    function enfocar() {
        if (ancha && editor)
            editor.forceActiveFocus()
    }

    // Mover o renombrar: si cambia enlaces de otras notas, lo enseña antes.
    function mover(ruta: string, carpeta: string) {
        const nombre = ruta.slice(ruta.lastIndexOf("/") + 1)
        const destino = carpeta === "" ? nombre : carpeta + "/" + nombre
        const e = boveda.prepararMudanza(ruta, destino)
        if (e !== "") {
            avisar(e)
            return
        }
        if (boveda.afectadas.cuantas > 0)
            dlgMover.preguntar(ruta, destino)
        else
            avisar(boveda.mudar(ruta, destino))
    }

    function decidir() {
        if (nota.conflicto) {
            nota.prepararConflicto()
            dlgConflicto.open()
        } else if (nota.borradaFuera) {
            dlgBorrada.open()
        } else if (nota.error !== "") {
            dlgError.open()
        } else {
            dlgPreguntar.open()
        }
    }

    function seguir() {
        const accion = pendiente
        pendiente = null
        if (accion)
            accion()
    }

    function abrirNota(n: int, linea: int, nueva: bool) {
        abrirRuta(boveda.rutaDe(n), nueva)
        if (linea >= 0 && vista)
            vista.irALinea(linea)
    }

    function buscar() {
        if (!ancha)
            cajon.open()
        panel.irABuscar("")
    }

    onClosing: cierre => {
        if (saliendo)
            return
        cierre.accepted = false
        dejarYLuego([], () => {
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
        function onNotaCreada(ruta) {
            ventana.abrirRuta(ruta, ventana.sesion.cuantas > 0)
        }
    }
    Connections {
        target: ventana.sesion
        function onAparte(titulo) { ventana.avisar("«" + titulo + "» no se ha podido guardar: sigue abierta en su pestaña.") }
        function onCambioActual() { ventana.enfocar() }
    }
    Connections {
        target: ventana.selector
        function onElegida(carpeta) { ventana.dejarYLuego([], () => ventana.boveda.abrirUrl(carpeta)) }
        function onSinPortal() { selectorQt.mostrar() }
    }

    Comandos {
        id: comandos
        teclas: ventana.teclas
        lista: {
            const b = ventana.boveda, s = ventana.sesion
            const hay = () => ventana.hayBoveda, abierta = () => ventana.abierta
            const escribe = () => ventana.hayBoveda && b.escribible
            const editable = () => escribe() && ventana.abierta && !ventana.nota.soloLectura
            return [
                { id: "abrir-rapido", nombre: "Abrir una nota", atajo: "Ctrl+O", cuando: hay, hacer: () => rapida.open() },
                { id: "paleta", nombre: "Paleta de comandos", atajo: "Ctrl+P", hacer: () => paleta.open() },
                { id: "buscar-global", nombre: "Buscar en todas las notas", atajo: "Ctrl+Shift+F", cuando: hay, hacer: () => ventana.buscar() },
                { id: "mostrar-archivos", nombre: "Ir al árbol de notas", atajo: "Ctrl+Shift+E", cuando: hay, hacer: () => { panelVisto = true; if (!ventana.ancha) cajon.open(); panel.irANotas() } },
                { id: "explorador", nombre: "Mostrar u ocultar el panel", atajo: "Ctrl+Alt+B", cuando: hay, hacer: () => { if (ventana.ancha) panelVisto = !panelVisto; else cajon.open() } },
                { id: "ver-etiquetas", nombre: "Ver las etiquetas", cuando: hay, hacer: () => ventana.verPanel(2) },
                { id: "ver-ficha", nombre: "Ver la ficha: esquema, enlaces y etiquetas de la nota", cuando: abierta, hacer: () => ventana.verPanel(3) },
                { id: "plegar-arbol", nombre: "Plegar todas las carpetas del árbol", cuando: hay, hacer: () => b.arbol.plegarTodo() },
                { id: "nueva-nota", nombre: "Nueva nota", atajo: "Ctrl+N", cuando: escribe, hacer: () => dlgNueva.pedir("", false) },
                { id: "nueva-carpeta", nombre: "Nueva carpeta", cuando: escribe, hacer: () => dlgNueva.pedir("", true) },
                { id: "guardar", nombre: "Guardar", atajo: "Ctrl+S", cuando: abierta, hacer: () => { if (!ventana.nota.guardar()) ventana.decidir() } },
                { id: "renombrar", nombre: "Renombrar o mover la nota", atajo: "F2", cuando: editable, hacer: () => dlgRenombrar.pedir(ventana.nota.ruta, false) },
                { id: "eliminar", nombre: "Borrar la nota", cuando: () => escribe() && ventana.abierta, hacer: () => dlgBorrar.pedir(ventana.nota.ruta) },
                { id: "historial-nota", nombre: "Versiones anteriores de la nota", cuando: () => ventana.abierta && !b.esEjemplo, hacer: () => dlgVersiones.open() },
                { id: "notas-borradas", nombre: "Recuperar una nota borrada", cuando: () => ventana.hayBoveda && !b.esEjemplo, hacer: () => dlgBorradas.open() },
                { id: "abrir-enlace", nombre: "Abrir el enlace que hay bajo el cursor", atajo: "Alt+Return", cuando: abierta, hacer: () => ventana.seguirEnlace(ventana.editor.cursorPosition, false) },
                { id: "cerrar-pestana", nombre: "Cerrar la pestaña", atajo: "Ctrl+W", cuando: () => s.cuantas > 0, hacer: () => ventana.cerrarPestanas([s.activa]) },
                { id: "reabrir-pestana", nombre: "Reabrir la última pestaña cerrada", atajo: "Ctrl+Shift+T", cuando: () => s.puedeReabrir, hacer: () => s.reabrir() },
                { id: "duplicar-pestana", nombre: "Duplicar la pestaña", atajo: "Ctrl+Alt+Shift+D", cuando: abierta, hacer: () => s.duplicar() },
                { id: "cerrar-otras", nombre: "Cerrar las demás pestañas", cuando: () => s.cuantas > 1, hacer: () => ventana.cerrarPestanas(ventana.todasMenos(s.activa)) },
                { id: "cerrar-derecha", nombre: "Cerrar las pestañas de la derecha", cuando: () => s.activa < s.cuantas - 1, hacer: () => ventana.cerrarPestanas(ventana.todasMenos(-1).filter(i => i > s.activa)) },
                { id: "pestana-siguiente", nombre: "Pestaña siguiente", atajo: "Ctrl+Tab", cuando: () => s.cuantas > 1, hacer: () => s.siguiente(1) },
                { id: "pestana-anterior", nombre: "Pestaña anterior", atajo: "Ctrl+Shift+Tab", cuando: () => s.cuantas > 1, hacer: () => s.siguiente(-1) },
                { id: "atras", nombre: "Atrás: nota anterior en esta pestaña", atajo: "Ctrl+Alt+Left", cuando: () => s.puedeAtras, hacer: () => s.navegar(-1) },
                { id: "adelante", nombre: "Adelante: nota siguiente en esta pestaña", atajo: "Ctrl+Alt+Right", cuando: () => s.puedeAdelante, hacer: () => s.navegar(1) },
                { id: "cambiar-boveda", nombre: "Cambiar de bóveda", atajo: "Ctrl+Alt+O", cuando: hay, hacer: () => { cajon.close(); ventana.eligiendo = true } },
                { id: "recargar", nombre: "Volver a mirar los archivos de la bóveda", cuando: hay, hacer: () => b.refrescar() },
                { id: "ajustes", nombre: "Ajustes", atajo: "Ctrl+,", hacer: () => dlgAjustes.open() },
                { id: "tema", nombre: "Cambiar entre tema claro y oscuro", hacer: () => tema.claro = !tema.claro },
                { id: "licencias", nombre: "Acerca de DOCText Plus y licencias", hacer: () => dlgLicencias.open() },
                { id: "atajos", nombre: "Atajos de teclado", hacer: () => dlgAtajos.open() }
            ]
        }
    }
    property bool panelVisto: true

    function verPanel(cual: int) {
        panelVisto = true
        if (!ancha)
            cajon.open()
        panel.pestana = cual
    }
    function seguirEnlace(posicion: int, callado: bool) {
        const n = boveda.enlaceEn(editor.text, posicion)
        if (n >= 0)
            abrirNota(n, -1, false)
        else if (!callado)
            avisar("Aquí no hay ningún enlace a una nota que exista.")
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

    header: Column {
        visible: ventana.hayBoveda
        Rectangle {
            width: parent.width
            height: 48
            color: tema.cabecera
            RowLayout {
                anchors.fill: parent
                spacing: 0
                Boton { text: "Mostrar u ocultar el panel"; icono: "sidebar-expand-left"; soloIcono: true; onClicked: if (ventana.ancha) ventana.panelVisto = !ventana.panelVisto; else cajon.open() }
                Boton { text: "Atrás"; icono: "go-previous"; soloIcono: true; enabled: ventana.sesion.puedeAtras; onClicked: ventana.sesion.navegar(-1) }
                Boton { text: "Adelante"; icono: "go-next"; soloIcono: true; visible: ventana.ancha; enabled: ventana.sesion.puedeAdelante; onClicked: ventana.sesion.navegar(1) }
                Boton { text: "Abrir una nota"; icono: "document-open"; soloIcono: true; onClicked: rapida.open() }
                Boton { text: "Nueva nota"; icono: "document-new"; soloIcono: true; visible: ventana.boveda.escribible && ventana.ancha; onClicked: dlgNueva.pedir("", false) }
                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    text: ventana.nota.titulo
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 15
                    color: tema.texto
                }
                Text {
                    objectName: "estado"
                    Layout.maximumWidth: ventana.width * 0.35
                    text: ventana.nota.estado
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    color: ventana.nota.error !== "" || ventana.nota.conflicto ? tema.negativo : ventana.nota.sinGuardar ? tema.neutro : tema.tenue
                }
                Boton { text: "Menú"; icono: "application-menu"; soloIcono: true; onClicked: menuNota.popup(ventana.width - 230, 48) }
            }
        }
        Franja {
            visible: ventana.nota.conflicto || ventana.nota.borradaFuera
            grave: true
            texto: ventana.nota.borradaFuera ? "Esta nota se ha borrado o movido fuera del programa."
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
                ? "Quedó texto sin guardar en «" + ventana.boveda.pendientes[0] + "»."
                : "Quedó texto sin guardar en " + ventana.boveda.pendientes.length + " notas. La primera: «" + ventana.boveda.pendientes[0] + "»."
            accion: "Ver"
            onPulsada: ventana.abrirRuta(ventana.boveda.pendientes[0], ventana.sesion.cuantas > 0)
        }
        Franja {
            visible: ventana.avisoLectura && !ventana.boveda.escribible && !ventana.boveda.esEjemplo
            texto: "Bóveda abierta en solo lectura."
            accion: "Permitir guardar…"
            otra: "Ocultar"
            onPulsada: dlgPermiso.open()
            onOtraPulsada: ventana.avisoLectura = false
        }
    }

    Item {
        id: hueco
        width: ventana.ancha && ventana.hayBoveda && ventana.panelVisto ? 320 : 0
        clip: true
        height: parent.height
    }
    Drawer {
        id: cajon
        width: Math.min(ventana.width * 0.88, 400)
        height: ventana.height
        interactive: !ventana.ancha && ventana.hayBoveda
        padding: 0
        background: Rectangle { color: tema.ventana }
        contentItem: Item { id: huecoCajon }
    }
    Panel {
        id: panel
        parent: ventana.ancha ? hueco : huecoCajon
        anchors.fill: parent
        visible: ventana.hayBoveda
        boveda: ventana.boveda
        notaActual: ventana.boveda.notaActual
        rutaActual: ventana.nota.ruta
        onAbrirNota: (n, linea) => ventana.abrirNota(n, linea, false)
        onAbrirRuta: (ruta, nueva) => ventana.abrirRuta(ruta, nueva)
        onMenuPedido: (ruta, carpeta) => { menuArbol.ruta = ruta; menuArbol.carpeta = carpeta; menuArbol.popup() }
        onMover: (ruta, carpeta) => ventana.mover(ruta, carpeta)
        onCambiarBoveda: { cajon.close(); ventana.eligiendo = true }
    }
    onAnchaChanged: if (ancha) cajon.close()

    Rapida {
        id: rapida
        boveda: ventana.boveda
        onAbrirNota: (n, linea, nueva) => ventana.abrirNota(n, linea, nueva)
    }

    Paleta { id: paleta; comandos: comandos; boveda: ventana.boveda }

    Pestanas {
        id: barra
        anchors { left: hueco.right; right: parent.right; top: parent.top }
        height: visible ? 38 : 0
        visible: ventana.hayBoveda && ventana.sesion.cuantas > (ventana.ancha ? 0 : 1)
        sesion: ventana.sesion
        onCerrarPedido: i => ventana.cerrarPestanas([i])
        onMenuPedido: i => { menuPestana.pestana = i; menuPestana.popup() }
    }
    Item {
        id: zona
        anchors { left: hueco.right; right: parent.right; top: barra.bottom; bottom: parent.bottom }
        Repeater {
            id: vistas
            model: ventana.sesion.documentos
            Vista {
                anchors.fill: parent
                sesion: ventana.sesion
                onMenuPedido: menu.popup()
                onEnlacePulsado: posicion => ventana.seguirEnlace(posicion, true)
            }
        }
    }

    component Opcion: MenuItem {
        id: opcion
        implicitWidth: 200
        implicitHeight: 38
        contentItem: Text {
            text: opcion.text
            leftPadding: 8
            font.pixelSize: 14
            color: opcion.enabled ? tema.texto : tema.tenue
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { color: opcion.highlighted && opcion.enabled ? tema.borde : "transparent" }
    }
    Menu {
        id: menuNota
        background: Rectangle { implicitWidth: 220; color: tema.cabecera; radius: 6; border.color: tema.borde }
        Opcion { text: "Todas las órdenes…"; onTriggered: paleta.open() }
        Opcion { text: "Nueva nota…"; enabled: ventana.boveda.escribible; onTriggered: dlgNueva.pedir("", false) }
        Opcion { text: "Renombrar o mover…"; enabled: ventana.abierta && ventana.boveda.escribible && !ventana.nota.soloLectura; onTriggered: dlgRenombrar.pedir(ventana.nota.ruta, false) }
        Opcion { text: "Versiones anteriores…"; enabled: ventana.abierta && !ventana.boveda.esEjemplo; onTriggered: dlgVersiones.open() }
        Opcion { text: "Borrar la nota…"; enabled: ventana.abierta && ventana.boveda.escribible; onTriggered: dlgBorrar.pedir(ventana.nota.ruta) }
        Opcion { text: "Recuperar una borrada…"; enabled: !ventana.boveda.esEjemplo; onTriggered: dlgBorradas.open() }
        Opcion { text: "Ajustes…"; onTriggered: dlgAjustes.open() }
    }
    Menu {
        id: menu
        objectName: "menu"
        background: Rectangle { implicitWidth: 200; color: tema.cabecera; radius: 6; border.color: tema.borde }
        Opcion { text: "Cortar"; enabled: !!ventana.editor && ventana.editor.selectedText !== "" && !ventana.editor.readOnly; onTriggered: ventana.editor.cut() }
        Opcion { text: "Copiar"; enabled: !!ventana.editor && ventana.editor.selectedText !== ""; onTriggered: ventana.editor.copy() }
        Opcion { text: "Pegar"; enabled: !!ventana.editor && ventana.editor.canPaste; onTriggered: ventana.editor.paste() }
        Opcion { text: "Seleccionar todo"; onTriggered: ventana.editor.selectAll() }
    }

    Menu {
        id: menuArbol
        property string ruta: ""
        property bool carpeta: false
        readonly property string dentro: carpeta ? ruta : ruta.includes("/") ? ruta.slice(0, ruta.lastIndexOf("/")) : ""
        background: Rectangle { implicitWidth: 220; color: tema.cabecera; radius: 6; border.color: tema.borde }
        Opcion { text: "Abrir en otra pestaña"; enabled: !menuArbol.carpeta; onTriggered: ventana.abrirRuta(menuArbol.ruta, true) }
        Opcion { text: "Nueva nota aquí…"; enabled: ventana.boveda.escribible; onTriggered: dlgNueva.pedir(menuArbol.dentro, false) }
        Opcion { text: "Nueva carpeta aquí…"; enabled: ventana.boveda.escribible; onTriggered: dlgNueva.pedir(menuArbol.dentro, true) }
        Opcion { text: "Renombrar o mover…"; enabled: ventana.boveda.escribible && menuArbol.ruta !== ""; onTriggered: dlgRenombrar.pedir(menuArbol.ruta, menuArbol.carpeta) }
        Opcion { text: "Borrar…"; enabled: ventana.boveda.escribible && menuArbol.ruta !== ""; onTriggered: dlgBorrar.pedir(menuArbol.ruta) }
    }
    Menu {
        id: menuPestana
        property int pestana: -1
        background: Rectangle { implicitWidth: 220; color: tema.cabecera; radius: 6; border.color: tema.borde }
        Opcion { text: "Cerrar"; onTriggered: ventana.cerrarPestanas([menuPestana.pestana]) }
        Opcion { text: "Cerrar las demás"; enabled: ventana.sesion.cuantas > 1; onTriggered: ventana.cerrarPestanas(ventana.todasMenos(menuPestana.pestana)) }
        Opcion { text: "Cerrar las de la derecha"; enabled: menuPestana.pestana < ventana.sesion.cuantas - 1; onTriggered: ventana.cerrarPestanas(ventana.todasMenos(-1).filter(i => i > menuPestana.pestana)) }
        Opcion { text: "Duplicar"; onTriggered: { ventana.sesion.activar(menuPestana.pestana); ventana.sesion.duplicar() } }
        Opcion { text: "Reabrir la última cerrada"; enabled: ventana.sesion.puedeReabrir; onTriggered: ventana.sesion.reabrir() }
    }

    // Mensajes cortos que se van solos.
    Rectangle {
        id: nube
        property string texto: ""
        z: 50
        visible: false
        anchors { bottom: parent.bottom; bottomMargin: 24; horizontalCenter: parent.horizontalCenter }
        width: Math.min(mensaje.implicitWidth + 32, parent.width - 32)
        height: mensaje.height + 20
        radius: 8
        color: tema.borde
        border.color: tema.borde
        Text { id: mensaje; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.parent.width - 64); text: nube.texto; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: 14; color: tema.texto }
        MouseArea { anchors.fill: parent; onClicked: nube.visible = false }
        Timer { id: apagar; interval: 5000; onTriggered: nube.visible = false }
    }

    Text {
        anchors.centerIn: zona
        width: zona.width - 40
        visible: ventana.hayBoveda && !ventana.abierta && !inicio.visible
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: ventana.ancha ? "Elige una nota de la lista o pulsa Ctrl+O" : "Abre el panel o pulsa la carpeta de arriba para elegir una nota"
        font.pixelSize: 15
        color: tema.tenue
    }

    // Pantalla de inicio: elegir la carpeta.
    Rectangle {
        id: inicio
        anchors.fill: parent
        color: ventana.color
        visible: !ventana.hayBoveda || ventana.eligiendo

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
                id: carpeta
                width: parent.width
                placeholderText: "Ruta de la carpeta"
                onAccepted: ventana.dejarYLuego([], () => ventana.boveda.abrir(text))
            }
            Row {
                spacing: 8
                enabled: ventana.boveda.estado !== "cargando"
                Boton { text: "Elegir carpeta…"; relleno: true; visible: selectorQt.status !== Loader.Error; onClicked: ventana.selector.pedirCarpeta("Elige la carpeta de tu bóveda") }
                Boton { text: "Abrir ruta"; enabled: carpeta.text !== ""; onClicked: ventana.dejarYLuego([], () => ventana.boveda.abrir(carpeta.text)) }
                Boton { text: "Ejemplo"; onClicked: ventana.dejarYLuego([], () => ventana.boveda.abrirEjemplo()) }
                Boton { text: "Volver"; visible: ventana.eligiendo && ventana.hayBoveda; onClicked: ventana.eligiendo = false }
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
            function onAccepted() { ventana.dejarYLuego([], () => ventana.boveda.abrirUrl(selectorQt.item.selectedFolder)) }
        }
    }

    // ---------- Diálogos ----------

    Dialogo {
        id: dlgPermiso
        titulo: "Permitir guardar en esta bóveda"
        mensaje: "El programa podrá cambiar, crear, renombrar y borrar notas en:\n" + ventana.boveda.ruta + "\n\nEs una versión de prueba: hazlo primero con una copia. Se recuerda para esta carpeta y se puede quitar en Ajustes."
        botones: [
            Boton { text: "Permitir"; relleno: true; onClicked: { dlgPermiso.close(); ventana.boveda.permitirEscribir(true) } },
            Boton { text: "Cancelar"; onClicked: dlgPermiso.close() }
        ]
    }

    Dialogo {
        id: dlgAjustes
        titulo: "Ajustes"
        Interruptor {
            text: "Guardado automático"
            checked: ventana.sesion.automatico
            onToggled: ventana.sesion.automatico = checked
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: "Si lo quitas, guarda con Ctrl+S. Al cambiar de nota o cerrar con cambios, te preguntará."
            font.pixelSize: 13
            color: tema.tenue
        }
        Interruptor {
            visible: !ventana.boveda.esEjemplo
            text: "Permitir guardar en esta bóveda"
            checked: ventana.boveda.escribible
            onToggled: {
                if (checked) {
                    dlgAjustes.close()
                    dlgPermiso.open()
                } else {
                    ventana.boveda.permitirEscribir(false)
                }
                checked = Qt.binding(() => ventana.boveda.escribible)
            }
        }
        Interruptor {
            text: "Tema claro"
            checked: tema.claro
            onToggled: tema.claro = checked
        }
        Boton { text: "Atajos de teclado…"; onClicked: { dlgAjustes.close(); dlgAtajos.open() } }
        botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlgAjustes.close() }
    }

    Dialogo {
        id: dlgNueva
        property bool carpeta: false
        titulo: carpeta ? "Nueva carpeta" : "Nueva nota"
        function pedir(donde: string, esCarpeta: bool) {
            carpeta = esCarpeta
            problema = ""
            nombreNueva.text = donde === "" ? "" : donde + "/"
            open()
        }
        function crear() {
            problema = carpeta ? ventana.boveda.crearCarpeta(nombreNueva.text) : ventana.boveda.crear(nombreNueva.text)
            if (problema === "")
                close()
        }
        onOpened: { nombreNueva.forceActiveFocus(); nombreNueva.cursorPosition = nombreNueva.length }
        Campo { id: nombreNueva; width: parent.width; placeholderText: "Nombre, o Carpeta/Nombre"; onAccepted: dlgNueva.crear() }
        botones: [
            Boton { text: "Crear"; relleno: true; onClicked: dlgNueva.crear() },
            Boton { text: "Cancelar"; onClicked: dlgNueva.close() }
        ]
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
        titulo: "Mover"
        mensaje: "De: " + ruta + "\nA: " + destino
        Afectadas {}
        botones: [
            Boton { text: "Mover"; relleno: true; onClicked: { dlgMover.problema = ventana.boveda.mudar(dlgMover.ruta, dlgMover.destino); if (dlgMover.problema === "") dlgMover.close() } },
            Boton { text: "Cancelar"; onClicked: dlgMover.close() }
        ]
    }

    Dialogo {
        id: dlgRenombrar
        property bool visto: false
        property string ruta: ""
        property bool carpeta: false
        titulo: carpeta ? "Renombrar o mover la carpeta" : "Renombrar o mover"
        function pedir(que: string, esCarpeta: bool) {
            ruta = que
            carpeta = esCarpeta
            problema = ""
            nombreNuevo.text = esCarpeta ? que : que.replace(/\.(md|markdown)$/i, "")
            visto = false
            open()
        }
        function hacer() {
            if (!visto) {
                problema = ventana.boveda.prepararMudanza(ruta, nombreNuevo.text)
                visto = problema === ""
                return
            }
            problema = ventana.boveda.mudar(ruta, nombreNuevo.text)
            if (problema === "")
                close()
        }
        onOpened: {
            nombreNuevo.forceActiveFocus()
            nombreNuevo.select(nombreNuevo.text.lastIndexOf("/") + 1, nombreNuevo.text.length)
        }
        Campo { id: nombreNuevo; width: parent.width; onTextChanged: dlgRenombrar.visto = false; onAccepted: dlgRenombrar.hacer() }
        Text {
            width: parent.width
            visible: !dlgRenombrar.visto
            wrapMode: Text.Wrap
            text: "Para moverla, cambia también la carpeta: Carpeta/Nombre."
            font.pixelSize: 14
            color: tema.tenue
        }
        Afectadas { visible: dlgRenombrar.visto }
        botones: [
            Boton { text: dlgRenombrar.visto ? "Renombrar" : "Ver qué cambia"; relleno: true; onClicked: dlgRenombrar.hacer() },
            Boton { text: "Cancelar"; onClicked: dlgRenombrar.close() }
        ]
    }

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
        titulo: "Borrar «" + ruta.slice(ruta.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "") + "»"
        mensaje: (sinPapelera ? "Aquí no hay papelera. ¿Lo borro para siempre?" : "Irá a la papelera.")
            + (datos.carpeta ? "\nDentro hay " + cuantos(datos.notas, "nota", "notas") + (datos.otros > 0 ? " y " + cuantos(datos.otros, "archivo más", "archivos más") : "") + "." : "")
            + (datos.enlazan > 0 ? "\n" + cuantos(datos.enlazan, "nota enlaza aquí.", "notas enlazan aquí.") : "")
        botones: [
            Boton {
                text: dlgBorrar.sinPapelera ? "Borrar para siempre" : "Borrar"
                relleno: true
                onClicked: {
                    const e = ventana.boveda.borrar(dlgBorrar.ruta, dlgBorrar.sinPapelera)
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
    }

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
            filas = comandos.lista.filter(c => q === "" || ventana.boveda.puntos(q, c.nombre) >= 0)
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
        }
        onAboutToShow: { problema = ""; filtroAtajos.clear(); filtrar() }
        onClosed: eligiendo = ""
        Item {
            id: captura
            Keys.onShortcutOverride: e => e.accepted = dlgAtajos.eligiendo !== ""
            Keys.onPressed: e => dlgAtajos.tecla(e)
        }
        Campo { id: filtroAtajos; width: parent.width; placeholderText: "Filtrar"; onDisplayTextChanged: dlgAtajos.filtrar() }
        ListView {
            width: parent.width
            height: Math.min(contentHeight, ventana.height * 0.45)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dlgAtajos.filas
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: filaAtajo
                required property var modelData
                readonly property bool esperando: dlgAtajos.eligiendo === modelData.id
                width: ListView.view.width
                height: 40
                Text {
                    anchors { left: parent.left; right: boton.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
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

    Dialogo {
        id: dlgLicencias
        anchura: 640
        titulo: "DOCText Plus " + Qt.application.version
        mensaje: "Hecho con Qt (LGPL 3).\n\nIconos y colores: Breeze, © 2014 Uri Herrera y otros, de KDE. LGPL 3 o posterior. Los iconos se tiñen con el color del tema.\n\nLetra del editor: DejaVu Sans Mono, © Bitstream, Inc. y Tavmjong Bah; los cambios de DejaVu son de dominio público."
        botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlgLicencias.close() }
    }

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

    Decision {
        id: dlgPreguntar
        titulo: "Hay cambios sin guardar"
        mensaje: "¿Guardo los cambios de «" + ventana.nota.titulo + "»?"
        botones: [
            Boton { text: "Guardar"; relleno: true; onClicked: { if (ventana.nota.guardar()) dlgPreguntar.listo(); else { const p = ventana.pendiente; dlgPreguntar.close(); ventana.pendiente = p; ventana.decidir() } } },
            Boton { text: "No guardar"; onClicked: { ventana.nota.descartar(); dlgPreguntar.listo() } },
            Boton { text: "Volver"; onClicked: dlgPreguntar.close() }
        ]
    }

    Decision {
        id: dlgError
        titulo: "No se ha podido guardar"
        mensaje: ventana.nota.error + "\n\nEl texto está a salvo en este equipo: puedes seguir y te lo ofreceré al volver a abrir la nota."
        botones: [
            Boton { text: "Reintentar"; relleno: true; onClicked: if (ventana.nota.guardar()) dlgError.listo(); else dlgError.problema = "Sigue sin poderse guardar." },
            Boton { text: "Seguir y decidir luego"; visible: ventana.pendiente !== null; onClicked: if (ventana.nota.aparcar()) dlgError.listo(); else dlgError.problema = "Tampoco se puede guardar la copia. Copia el texto a mano." },
            Boton { text: "Volver"; onClicked: dlgError.close() }
        ]
    }

    Decision {
        id: dlgBorrada
        titulo: "La nota ya no está"
        mensaje: "«" + ventana.nota.titulo + "» se ha borrado o movido fuera del programa. Aquí sigue su texto."
        botones: [
            Boton { text: "Volver a crearla"; relleno: true; enabled: ventana.boveda.escribible; onClicked: if (ventana.nota.quedarseLaMia()) dlgBorrada.listo(); else dlgBorrada.problema = ventana.nota.error },
            Boton { text: "Cerrarla"; onClicked: { ventana.nota.descartar(); if (!ventana.pendiente) ventana.pendiente = () => ventana.sesion.cerrar(ventana.sesion.activa); dlgBorrada.listo() } },
            Boton { text: "Volver"; onClicked: dlgBorrada.close() }
        ]
    }

    Decision {
        id: dlgConflicto
        anchura: 720
        titulo: "Dos versiones de «" + ventana.nota.titulo + "»"
        mensaje: "Rojo: lo que tienes aquí. Verde: lo que hay en el disco. Elijas lo que elijas, la otra queda en «Versiones anteriores»."
        ListView {
            width: parent.width
            height: Math.min(contentHeight, ventana.height * 0.42)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: ventana.nota.diferencias
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property string titulo
                required property string tipo
                width: ListView.view.width
                height: renglon.height + 4
                color: tipo === "mia" ? tema.fondoNegativo : tipo === "disco" ? tema.fondoPositivo : "transparent"
                Text {
                    id: renglon
                    x: 8
                    y: 2
                    width: parent.width - 16
                    text: (parent.tipo === "mia" ? "- " : parent.tipo === "disco" ? "+ " : "  ") + parent.titulo
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    color: parent.tipo === "salto" ? tema.tenue : tema.texto
                }
            }
        }
        botones: [
            Boton { text: "Quedarme con la mía"; relleno: true; onClicked: if (ventana.nota.quedarseLaMia()) dlgConflicto.listo(); else dlgConflicto.problema = ventana.nota.error },
            Boton { text: "Quedarme con la del disco"; onClicked: { ventana.nota.quedarseLaDelDisco(); dlgConflicto.listo() } },
            Boton { text: "Guardar la mía como otra nota"; onClicked: if (ventana.nota.guardarAparte() !== "") dlgConflicto.listo(); else dlgConflicto.problema = ventana.nota.error },
            Boton { text: "Decidir luego"; onClicked: { if (ventana.pendiente === null) dlgConflicto.close(); else if (ventana.nota.aparcar()) dlgConflicto.listo(); else dlgConflicto.problema = "No se puede guardar la copia de recuperación." } }
        ]
    }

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
