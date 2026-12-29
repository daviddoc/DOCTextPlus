import QtQuick
import QtQuick.Controls.Basic

// Menú tan ancho como pida su texto más largo.
Menu {
    id: menu
    property real tope: 600 // la ventana puede ser más estrecha
    width: {
        let ancho = 180
        for (let i = 0; i < count; ++i) {
            const o = itemAt(i)
            if (o)
                ancho = Math.max(ancho, o.implicitWidth)
        }
        return Math.ceil(Math.min(ancho, tope - 16))
    }
    margins: 8
    topPadding: 4
    bottomPadding: 4
    leftPadding: 0
    rightPadding: 0
    background: Rectangle { color: tema.cabecera; radius: 8; border.color: tema.borde }
}
