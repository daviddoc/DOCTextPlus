import QtQuick
import QtQuick.Controls.Basic
import DOCText

// La nota para leerla. Cada trozo es una fila y solo existen las que se ven.
FocusScope {
    id: raiz

    property var boveda
    property var documento
    readonly property int margen: width < 500 ? 16 : 28
    readonly property real util: Math.min(width - margen * 2, tema.anchoTexto > 0 ? letra * 46 : 1000) // unas ochenta letras
    readonly property real lado: tema.anchoTexto === 1 ? margen : (width - util) / 2
    readonly property int letra: tema.letra + (tema.tactil ? 0 : 1)
    property real arriba: 0           // por qué línea de la nota se va, con decimales
    property int primera: 0           // la línea que se ve arriba del todo
    property real avance: 0           // cuánto se ha avanzado, de 0 a 1
    readonly property int cuantas: modelo.cuantas
    readonly property alias lista: lista
    property var seleccionado: null   // el único trozo con texto seleccionado
    signal cambiada()                 // el texto
    signal movida()                   // la ha movido la persona
    signal enfocada()
    signal enlace(string cual, bool nueva, int linea)
    signal editarEn(int linea)

    // ---------- Anotaciones ----------

    property var tramos: [] // { id, cat, cita, linea, hasta }
    property var coloresNotas: []
    signal notaPulsada(string id)
    signal anotarPedido(int cat)
    property var elTrozo: null // del menú: el párrafo entero, si no hay nada seleccionado
    function seleccion(): string { return seleccionado ? seleccionado.selectedText.replace(/\s+/g, " ").trim() : "" }
    function deseleccionar() { if (seleccionado) seleccionado.deselect(); elTrozo = null }
    function porAnotar(): var {
        const s = seleccion()
        if (s !== "")
            return { cita: s, linea: seleccionado.suLinea() }
        return elTrozo || { cita: "", linea: primera }
    }
    // Las zonas de un letrero que están anotadas.
    function zonasDe(l: var, de: int, a: int): var {
        const r = []
        for (const t of tramos) {
            if (t.linea > a || t.hasta < de || l.length === 0)
                continue
            const s = lasNotas.buscarEn(l.getText(0, l.length), t.cita)
            if (s.desde === undefined)
                continue
            const i = s.desde, j = s.hasta
            let c = l.positionToRectangle(i), fin = c.x, y = c.y, alto = c.height
            for (let k = i + 1; k <= j; ++k) {
                const p = l.positionToRectangle(k)
                if (Math.abs(p.y - y) > 2) { // otro renglón
                    r.push({ id: t.id, cat: t.cat, x: c.x, y: y, w: fin - c.x, h: alto })
                    c = p
                    y = p.y
                    alto = p.height
                }
                fin = p.x
            }
            r.push({ id: t.id, cat: t.cat, x: c.x, y: y, w: fin - c.x, h: alto })
        }
        return r
    }
    MarcasNotas { id: lasNotas; visible: false }

    function enfocar() { lista.forceActiveFocus() }

    // La referencia baja por la ventana según se avanza en la nota: así el principio y el final coinciden con los del editor.
    readonly property real recorrido: Math.max(0, lista.contentHeight - lista.height)
    function mirarPrimera() {
        const i = lista.indexAt(lista.width / 2, lista.contentY + 1), f = i >= 0 ? lista.itemAtIndex(i) : null
        primera = f ? Math.floor(modelo.lineaDe(i, (lista.contentY - f.y) / Math.max(1, f.height))) : 0
    }
    function mirarArriba() {
        mirarPrimera()
        avance = recorrido < 1 ? 0 : Math.max(0, Math.min((lista.contentY - lista.originY) / recorrido, 1))
        const y = lista.contentY + avance * lista.height
        const i = lista.indexAt(lista.width / 2, y), f = i >= 0 ? lista.itemAtIndex(i) : null
        arriba = f ? modelo.lineaDe(i, (y - f.y) / Math.max(1, f.height)) : avance < 0.5 ? 0 : modelo.lineaDe(modelo.cuantas - 1, 1)
    }
    // Deja esa línea a esa altura de la ventana (de 0 a 1).
    function ponerArriba(linea: real, parte: real) {
        if (lista.movida)
            return
        const f = modelo.filaDe(linea)
        if (parte <= 0 || f.x < 0) {
            lista.positionViewAtBeginning()
        } else if (parte >= 0.999) {
            lista.positionViewAtEnd()
        } else {
            lista.positionViewAtIndex(f.x, ListView.Beginning)
            const o = lista.itemAtIndex(f.x)
            if (o)
                lista.contentY = Math.max(lista.originY, Math.min(o.y + f.y * o.height - parte * lista.height, lista.originY + recorrido))
        }
        arriba = linea
        avance = parte
        mirarPrimera()
    }
    // Lleva a esa línea y la señala.
    function irA(linea: int) {
        modelo.desplegarHasta(linea)
        const f = modelo.filaDe(linea)
        if (f.x < 0)
            return
        lista.positionViewAtIndex(f.x, ListView.Beginning)
        const o = lista.itemAtIndex(f.x) // en un trozo largo, la línea puede quedar lejos de su principio
        lista.contentY = Math.max(lista.originY, Math.min((o ? o.y + f.y * o.height : lista.contentY) - Math.min(60, lista.height / 4), lista.originY + recorrido))
        mirarArriba()
        senalar(linea)
    }
    function senalar(linea: int) {
        const o = lista.itemAtIndex(modelo.filaDe(linea).x)
        if (o)
            o.senalar()
    }
    function paso(cuanto: real) {
        lista.contentY = Math.max(lista.originY, Math.min(lista.contentY + cuanto, lista.originY + lista.contentHeight - lista.height))
        movidaAhora()
    }
    function movidaAhora() { mirarArriba(); movida() }
    function pulsado(destino: string, nueva: bool, linea: int) { enfocada(); enlace(destino, nueva, linea) }
    function lineaEnPunto(punto: point): int { // en coordenadas de lo que se desplaza
        const i = lista.indexAt(lista.width / 2, punto.y), f = i >= 0 ? lista.itemAtIndex(i) : null
        return f ? Math.floor(modelo.lineaDe(i, (punto.y - f.y) / Math.max(1, f.height))) : 0
    }
    function copiar() {
        if (seleccionado && seleccionado.selectedText !== "")
            seleccionado.copy()
    }

    Rectangle { anchors.fill: parent; color: tema.vista }
    Lectura {
        id: modelo
        boveda: raiz.boveda
        documento: raiz.documento
        letra: raiz.letra
        ancho: raiz.util
        onCambioFilas: raiz.cambiada()
    }

    ListView {
        id: lista
        anchors.fill: parent
        focus: true
        model: modelo
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 200
        // Con la rueda, el dedo o la barra; no cuando la coloca el programa.
        readonly property bool movida: moving || barra.pressed
        onContentYChanged: if (movida) raiz.movidaAhora()
        ScrollBar.vertical: ScrollBar { id: barra }
        property var desplazadas: ({})   // lo que se ha corrido de lado cada tabla
        property int turno: 0
        function correr(tabla: int, x: real) { desplazadas[tabla] = x; ++turno }

        TapHandler { onPressedChanged: if (pressed) { raiz.enfocada(); raiz.enfocar() } }
        Keys.onPressed: e => {
            const h = height - 40
            if (e.matches(StandardKey.Copy)) raiz.copiar()
            else if (!e.modifiers && e.key === Qt.Key_N) raiz.anotarPedido(0)
            else if (!e.modifiers && e.key >= Qt.Key_1 && e.key <= Qt.Key_8 && raiz.seleccion() !== "") raiz.anotarPedido(e.key - Qt.Key_0)
            else if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier) && e.key !== Qt.Key_Home && e.key !== Qt.Key_End) return
            else if (e.key === Qt.Key_Down) raiz.paso(50)
            else if (e.key === Qt.Key_Up) raiz.paso(-50)
            else if (e.key === Qt.Key_PageDown || (e.key === Qt.Key_Space && !(e.modifiers & Qt.ShiftModifier))) raiz.paso(h)
            else if (e.key === Qt.Key_PageUp || e.key === Qt.Key_Space) raiz.paso(-h)
            else if (e.key === Qt.Key_Home) { positionViewAtBeginning(); raiz.movidaAhora() }
            else if (e.key === Qt.Key_End) { positionViewAtEnd(); raiz.movidaAhora() }
            else return
            e.accepted = true
        }

        header: Text {
            x: raiz.lado
            width: raiz.util
            topPadding: 18
            bottomPadding: 12
            text: raiz.documento ? raiz.documento.titulo : ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: Math.round(raiz.letra * (tema.tactil ? 1.53 : 1.75))
            font.bold: true
            color: tema.texto
        }
        footer: Item { width: 1; height: Math.min(200, lista.height / 3) }

        // Texto con formato, que se puede seleccionar y tiene enlaces.
        component Letra: TextEdit {
            id: letrero
            property bool largo: true // renglones más separados
            property string cuerpo: ""
            text: largo ? "<div style=\"line-height:135%\">" + cuerpo + "</div>" : cuerpo
            textFormat: TextEdit.RichText
            readOnly: true
            selectByMouse: true
            activeFocusOnPress: false // el teclado lo lleva la lista entera
            persistentSelection: true
            wrapMode: TextEdit.Wrap
            font.pixelSize: raiz.letra
            color: tema.texto
            selectionColor: tema.seleccion
            selectedTextColor: tema.texto
            onSelectedTextChanged: {
                if (selectedText === "" || raiz.seleccionado === letrero)
                    return
                if (raiz.seleccionado)
                    raiz.seleccionado.deselect()
                raiz.seleccionado = letrero
            }
            // De qué líneas de la nota es.
            property var suFila: { let p = parent; while (p && p.suIndice === undefined) p = p.parent; return p }
            function suLinea(): int { return suFila ? Math.floor(modelo.lineaDe(suFila.suIndice, 0)) : 0 }
            readonly property var zonas: {
                raiz.tramos; width; contentHeight; length
                return raiz.tramos.length > 0 && suFila ? raiz.zonasDe(letrero, suLinea(), Math.max(suLinea(), Math.ceil(modelo.lineaDe(suFila.suIndice, 1)) - 1)) : []
            }
            Repeater {
                model: letrero.zonas
                Rectangle {
                    required property var modelData
                    objectName: "anotadoLeido"
                    x: modelData.x
                    y: modelData.y
                    width: modelData.w
                    height: modelData.h
                    color: raiz.coloresNotas[modelData.cat] || "gray"
                    opacity: 0.3
                }
            }
            Component.onDestruction: if (raiz.seleccionado === letrero) raiz.seleccionado = null
            HoverHandler { enabled: letrero.hoveredLink !== ""; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                id: toque
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                onTapped: (punto, boton) => {
                    const a = letrero.linkAt(punto.position.x, punto.position.y)
                    if (a !== "")
                        raiz.pulsado(a, boton === Qt.MiddleButton || (toque.point.modifiers & Qt.ControlModifier) !== 0,
                                     raiz.lineaEnPunto(letrero.mapToItem(lista.contentItem, punto.position.x, punto.position.y)))
                    else if (boton === Qt.LeftButton && letrero.selectedText === "") {
                        const z = letrero.zonas.find(z => punto.position.x >= z.x && punto.position.x <= z.x + z.w && punto.position.y >= z.y && punto.position.y <= z.y + z.h)
                        if (z)
                            raiz.notaPulsada(z.id)
                    }
                }
            }
        }

        delegate: Item {
            id: fila
            required property int index
            readonly property int suIndice: index
            required property int tipo
            required property string html
            required property string plano
            required property int nivel
            required property int arriba
            required property var capas
            required property string marca
            required property string cuenta
            required property int apuro
            required property int casilla
            required property bool otra
            required property bool pliegue
            required property bool cerrada
            required property var celdas
            required property var anchos
            required property var lados
            required property int tabla
            required property bool ultima
            required property size tamano
            readonly property color tinta: capas.rayas.length ? capas.rayas[capas.rayas.length - 1].tinta : tema.acento
            readonly property real dentro: raiz.util - capas.ancho
            readonly property int abajo: capas.rayas.some(c => c.acaba && c.fondo) ? 8 : 0
            function senalar() { senal.restart() }

            width: lista.width
            height: arriba + Math.ceil(hueco.height) + abajo // entero: si no, se notan las juntas

            Item {
                id: columna
                x: raiz.lado
                width: raiz.util
                height: parent.height

                Repeater { // citas y llamadas
                    model: fila.capas.rayas
                    Item {
                        required property var modelData
                        x: modelData.x
                        y: modelData.empieza ? fila.arriba : 0
                        width: columna.width - x
                        height: columna.height - y
                        Rectangle { anchors.fill: parent; visible: modelData.fondo; color: modelData.tinta; opacity: 0.1 }
                        Rectangle { width: 3; height: parent.height; color: modelData.tinta; opacity: modelData.fondo ? 1 : 0.6 }
                    }
                }
                Rectangle { // «es aquí»
                    id: aqui
                    y: fila.arriba
                    width: parent.width
                    height: hueco.height
                    color: tema.acento
                    opacity: 0
                    SequentialAnimation {
                        id: senal
                        PropertyAction { target: aqui; property: "opacity"; value: 0.45 }
                        PauseAnimation { duration: 700 }
                        NumberAnimation { target: aqui; property: "opacity"; to: 0; duration: 900 }
                    }
                }
                Text { // viñeta o número
                    visible: fila.marca !== "" && fila.casilla < 0
                    x: fila.capas.ancho - width - 7
                    y: fila.arriba + 2
                    text: fila.marca
                    font.pixelSize: raiz.letra
                    color: tema.acento
                }
                Rectangle {
                    id: caja
                    visible: fila.casilla >= 0
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: "Tarea"
                    Accessible.checked: fila.casilla === 1
                    Accessible.onPressAction: if (!fila.otra) modelo.marcar(fila.index)
                    width: 16
                    height: 16
                    x: fila.capas.ancho - width - 6
                    y: fila.arriba + 4
                    radius: 3
                    color: fila.casilla === 1 ? tema.acento : "transparent"
                    border.color: fila.casilla === 1 ? tema.acento : tema.tenue
                    opacity: fila.otra ? 0.6 : 1
                    Text { anchors.centerIn: parent; visible: fila.casilla === 1; text: "✓"; font.pixelSize: 13; font.bold: true; color: tema.sobreAcento }
                    TapHandler { enabled: fila.casilla >= 0 && !fila.otra; margin: tema.tactil ? 12 : 4; onTapped: { raiz.enfocada(); modelo.marcar(fila.index) } }
                    HoverHandler { cursorShape: fila.otra ? Qt.ArrowCursor : Qt.PointingHandCursor }
                }
                Loader {
                    id: hueco
                    x: fila.capas.ancho
                    y: fila.arriba
                    width: fila.dentro
                    sourceComponent: [texto, titulo, codigo, renglon, raya, imagen, falta, llamada, nota, texto][fila.tipo]
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onTapped: fila.menu()
            }
            TapHandler { acceptedDevices: PointerDevice.TouchScreen; onLongPressed: fila.menu() }
            function menu() {
                raiz.enfocada()
                cargaMenu.active = true
                cargaMenu.item.linea = Math.floor(modelo.lineaDe(index, 0))
                cargaMenu.item.trozo = tipo === 3 ? celdas.join("\t").replace(/<[^>]*>/g, "") : plano
                cargaMenu.item.popup()
            }

            Component {
                id: texto
                Letra { cuerpo: fila.html; color: fila.casilla === 1 ? tema.tenue : tema.texto }
            }
            Component {
                id: titulo
                Letra {
                    cuerpo: fila.html
                    largo: false
                    font.bold: true
                    font.pixelSize: Math.round(raiz.letra * [1.85, 1.45, 1.2, 1.08, 1, 1][fila.nivel - 1])
                    color: fila.nivel > 4 ? tema.tenue : tema.texto
                }
            }
            Component {
                id: codigo
                Rectangle {
                    height: trozo.height
                    color: tema.cabecera
                    radius: fila.nivel === 3 ? 6 : 0
                    Letra {
                        id: trozo
                        width: parent.width
                        largo: false
                        cuerpo: "<div style=\"white-space:pre-wrap\">" + fila.html + "</div>"
                        wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                        font.family: tema.letraEditor
                        font.pixelSize: raiz.letra - 2
                        leftPadding: 12
                        rightPadding: fila.cuenta !== "" ? 110 : fila.nivel & 1 ? 36 : 12
                        topPadding: fila.nivel & 1 ? 10 : 0
                        bottomPadding: fila.nivel & 2 ? 10 : 0
                    }
                    HoverHandler { id: encima }
                    Boton {
                        anchors { right: parent.right; top: parent.top; margins: 2 }
                        id: copiarlo
                        visible: (fila.nivel & 1) && (encima.hovered || tema.tactil || fila.cuenta !== "")
                        text: fila.cuenta !== "" ? "Copiar el texto" : "Copiar el código"
                        icono: "edit-copy"
                        soloIcono: true
                        onClicked: modelo.copiar(fila.plano)
                    }
                    Cuenta { visible: texto !== ""; anchors { right: copiarlo.left; rightMargin: 6; verticalCenter: copiarlo.verticalCenter } texto: fila.cuenta; nivel: fila.apuro }
                }
            }
            Component {
                id: renglon
                Flickable {
                    id: carril
                    height: renglones.height + (barraLado.visible ? barraLado.height + 2 : 0)
                    contentWidth: renglones.width
                    flickableDirection: Flickable.HorizontalFlick
                    interactive: contentWidth > width
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    ScrollBar.horizontal: BarraLado { id: barraLado; visible: fila.ultima && carril.contentWidth > carril.width; onPositionChanged: if (pressed) lista.correr(fila.tabla, carril.contentX) }
                    function rodarDeLado(cuanto: real): bool {
                        if (!interactive)
                            return false
                        lista.correr(fila.tabla, Math.max(0, Math.min(carril.contentX - cuanto, carril.contentWidth - carril.width)))
                        return true
                    }
                    onContentXChanged: if (moving) lista.correr(fila.tabla, contentX)
                    Binding {
                        target: carril
                        property: "contentX"
                        value: { lista.turno; return Math.max(0, Math.min(lista.desplazadas[fila.tabla] || 0, carril.contentWidth - carril.width)) }
                        when: !carril.moving && !barraLado.pressed
                    }
                    Item {
                        id: renglones
                        width: fila.anchos.reduce((a, b) => a + b, 0) + 1
                        height: Math.max(...Array.from({ length: celdillas.count }, (_, i) => celdillas.itemAt(i) ? celdillas.itemAt(i).alto : 0), 30)
                        Rectangle { anchors.fill: parent; color: fila.nivel === 0 ? tema.cabecera : fila.nivel % 2 === 0 ? tema.lineaActiva : "transparent" }
                        Repeater {
                            id: celdillas
                            model: fila.anchos.length
                            Item {
                                required property int index
                                readonly property real alto: celda.implicitHeight
                                x: fila.anchos.slice(0, index).reduce((a, b) => a + b, 0)
                                width: fila.anchos[index] || 0
                                height: renglones.height
                                Rectangle { width: 1; height: parent.height; color: tema.borde }
                                Letra {
                                    id: celda
                                    width: parent.width
                                    leftPadding: 11
                                    rightPadding: 9
                                    topPadding: 5
                                    bottomPadding: 6
                                    largo: false
                                    cuerpo: fila.celdas[parent.index] || ""
                                    font.pixelSize: raiz.letra - 1
                                    font.bold: fila.nivel === 0
                                    horizontalAlignment: ({ right: TextEdit.AlignRight, center: TextEdit.AlignHCenter })[fila.lados[parent.index]] || TextEdit.AlignLeft
                                }
                            }
                        }
                        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: tema.borde }
                        Rectangle { visible: fila.nivel === 0; width: parent.width; height: 1; color: tema.borde }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: tema.borde }
                    }
                }
            }
            Component {
                id: raya
                Item { height: 17; Rectangle { y: 8; width: parent.width; height: 1; color: tema.borde } }
            }
            Component {
                id: imagen
                Item {
                    readonly property real natural: fila.tamano.width > 0 ? fila.tamano.width : 200
                    readonly property real quiere: Math.min(fila.nivel > 0 ? fila.nivel : natural, width)
                    height: foto.status === Image.Error || fila.tamano.width <= 0 ? 28 : Math.ceil(quiere * fila.tamano.height / fila.tamano.width)
                    Image {
                        id: foto
                        width: parent.quiere
                        height: parent.height
                        visible: status === Image.Ready
                        asynchronous: true
                        cache: false
                        fillMode: Image.PreserveAspectFit
                        // Del tamaño al que se ve, y no más: una foto grande entera ocupa mucha memoria.
                        sourceSize.width: Math.ceil(parent.quiere * Screen.devicePixelRatio)
                        source: fila.tamano.width > 0 ? raiz.deArchivo(fila.html) : ""
                    }
                    Text {
                        visible: !foto.visible && foto.status !== Image.Loading
                        text: "No se puede enseñar «" + fila.html.slice(fila.html.lastIndexOf("/") + 1) + "»: toca para abrirla"
                        textFormat: Text.PlainText
                        font.pixelSize: 14
                        color: tema.tenue
                    }
                    TapHandler { onTapped: raiz.pulsado("archivo:" + fila.html, false, 0) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
            Component {
                id: falta
                Text { text: fila.html; textFormat: Text.StyledText; wrapMode: Text.Wrap; font.pixelSize: raiz.letra - 1; font.italic: true; color: tema.tenue }
            }
            Component {
                id: llamada
                Letra {
                    cuerpo: fila.html + (fila.pliegue ? "&nbsp; <span style=\"font-weight:normal\">" + (fila.cerrada ? "▸" : "▾") + "</span>" : "")
                    largo: false
                    topPadding: 8
                    bottomPadding: 2
                    font.bold: true
                    color: fila.tinta
                    TapHandler { enabled: fila.pliegue; onTapped: { raiz.enfocada(); modelo.plegar(fila.index) } }
                    HoverHandler { enabled: fila.pliegue; cursorShape: Qt.PointingHandCursor }
                }
            }
            Component {
                id: nota
                Letra {
                    cuerpo: "<a href=\"" + fila.plano.replace(/&/g, "&amp;").replace(/"/g, "&quot;") + "\" style=\"text-decoration:none;color:" + tema.tenue + "\">" + fila.html + "</a>"
                    largo: false
                    font.pixelSize: raiz.letra - 2
                    font.bold: true
                }
            }
        }
    }
    Text {
        anchors.centerIn: parent
        visible: modelo.cuantas === 0
        text: raiz.documento.soloLectura ? "La nota está vacía" : "La nota está vacía. Pulsa para escribir"
        font.pixelSize: 15
        color: tema.tenue
    }
    MouseArea { anchors.fill: parent; enabled: modelo.cuantas === 0 && !raiz.documento.soloLectura; visible: enabled; cursorShape: Qt.IBeamCursor; onClicked: raiz.editarEn(0) }
    Loader {
        id: cargaMenu
        active: false
        sourceComponent: Menus {
            property int linea: 0
            property string trozo: ""
            tope: raiz.width
            Opcion { text: "Copiar lo seleccionado"; atajo: "Ctrl+C"; enabled: raiz.seleccionado !== null; onTriggered: raiz.copiar() }
            Opcion { text: raiz.seleccion() !== "" ? "Anotar lo seleccionado…" : "Anotar este párrafo…"; atajo: "N"; enabled: trozo !== ""; onTriggered: {
                raiz.elTrozo = { cita: trozo.replace(/\s+/g, " ").trim(), linea: linea }
                Qt.callLater(raiz.anotarPedido, 0)
            } }
            Opcion { text: "Copiar este trozo"; enabled: trozo !== ""; onTriggered: modelo.copiar(trozo) }
            Opcion { text: "Copiar la nota entera"; onTriggered: modelo.copiar(raiz.documento.texto()) }
            Opcion { text: "Editar aquí"; onTriggered: raiz.editarEn(linea) }
        }
    }
    function deArchivo(ruta: string): string { return (ruta.startsWith("/") ? "file://" : "file:///") + ruta.split("/").map(encodeURIComponent).join("/") }
}
