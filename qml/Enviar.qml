import QtQuick
import QtQuick.Controls.Basic

// Copiar o mover un texto a una o varias notas. Intro envía a la marcada; con Espacio (o la casilla) se eligen varias.
Dialogo {
    id: dlg

    required property var boveda
    property string texto: ""
    property string salvo: ""  // la nota de donde sale
    property bool mover: false
    property bool puedeMover: true
    property bool alFinal: true
    property var elegidas: [] // rutas, y nombres de las nuevas con un «+» delante
    signal enviado(bool mover, bool alFinal, var rutas, var nuevas)

    anchura: 600
    titulo: mover ? "Mover a otra nota" : "Copiar a otra nota"
    function pedir(t: string, de: string, moverlo: bool, sePuede: bool) {
        texto = t
        salvo = de
        puedeMover = sePuede
        mover = moverlo && sePuede
        elegidas = []
        problema = ""
        open()
        campo.clear()
        filtrar()
        campo.forceActiveFocus()
    }
    function filtrar() { boveda.filtrarDestinos(campo.displayText, salvo, true); lista.primera() }
    function clave(i: int): string {
        const f = lista.itemAtIndex(i)
        return !f ? "" : f.tipo === "nueva" ? "+" + f.titulo : boveda.rutaDe(f.nota)
    }
    function alternar(i: int) {
        const c = clave(i)
        if (c === "")
            return
        elegidas = elegidas.includes(c) ? elegidas.filter(x => x !== c) : elegidas.concat(c)
        if (c.startsWith("+"))
            campo.clear()
    }
    function mandar() {
        if (elegidas.length === 0)
            return
        const rutas = elegidas.filter(x => !x.startsWith("+")), nuevas = elegidas.filter(x => x.startsWith("+")).map(x => x.slice(1))
        close()
        enviado(mover, alFinal, rutas, nuevas)
    }
    function intro(i: int) {
        if (elegidas.length === 0) {
            alternar(i)
            mandar()
        } else if (campo.displayText.trim() !== "" && campo.activeFocus) { // ya hay alguna: esta también
            alternar(i)
            campo.clear()
        } else {
            mandar()
        }
    }

    Text {
        width: parent.width
        text: dlg.texto.replace(/\s+/g, " ").trim()
        textFormat: Text.PlainText
        maximumLineCount: 2
        wrapMode: Text.Wrap
        elide: Text.ElideRight
        font.pixelSize: 13
        color: tema.tenue
    }
    Row {
        width: parent.width
        spacing: 8
        Segmentos { width: (parent.width - 8) / 2; enabled: dlg.puedeMover; opciones: [{ texto: "Copiar" }, { texto: "Mover" }]; actual: dlg.mover ? 1 : 0; onElegida: n => dlg.mover = n === 1 }
        Segmentos { width: (parent.width - 8) / 2; opciones: [{ texto: "Al principio" }, { texto: "Al final" }]; actual: dlg.alFinal ? 1 : 0; onElegida: n => dlg.alFinal = n === 1 }
    }
    Flow {
        width: parent.width
        spacing: 6
        visible: dlg.elegidas.length > 0
        Repeater {
            model: dlg.elegidas
            Rectangle {
                id: ficha
                required property string modelData
                width: Math.min(nombre.implicitWidth, 260) + 40
                height: tema.tactil ? 36 : 26
                radius: 13
                color: tema.marcado
                Text { id: nombre; x: 12; width: Math.min(implicitWidth, 260); anchors.verticalCenter: parent.verticalCenter; text: ficha.modelData.startsWith("+") ? ficha.modelData.slice(1) + " (nueva)" : ficha.modelData.slice(ficha.modelData.lastIndexOf("/") + 1).replace(/\.(md|markdown)$/i, ""); textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; color: tema.texto }
                Icono { anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter } width: 12; height: 12; nombre: "window-close"; color: tema.texto }
                MouseArea { anchors.fill: parent; onClicked: dlg.elegidas = dlg.elegidas.filter(x => x !== ficha.modelData) }
            }
        }
    }
    Campo {
        id: campo
        objectName: "destino"
        width: parent.width
        busca: true
        placeholderText: "Buscar una nota, o escribir el nombre de una nueva"
        resultados: lista
        conIntro: false
        onDisplayTextChanged: dlg.filtrar()
        onAccepted: dlg.intro(lista.marcada)
        onSalir: dlg.close()
    }
    ListaBuscada {
        id: lista
        objectName: "destinos"
        width: parent.width
        height: Math.min(320, dlg.parent ? dlg.parent.height * 0.4 : 320)
        buscador: campo
        model: dlg.boveda.destinos
        onElegidaFila: i => dlg.intro(i)
        Keys.onSpacePressed: dlg.alternar(marcada)
        delegate: Rectangle {
            id: fila
            required property int index
            required property string titulo
            required property string detalle
            required property string tipo
            required property int nota
            readonly property bool nueva: tipo === "nueva"
            readonly property bool puesta: dlg.elegidas.includes(nueva ? "+" + titulo : dlg.boveda.rutaDe(nota))
            Accessible.role: Accessible.CheckBox
            Accessible.name: titulo + (detalle !== "" ? ", " + detalle : "")
            Accessible.checked: puesta
            Accessible.onPressAction: { lista.marcada = index; dlg.alternar(index) }
            width: lista.width
            height: tema.tactil ? 50 : 40
            radius: 6
            color: lista.senalada === index ? (lista.activeFocus ? tema.pulsado : tema.marcado) : raton.containsMouse ? tema.sobre : "transparent"
            MouseArea { id: raton; anchors.fill: parent; hoverEnabled: true; onClicked: { lista.marcada = fila.index; dlg.alternar(fila.index) } }
            Rectangle {
                id: casilla
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                radius: fila.nueva ? 8 : 3
                border.color: fila.puesta ? tema.acento : tema.tenue
                color: fila.puesta ? tema.acento : "transparent"
                Text { anchors.centerIn: parent; text: fila.puesta ? "✓" : fila.nueva ? "+" : ""; font.pixelSize: 12; font.bold: true; color: fila.puesta ? tema.sobreAcento : tema.tenue }
            }
            Text { x: 38; y: fila.detalle === "" ? (parent.height - height) / 2 : 4; width: parent.width - 50; text: fila.titulo; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 14; color: tema.texto }
            Text { x: 38; anchors { bottom: parent.bottom; bottomMargin: 4 } width: parent.width - 50; visible: fila.detalle !== ""; text: fila.detalle; textFormat: Text.PlainText; elide: Text.ElideMiddle; font.pixelSize: 12; color: tema.tenue }
        }
    }
    botones: [
        Boton { text: (dlg.mover ? "Mover" : "Copiar") + (dlg.elegidas.length > 1 ? " a " + dlg.elegidas.length + " notas" : ""); relleno: true; enabled: dlg.elegidas.length > 0; onClicked: dlg.mandar() },
        Boton { text: "Cancelar"; onClicked: dlg.close() }
    ]
}
