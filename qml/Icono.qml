import QtQuick

// Un icono de Breeze, del color que se le pida.
Image {
    property string nombre: ""
    property color color: tema.texto
    width: 22
    height: 22
    sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
    source: nombre === "" ? "" : "image://icono/" + nombre + "/" + color.toString().slice(-6)
}
