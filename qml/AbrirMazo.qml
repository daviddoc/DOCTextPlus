import QtQuick
import QtQuick.Controls.Basic

// Abrir un mazo de tarjetas: los .csv de la bóveda.
Popup {
    id: mazos

    required property var boveda
    signal elegido(string ruta)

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
        boveda.filtrarMazos("")
        lista.primera()
    }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Text {
            id: titulo
            width: parent.width
            leftPadding: 4
            text: "Abrir un mazo de tarjetas"
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 16
            font.bold: true
            color: tema.texto
        }
        Campo {
            id: campo
            busca: true
            width: parent.width
            placeholderText: "Buscar en los .csv de la bóveda"
            resultados: lista
            onDisplayTextChanged: {
                mazos.boveda.filtrarMazos(displayText)
                lista.primera()
            }
        }
        Filas {
            id: lista
            objectName: "mazos"
            width: parent.width
            height: parent.height - titulo.height - campo.height - 2 * parent.spacing
            model: mazos.boveda.mazos
            buscador: campo
            notaActual: -2
            onElegida: (tipo, texto, nota, linea, otra) => {
                const ruta = mazos.boveda.mazoEn(linea)
                mazos.close()
                mazos.elegido(ruta)
            }
        }
    }
}
