import QtQuick
import QtQuick.Controls.Basic

// Paleta de comandos: escribir lo que se quiere hacer y pulsar Intro.
Popup {
    id: paleta

    required property var comandos
    required property var boveda
    property var filas: []
    property int cuantasRecientes: 0 // van primero, con una raya debajo
    property var recientes: prefs.valor("recientes", "").split(" ").filter(x => x !== "")

    // Lo elegido hace poco sale arriba, también al buscar.
    function filtrar() {
        const q = campo.displayText.trim()
        let f = comandos.lista.filter(c => comandos.disponible(c)).map(c => ({ c, n: q === "" ? 0 : boveda.puntos(q, c.nombre), r: recientes.indexOf(c.id) }))
        f = f.filter(x => x.n >= 0)
        if (q !== "")
            f.sort((a, b) => b.n - a.n)
        const antes = f.filter(x => x.r >= 0).sort((a, b) => a.r - b.r)
        cuantasRecientes = antes.length
        filas = antes.concat(f.filter(x => x.r < 0)).map(x => x.c)
        lista.currentIndex = 0
        lista.positionViewAtBeginning()
    }
    function hacer(c: var) {
        close()
        if (!c)
            return
        recientes = [c.id].concat(recientes.filter(x => x !== c.id)).slice(0, 6)
        prefs.poner("recientes", recientes.join(" "))
        c.hacer()
    }

    x: (parent.width - width) / 2
    y: Math.min(40, parent.height * 0.05)
    width: Math.min(parent.width - 24, 600)
    height: Math.min(parent.height - 2 * y, 460)
    padding: 8
    modal: true
    focus: true
    background: Rectangle { color: tema.cabecera; radius: 8; border.color: tema.borde }
    onAboutToShow: { campo.clear(); filtrar() }
    onOpened: campo.forceActiveFocus()

    contentItem: Column {
        spacing: 6
        Campo {
            id: campo
            busca: true
            width: parent.width
            placeholderText: "Qué quieres hacer…"
            onDisplayTextChanged: paleta.filtrar()
            onAccepted: paleta.hacer(paleta.filas[lista.currentIndex])
            Keys.onDownPressed: lista.incrementCurrentIndex()
            Keys.onUpPressed: lista.decrementCurrentIndex()
        }
        ListView {
            id: lista
            width: parent.width
            height: parent.height - campo.height - parent.spacing
            clip: true
            model: paleta.filas
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: fila
                required property int index
                required property var modelData
                width: ListView.view.width
                height: tema.tactil ? 44 : 34
                radius: 6
                color: ListView.isCurrentItem ? tema.marcado : raton.containsMouse ? tema.sobre : "transparent"
                Rectangle { // hasta aquí, lo reciente
                    visible: fila.index === paleta.cuantasRecientes - 1 && paleta.filas.length > paleta.cuantasRecientes
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: tema.borde
                }
                Text {
                    anchors { left: parent.left; leftMargin: 12; right: tecla.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    text: fila.modelData.nombre
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    color: tema.texto
                }
                Text {
                    id: tecla
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    text: {
                        const a = paleta.comandos.teclas.bonito(paleta.comandos.atajoDe(fila.modelData))
                        return fila.index < paleta.cuantasRecientes ? (a !== "" ? a + "  ·  " : "") + "reciente" : a
                    }
                    font.pixelSize: 12
                    color: tema.tenue
                }
                MouseArea { id: raton; anchors.fill: parent; hoverEnabled: true; onClicked: paleta.hacer(fila.modelData) }
            }
        }
    }
}
