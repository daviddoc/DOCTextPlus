import QtQuick

// El cursor del editor cuando no es el de siempre: barra, bloque o subrayado, con su color.
Item {
    id: cursor
    property Item editor: null
    readonly property color tinta: tema.cursorColor !== "" ? tema.cursorColor : tema.texto
    property real ancho: 8
    property bool apagado: false
    property var comparte: null // con varios cursores, quien marca el parpadeo de todos
    readonly property bool juntos: comparte !== null && comparte.cursores > 1
    visible: editor !== null && editor.cursorVisible
    function mirar() {
        apagado = false
        if (parpadeo.running)
            parpadeo.restart()
        if (!editor || tema.cursorForma === 0)
            return
        // Lo que ocupa la letra de delante; al final de la línea, lo de un espacio.
        if (editor.inputMethodComposing) { // el teclado tiene cogida la palabra: la letra siguiente no está en el texto, y lo de detrás empieza tras ella
            ancho = editor.cursorRectangle.height * 0.5
            return
        }
        const p = editor.cursorPosition, a = editor.positionToRectangle(p), b = p < editor.length ? editor.positionToRectangle(p + 1) : a
        ancho = a.y === b.y && b.x > a.x + 1 && b.x - a.x < a.height * 3 ? b.x - a.x : a.height * 0.5
    }
    onVisibleChanged: if (visible) mirar()
    Component.onCompleted: mirar()
    Connections {
        target: cursor.editor
        function onCursorRectangleChanged() { cursor.mirar() }
        function onTextChanged() { cursor.mirar() }
        function onPreeditTextChanged() { cursor.mirar() }
    }
    readonly property int forma: tema.cursorForma
    onFormaChanged: Qt.callLater(cursor.mirar) // luego: con la de siempre, este cursor desaparece
    Timer {
        id: parpadeo
        interval: Math.max(300, Qt.styleHints.cursorFlashTime / 2)
        repeat: true
        running: cursor.visible && !cursor.juntos && tema.cursorParpadeo && Qt.styleHints.cursorFlashTime > 0
        onTriggered: cursor.apagado = !cursor.apagado
        onRunningChanged: cursor.apagado = false
    }
    Rectangle {
        visible: cursor.juntos ? cursor.comparte.encendido : !cursor.apagado
        y: tema.cursorForma === 2 ? parent.height - height : 0
        width: tema.cursorForma === 0 ? 2 : cursor.ancho
        height: tema.cursorForma === 2 ? 3 : parent.height
        color: cursor.tinta
        opacity: tema.cursorForma === 1 ? 0.55 : 1 // se lee la letra que tapa
    }
}
