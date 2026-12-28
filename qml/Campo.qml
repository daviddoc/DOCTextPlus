import QtQuick
import QtQuick.Controls.Basic

TextField {
    implicitHeight: 42
    font.pixelSize: 16
    color: "#e6e8eb"
    placeholderTextColor: "#7a8088"
    selectionColor: "#1d5f86"
    selectedTextColor: "#ffffff"
    selectByMouse: true
    leftPadding: 10
    inputMethodHints: Qt.ImhNoAutoUppercase
    background: Rectangle {
        color: "#101215"
        radius: 6
        border.width: 1
        border.color: parent.activeFocus ? "#38bdf8" : "#343a43"
    }
}
