import QtQuick
import QtQuick.Controls.Basic

// Los resultados de un buscador. Todos se manejan igual:
// en el buscador, ↓ baja a la lista e Intro elige el primero; en la lista, flechas, Inicio, Fin, RePág y AvPág,
// Intro para elegir, y ↑ desde el primero o Esc para volver a lo escrito.
ListView {
    id: lista
    property var buscador: null // su Campo
    property int marcada: 0
    property var elegible: i => true
    property var atender: e => false // las teclas propias de esta lista, antes que las de todas
    // Lo que se elegiría con Intro: en la lista, donde se esté; escribiendo, el primero.
    readonly property int senalada: activeFocus || (buscador && buscador.activeFocus && buscador.displayText !== "") ? marcada : -1
    signal elegidaFila(int fila, bool otra) // «otra»: con Ctrl
    signal editarFila(int fila)             // F2

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    keyNavigationEnabled: false
    currentIndex: -1
    ScrollBar.vertical: ScrollBar {}

    function siguiente(desde: int, paso: int): int {
        for (let i = desde; i >= 0 && i < count; i += paso)
            if (elegible(i))
                return i
        return -1
    }
    function primera() {
        marcada = Math.max(0, siguiente(0, 1))
        positionViewAtBeginning()
    }
    function irA(i: int) {
        if (i < 0 || i >= count)
            return
        marcada = i
        positionViewAtIndex(i <= siguiente(0, 1) ? 0 : i, ListView.Contain)
    }
    function entrar() {
        const i = siguiente(0, 1)
        if (i < 0)
            return
        irA(marcada < count && elegible(marcada) ? marcada : i)
        forceActiveFocus()
    }
    function elegirMarcada(otra: bool) {
        if (marcada >= 0 && marcada < count && elegible(marcada))
            elegidaFila(marcada, otra)
    }
    function volver() { if (buscador) buscador.enfocarTodo() }
    function pagina(sentido: int) {
        const it = itemAtIndex(marcada), y = it ? it.y : contentY
        const destino = Math.max(originY, Math.min(y + sentido * Math.max(30, height - 40), originY + contentHeight - 1))
        contentY = Math.max(originY, Math.min(destino - (sentido > 0 ? height - 40 : 0), originY + Math.max(0, contentHeight - height)))
        forceLayout()
        let i = indexAt(10, destino)
        if (i < 0)
            i = sentido > 0 ? count - 1 : 0
        const bueno = siguiente(i, -sentido)
        irA(bueno >= 0 ? bueno : siguiente(i, sentido))
    }

    Keys.onPressed: e => {
        if (atender(e)) {
            e.accepted = true
            return
        }
        const mandos = e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)
        const intro = e.key === Qt.Key_Return || e.key === Qt.Key_Enter
        if (mandos && !(intro && mandos === Qt.ControlModifier)) {
            e.accepted = false
            return
        }
        e.accepted = true
        const i = siguiente(marcada + 1, 1), j = siguiente(marcada - 1, -1)
        if (intro)
            elegirMarcada(mandos !== 0)
        else if (e.key === Qt.Key_Down)
            irA(i)
        else if (e.key === Qt.Key_Up && j < 0)
            volver()
        else if (e.key === Qt.Key_Up)
            irA(j)
        else if (e.key === Qt.Key_Home)
            irA(siguiente(0, 1))
        else if (e.key === Qt.Key_End)
            irA(siguiente(count - 1, -1))
        else if (e.key === Qt.Key_PageDown)
            pagina(1)
        else if (e.key === Qt.Key_PageUp)
            pagina(-1)
        else if (e.key === Qt.Key_Escape)
            volver()
        else if (e.key === Qt.Key_F2)
            editarFila(marcada)
        else if (buscador && e.text !== "" && e.text >= " " && e.key !== Qt.Key_Delete) {
            buscador.forceActiveFocus() // seguir escribiendo
            buscador.insert(buscador.cursorPosition = buscador.length, e.text)
        } else
            e.accepted = false
    }
    Keys.onShortcutOverride: e => e.accepted = e.key === Qt.Key_F2 && !e.modifiers
}
