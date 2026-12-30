import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Emojis y símbolos. Se busca escribiendo; ↓ baja a los resultados y allí valen las flechas. Mayús+Intro (o Ctrl+clic) pone uno y no cierra.
Popup {
    id: cuadro
    signal elegido(string signo)

    readonly property int lado: tema.tactil ? 46 : 36
    width: Math.min(parent.width - 16, lado * 10 + 26)
    height: Math.min(parent.height - 16, 380)
    padding: 8
    modal: tema.tactil
    focus: true
    background: Rectangle { color: tema.cabecera; radius: 8; border.color: tema.borde }
    onOpened: if (!tema.tactil) escrito.forceActiveFocus(); else reja.forceActiveFocus()

    // Junto a ese punto de la ventana; si no cabe debajo, encima.
    function abrirEn(x: real, y: real, alto: real) {
        cuadro.x = Math.max(8, Math.min(x, parent.width - width - 8))
        cuadro.y = y + alto + 6 + height < parent.height ? y + alto + 6 : Math.max(8, y - height - 6)
        open()
    }
    function poner(i: int, seguir: bool) {
        const s = modelo.signo(i)
        if (s === "")
            return
        modelo.usado(i)
        if (!seguir)
            close()
        elegido(s)
    }

    ListaEmojis { id: modelo; onCambio: reja.currentIndex = 0 }
    readonly property var grupos: [["recientes", "🕘", "Usados hace poco"], ["0", "😀", "Caras y emociones"], ["1", "👋", "Personas y cuerpo"], ["3", "🐻", "Animales y naturaleza"], ["4", "🍎", "Comida y bebida"],
        ["5", "✈️", "Viajes y lugares"], ["6", "⚽", "Actividades"], ["7", "💡", "Objetos"], ["8", "❤️", "Símbolos (emoji)"], ["9", "🏁", "Banderas"], ["simbolos", "Ω", "Símbolos: flechas, matemáticas, griego…"]]
    function otroGrupo(paso: int) {
        const i = grupos.findIndex(g => g[0] === modelo.grupo)
        escrito.clear()
        modelo.grupo = grupos[(i + paso + grupos.length) % grupos.length][0]
    }

    contentItem: Column {
        spacing: 6
        Campo {
            id: escrito
            objectName: "buscarEmoji"
            width: parent.width
            busca: true
            placeholderText: "Buscar un emoji o un símbolo"
            onDisplayTextChanged: modelo.busca = displayText
            onSalir: cuadro.close()
            resultados: QtObject {
                function entrar() { if (modelo.cuantos > 0) reja.forceActiveFocus() }
                function elegirMarcada(otra) { cuadro.poner(reja.currentIndex, false) }
            }
            Keys.onTabPressed: cuadro.otroGrupo(1)
            Keys.onBacktabPressed: cuadro.otroGrupo(-1)
            Keys.onPressed: e => {
                if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ShiftModifier)) {
                    e.accepted = true
                    cuadro.poner(reja.currentIndex, true)
                }
            }
        }
        Row {
            width: parent.width
            Repeater {
                model: cuadro.grupos
                Rectangle {
                    required property var modelData
                    width: parent.width / cuadro.grupos.length
                    height: tema.tactil ? 40 : 30
                    radius: 6
                    color: modelo.busca === "" && modelo.grupo === modelData[0] ? tema.marcado : sobre.containsMouse ? tema.sobre : "transparent"
                    Text { anchors.centerIn: parent; text: parent.modelData[1]; font.pixelSize: 16; color: tema.texto }
                    MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: true; onClicked: { escrito.clear(); modelo.grupo = parent.modelData[0] } }
                    ToolTip.visible: sobre.containsMouse
                    ToolTip.delay: 500
                    ToolTip.text: modelData[2]
                }
            }
        }
        GridView {
            id: reja
            objectName: "emojis"
            width: parent.width
            height: cuadro.availableHeight - y - nombre.height - 6
            clip: true
            cellWidth: width / Math.floor(width / cuadro.lado)
            cellHeight: cuadro.lado
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: false
            model: modelo
            ScrollBar.vertical: ScrollBar {}
            readonly property int columnas: Math.floor(width / cuadro.lado)
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)
            Keys.onPressed: e => {
                const n = modelo.cuantos, i = currentIndex, pagina = columnas * Math.max(1, Math.floor(height / cellHeight) - 1)
                const a = { [Qt.Key_Right]: i + 1, [Qt.Key_Left]: i - 1, [Qt.Key_Down]: i + columnas, [Qt.Key_Up]: i - columnas, [Qt.Key_Home]: 0, [Qt.Key_End]: n - 1, [Qt.Key_PageDown]: i + pagina, [Qt.Key_PageUp]: i - pagina }[e.key]
                e.accepted = true
                if (a !== undefined) {
                    if (a < 0 && e.key === Qt.Key_Up)
                        escrito.enfocarTodo()
                    else
                        currentIndex = Math.max(0, Math.min(a, n - 1))
                } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                    cuadro.poner(i, (e.modifiers & Qt.ShiftModifier) !== 0)
                } else if (e.key === Qt.Key_Escape) {
                    escrito.enfocarTodo()
                } else if (e.key === Qt.Key_Tab || e.key === Qt.Key_Backtab) {
                    cuadro.otroGrupo(e.key === Qt.Key_Tab ? 1 : -1)
                } else if (e.text !== "" && e.text >= " " && !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
                    escrito.forceActiveFocus()
                    escrito.insert(escrito.cursorPosition = escrito.length, e.text)
                } else {
                    e.accepted = false
                }
            }
            delegate: Rectangle {
                required property int index
                required property string signo
                Accessible.role: Accessible.Button
                Accessible.name: signo
                Accessible.onPressAction: cuadro.poner(index, false)
                width: reja.cellWidth
                height: reja.cellHeight
                radius: 6
                color: index === reja.currentIndex ? (reja.activeFocus ? tema.pulsado : tema.marcado) : "transparent"
                Text { anchors.centerIn: parent; text: parent.signo; font.pixelSize: tema.tactil ? 26 : 20; color: tema.texto }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: reja.currentIndex = parent.index
                    onClicked: e => cuadro.poner(parent.index, (e.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0)
                }
            }
            Text {
                anchors.centerIn: parent
                visible: modelo.cuantos === 0
                text: modelo.busca !== "" ? "Nada" : "Aún no has usado ninguno"
                font.pixelSize: 14
                color: tema.tenue
            }
        }
        Text {
            id: nombre
            width: parent.width
            text: { modelo.cuantos; return modelo.nombre(reja.currentIndex) || " " }
            elide: Text.ElideRight
            font.pixelSize: 13
            color: tema.tenue
        }
    }
}
