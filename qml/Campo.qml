import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: campo
    property bool busca: false // de buscar o filtrar: con una x para limpiarlo, y Esc
    property var resultados: null // su ListaBuscada
    property bool conIntro: true          // Intro elige el primero
    signal limpiado()
    signal salir() // Esc sin nada escrito

    function limpiar() {
        clear()
        limpiado()
    }

    function enfocarTodo() { forceActiveFocus(); selectAll() }
    onAccepted: if (resultados && conIntro) resultados.elegirMarcada(false)
    Keys.onDownPressed: e => { e.accepted = resultados !== null; if (resultados) resultados.entrar() }

    Accessible.name: placeholderText
    implicitHeight: tema.tactil ? 44 : 34
    font.pixelSize: tema.tactil ? 16 : 14
    color: tema.texto
    placeholderTextColor: tema.tenue
    selectionColor: tema.seleccion
    selectedTextColor: tema.texto
    selectByMouse: true
    leftPadding: 10
    rightPadding: cruz.visible ? cruz.width + 6 : 10
    inputMethodHints: Qt.ImhNoAutoUppercase
    Keys.onEscapePressed: e => {
        e.accepted = busca && length > 0
        if (e.accepted)
            limpiar()
        else
            salir()
    }
    background: Rectangle {
        color: tema.vista
        radius: 6
        border.width: 1
        border.color: campo.activeFocus ? tema.acento : tema.borde
    }
    Rectangle {
        id: cruz
        anchors { right: parent.right; rightMargin: 5; verticalCenter: parent.verticalCenter }
        width: tema.tactil ? 34 : 22
        height: width
        radius: 4
        visible: campo.busca && campo.displayText !== ""
        color: raton.containsMouse ? tema.borde : "transparent"
        Icono { anchors.centerIn: parent; width: 14; height: 14; nombre: "window-close"; color: raton.containsMouse ? tema.texto : tema.tenue }
        MouseArea {
            id: raton
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { campo.limpiar(); campo.forceActiveFocus() }
        }
    }
}
