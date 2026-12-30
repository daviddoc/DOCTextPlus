import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Lo que lleva escrito una celda: un texto, un importe o las horas y la tarifa de un ponente.
Popup {
    id: panel
    property var raiz // Procesos
    property int fila: -1
    property int col: -1
    property var c: ({})
    property int tarifa: 60
    property string error: ""
    readonly property bool abajo: parent && parent.width < 700
    readonly property bool horas: c.clase === "horas"
    readonly property bool dinero: c.clase === "desplazamiento" || c.clase === "importe"
    readonly property var cuenta: visible && horas ? raiz.modelo.calcular(cuantas.displayText, tarifa, c.ancho) : ({ ok: false, texto: "", importe: "" })
    function abrir(f: int, c1: int) {
        fila = f
        col = c1
        c = raiz.modelo.celda(f, c1)
        if (c.nombre === undefined)
            return
        tarifa = c.tarifa
        error = ""
        cuantas.text = c.horas
        escrito.text = horas && c.estado === "h" ? "" : c.texto
        open()
    }
    function poner(t: string) {
        const r = raiz.modelo.ponerValor(fila, col, t)
        if (!r.ok) {
            error = r.mensaje
            return
        }
        close()
        raiz.contar(r)
    }
    function estado(e: string) { if (raiz.contar(raiz.modelo.marcarUna(fila, col, e))) close() }
    function guardar() {
        Qt.inputMethod.commit()
        const t = escrito.text.trim()
        if (horas && t === "") {
            if (cuenta.ok)
                poner(cuenta.texto)
            else
                error = "Escribe las horas, por ejemplo 2,5."
        } else if (horas || dinero) {
            const v = raiz.modelo.importe(t)
            if (v === "")
                error = "Escribe un importe, por ejemplo 42,93."
            else
                poner(v)
        } else if (t === "" && c.clase !== "dato") {
            estado("p")
        } else {
            poner(t)
        }
    }

    parent: T.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: abajo ? parent.height - height : Math.round(parent.height * 0.16)
    width: abajo ? parent.width : 460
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
    }
    onOpened: { const q = horas && escrito.text === "" ? cuantas : escrito; q.forceActiveFocus(); q.selectAll(); if (tema.tactil) Qt.inputMethod.show() }
    onClosed: if (!tema.tactil) raiz.enfocar()
    contentItem: Column {
        spacing: 10
        Column {
            width: parent.width
            Text { width: parent.width; text: panel.c.nombre || ""; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: 18; font.weight: Font.DemiBold; color: tema.texto }
            Text { width: parent.width; text: panel.c.de || ""; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; color: tema.tenue }
        }
        Row {
            visible: panel.horas
            width: parent.width
            spacing: 8
            Campo { id: cuantas; objectName: "horasProcesos"; width: 110; placeholderText: "Horas"; inputMethodHints: Qt.ImhFormattedNumbersOnly; onAccepted: panel.guardar() }
            Segmentos { width: parent.width - 118; implicitHeight: cuantas.height; opciones: [{ texto: "60 €/h" }, { texto: "48 €/h" }]; actual: panel.tarifa === 48 ? 1 : panel.tarifa === 60 ? 0 : -1; onElegida: n => panel.tarifa = n ? 48 : 60 }
        }
        Item {
            visible: panel.horas
            width: parent.width
            height: previsto.height
            Text { anchors { left: parent.left; right: botonesHoras.left; verticalCenter: parent.verticalCenter } text: panel.cuenta.ok ? "Son " + panel.cuenta.importe + " €" : ""; font.pixelSize: 15; color: tema.texto }
            Row {
                id: botonesHoras
                anchors.right: parent.right
                spacing: 6
                Boton { id: previsto; text: "Dejar previsto"; enabled: panel.cuenta.ok; onClicked: panel.poner(panel.cuenta.texto) }
                Boton { text: "Cerrar el importe"; enabled: panel.cuenta.ok; relleno: true; onClicked: panel.poner(panel.cuenta.importe) }
            }
        }
        Campo {
            id: escrito
            objectName: "valorProcesos"
            width: parent.width
            placeholderText: panel.horas ? "O el importe a mano" : panel.dinero ? "Importe" : "Valor, hasta " + (panel.c.ancho || 8) + " letras"
            maximumLength: panel.horas || panel.dinero ? 12 : (panel.c.ancho || 8)
            inputMethodHints: panel.horas || panel.dinero ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
            onAccepted: panel.guardar()
        }
        Item { // los gastos: la suma, para ponerla o volver a ella
            visible: !!panel.c.gastos
            width: parent.width
            height: laSuma.implicitHeight
            readonly property string suma: panel.c.suma || ""
            Text {
                anchors { left: parent.left; right: laSuma.visible ? laSuma.left : parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                wrapMode: Text.Wrap
                font.pixelSize: 14
                color: tema.tenue
                text: parent.suma === "" ? "Se rellena sola cuando estén las enseñanzas y el desplazamiento." : parent.suma === "no" ? "Ni enseñanzas ni desplazamiento: no aplica." : parent.suma === (panel.c.texto || "") ? "Es la suma de enseñanzas y desplazamiento." : "Enseñanzas y desplazamiento suman " + parent.suma + " €."
            }
            Boton { id: laSuma; objectName: "usarSuma"; anchors.right: parent.right; visible: parent.suma !== "" && parent.suma !== "no" && parent.suma !== (panel.c.texto || ""); text: "Poner la suma"; onClicked: panel.poner(parent.suma) }
        }
        Text { visible: text !== ""; width: parent.width; wrapMode: Text.Wrap; text: panel.error; font.pixelSize: 14; color: tema.negativo }
        Item {
            width: parent.width
            height: guarda.height
            Row {
                visible: panel.c.clase !== "dato"
                spacing: 2
                Boton { text: "Vacío"; elegido: panel.c.estado === "p"; onClicked: panel.estado("p") }
                Boton { text: "Hecho"; elegido: panel.c.estado === "d"; onClicked: panel.estado("d") }
                Boton { text: panel.horas ? "No cobra" : panel.c.clase === "desplazamiento" ? "Sin desplaz." : "No aplica"; elegido: panel.c.estado === "n"; onClicked: panel.estado("n") }
            }
            Boton { id: guarda; anchors.right: parent.right; implicitWidth: 100; text: "Guardar"; relleno: !panel.horas || escrito.displayText !== ""; onClicked: panel.guardar() }
        }
    }
}
