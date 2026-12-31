import QtQuick

// «120/280»: verde y, según se acerca al máximo, naranja, amarillo y rojo; si se pasa, con el fondo rojo.
Rectangle {
    id: cuenta
    property string texto: ""
    property int nivel: 0
    readonly property color tinta: tema.claro ? ["#1a8f4f", "#c96a00", "#9a7a00", "#c92a3a", "#ffffff"][nivel] : ["#3fc380", "#ffa94d", "#ffe066", "#ff6b7a", "#ffffff"][nivel]
    width: numero.implicitWidth + 14
    height: 20
    radius: 10
    color: nivel === 4 ? tema.negativo : tema.vista
    border.width: nivel === 4 ? 0 : 1
    border.color: tinta
    Accessible.role: Accessible.StaticText
    Accessible.name: texto.replace("/", " de ") + " caracteres" + (nivel === 4 ? ", se pasa" : "")
    Text { id: numero; anchors.centerIn: parent; text: cuenta.texto; font.pixelSize: 12; font.bold: true; color: cuenta.tinta }
}
