import QtQuick
import QtQuick.Controls.Basic

// Buscar y reemplazar en la nota: encima del texto. Intro o ↓, el siguiente; Mayús+Intro o ↑, el anterior; Esc cierra.
Rectangle {
    id: barra

    required property var busqueda // { texto, pone, conPone, caso, palabra, regex }
    property var hallador: null
    property bool editable: true
    readonly property bool estrecha: width < 620
    readonly property bool conPone: busqueda.conPone && editable
    property string dicho: "" // lo último que se ha hecho
    signal ir(int paso, bool aqui)
    signal este()
    signal salir()
    signal enfocada()

    function empezar(enPone: bool) {
        dicho = ""
        if (escrito.text !== busqueda.texto)
            escrito.text = busqueda.texto
        if (enPone && conPone)
            pone.enfocarTodo()
        else
            escrito.enfocarTodo()
    }
    function todos() {
        const n = hallador.reemplazarTodos()
        dicho = n === 0 ? "" : n === 1 ? "1 cambiada" : n + " cambiadas"
    }
    function cambiar(que: string) {
        busqueda.poner(que, !busqueda[que])
        escrito.forceActiveFocus()
    }

    Component.onCompleted: escrito.text = busqueda.texto
    Connections { // se ha escrito en la de otro panel
        target: barra.busqueda
        function onTextoChanged() { barra.dicho = ""; if (!escrito.activeFocus && escrito.text !== barra.busqueda.texto) escrito.text = barra.busqueda.texto }
        function onPoneChanged() { if (!pone.activeFocus && pone.text !== barra.busqueda.pone) pone.text = barra.busqueda.pone }
    }

    implicitHeight: filas.height + 12
    color: tema.ventana
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: tema.borde }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: e => e.accepted = true } // que no llegue al texto

    component Marca: Boton {
        id: marca
        property string dice: ""
        implicitWidth: Math.max(tema.tactil ? 44 : 34, contentItem.children[1].implicitWidth + 16)
        ToolTip.visible: hovered && !down
        ToolTip.delay: 700
        ToolTip.text: dice
    }
    component Opciones: Row {
        spacing: 2
        Marca { text: "Aa"; dice: "Distinguir mayúsculas y minúsculas"; elegido: barra.busqueda.caso; onClicked: barra.cambiar("caso") }
        Marca { text: "[ab]"; dice: "Palabra completa"; elegido: barra.busqueda.palabra; onClicked: barra.cambiar("palabra") }
        Marca { text: ".*"; dice: "Expresión regular"; elegido: barra.busqueda.regex; onClicked: barra.cambiar("regex") }
        Marca {
            text: "Sel"
            dice: "Solo en lo seleccionado"
            elegido: !!barra.hallador && barra.hallador.limitado
            onClicked: {
                if (!barra.hallador.limitar(!elegido))
                    barra.dicho = "Selecciona antes un trozo"
                escrito.forceActiveFocus()
            }
        }
    }

    Column {
        id: filas
        x: 8
        y: 6
        width: parent.width - 16
        spacing: 4
        Item {
            width: parent.width
            height: escrito.height
            Boton {
                id: flecha
                anchors.verticalCenter: parent.verticalCenter
                visible: barra.editable
                width: visible ? implicitWidth : 0
                text: barra.conPone ? "Solo buscar" : "Reemplazar"
                icono: barra.conPone ? "go-down" : "go-next"
                soloIcono: true
                onClicked: { barra.busqueda.conPone = !barra.busqueda.conPone; (barra.conPone ? pone : escrito).forceActiveFocus() }
            }
            Campo {
                id: escrito
                objectName: "buscarEnNota"
                anchors { left: flecha.right; leftMargin: 4; right: cuenta.left; rightMargin: 8 }
                placeholderText: "Buscar en la nota"
                resultados: QtObject { // ↓ e Intro
                    function entrar() { barra.ir(1, false) }
                    function elegirMarcada(otra) { barra.ir(1, false) }
                }
                onDisplayTextChanged: {
                    if (displayText === barra.busqueda.texto)
                        return
                    barra.busqueda.texto = displayText
                    barra.ir(1, true)
                }
                onActiveFocusChanged: if (activeFocus) barra.enfocada()
                onSalir: barra.salir()
                Keys.onUpPressed: barra.ir(-1, false)
                Keys.onPressed: e => {
                    if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ShiftModifier)) {
                        e.accepted = true
                        barra.ir(-1, false)
                    }
                }
            }
            Text {
                id: cuenta
                objectName: "cuentaHallados"
                anchors { right: mandos.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
                readonly property bool mal: !!barra.hallador && (barra.hallador.error !== "" || (barra.busqueda.texto !== "" && barra.hallador.cuantos === 0))
                width: Math.max(implicitWidth, barra.estrecha ? 0 : 90)
                horizontalAlignment: Text.AlignRight
                text: barra.dicho !== "" ? barra.dicho : !barra.hallador || barra.busqueda.texto === "" ? "" : barra.hallador.error !== "" ? "No vale" : mal ? "Nada"
                      : (barra.hallador.cual > 0 ? barra.hallador.cual : "–") + " de " + barra.hallador.cuantos
                font.pixelSize: 13
                color: mal && barra.dicho === "" ? tema.negativo : tema.tenue
            }
            Row {
                id: mandos
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                Boton { text: "Anterior"; atajo: "Mayús+Intro"; icono: "go-up"; soloIcono: true; onClicked: barra.ir(-1, false) }
                Boton { text: "Siguiente"; atajo: "Intro"; icono: "go-down"; soloIcono: true; onClicked: barra.ir(1, false) }
                Loader { active: !barra.estrecha; visible: active; sourceComponent: Opciones {} }
                Boton { text: "Cerrar"; atajo: "Esc"; icono: "window-close"; soloIcono: true; onClicked: barra.salir() }
            }
        }
        Loader { active: barra.estrecha; visible: active; sourceComponent: Opciones {} }
        Item {
            width: parent.width
            height: pone.height
            visible: barra.conPone
            Campo {
                id: pone
                objectName: "reemplazarEnNota"
                anchors { left: parent.left; leftMargin: flecha.width + 4; right: hacer.left; rightMargin: 8 }
                placeholderText: "Reemplazar con"
                Component.onCompleted: text = barra.busqueda.pone
                resultados: QtObject {
                    function entrar() { barra.ir(1, false) }
                    function elegirMarcada(otra) { barra.dicho = ""; barra.este() }
                }
                onDisplayTextChanged: barra.busqueda.pone = displayText
                onActiveFocusChanged: if (activeFocus) barra.enfocada()
                onSalir: barra.salir()
                Keys.onUpPressed: escrito.enfocarTodo()
                Keys.onPressed: e => {
                    if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & (Qt.AltModifier | Qt.ControlModifier))) {
                        e.accepted = true
                        barra.todos()
                    }
                }
            }
            Row {
                id: hacer
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 4
                enabled: !!barra.hallador && barra.hallador.cuantos > 0
                Boton { text: barra.estrecha ? "Este" : "Reemplazar"; onClicked: { barra.dicho = ""; barra.este() } }
                Boton { text: "Todos"; onClicked: barra.todos() }
            }
        }
    }
}
