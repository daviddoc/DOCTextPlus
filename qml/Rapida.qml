import QtQuick
import QtQuick.Controls.Basic

// Apertura rápida: escribir unas letras y Intro.
Popup {
    id: rapida

    required property var boveda
    signal abrirNota(int nota, int linea, bool nueva)
    property bool nueva: false

    x: (parent.width - width) / 2
    y: Math.min(60, parent.height * 0.06)
    width: Math.min(parent.width - 24, 600)
    height: Math.min(parent.height - 2 * y, 460)
    padding: 8
    modal: true
    focus: true
    background: Rectangle { color: tema.cabecera; radius: 8; border.color: tema.borde }

    onAboutToShow: {
        campo.clear()
        nueva = false
        boveda.filtrarRapida("")
        lista.currentIndex = 0
    }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Campo {
            id: campo
            busca: true
            width: parent.width
            placeholderText: "Abrir nota… (Ctrl+Intro, en otra pestaña)"
            // También con lo que el teclado del móvil aún está componiendo.
            onDisplayTextChanged: {
                rapida.boveda.filtrarRapida(displayText)
                lista.currentIndex = 0
            }
            onAccepted: { rapida.nueva = false; lista.elegirActual() }
            Keys.onPressed: e => {
                if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                    rapida.nueva = true
                    lista.elegirActual()
                    e.accepted = true
                }
            }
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
                rapida.abrirNota(nota, -1, rapida.nueva)
            }
        }
    }
}
