import QtQuick
import QtQuick.Controls.Basic

// Una nota abierta. Hay una por documento; solo se ve la de la pestaña activa.
Flickable {
    id: vista

    required property var documento
    required property var sesion
    readonly property alias texto: editor
    signal menuPedido()
    signal enlacePulsado(int posicion)

    visible: sesion.actual === documento
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    contentWidth: width
    contentHeight: editor.height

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
        contentY = Math.max(0, Math.min(y - 60, contentHeight - height))
    }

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

    Component.onCompleted: sesion.conectar(documento, editor, vista)

    // TextEdit y no TextArea: en Android, TextArea pierde la palabra
    // seleccionada al levantar el dedo (QTBUG-111504).
    TextEdit {
        id: editor
        width: vista.width
        height: Math.max(implicitHeight, vista.height)
        textFormat: TextEdit.PlainText
        readOnly: vista.documento.soloLectura
        wrapMode: TextEdit.Wrap
        selectByMouse: true
        persistentSelection: true
        font.family: tema.letraEditor
        font.pixelSize: 15
        color: tema.texto
        selectionColor: tema.seleccion
        selectedTextColor: tema.texto
        leftPadding: 16
        rightPadding: 16
        topPadding: 8
        bottomPadding: 8
        onCursorRectangleChanged: vista.seguirCursor()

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
