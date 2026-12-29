import QtQuick
import QtQuick.Controls.Basic

// Apertura rápida: escribir unas letras e Intro. Con una barra al final, carpetas.
Popup {
    id: rapida

    required property var boveda
    signal abrirNota(int nota, int linea, bool nueva)
    signal abrirCarpeta(string ruta)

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
        boveda.filtrarRapida("")
        lista.primera()
    }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Campo {
            id: campo
            busca: true
            width: parent.width
            placeholderText: "Abrir nota… (Ctrl+Intro, en otra pestaña; nota#título; con / al final, carpetas)"
            resultados: lista
            // También con lo que el teclado del móvil aún está componiendo.
            onDisplayTextChanged: {
                rapida.boveda.filtrarRapida(displayText)
                lista.primera()
            }
            Keys.onPressed: e => {
                if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                    lista.elegirMarcada(true)
                    e.accepted = true
                }
            }
        }
        Filas {
            id: lista
            width: parent.width
            height: parent.height - campo.height - parent.spacing
            model: rapida.boveda.rapida
            buscador: campo
            onElegida: (tipo, titulo, nota, linea, otra) => {
                const carpeta = tipo === "carpeta" ? rapida.boveda.carpetaRapida(linea) : ""
                rapida.close()
                if (carpeta !== "")
                    rapida.abrirCarpeta(carpeta)
                else
                    rapida.abrirNota(nota, tipo === "apartado" ? linea : -1, otra)
            }
        }
    }
}
