import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Un paso en todos los centros o actividades: se marca de uno en uno, sin salir, o todos a la vez.
Popup {
    id: panel
    property var raiz // Procesos
    property var valor
    property int fila: -1
    readonly property var d: { raiz.modelo.version; return visible ? raiz.modelo.paso(fila) : ({}) }
    readonly property var cuales: d.cuales || []
    readonly property bool abajo: parent && parent.width < 700
    function abrir(f: int) { fila = f; open() }

    parent: T.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: abajo ? parent.height - height : Math.round(parent.height * 0.1)
    width: abajo ? parent.width : 520
    height: Math.min(implicitHeight, parent.height - (abajo ? 40 : 80))
    padding: 16
    topPadding: abajo ? 22 : 16
    modal: true
    focus: true
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, tema.claro ? 0.25 : 0.5) }
    background: Rectangle {
        radius: 18
        color: tema.ventana
        border.color: panel.abajo ? "transparent" : tema.borde
        Rectangle { visible: panel.abajo; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 20; color: parent.color }
        Rectangle { visible: panel.abajo; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 8 } width: 38; height: 4; radius: 2; color: tema.borde }
    }
    onClosed: if (!tema.tactil) raiz.enfocar()
    onOpened: lista.forceActiveFocus()
    contentItem: Item {
        implicitHeight: cabeza.height + lista.contentHeight + pie.height + 20
        Column {
            id: cabeza
            width: parent.width
            spacing: 2
            bottomPadding: 10
            Text { width: parent.width; text: panel.d.nombre || ""; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: 18; font.weight: Font.DemiBold; color: tema.texto }
            Text { width: parent.width; text: (panel.d.codigo || "") + " · " + (panel.d.quedan > 0 ? "falta en " + panel.d.quedan : "hecho en todos") + (panel.d.dep ? " · depende de otros" : ""); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; color: tema.tenue }
        }
        ListView {
            id: lista
            anchors { top: cabeza.bottom; bottom: pie.top; bottomMargin: 8; left: parent.left; right: parent.right }
            clip: true
            focus: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.cuales.length // las filas se quedan al marcar
            currentIndex: 0
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: e => {
                const a = { [Qt.Key_Down]: currentIndex + 1, [Qt.Key_Up]: currentIndex - 1, [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1, [Qt.Key_PageDown]: currentIndex + 8, [Qt.Key_PageUp]: currentIndex - 8 }[e.key]
                e.accepted = true
                const c = panel.cuales[currentIndex]
                if (a !== undefined)
                    currentIndex = Math.max(0, Math.min(count - 1, a))
                else if (c && (e.key === Qt.Key_Space || e.key === Qt.Key_Return || e.key === Qt.Key_Enter))
                    tocar(c)
                else if (c && (e.text === "d" || e.text === "p" || e.text === "n"))
                    panel.raiz.contar(panel.raiz.modelo.marcarUna(panel.fila, c.col, e.text))
                else
                    e.accepted = false
            }
            function tocar(c: var) {
                if (panel.d.casilla && c.estado !== "v")
                    panel.raiz.contar(panel.raiz.modelo.marcarUna(panel.fila, c.col, ""))
                else
                    panel.valor.abrir(panel.fila, c.col)
            }
            delegate: AbstractButton {
                id: uno
                required property int index
                readonly property var c: panel.cuales[index] || ({ nombre: "", estado: " ", valor: "", col: -1 })
                Accessible.name: c.nombre + ", " + ({ p: "pendiente", d: "hecho", n: "no aplica", h: "falta el valor", v: "con valor" }[c.estado] || "vacío") + (c.valor !== "" ? ", " + c.valor : "")
                width: lista.width
                height: tema.tactil ? 46 : 34
                focusPolicy: Qt.NoFocus
                background: Rectangle { radius: 8; color: uno.hovered ? tema.sobre : "transparent"; border.width: uno.ListView.isCurrentItem && lista.activeFocus && !tema.tactil ? 2 : 0; border.color: tema.acento }
                contentItem: Item {
                    Rectangle {
                        id: caja
                        x: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22; height: 22; radius: 6
                        color: "dv".includes(uno.c.estado) ? panel.raiz.verde : uno.c.estado === "n" ? panel.raiz.naranja : "transparent"
                        border.width: "ph".includes(uno.c.estado) ? 1.5 : 0
                        border.color: tema.tenue
                        Text { anchors.centerIn: parent; visible: "dvn".includes(uno.c.estado); text: uno.c.estado === "n" ? "–" : "✓"; font.pixelSize: 15; font.bold: true; color: uno.c.estado === "n" ? tema.neutro : tema.positivo }
                    }
                    Text { anchors { left: caja.right; leftMargin: 12; right: suyo.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: uno.c.nombre; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: tema.tactil ? 15 : 14; color: "ph".includes(uno.c.estado) ? tema.texto : tema.tenue }
                    Text { id: suyo; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: uno.c.estado === "n" ? "no aplica" : uno.c.valor; textFormat: Text.PlainText; font.pixelSize: 13; color: uno.c.estado === "h" ? tema.acento : tema.tenue }
                }
                onClicked: { lista.currentIndex = index; lista.tocar(uno.c) }
            }
        }
        Item {
            id: pie
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: listo.height
            Boton {
                visible: !!panel.d.casilla && panel.d.quedan > 0
                text: "Marcar los " + panel.d.quedan + " que faltan"
                onClicked: panel.raiz.contar(panel.raiz.modelo.marcar(panel.cuales.filter(c => c.estado === "p").map(c => ({ fila: panel.fila, col: c.col })), "d"))
            }
            Boton { id: listo; anchors.right: parent.right; implicitWidth: 96; text: "Listo"; relleno: true; onClicked: panel.close() }
        }
    }
}
