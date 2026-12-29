import QtQuick
import QtQuick.Controls.Basic

// Un campo de varias líneas.
Rectangle {
    id: campo
    property alias text: editor.text
    readonly property alias editor: editor
    implicitHeight: Math.max(90, Math.min(editor.implicitHeight + 4, 260))
    color: tema.vista
    radius: 6
    border.color: editor.activeFocus ? tema.acento : tema.borde
    Flickable {
        id: carril
        anchors { fill: parent; margins: 2 }
        clip: true
        contentHeight: editor.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        TextEdit {
            id: editor
            width: carril.width
            height: Math.max(implicitHeight, carril.height)
            padding: 8
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            font.family: tema.letraEditor
            font.pixelSize: tema.tactil ? 16 : 14
            color: tema.texto
            selectionColor: tema.seleccion
            selectedTextColor: tema.texto
            onCursorRectangleChanged: {
                const r = cursorRectangle
                if (r.y < carril.contentY)
                    carril.contentY = Math.max(0, r.y - 8)
                else if (r.y + r.height > carril.contentY + carril.height)
                    carril.contentY = r.y + r.height + 8 - carril.height
            }
            Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus()
        }
    }
}
