import QtQuick
import QtQuick.Controls.Basic

TextField {
    implicitHeight: tema.tactil ? 44 : 34
    font.pixelSize: tema.tactil ? 16 : 14
    color: tema.texto
    placeholderTextColor: tema.tenue
    selectionColor: tema.seleccion
    selectedTextColor: tema.texto
    selectByMouse: true
    leftPadding: 10
    inputMethodHints: Qt.ImhNoAutoUppercase
    background: Rectangle {
        color: tema.vista
        radius: 6
        border.width: 1
        border.color: parent.activeFocus ? tema.acento : tema.borde
    }
}
