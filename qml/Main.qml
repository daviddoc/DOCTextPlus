import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: ventana

    required property var boveda
    required property var nota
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
    color: "#16181c"

    // Hace algo que obliga a dejar la nota abierta. Si no se puede guardar, pregunta antes.
    function dejarYLuego(accion: var) {
        Qt.inputMethod.commit()
        if (nota.dejar()) {
            accion()
            return
        }
        pendiente = accion
        decidir()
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

    function abrirNota(n: int, linea: int) {
        cajon.close()
        if (n === boveda.notaActual) {
            irALinea(linea)
            return
        }
        const ruta = boveda.rutaDe(n)
        dejarYLuego(() => {
            boveda.abrirNota(boveda.notaDe(ruta)) // al guardar la anterior pueden haber cambiado los números
            editor.cursorPosition = 0
            zona.contentY = 0
            irALinea(linea)
            if (nota.conflicto)
                decidir()
        })
    }

    function irALinea(linea: int) {
        if (ancha)
            editor.forceActiveFocus()
        if (linea < 0)
            return
        const t = editor.text
        let pos = 0
        for (let i = 0; i < linea; ++i) {
            const s = t.indexOf("\n", pos)
            if (s < 0)
                break
            pos = s + 1
        }
        editor.cursorPosition = pos
        const y = editor.positionToRectangle(pos).y
        zona.contentY = Math.max(0, Math.min(y - 60, zona.contentHeight - zona.height))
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
        dejarYLuego(() => { saliendo = true; close() })
    }
    onActiveChanged: if (active) boveda.refrescar()

    Connections {
        target: ventana.boveda
        function onAbierta() {
            ventana.eligiendo = false
            ventana.avisoLectura = true
        }
        function onNotaCreada(ruta) {
            ventana.abrirNota(ventana.boveda.notaDe(ruta), -1)
        }
    }

    Shortcut { sequence: "Ctrl+O"; enabled: ventana.hayBoveda; onActivated: rapida.open() }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: ventana.hayBoveda; onActivated: ventana.buscar() }
    Shortcut { sequence: "Ctrl+S"; enabled: ventana.abierta; onActivated: if (!ventana.nota.guardar()) ventana.decidir() }
    Shortcut { sequence: "Ctrl+N"; enabled: ventana.boveda.escribible; onActivated: dlgNueva.open() }
    Shortcut { sequence: "F2"; enabled: ventana.abierta && !ventana.nota.soloLectura && ventana.boveda.escribible; onActivated: dlgRenombrar.open() }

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
        color: grave ? "#4a2327" : "#24303a"
        Text {
            id: letrero
            anchors { left: parent.left; leftMargin: 14; right: botones.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: franja.texto
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: 14
            color: "#e6e8eb"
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
            color: "#1f2329"
            RowLayout {
                anchors.fill: parent
                spacing: 0
                Boton { text: "Panel"; visible: !ventana.ancha; onClicked: cajon.open() }
                Boton { text: "Abrir…"; onClicked: rapida.open() }
                Boton { text: "Nueva"; visible: ventana.boveda.escribible && ventana.ancha; onClicked: dlgNueva.open() }
                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    text: ventana.nota.titulo
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 15
                    color: "#e6e8eb"
                }
                Text {
                    objectName: "estado"
                    Layout.maximumWidth: ventana.width * 0.35
                    text: ventana.nota.estado
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 13
                    color: ventana.nota.error !== "" || ventana.nota.conflicto ? "#f08c8c" : ventana.nota.sinGuardar ? "#e5c07b" : "#8b929b"
                }
                Boton { text: "Menú"; onClicked: menuNota.popup(ventana.width - 230, 48) }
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
            onPulsada: ventana.abrirNota(ventana.boveda.notaDe(ventana.boveda.pendientes[0]), -1)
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
        width: ventana.ancha && ventana.hayBoveda ? 320 : 0
        height: parent.height
    }
    Drawer {
        id: cajon
        width: Math.min(ventana.width * 0.88, 400)
        height: ventana.height
        interactive: !ventana.ancha && ventana.hayBoveda
        padding: 0
        background: Rectangle { color: "#1b1e23" }
        contentItem: Item { id: huecoCajon }
    }
    Panel {
        id: panel
        parent: ventana.ancha ? hueco : huecoCajon
        anchors.fill: parent
        visible: ventana.hayBoveda
        boveda: ventana.boveda
        notaActual: ventana.boveda.notaActual
        onAbrirNota: (n, linea) => ventana.abrirNota(n, linea)
        onCambiarBoveda: { cajon.close(); ventana.eligiendo = true }
    }
    onAnchaChanged: if (ancha) cajon.close()

    Rapida {
        id: rapida
        boveda: ventana.boveda
        onAbrirNota: (n, linea) => ventana.abrirNota(n, linea)
    }

    Flickable {
        id: zona
        anchors { left: hueco.right; right: parent.right; top: parent.top; bottom: parent.bottom }
        visible: ventana.hayBoveda && ventana.abierta
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        contentWidth: width
        contentHeight: editor.height

        // Mantiene a la vista el cursor al escribir y cuando el teclado encoge la ventana.
        function seguirCursor() {
            if (!editor.activeFocus)
                return
            const r = editor.cursorRectangle
            if (r.y - 8 < contentY)
                contentY = Math.max(0, r.y - 8)
            else if (r.y + r.height + 8 > contentY + height)
                contentY = r.y + r.height + 8 - height
        }
        onHeightChanged: seguirCursor()

        // TextEdit y no TextArea: en Android, TextArea pierde la palabra
        // seleccionada al levantar el dedo (QTBUG-111504).
        TextEdit {
            id: editor
            objectName: "editor"
            width: zona.width
            height: Math.max(implicitHeight, zona.height)
            textFormat: TextEdit.PlainText
            readOnly: ventana.nota.soloLectura
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            persistentSelection: true
            font.pixelSize: 17
            color: "#e6e8eb"
            selectionColor: "#1d5f86"
            selectedTextColor: "#ffffff"
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            onCursorRectangleChanged: zona.seguirCursor()

            // Ctrl + clic en un enlace [[ ]] abre la nota.
            TapHandler {
                acceptedModifiers: Qt.ControlModifier
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: punto => {
                    const n = ventana.boveda.enlaceEn(editor.text, editor.positionAt(punto.position.x, punto.position.y))
                    if (n >= 0)
                        ventana.abrirNota(n, -1)
                }
            }
            // Menú del botón derecho en el escritorio.
            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: menu.popup()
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
            color: opcion.enabled ? "#e6e8eb" : "#666c75"
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { color: opcion.highlighted && opcion.enabled ? "#2c323a" : "transparent" }
    }
    Menu {
        id: menuNota
        background: Rectangle { implicitWidth: 220; color: "#1f2329"; radius: 6; border.color: "#343a43" }
        Opcion { text: "Nueva nota…"; enabled: ventana.boveda.escribible; onTriggered: dlgNueva.open() }
        Opcion { text: "Renombrar o mover…"; enabled: ventana.abierta && ventana.boveda.escribible && !ventana.nota.soloLectura; onTriggered: dlgRenombrar.open() }
        Opcion { text: "Versiones anteriores…"; enabled: ventana.abierta && !ventana.boveda.esEjemplo; onTriggered: dlgVersiones.open() }
        Opcion { text: "Borrar la nota…"; enabled: ventana.abierta && ventana.boveda.escribible; onTriggered: dlgBorrar.open() }
        Opcion { text: "Ajustes…"; onTriggered: dlgAjustes.open() }
    }
    Menu {
        id: menu
        objectName: "menu"
        background: Rectangle { implicitWidth: 200; color: "#1f2329"; radius: 6; border.color: "#343a43" }
        Opcion { text: "Cortar"; enabled: editor.selectedText !== "" && !editor.readOnly; onTriggered: editor.cut() }
        Opcion { text: "Copiar"; enabled: editor.selectedText !== ""; onTriggered: editor.copy() }
        Opcion { text: "Pegar"; enabled: editor.canPaste; onTriggered: editor.paste() }
        Opcion { text: "Seleccionar todo"; onTriggered: editor.selectAll() }
    }

    Text {
        anchors.centerIn: zona
        width: zona.width - 40
        visible: ventana.hayBoveda && !ventana.abierta && !inicio.visible
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: ventana.ancha ? "Elige una nota de la lista o pulsa Ctrl+O" : "Pulsa «Abrir…» o «Panel» para elegir una nota"
        font.pixelSize: 15
        color: "#8b929b"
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
            Text { text: "Abrir una bóveda"; font.pixelSize: 24; font.bold: true; color: "#e6e8eb" }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: "Se abre en solo lectura. Luego puedes permitir que guarde cambios; para las primeras pruebas, usa una copia de tu bóveda."
                font.pixelSize: 15
                color: "#aab0b8"
            }
            Text {
                width: parent.width
                visible: text !== ""
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: ventana.boveda.estado === "cargando" ? ventana.boveda.resumen : ventana.boveda.error
                font.pixelSize: 15
                color: ventana.boveda.estado === "cargando" ? "#38bdf8" : "#f08c8c"
            }
            Campo {
                id: carpeta
                width: parent.width
                placeholderText: "Ruta de la carpeta"
                onAccepted: ventana.dejarYLuego(() => ventana.boveda.abrir(text))
            }
            Row {
                spacing: 8
                enabled: ventana.boveda.estado !== "cargando"
                Boton { text: "Elegir carpeta…"; relleno: true; visible: selector.status !== Loader.Error; onClicked: selector.mostrar() }
                Boton { text: "Abrir ruta"; enabled: carpeta.text !== ""; onClicked: ventana.dejarYLuego(() => ventana.boveda.abrir(carpeta.text)) }
                Boton { text: "Ejemplo"; onClicked: ventana.dejarYLuego(() => ventana.boveda.abrirEjemplo()) }
                Boton { text: "Volver"; visible: ventana.eligiendo && ventana.hayBoveda; onClicked: ventana.eligiendo = false }
            }
        }
    }

    // El selector de carpetas solo se carga si hace falta (y si el sistema lo tiene).
    Loader {
        id: selector
        active: false
        source: "Elegir.qml"
        function mostrar() {
            active = true
            if (item)
                item.open()
        }
        Connections {
            target: selector.item
            function onAccepted() { ventana.dejarYLuego(() => ventana.boveda.abrirUrl(selector.item.selectedFolder)) }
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
            checked: ventana.nota.automatico
            onToggled: ventana.nota.automatico = checked
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: "Si lo quitas, guarda con Ctrl+S. Al cambiar de nota o cerrar con cambios, te preguntará."
            font.pixelSize: 13
            color: "#8b929b"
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
        botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlgAjustes.close() }
    }

    Dialogo {
        id: dlgNueva
        titulo: "Nueva nota"
        function crear() {
            problema = ""
            ventana.dejarYLuego(() => {
                problema = ventana.boveda.crear(nombreNueva.text)
                if (problema === "")
                    close()
            })
        }
        onAboutToShow: { problema = ""; nombreNueva.clear() }
        onOpened: nombreNueva.forceActiveFocus()
        Campo { id: nombreNueva; width: parent.width; placeholderText: "Nombre, o Carpeta/Nombre"; onAccepted: dlgNueva.crear() }
        botones: [
            Boton { text: "Crear"; relleno: true; onClicked: dlgNueva.crear() },
            Boton { text: "Cancelar"; onClicked: dlgNueva.close() }
        ]
    }

    Dialogo {
        id: dlgRenombrar
        titulo: "Renombrar o mover"
        property bool visto: false
        function preparar() {
            problema = ventana.boveda.prepararRenombrar(nombreNuevo.text)
            visto = problema === ""
        }
        function hacer() {
            if (!visto) {
                preparar()
                return
            }
            problema = ventana.boveda.renombrar(nombreNuevo.text)
            if (problema === "")
                close()
        }
        onAboutToShow: {
            problema = ""
            visto = false
            nombreNuevo.text = ventana.nota.ruta.replace(/\.(md|markdown)$/i, "")
        }
        onOpened: {
            nombreNuevo.forceActiveFocus()
            nombreNuevo.select(nombreNuevo.text.lastIndexOf("/") + 1, nombreNuevo.text.length)
        }
        Campo { id: nombreNuevo; width: parent.width; onTextChanged: dlgRenombrar.visto = false; onAccepted: dlgRenombrar.hacer() }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: !dlgRenombrar.visto ? "Para moverla, cambia también la carpeta: Carpeta/Nombre."
                : ventana.boveda.afectadas.cuantas === 0 ? "Ninguna otra nota la enlaza: no hay enlaces que cambiar."
                : "Se actualizarán los enlaces de estas notas:"
            font.pixelSize: 14
            color: "#aab0b8"
        }
        Filas {
            width: parent.width
            height: dlgRenombrar.visto ? Math.min(contentHeight, 200) : 0
            visible: height > 0
            model: ventana.boveda.afectadas
        }
        botones: [
            Boton { text: dlgRenombrar.visto ? "Renombrar" : "Ver qué cambia"; relleno: true; onClicked: dlgRenombrar.hacer() },
            Boton { text: "Cancelar"; onClicked: dlgRenombrar.close() }
        ]
    }

    Dialogo {
        id: dlgBorrar
        property bool sinPapelera: false
        property int enlazan: 0
        titulo: "Borrar «" + ventana.nota.titulo + "»"
        mensaje: (sinPapelera ? "Aquí no hay papelera. ¿La borro para siempre?" : "Irá a la papelera.")
            + (enlazan === 1 ? "\n1 nota la enlaza." : enlazan > 1 ? "\n" + enlazan + " notas la enlazan." : "")
        onAboutToShow: { problema = ""; sinPapelera = false; enlazan = ventana.boveda.cuantasEnlazan() }
        botones: [
            Boton {
                text: dlgBorrar.sinPapelera ? "Borrar para siempre" : "Borrar"
                relleno: true
                onClicked: {
                    const e = ventana.boveda.borrar(dlgBorrar.sinPapelera)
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
            Boton { text: "Cerrarla"; onClicked: { ventana.nota.descartar(); if (!ventana.pendiente) ventana.pendiente = () => ventana.boveda.cerrarNota(); dlgBorrada.listo() } },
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
                color: tipo === "mia" ? "#4a2327" : tipo === "disco" ? "#1f3d2a" : "transparent"
                Text {
                    id: renglon
                    x: 8
                    y: 2
                    width: parent.width - 16
                    text: (parent.tipo === "mia" ? "- " : parent.tipo === "disco" ? "+ " : "  ") + parent.titulo
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    color: parent.tipo === "salto" ? "#8b929b" : "#e6e8eb"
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
        Flickable {
            width: parent.width
            height: dlgVersiones.elegida >= 0 ? ventana.height * 0.32 : 0
            visible: height > 0
            clip: true
            contentHeight: muestra.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Rectangle { anchors.fill: muestra; color: "#101215" }
            TextEdit {
                id: muestra
                width: parent.width
                padding: 10
                readOnly: true
                selectByMouse: true
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                font.pixelSize: 14
                color: "#aab0b8"
            }
        }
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
