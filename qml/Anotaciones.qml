import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Las anotaciones de un documento, para estudiarlas sin el original. Con el teclado: escribir busca, ↓ pasa a la lista,
// Intro abre el original por ese punto (en una sección, la pliega), ← → pliegan, T va al texto.
FocusScope {
    id: raiz

    required property var modelo // VistaAnotaciones
    property var cats: []        // las categorías elegidas: ninguna, todas
    property bool repetir: false
    signal enfocada()
    signal abrirPedido(string archivo, string ancla, string cita)
    signal textoPedido(int linea)
    signal enlacePedido(string enlace)

    readonly property var oscuros: ["#8a9199", "#ffd43b", "#51cf66", "#ff6b6b", "#4dabf7", "#ffa94d", "#b197fc", "#3bc9db", "#a9b665"]
    readonly property var claros: ["#6b737c", "#c99700", "#2b8a3e", "#d6336c", "#1971c2", "#e8590c", "#7048e8", "#0c8599", "#66800b"]
    function color(cat: int): color { return (tema.claro ? claros : oscuros)[cat] || tema.tenue }
    readonly property int normal: tema.tactil ? 16 : 15
    readonly property real margen: Math.max(12, (width - 760) / 2)

    function enfocar() {
        if (tema.tactil) // que no salga el teclado
            lista.forceActiveFocus()
        else
            buscar.forceActiveFocus()
    }
    onActiveFocusChanged: if (activeFocus) enfocada()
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

    Rectangle { anchors.fill: parent; color: tema.vista }

    Column {
        id: arriba
        x: raiz.margen
        width: raiz.width - 2 * raiz.margen
        topPadding: 10
        bottomPadding: 8
        spacing: 8
        Text {
            width: parent.width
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
        Keys.onPressed: e => {
            const f = model[marcada]
            if (!f || (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)))
                return
            if ((e.key === Qt.Key_Left || e.key === Qt.Key_Right) && f.clase === "seccion" && !raiz.modelo.filtrando) {
                if (f.plegada === (e.key === Qt.Key_Right))
                    raiz.modelo.plegar(f.seccion)
                e.accepted = true
            } else if (e.text === "t" && f.linea >= 0) {
                raiz.textoPedido(f.linea)
                e.accepted = true
            } else if (e.text === "/") {
                buscar.enfocarTodo()
                e.accepted = true
            }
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
                color: tema.ventana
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
                    onClicked: { lista.marcada = fila.index; lista.forceActiveFocus() }
                    onDoubleClicked: raiz.abrir(fila.modelData)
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
                            width: parent.width - punto.width - 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: fila.clase === "nota" ? (fila.modelData.titulo || fila.modelData.categoria) + (fila.modelData.repaso === "repetir" ? "  ↻" : fila.modelData.repaso === "aprendida" ? "  ✓" : "") : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.pixelSize: fila.modelData.titulo ? raiz.normal + 1 : 12
                            font.weight: fila.modelData.titulo ? Font.Bold : Font.Normal
                            color: fila.modelData.titulo ? tema.texto : tema.tenue
                        }
                        Rectangle { // dónde está: abre el original
                            id: punto
                            anchors.right: parent.right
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
}
