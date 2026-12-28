import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: ventana

    required property var boveda
    property int nota: -1
    property bool eligiendo: false
    readonly property bool ancha: width >= 720
    readonly property bool hayBoveda: boveda.estado === "lista"

    width: 1100
    height: 720
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: nota >= 0 ? boveda.tituloDe(nota) + " - DOCText Plus" : "DOCText Plus"
    color: "#16181c"

    // Los cambios se quedan en memoria: la bóveda no se toca.
    function recordar() {
        if (nota >= 0)
            boveda.recordar(nota, editor.text)
    }

    function abrirNota(n: int, linea: int) {
        cajon.close()
        if (n !== nota) {
            recordar()
            editor.text = boveda.textoDe(n)
            nota = n
            editor.cursorPosition = 0
            zona.contentY = 0
            boveda.mostrarFicha(n)
        }
        if (linea >= 0)
            irALinea(linea)
        if (ancha)
            editor.forceActiveFocus()
    }

    function irALinea(linea: int) {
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

    function restaurar() {
        boveda.descartar(nota)
        editor.text = boveda.textoDe(nota)
        editor.cursorPosition = 0
        zona.contentY = 0
    }

    function buscar() {
        if (!ancha)
            cajon.open()
        panel.irABuscar("")
    }

    Connections {
        target: ventana.boveda
        function onAbierta() {
            ventana.nota = -1
            ventana.eligiendo = false
            editor.clear()
        }
    }

    Shortcut { sequence: "Ctrl+O"; enabled: ventana.hayBoveda; onActivated: rapida.open() }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: ventana.hayBoveda; onActivated: ventana.buscar() }

    header: Rectangle {
        implicitHeight: 48
        color: "#1f2329"
        visible: ventana.hayBoveda
        RowLayout {
            anchors.fill: parent
            spacing: 0
            Boton { text: "Panel"; visible: !ventana.ancha; onClicked: cajon.open() }
            Boton { text: "Abrir…"; onClicked: rapida.open() }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                text: ventana.boveda.tituloDe(ventana.nota)
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 15
                color: "#aab0b8"
            }
            Boton { text: "Restaurar"; visible: ventana.nota >= 0; onClicked: ventana.restaurar() }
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
        notaActual: ventana.nota
        onAbrirNota: (n, linea) => ventana.abrirNota(n, linea)
        onAntesDeBuscar: ventana.recordar()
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
        visible: ventana.hayBoveda && ventana.nota >= 0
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
                    const n = ventana.boveda.enlaceEn(editor.text, editor.positionAt(punto.position.x, punto.position.y), ventana.nota)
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
        id: menu
        objectName: "menu"
        background: Rectangle { implicitWidth: 200; color: "#1f2329"; radius: 6; border.color: "#343a43" }
        Opcion { text: "Cortar"; enabled: editor.selectedText !== ""; onTriggered: editor.cut() }
        Opcion { text: "Copiar"; enabled: editor.selectedText !== ""; onTriggered: editor.copy() }
        Opcion { text: "Pegar"; enabled: editor.canPaste; onTriggered: editor.paste() }
        Opcion { text: "Seleccionar todo"; onTriggered: editor.selectAll() }
    }

    Text {
        anchors.centerIn: zona
        width: zona.width - 40
        visible: ventana.hayBoveda && ventana.nota < 0 && !inicio.visible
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
                text: "Solo se lee: el programa no escribe ni crea nada en tu carpeta. Lo que cambies en una nota se pierde al cerrar."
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
                onAccepted: ventana.boveda.abrir(text)
            }
            Row {
                spacing: 8
                enabled: ventana.boveda.estado !== "cargando"
                Boton { text: "Elegir carpeta…"; relleno: true; visible: selector.status !== Loader.Error; onClicked: selector.mostrar() }
                Boton { text: "Abrir ruta"; enabled: carpeta.text !== ""; onClicked: ventana.boveda.abrir(carpeta.text) }
                Boton { text: "Ejemplo"; onClicked: ventana.boveda.abrirEjemplo() }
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
            function onAccepted() { ventana.boveda.abrirUrl(selector.item.selectedFolder) }
        }
    }
}
