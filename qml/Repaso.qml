import QtQuick
import QtQuick.Controls.Basic

// Repasar anotaciones de una en una: se piensa, se destapa y se dice si ya se sabe. Lo que se elige queda en el archivo.
// Espacio o Intro destapan; después, 1 o R, repetir; 2, A o Intro, aprendida; → la salta; Z vuelve atrás; V va al documento; Esc termina.
FocusScope {
    id: raiz

    required property var modelo // VistaAnotaciones
    property var colores: []
    property int normal: 16
    property var cola: []
    property int i: 0
    property bool vista: false
    property var hechas: []    // { id, antes, i } para volver
    property int aprendidas: 0
    property var otraVez: []
    signal terminado()
    signal abrirPedido(string ancla, string cita)
    signal aviso(string texto, bool conDeshacer, bool grave)

    property int version: 0
    Connections { target: raiz.modelo; function onCambio() { ++raiz.version } }
    readonly property bool fin: i >= cola.length
    readonly property var carta: { version; return fin ? {} : modelo.anotacion(cola[i]) }
    onCartaChanged: if (!fin && carta.cat === undefined) Qt.callLater(faltaUna) // la han borrado
    function faltaUna() {
        if (fin || carta.cat !== undefined)
            return
        if (cola.every(x => modelo.anotacion(x).cat === undefined)) { // se está viendo otro documento
            terminado()
            return
        }
        cola = cola.filter((x, k) => k !== i)
        vista = false
    }
    // Delante va el título; si no lo hay, la cita; y si solo hay nota, dónde está.
    readonly property string delante: carta.titulo || carta.cita || carta.seccion || carta.etiqueta || ""
    readonly property bool hayDetras: !!carta.nota || (!!carta.titulo && !!carta.cita) || (carta.hijas || []).length > 0

    function empezar(ids: var) {
        cola = ids
        i = 0
        vista = false
        hechas = []
        aprendidas = 0
        otraVez = []
        carril.contentY = 0
        forceActiveFocus()
    }
    function calificar(que: string) {
        if (fin)
            return
        if (!vista && hayDetras) {
            vista = true
            return
        }
        const id = cola[i], antes = carta.repaso, mensaje = modelo.ponerRepaso(id, que)
        if (mensaje !== "") {
            aviso(mensaje, false, true)
            return
        }
        hechas = hechas.concat([{ id: id, antes: antes, i: i, aprendidas: aprendidas, otraVez: otraVez }])
        if (que === "aprendida")
            ++aprendidas
        else
            otraVez = otraVez.concat([id])
        pasar()
    }
    function pasar() { if (!fin) { ++i; vista = false; carril.contentY = 0 } }
    function volver() {
        if (hechas.length === 0)
            return
        const h = hechas[hechas.length - 1], mensaje = modelo.ponerRepaso(h.id, h.antes)
        if (mensaje !== "") {
            aviso(mensaje, false, true)
            return
        }
        hechas = hechas.slice(0, -1)
        aprendidas = h.aprendidas
        otraVez = h.otraVez
        i = h.i
        vista = true
    }

    Keys.onPressed: e => {
        if (e.modifiers & ~(Qt.ShiftModifier | Qt.KeypadModifier))
            return
        const k = e.key, si = k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space
        e.accepted = true
        if (k === Qt.Key_Escape)
            terminado()
        else if (k === Qt.Key_Z || k === Qt.Key_Left)
            volver()
        else if (fin)
            si ? (otraVez.length > 0 ? empezar(otraVez) : terminado()) : e.accepted = false
        else if (si)
            calificar("aprendida")
        else if (k === Qt.Key_1 || k === Qt.Key_R)
            calificar("repetir")
        else if (k === Qt.Key_2 || k === Qt.Key_A)
            calificar("aprendida")
        else if (k === Qt.Key_Right)
            pasar()
        else if (k === Qt.Key_V)
            abrirPedido(carta.ancla, carta.cita)
        else if (k === Qt.Key_Down || k === Qt.Key_PageDown)
            carril.contentY = Math.max(0, Math.min(carril.contentY + (k === Qt.Key_Down ? 50 : carril.height * 0.8), carril.contentHeight - carril.height))
        else if (k === Qt.Key_Up || k === Qt.Key_PageUp)
            carril.contentY = Math.max(0, carril.contentY - (k === Qt.Key_Up ? 50 : carril.height * 0.8))
        else
            e.accepted = false
    }

    component Parrafo: Text { width: parent ? parent.width : 0; wrapMode: Text.Wrap; textFormat: Text.PlainText; font.pixelSize: raiz.normal; lineHeight: 1.15; color: tema.texto }

    Rectangle { anchors.fill: parent; color: tema.vista }
    MouseArea { anchors.fill: parent; onClicked: raiz.forceActiveFocus() } // que no llegue a la lista de debajo

    Item {
        id: arriba
        width: parent.width
        height: tema.tactil ? 50 : 40
        Boton { id: atras; x: 6; anchors.verticalCenter: parent.verticalCenter; soloIcono: true; icono: "window-close"; text: "Terminar"; atajo: "Esc"; onClicked: raiz.terminado() }
        Rectangle {
            anchors { left: atras.right; leftMargin: 8; right: cuantas.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
            height: 6
            radius: 3
            color: tema.cabecera
            Rectangle { width: raiz.cola.length ? parent.width * raiz.i / raiz.cola.length : 0; height: 6; radius: 3; color: tema.acento }
        }
        Text { id: cuantas; anchors { right: deshacer.left; rightMargin: 4; verticalCenter: parent.verticalCenter } text: Math.min(raiz.i + 1, raiz.cola.length) + " de " + raiz.cola.length; font.pixelSize: 13; color: tema.tenue }
        Boton { id: deshacer; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } enabled: raiz.hechas.length > 0; soloIcono: true; icono: "edit-undo"; text: "Volver a la anterior"; atajo: "Z"; onClicked: raiz.volver() }
    }

    Flickable {
        id: carril
        readonly property real margen: Math.max(14, (width - 640) / 2)
        anchors { top: arriba.bottom; bottom: abajo.top; left: parent.left; right: parent.right }
        visible: !raiz.fin
        clip: true
        contentHeight: dentro.height + 30
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        MouseArea { // tocar la tarjeta también la destapa
            width: carril.width
            height: Math.max(carril.height, carril.contentHeight)
            onClicked: { raiz.forceActiveFocus(); raiz.vista = true }
        }
        Column {
            id: dentro
            x: carril.margen
            y: 14
            width: carril.width - 2 * carril.margen
            spacing: 14
            Row {
                spacing: 8
                Rectangle { width: 10; height: 10; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: raiz.colores[raiz.carta.cat || 0] || tema.tenue }
                Text { text: [raiz.carta.categoria, raiz.carta.etiqueta].filter(x => !!x).join("  ·  "); font.pixelSize: 13; color: tema.tenue }
            }
            Parrafo { visible: !!raiz.carta.seccion && raiz.delante !== raiz.carta.seccion; text: raiz.carta.seccion || ""; font.pixelSize: 13; color: tema.tenue }
            Parrafo { text: raiz.delante; font.pixelSize: raiz.normal + 5; font.weight: Font.DemiBold }
            Column {
                visible: raiz.vista && raiz.hayDetras
                width: parent.width
                spacing: 12
                Rectangle { width: parent.width; height: 1; color: tema.borde }
                Parrafo { visible: !!raiz.carta.titulo && !!raiz.carta.cita; text: raiz.carta.cita ? "“" + raiz.carta.cita + "”" : "" }
                Text {
                    visible: !!raiz.carta.nota
                    width: parent.width
                    text: raiz.carta.nota || ""
                    textFormat: Text.MarkdownText
                    wrapMode: Text.Wrap
                    font.pixelSize: raiz.normal
                    color: tema.texto
                    linkColor: tema.acento
                }
                Repeater { // lo que cuelga de ella
                    model: raiz.carta.hijas || []
                    Column {
                        required property var modelData
                        x: 14
                        width: parent.width - 14
                        Parrafo { visible: text !== ""; text: modelData.titulo; font.weight: Font.DemiBold }
                        Parrafo { visible: text !== ""; text: modelData.cita ? "“" + modelData.cita + "”" : "" }
                        Parrafo { visible: text !== ""; text: modelData.nota; color: tema.tenue }
                    }
                }
            }
        }
    }

    Column { // al acabar
        visible: raiz.fin
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 360)
        spacing: 12
        Parrafo { horizontalAlignment: Text.AlignHCenter; text: raiz.cola.length === 0 ? "No hay nada que repasar." : "Repaso terminado"; font.pixelSize: raiz.normal + 5; font.weight: Font.DemiBold }
        Parrafo { visible: raiz.cola.length > 0; horizontalAlignment: Text.AlignHCenter; color: tema.tenue
            text: raiz.aprendidas + (raiz.aprendidas === 1 ? " aprendida" : " aprendidas") + "  ·  " + raiz.otraVez.length + " para repetir" }
        Flow {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, implicitWidth)
            spacing: 8
            Boton { visible: raiz.otraVez.length > 0; relleno: true; text: "Otra vuelta con las de repetir"; onClicked: raiz.empezar(raiz.otraVez) }
            Boton { relleno: raiz.otraVez.length === 0; text: "Terminar"; onClicked: raiz.terminado() }
        }
    }

    Item {
        id: abajo
        anchors.bottom: parent.bottom
        width: parent.width
        height: visible ? botones.height + 16 : 0
        visible: !raiz.fin
        Flow {
            id: botones
            anchors { left: parent.left; right: parent.right; leftMargin: carril.margen; rightMargin: carril.margen; verticalCenter: parent.verticalCenter }
            spacing: 8
            Boton { visible: !raiz.vista && raiz.hayDetras; width: parent.width; relleno: true; text: "Ver la respuesta"; onClicked: { raiz.forceActiveFocus(); raiz.vista = true } }
            Boton { visible: raiz.vista || !raiz.hayDetras; width: (parent.width - 8) / 2; text: "Repetir"; elegido: true; onClicked: { raiz.forceActiveFocus(); raiz.vista = true; raiz.calificar("repetir") } }
            Boton { visible: raiz.vista || !raiz.hayDetras; width: (parent.width - 8) / 2; relleno: true; text: "Aprendida"; onClicked: { raiz.forceActiveFocus(); raiz.vista = true; raiz.calificar("aprendida") } }
            Boton { visible: raiz.vista || !raiz.hayDetras; text: "Ver en el documento"; onClicked: raiz.abrirPedido(raiz.carta.ancla, raiz.carta.cita) }
            Boton { text: "Saltar"; onClicked: { raiz.forceActiveFocus(); raiz.pasar() } }
        }
    }
}
