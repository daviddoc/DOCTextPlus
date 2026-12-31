import QtQuick
import QtQuick.Controls.Basic

// «Mover a…»: la carpeta se busca, no hace falta saberse la ruta.
Popup {
    id: mover

    required property var boveda
    property string ruta: ""
    signal elegida(string ruta, string carpeta)

    function pedir(que: string) {
        ruta = que
        open()
    }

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
        boveda.filtrarMover("", ruta)
        lista.primera()
    }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Text {
            id: titulo
            width: parent.width
            leftPadding: 4
            text: "Mover «" + mover.ruta.slice(mover.ruta.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, "") + "» a…"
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
            placeholderText: "Buscar la carpeta, o escribir una nueva"
            resultados: lista
            onDisplayTextChanged: {
                mover.boveda.filtrarMover(displayText, mover.ruta)
                lista.primera()
            }
        }
        Filas {
            id: lista
            objectName: "carpetasMover"
            width: parent.width
            height: parent.height - titulo.height - campo.height - 2 * parent.spacing
            model: mover.boveda.carpetasMover
            buscador: campo
            onElegida: (tipo, texto, nota, linea, otra) => {
                const carpeta = mover.boveda.carpetaMover(linea), que = mover.ruta
                mover.close()
                mover.elegida(que, carpeta)
            }
        }
    }
}
