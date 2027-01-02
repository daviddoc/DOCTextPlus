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
    // Donde se acaba de tocar: con el dedo, popup() lo pondría donde estuviera el ratón.
    function aqui() {
        const p = tema.dedo()
        if (p.x < 0 || !parent) {
            popup()
            return
        }
        const q = parent.mapFromItem(null, p.x, p.y)
        popup(q.x, q.y)
    }
    margins: 8
    topPadding: 4
    bottomPadding: 4
    leftPadding: 0
    rightPadding: 0
    background: Rectangle { color: tema.cabecera; radius: 8; border.color: tema.borde }
}
