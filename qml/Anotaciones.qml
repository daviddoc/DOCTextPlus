import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Las anotaciones de un documento, para estudiarlas sin el original. Con el teclado: escribir busca, ↓ pasa a la lista,
// Intro abre el original por ese punto (en una sección, la pliega), ← → pliegan, T va al texto.
// Sobre una anotación: 0-8 categoría, R repetir, E escribir la nota, Supr borrar, Tab colgar, Mayús+Tab soltar, Ctrl+Z deshacer.
FocusScope {
    id: raiz

    required property var modelo // VistaAnotaciones
    property var cats: []        // las categorías elegidas: ninguna, todas
    property bool repetir: false
    property bool enPanel: false // al lado del documento: pulsar una lleva a su sitio
    signal enfocada()
    signal salir()
    signal abrirPedido(string archivo, string ancla, string cita)
    signal textoPedido(int linea)
    signal enlacePedido(string enlace)
    signal aviso(string texto, bool conDeshacer, bool grave)

    // ---------- Cambiar ----------

    property string editando: "" // el identificador de la que está en la ficha
    property var suya: ({})
    function hecho(mensaje: string, id: string) {
        if (mensaje !== "") {
            aviso(mensaje, false, true)
            return
        }
        Qt.callLater(() => {
            const i = modelo.filaDe(id)
            if (i >= 0)
                lista.irA(i)
        })
    }
    function cambiar(que: string, id: string, valor: var) {
        const mensaje = que === "cat" ? modelo.ponerCategoria(id, valor) : que === "repetir" ? modelo.alternarRepetir(id) : que === "colgar" ? modelo.colgar(id) : modelo.soltar(id)
        hecho(mensaje, id)
        if (editando === id)
            suya = modelo.anotacion(id)
    }
    function borrar(id: string) {
        const mensaje = modelo.borrar(id)
        if (mensaje !== "")
            aviso(mensaje, false, true)
        else
            aviso("Anotación borrada", true, false)
    }
    function abrirFicha(id: string, escribir: bool) {
        suya = modelo.anotacion(id)
        if (suya.cat === undefined)
            return
        rotulo.text = suya.titulo
        escrito.text = suya.nota
        editando = id
        if (escribir || !tema.tactil)
            escrito.forceActiveFocus()
        else
            ficha.forceActiveFocus()
        escrito.cursorPosition = escrito.length
    }
    function cerrarFicha(guardar: bool) {
        if (editando === "")
            return
        const id = editando
        if (guardar) {
            Qt.inputMethod.commit()
            const mensaje = modelo.ponerNota(id, rotulo.text, escrito.text)
            if (mensaje !== "") { // no se pierde lo escrito
                aviso(mensaje, false, true)
                return
            }
        }
        editando = ""
        lista.forceActiveFocus()
        hecho("", id)
    }
    Component.onDestruction: if (editando !== "") modelo.ponerNota(editando, rotulo.text, escrito.text) // al cambiar de pestaña no se pierde

    readonly property var oscuros: ["#8a9199", "#ffd43b", "#51cf66", "#ff6b6b", "#4dabf7", "#ffa94d", "#b197fc", "#3bc9db", "#a9b665"]
    readonly property var claros: ["#6b737c", "#c99700", "#2b8a3e", "#d6336c", "#1971c2", "#e8590c", "#7048e8", "#0c8599", "#66800b"]
    function color(cat: int): color { return (tema.claro ? claros : oscuros)[cat] || tema.tenue }
    readonly property int normal: tema.tactil ? 16 : enPanel ? 14 : 15
    readonly property real margen: enPanel ? 8 : Math.max(12, (width - 760) / 2)

    // Con «todas», las que aún no están aprendidas.
    function repasar(todas: bool) {
        const ids = modelo.paraRepasar(todas)
        if (ids.length === 0) {
            aviso(todas ? "Ya están todas aprendidas." : "No hay ninguna marcada para repetir. Se marcan con R, o en la ficha de cada una.", false, false)
            return
        }
        cargaRepaso.active = true
        cargaRepaso.item.empezar(ids)
    }
    function enfocar() {
        if (cargaRepaso.item) {
            cargaRepaso.item.forceActiveFocus()
            return
        }
        if (editando !== "")
            escrito.forceActiveFocus()
        else if (tema.tactil) // que no salga el teclado
            lista.forceActiveFocus()
        else
            buscar.forceActiveFocus()
    }
    onActiveFocusChanged: if (activeFocus) enfocada()
    function senalar(id: string) {
        let i = modelo.filaDe(id)
        if (i < 0 && modelo.filtrando) { // la escondía el filtro
            cats = []
            repetir = false
            buscar.clear()
            filtrar()
            i = modelo.filaDe(id)
        }
        if (i >= 0) {
            lista.irA(i)
            lista.forceActiveFocus()
        }
    }
    // La fila de esa línea del texto, señalada y a la vista.
    function seguir(linea: int) {
        const i = modelo.filaEn(linea)
        if (i >= 0)
            lista.irA(i)
    }
    readonly property int lineaMarcada: { const f = lista.model[lista.marcada]; return f ? f.linea : -1 }

    function filtrar() {
        modelo.filtrar(buscar.displayText, cats, repetir)
        lista.primera()
        const i = modelo.filtrando ? modelo.filas.findIndex(f => f.clase === "nota") : -1 // lo señalado, la primera que coincide
        if (i >= 0)
            lista.marcada = i
    }
    function alternar(cat: int) {
        cats = cats.includes(cat) ? cats.filter(c => c !== cat) : cats.concat([cat])
        filtrar()
    }
    function abrir(f: var) {
        if (f.clase === "nota" && f.ancla !== "" && modelo.fuente !== "")
            abrirPedido(modelo.fuente, f.ancla, f.cita)
    }
    Component.onCompleted: modelo.filtrar("", [], false)

    Rectangle { anchors.fill: parent; color: raiz.enPanel ? tema.ventana : tema.vista }

    Column {
        id: arriba
        x: raiz.margen
        width: raiz.width - 2 * raiz.margen
        topPadding: 10
        bottomPadding: 8
        spacing: 8
        Text {
            width: parent.width
            visible: !raiz.enPanel // ahí ya está el nombre del documento
            text: raiz.modelo.titulo
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: raiz.normal + 5
            font.weight: Font.Bold
            color: tema.texto
        }
        Campo {
            id: buscar
            objectName: "buscarAnotacion"
            width: parent.width
            busca: true
            resultados: lista
            conIntro: false
            placeholderText: raiz.modelo.total === 1 ? "Buscar en 1 anotación" : "Buscar en " + raiz.modelo.total + " anotaciones"
            onDisplayTextChanged: raiz.filtrar()
            onLimpiado: raiz.filtrar()
            onSalir: raiz.salir()
            onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: raiz.modelo.categorias
                Ficha {
                    required property var modelData
                    texto: modelData.nombre + "  " + modelData.cuantas
                    punto: raiz.color(modelData.n)
                    puesta: raiz.cats.includes(modelData.n)
                    onPulsada: raiz.alternar(modelData.n)
                }
            }
            Ficha {
                visible: raiz.modelo.repetir > 0 || raiz.repetir
                texto: "Para repetir  " + raiz.modelo.repetir
                puesta: raiz.repetir
                onPulsada: { raiz.repetir = !raiz.repetir; raiz.filtrar() }
            }
            Ficha {
                visible: raiz.modelo.repetir > 0
                texto: "Repasar"
                punto: tema.acento
                onPulsada: raiz.repasar(false)
            }
            Ficha {
                visible: raiz.modelo.haySecciones && !raiz.modelo.filtrando
                texto: "Plegar o desplegar"
                onPulsada: raiz.modelo.plegarTodo()
            }
        }
    }
    component Ficha: Rectangle {
        id: ficha
        property string texto: ""
        property color punto: "transparent"
        property bool puesta: false
        signal pulsada()
        implicitWidth: dentro.implicitWidth + 20
        implicitHeight: tema.tactil ? 36 : 26
        radius: height / 2
        color: puesta ? tema.marcado : sobreFicha.containsMouse ? tema.sobre : tema.ventana
        border.width: 1
        border.color: puesta ? tema.acento : tema.borde
        Accessible.role: Accessible.Button
        Accessible.name: texto
        Accessible.onPressAction: pulsada()
        Row {
            id: dentro
            anchors.centerIn: parent
            spacing: 6
            Rectangle { visible: ficha.punto.a > 0; width: 9; height: 9; radius: 5; color: ficha.punto; anchors.verticalCenter: parent.verticalCenter }
            Text { text: ficha.texto; font.pixelSize: 13; color: tema.texto }
        }
        MouseArea { id: sobreFicha; anchors.fill: parent; hoverEnabled: true; onClicked: ficha.pulsada() }
    }

    ListaBuscada {
        id: lista
        objectName: "listaAnotaciones"
        anchors { top: arriba.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
        buscador: buscar
        model: raiz.modelo.filas
        elegible: i => lista.model[i] && lista.model[i].clase !== "libre"
        onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        // Al cambiar las filas, la lista vuelve arriba: se queda donde estaba.
        property real donde: 0
        onContentYChanged: if (count > 0) donde = contentY
        onModelChanged: { const y = donde; Qt.callLater(() => { forceLayout(); contentY = Math.max(originY, Math.min(y, originY + contentHeight - height)) }) }
        onElegidaFila: (i, otra) => {
            const f = model[i]
            if (f.clase === "seccion")
                raiz.modelo.plegar(f.seccion)
            else if (otra)
                raiz.textoPedido(f.linea)
            else
                raiz.abrir(f)
        }
        Keys.onShortcutOverride: e => e.accepted = (!e.modifiers && e.text !== "" && "012345678ret/".includes(e.text)) || e.key === Qt.Key_Delete || (e.modifiers === Qt.ControlModifier && e.key === Qt.Key_Z)
        atender: e => {
            const f = model[marcada], solo = !(e.modifiers & ~Qt.ShiftModifier)
            if (e.modifiers === Qt.ControlModifier && e.key === Qt.Key_Z) {
                raiz.modelo.deshacer()
                raiz.aviso("", false, false)
            } else if (!f) {
                return false
            } else if (f.clase === "nota" && (e.key === Qt.Key_Backtab || (e.key === Qt.Key_Tab && (e.modifiers & Qt.ShiftModifier)))) {
                raiz.cambiar("soltar", f.id)
            } else if (!solo) {
                return false
            } else if (f.clase === "nota" && e.key === Qt.Key_Tab) {
                raiz.cambiar("colgar", f.id)
            } else if (f.clase === "nota" && e.text.length === 1 && e.text >= "0" && e.text <= "8") {
                raiz.cambiar("cat", f.id, parseInt(e.text))
            } else if (f.clase === "nota" && e.text === "r") {
                raiz.cambiar("repetir", f.id)
            } else if (f.clase === "nota" && (e.text === "e" || e.key === Qt.Key_F2)) {
                raiz.abrirFicha(f.id, true)
            } else if (f.clase === "nota" && e.key === Qt.Key_Delete) {
                raiz.borrar(f.id)
            } else if ((e.key === Qt.Key_Left || e.key === Qt.Key_Right) && f.clase === "seccion" && !raiz.modelo.filtrando) {
                if (f.plegada === (e.key === Qt.Key_Right))
                    raiz.modelo.plegar(f.seccion)
            } else if (e.text === "t" && f.linea >= 0) {
                raiz.textoPedido(f.linea)
            } else if (e.text === "/") {
                buscar.enfocarTodo()
            } else {
                return false
            }
            return true
        }
        footer: Item { width: 1; height: 40 }

        delegate: Item {
            id: fila
            required property int index
            required property var modelData
            readonly property string clase: modelData.clase
            readonly property bool senalada: lista.senalada === index
            readonly property real hueco: raiz.margen + (clase === "nota" ? modelData.nivel * 22 : 0)
            width: lista.width
            height: clase === "nota" ? caja.height + 8 : clase === "seccion" ? cabeza.height + (modelData.nivel ? 10 : 18) : suelto.height + 10

            Rectangle { // sección
                id: cabeza
                visible: fila.clase === "seccion"
                x: fila.hueco - 4
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                width: lista.width - 2 * raiz.margen + 8
                height: visible ? Math.max(tema.tactil ? 38 : 28, rotulo.implicitHeight + 8) : 0
                radius: 6
                color: fila.senalada ? tema.marcado : ratonCabeza.containsMouse ? tema.sobre : "transparent"
                Row {
                    x: 4
                    width: parent.width - 8
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Text { text: fila.modelData.plegada ? "▸" : "▾"; color: tema.tenue; font.pixelSize: raiz.normal; width: 12; anchors.verticalCenter: parent.verticalCenter }
                    Text {
                        id: rotulo
                        width: Math.min(implicitWidth, parent.width - 70)
                        text: fila.modelData.titulo || ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.pixelSize: raiz.normal + Math.max(0, 3 - 2 * fila.modelData.nivel)
                        font.weight: Font.DemiBold
                        color: tema.texto
                    }
                    Text { text: fila.modelData.cuantas || ""; color: tema.tenue; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: ratonCabeza; anchors.fill: parent; hoverEnabled: true; onClicked: { lista.marcada = fila.index; lista.forceActiveFocus(); raiz.modelo.plegar(fila.modelData.seccion) } }
            }

            Rectangle { // anotación
                id: caja
                visible: fila.clase === "nota"
                x: fila.hueco
                y: 4
                width: lista.width - fila.hueco - raiz.margen
                height: visible ? texto.height + 20 : 0
                radius: 8
                color: raiz.enPanel ? tema.vista : tema.ventana
                border.width: fila.senalada ? 2 : 0
                border.color: tema.acento
                Rectangle { // la categoría
                    width: 5
                    height: parent.height
                    radius: 2
                    color: fila.clase === "nota" ? raiz.color(fila.modelData.cat) : "transparent"
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { lista.marcada = fila.index; lista.forceActiveFocus(); if (raiz.enPanel) raiz.abrir(fila.modelData) }
                    onDoubleClicked: if (!raiz.enPanel) raiz.abrir(fila.modelData)
                }
                Column {
                    id: texto
                    x: 16
                    y: 10
                    width: parent.width - 28
                    spacing: 5
                    Item {
                        width: parent.width
                        height: Math.max(nombre.implicitHeight, punto.height)
                        Text {
                            id: nombre
                            width: parent.width - punto.width - mas.width - 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: fila.clase === "nota" ? (fila.modelData.titulo || fila.modelData.categoria) + (fila.modelData.repaso === "repetir" ? "  ↻" : fila.modelData.repaso === "aprendida" ? "  ✓" : "") : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.pixelSize: fila.modelData.titulo ? raiz.normal + 1 : 12
                            font.weight: fila.modelData.titulo ? Font.Bold : Font.Normal
                            color: fila.modelData.titulo ? tema.texto : tema.tenue
                        }
                        Rectangle { // cambiarla
                            id: mas
                            anchors.right: parent.right
                            width: tema.tactil ? 40 : 26
                            height: punto.height
                            radius: 4
                            color: ratonMas.containsMouse ? tema.sobre : "transparent"
                            Text { anchors.centerIn: parent; text: "⋯"; font.pixelSize: 16; color: tema.tenue }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Cambiar la anotación"
                            Accessible.onPressAction: raiz.abrirFicha(fila.modelData.id, false)
                            MouseArea { id: ratonMas; anchors.fill: parent; hoverEnabled: true; onClicked: { lista.marcada = fila.index; raiz.abrirFicha(fila.modelData.id, false) } }
                        }
                        Rectangle { // dónde está: abre el original
                            id: punto
                            anchors.right: mas.left
                            width: donde.implicitWidth + 12
                            height: tema.tactil ? 32 : 20
                            radius: 4
                            color: ratonPunto.containsMouse ? tema.sobre : "transparent"
                            Text { id: donde; anchors.centerIn: parent; text: fila.modelData.etiqueta || ""; textFormat: Text.PlainText; font.pixelSize: 12; color: tema.enlace }
                            Accessible.role: Accessible.Link
                            Accessible.name: "Abrir el original por " + donde.text
                            MouseArea { id: ratonPunto; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { lista.marcada = fila.index; raiz.abrir(fila.modelData) } }
                        }
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        text: fila.clase === "nota" ? fila.modelData.cita || "" : ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        lineHeight: 1.15
                        font.pixelSize: raiz.normal
                        color: tema.texto
                    }
                    Text { // lo escrito por quien anota
                        width: parent.width
                        visible: text !== ""
                        text: fila.clase === "nota" ? fila.modelData.nota || "" : ""
                        textFormat: text.includes("![") ? Text.PlainText : Text.MarkdownText // sin traer imágenes de fuera
                        wrapMode: Text.Wrap
                        lineHeight: 1.1
                        font.pixelSize: raiz.normal
                        font.italic: true
                        color: tema.tenue
                        linkColor: tema.enlace
                        onLinkActivated: l => raiz.enlacePedido(l)
                    }
                }
            }

            Text { // texto suelto, escrito a mano
                id: suelto
                visible: fila.clase === "libre"
                x: fila.hueco
                y: 5
                width: lista.width - 2 * raiz.margen
                height: visible ? implicitHeight : 0
                text: visible ? fila.modelData.nota : ""
                textFormat: text.includes("![") ? Text.PlainText : Text.MarkdownText
                wrapMode: Text.Wrap
                font.pixelSize: raiz.normal
                color: tema.texto
                linkColor: tema.enlace
                onLinkActivated: l => raiz.enlacePedido(l)
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 30
            visible: lista.count === 0
            text: "Nada coincide"
            color: tema.tenue
            font.pixelSize: raiz.normal
        }
    }

    // La ficha de una anotación: arriba, para que el teclado del móvil no la tape.
    Rectangle {
        anchors.fill: parent
        visible: raiz.editando !== ""
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea { anchors.fill: parent; onClicked: raiz.cerrarFicha(true); onWheel: e => e.accepted = true }
    }
    FocusScope {
        id: ficha
        objectName: "fichaAnotacion"
        visible: raiz.editando !== ""
        x: raiz.margen
        y: 8
        width: raiz.width - 2 * raiz.margen
        height: Math.min(dentro.implicitHeight + 24, raiz.height - 16)
        onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        Keys.onEscapePressed: raiz.cerrarFicha(false)
        Rectangle { anchors.fill: parent; radius: 10; color: tema.ventana; border.width: 1; border.color: tema.borde }
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors { fill: parent; margins: 12 }
            clip: true
            contentHeight: dentro.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: dentro
                width: parent.width
                spacing: 10
                Text {
                    width: parent.width
                    text: (raiz.suya.etiqueta || "") + "  ·  " + (raiz.suya.cita || raiz.suya.categoria || "")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.Wrap
                    font.pixelSize: raiz.normal
                    color: tema.tenue
                }
                Campo {
                    id: rotulo
                    objectName: "tituloAnotacion"
                    width: parent.width
                    placeholderText: "Título (opcional)"
                    Keys.onPressed: e => {
                        if (e.key !== Qt.Key_Return && e.key !== Qt.Key_Enter && e.key !== Qt.Key_Down)
                            return
                        e.accepted = true
                        if (e.modifiers & Qt.ControlModifier) raiz.cerrarFicha(true); else escrito.forceActiveFocus()
                    }
                    onSalir: raiz.cerrarFicha(false)
                }
                ScrollView {
                    width: parent.width
                    height: Math.max(90, Math.min(escrito.implicitHeight, Math.max(90, raiz.height * 0.35)))
                    TextArea {
                        id: escrito
                        objectName: "notaAnotacion"
                        placeholderText: "Tu nota"
                        wrapMode: TextEdit.Wrap
                        font.pixelSize: raiz.normal
                        color: tema.texto
                        placeholderTextColor: tema.tenue
                        selectionColor: tema.seleccion
                        selectedTextColor: tema.texto
                        selectByMouse: true
                        background: Rectangle { color: tema.vista; radius: 6; border.width: 1; border.color: escrito.activeFocus ? tema.acento : tema.borde }
                        KeyNavigation.priority: KeyNavigation.BeforeItem
                        KeyNavigation.backtab: rotulo
                        Keys.onPressed: e => {
                            if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                                e.accepted = true
                                raiz.cerrarFicha(true)
                            }
                        }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: raiz.editando !== "" ? raiz.modelo.todasLasCategorias() : []
                        Ficha {
                            required property var modelData
                            texto: modelData.n + "  " + modelData.nombre
                            punto: raiz.color(modelData.n)
                            puesta: raiz.suya.cat === modelData.n
                            onPulsada: raiz.cambiar("cat", raiz.editando, modelData.n)
                        }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: 6
                    Ficha { texto: "Para repetir"; puesta: raiz.suya.repaso === "repetir"; onPulsada: raiz.cambiar("repetir", raiz.editando) }
                    Ficha { texto: "Colgar de la anterior"; visible: raiz.suya.nivel < 2; onPulsada: raiz.cambiar("colgar", raiz.editando) }
                    Ficha { texto: "Soltar"; visible: raiz.suya.nivel > 0; onPulsada: raiz.cambiar("soltar", raiz.editando) }
                    Ficha {
                        texto: "Ver en el texto"
                        onPulsada: {
                            const id = raiz.editando
                            raiz.cerrarFicha(true)
                            const f = raiz.modelo.filas[raiz.modelo.filaDe(id)]
                            if (raiz.editando === "" && f)
                                raiz.textoPedido(f.linea)
                        }
                    }
                    Ficha { texto: "Borrar"; punto: tema.negativo; onPulsada: { const id = raiz.editando; raiz.editando = ""; lista.forceActiveFocus(); raiz.borrar(id) } }
                }
                Row {
                    anchors.right: parent.right
                    spacing: 8
                    Boton { text: "Cancelar"; onClicked: raiz.cerrarFicha(false) }
                    Boton { text: "Guardar"; onClicked: raiz.cerrarFicha(true) }
                }
            }
        }
    }

    Loader { // tapa la lista mientras dura
        id: cargaRepaso
        anchors.fill: parent
        active: false
        sourceComponent: Repaso {
            modelo: raiz.modelo
            colores: tema.claro ? raiz.claros : raiz.oscuros
            normal: raiz.normal
            onActiveFocusChanged: if (activeFocus) raiz.enfocada()
            onTerminado: { cargaRepaso.active = false; lista.forceActiveFocus() }
            onAbrirPedido: (ancla, cita) => raiz.abrirPedido(raiz.modelo.fuente, ancla, cita)
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer, grave)
        }
    }
}
