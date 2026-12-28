import QtQuick
import QtQuick.Controls.Basic

// Apertura rápida: escribir unas letras y Intro.
Popup {
    id: rapida

    required property var boveda
    signal abrirNota(int nota, int linea)

    x: (parent.width - width) / 2
    y: Math.min(60, parent.height * 0.06)
    width: Math.min(parent.width - 24, 600)
    height: Math.min(parent.height - 2 * y, 460)
    padding: 8
    modal: true
    focus: true
    background: Rectangle { color: "#1f2329"; radius: 8; border.color: "#343a43" }

    onAboutToShow: {
        campo.clear()
        boveda.filtrarRapida("")
        lista.currentIndex = 0
    }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Campo {
            id: campo
            width: parent.width
            placeholderText: "Abrir nota…"
            // También con lo que el teclado del móvil aún está componiendo.
            onDisplayTextChanged: {
                rapida.boveda.filtrarRapida(displayText)
                lista.currentIndex = 0
            }
            onAccepted: lista.elegirActual()
            Keys.onDownPressed: lista.incrementCurrentIndex()
            Keys.onUpPressed: lista.decrementCurrentIndex()
        }
        Filas {
            id: lista
            width: parent.width
            height: parent.height - campo.height - parent.spacing
            model: rapida.boveda.rapida
            conCursor: true
            onElegida: (tipo, titulo, nota, linea) => {
                rapida.close()
                rapida.abrirNota(nota, -1)
            }
        }
    }
}
