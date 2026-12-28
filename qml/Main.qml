import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: ventana

    required property string notaCorta
    required property string notaLarga
    property bool esLarga: false
    // Texto de la nota que no está a la vista (los cambios duran hasta cerrar).
    property string otra: notaLarga

    readonly property color fondo: "#16181c"
    readonly property color barra: "#1f2329"
    readonly property color tinta: "#e6e8eb"
    readonly property color acento: "#38bdf8"

    width: 900
    height: 700
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: "DOCText Plus"
    color: fondo

    function cambiar(larga: bool) {
        if (larga === esLarga)
            return
        const actual = editor.text
        editor.text = otra
        otra = actual
        esLarga = larga
        editor.cursorPosition = 0
        zona.contentY = 0
    }

    function restaurar() {
        editor.text = esLarga ? notaLarga : notaCorta
        editor.cursorPosition = 0
        zona.contentY = 0
    }

    Component.onCompleted: editor.text = notaCorta

    component Boton: AbstractButton {
        id: boton
        property bool activo: false
        implicitHeight: 48
        implicitWidth: etiqueta.implicitWidth + 28
        focusPolicy: Qt.NoFocus
        contentItem: Text {
            id: etiqueta
            text: boton.text
            font.pixelSize: 16
            font.bold: boton.activo
            color: boton.activo ? ventana.acento : ventana.tinta
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: boton.down ? "#2c323a" : "transparent"
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 2
                color: ventana.acento
                visible: boton.activo
            }
        }
    }

    header: Rectangle {
        implicitHeight: 48
        color: ventana.barra
        RowLayout {
            anchors.fill: parent
            spacing: 0
            Boton { text: "Corta"; activo: !ventana.esLarga; onClicked: ventana.cambiar(false) }
            Boton { text: "Larga"; activo: ventana.esLarga; onClicked: ventana.cambiar(true) }
            Item { Layout.fillWidth: true }
            Boton { text: "Restaurar"; onClicked: ventana.restaurar() }
        }
    }

    Flickable {
        id: zona
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        // Al salir el teclado, la ventana encoge: el cursor debe seguir a la vista.
        onHeightChanged: {
            if (!editor.activeFocus)
                return
            const r = editor.cursorRectangle
            if (r.y + r.height + 12 > contentY + height)
                contentY = r.y + r.height + 12 - height
        }

        TextArea.flickable: TextArea {
            id: editor
            objectName: "editor"
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            persistentSelection: true
            font.pixelSize: 17
            color: ventana.tinta
            selectionColor: "#1d5f86"
            selectedTextColor: "#ffffff"
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            background: null
        }
    }
}
