import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Una nota abierta. Hay una por documento; solo se ve la de la pestaña activa.
Item {
    id: vista

    required property var documento
    required property var sesion
    property bool ajustar: true // partir las líneas largas
    property bool numerar: true
    property bool editable: true // se puede renombrar desde el título
    readonly property alias texto: editor
    readonly property alias linea: numeros.linea
    signal menuPedido()
    signal enlacePulsado(int posicion)
    signal renombrar(string nombre)

    visible: sesion.actual === documento
    clip: true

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
        const y = editor.y + editor.positionToRectangle(pos).y
        carril.contentY = Math.max(0, Math.min(y - 60, carril.contentHeight - carril.height))
    }

    // Mantiene a la vista el cursor al escribir y cuando el teclado encoge la ventana.
    function seguirCursor() {
        if (!editor.activeFocus)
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
    onHeightChanged: seguirCursor()
    onAjustarChanged: carril.contentX = 0

    Component.onCompleted: sesion.conectar(documento, editor, carril)

    Rectangle { // la línea del cursor
        x: margen.width
        width: vista.width - x
        y: editor.y + numeros.lineaY - carril.contentY
        height: numeros.lineaAlto
        color: tema.lineaActiva
    }
    Rectangle {
        id: margen
        width: vista.numerar ? numeros.ancho : 0
        height: parent.height
        color: tema.ventana
        visible: vista.numerar
    }
    Numeros {
        id: numeros
        width: margen.width
        height: parent.height
        visible: vista.numerar
        editor: editor
        arriba: editor.y - carril.contentY
        color: tema.tenue
        colorActual: tema.texto
    }
    MouseArea { // clic en un número: su línea; arrastrando, varias
        anchors.fill: margen
        property int primera: 0
        preventStealing: true
        onPressed: e => { primera = numeros.lineaEn(e.y); editor.forceActiveFocus(); numeros.seleccionar(primera, primera) }
        onPositionChanged: e => { if (pressed) numeros.seleccionar(primera, numeros.lineaEn(e.y)) }
    }

    Flickable {
        id: carril
        anchors { fill: parent; leftMargin: margen.width }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ScrollBar.horizontal: ScrollBar { policy: vista.ajustar ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded }
        contentWidth: editor.width
        contentHeight: editor.y + editor.height

        // El nombre del archivo, como título. No forma parte del texto: al cambiarlo se renombra.
        TextEdit {
            id: titulo
            x: 0
            width: carril.width
            height: visible ? implicitHeight : 0
            leftPadding: editor.leftPadding
            rightPadding: 16
            topPadding: 18
            bottomPadding: 6
            text: vista.documento.titulo
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            readOnly: !vista.editable
            selectByMouse: true
            font.family: tema.letraEditor
            font.pixelSize: 26
            font.bold: true
            color: tema.texto
            selectionColor: tema.seleccion
            selectedTextColor: tema.texto
            function dejar(vale: bool) {
                const nuevo = text.replace(/\s*\n\s*/g, " ").trim()
                text = Qt.binding(() => vista.documento.titulo)
                if (vale && !readOnly && nuevo !== "" && nuevo !== vista.documento.titulo)
                    vista.renombrar(nuevo)
            }
            onActiveFocusChanged: if (!activeFocus) dejar(true)
            Keys.onPressed: e => {
                if (e.key === Qt.Key_Escape)
                    dejar(false)
                else if (e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter && !(e.key === Qt.Key_Down && cursorPosition === length))
                    return
                e.accepted = true
                editor.forceActiveFocus()
            }
        }

        // TextEdit y no TextArea: en Android, TextArea pierde la palabra
        // seleccionada al levantar el dedo (QTBUG-111504).
        TextEdit {
            id: editor
            y: titulo.height
            property real largo: 0 // la línea más larga
            onContentWidthChanged: largo = contentWidth
            width: vista.ajustar ? carril.width : Math.max(carril.width, largo + 40)
            height: Math.max(implicitHeight, carril.height - y)
            textFormat: TextEdit.PlainText
            readOnly: vista.documento.soloLectura
            wrapMode: vista.ajustar ? TextEdit.Wrap : TextEdit.NoWrap
            selectByMouse: true
            persistentSelection: true
            font.family: tema.letraEditor
            font.pixelSize: 15
            color: tema.texto
            selectionColor: tema.seleccion
            selectedTextColor: tema.texto
            leftPadding: 16
            rightPadding: 16
            topPadding: 6
            bottomPadding: 40
            onCursorRectangleChanged: vista.seguirCursor()
            onCursorPositionChanged: numeros.recolocar()

            // Ctrl + clic en un enlace [[ ]] abre la nota.
            TapHandler {
                acceptedModifiers: Qt.ControlModifier
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: punto => vista.enlacePulsado(editor.positionAt(punto.position.x, punto.position.y))
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: vista.menuPedido()
            }
        }
    }
}
