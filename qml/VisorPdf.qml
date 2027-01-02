import QtQuick
import QtQuick.Controls.Basic
import DOCTextPdf

// Un PDF: leerlo, ampliarlo, buscar, el índice y copiar texto. Todo se puede hacer con el teclado.
FocusScope {
    id: raiz

    required property string archivo
    signal enfocada()
    signal anotacionesPedidas()
    signal aviso(string texto, bool conDeshacer, bool grave)

    // ---------- Tamaño ----------

    property double zoom: 1       // puntos de la página por punto de pantalla
    property bool alAncho: true   // sigue al ancho
    readonly property double anchoMayor: { let w = 1; for (const t of doc.tamanos) w = Math.max(w, t.width); return w }
    readonly property double escala: alAncho ? Math.max(0.1, (horizontal.width - 16) / anchoMayor) : zoom * 96 / 72
    function ampliar(por: real) {
        const de = escala, donde = lugar()
        zoom = Math.max(0.25, Math.min(6, de * 72 / 96 * por))
        alAncho = false
        ir(donde.pagina, donde.parte)
    }
    function ajustar() { const d = lugar(); alAncho = true; ir(d.pagina, d.parte) }

    // ---------- Dónde se está ----------

    property int pagina: 0
    function lugar(): var {
        const i = paginas.indexAt(1, paginas.contentY + 1)
        const p = i >= 0 ? i : pagina, f = paginas.itemAtIndex(p)
        return { pagina: p, parte: f ? Math.max(0, Math.min(1, (paginas.contentY - f.y) / f.height)) : 0 }
    }
    function ir(p: int, parte: real) {
        if (doc.paginas === 0)
            return
        p = Math.max(0, Math.min(doc.paginas - 1, p))
        paginas.forceLayout()
        paginas.positionViewAtIndex(p, ListView.Beginning)
        paginas.forceLayout()
        const f = paginas.itemAtIndex(p)
        if (f && parte > 0)
            paginas.contentY = f.y + parte * f.height
        paginas.returnToBounds()
        pagina = p
    }
    function desplazar(cuanto: real) {
        paginas.contentY = Math.max(paginas.originY, Math.min(paginas.contentY + cuanto, paginas.originY + Math.max(0, paginas.contentHeight - paginas.height)))
    }
    function apuntar() {
        const d = lugar()
        doc.apuntarLugar(d.pagina, d.parte, alAncho ? 0 : zoom)
    }
    function volver() { // a donde se iba
        const l = doc.lugar()
        senalado = { pagina: -1, cajas: [] }
        alAncho = !(l.zoom > 0)
        if (l.zoom > 0)
            zoom = l.zoom
        Qt.callLater(() => ir(l.pagina || 0, l.parte || 0))
        Qt.callLater(irALaPedida)
    }
    function irALaPedida() {
        if (doc.paginas === 0) // aún no está abierto: al abrirse se vuelve a mirar
            return
        const s = visorPdf.recoger(archivo)
        if (!(s.pagina > 0))
            return
        let p = s.pagina - 1, cajas = []
        const r = (s.rect || "").split(",").map(Number)
        if (r.length === 4 && r.every(isFinite)) {
            cajas = [{ x: Math.min(r[0], r[2]), y: Math.min(r[1], r[3]), w: Math.abs(r[2] - r[0]), h: Math.abs(r[3] - r[1]) }]
        } else if (s.cita) {
            const l = doc.localizar(p, s.cita)
            if (l.cajas) {
                p = l.pagina
                cajas = l.cajas
            } else {
                aviso("No se encuentra la cita en el PDF.", false, false)
            }
        }
        senalado = { pagina: p, cajas: cajas }
        ir(p, 0)
        if (cajas.length > 0)
            desplazar(cajas[0].y * escala - paginas.height / 3)
    }
    property var senalado: ({ pagina: -1, cajas: [] }) // el sitio al que ha traído un enlace
    Connections { target: visorPdf; function onPedida() { Qt.callLater(raiz.irALaPedida) } }
    function enfocar() { (doc.pideClave ? clave : paginas).forceActiveFocus() }
    onActiveFocusChanged: if (activeFocus) enfocada()

    // ---------- Buscar ----------

    property bool conBuscador: false
    property int cual: -1
    function buscar() { conBuscador = true; conIndice = false; Qt.callLater(() => campo.enfocarTodo()) }
    function cerrarBuscador() { conBuscador = false; campo.clear(); doc.buscar(""); cual = -1; paginas.forceActiveFocus() }
    function hallado(paso: int) {
        if (doc.hallados === 0)
            return
        cual = (cual + paso + doc.hallados) % doc.hallados
        const p = doc.paginaDe(cual), m = doc.marcasDe(p).find(x => x.n === cual)
        ir(p, 0)
        if (m)
            desplazar(m.y * escala - paginas.height / 3)
    }

    // ---------- Índice ----------

    property bool conIndice: false
    property int ficha: 0 // 0 índice, 1 páginas
    function indice() {
        conIndice = !conIndice
        if (conIndice)
            verFicha(doc.indice.length === 0 ? 1 : prefs.valor("pdf-ficha", 0))
        else
            paginas.forceActiveFocus()
    }
    function verFicha(n: int) {
        ficha = n
        if (n === 0) {
            let i = 0
            while (i + 1 < doc.indice.length && doc.indice[i + 1].pagina <= pagina)
                ++i
            lista.currentIndex = doc.indice.length > 0 ? i : -1
            lista.positionViewAtIndex(i, ListView.Center)
            lista.forceActiveFocus()
        } else {
            miniaturas.currentIndex = pagina
            miniaturas.forceLayout()
            miniaturas.positionViewAtIndex(pagina, GridView.Center)
            miniaturas.forceActiveFocus()
        }
    }
    function irYCerrar(p: int) {
        ir(p, 0)
        conIndice = false
        paginas.forceActiveFocus()
    }
    function irAlIndice(i: int) { if (i >= 0 && i < doc.indice.length) irYCerrar(doc.indice[i].pagina) }
    function pedirPagina() { numero.forceActiveFocus(); numero.selectAll() }
    function copiar() { if (doc.copiar()) aviso("Copiado", false, false) }

    // ---------- Selección ----------

    property int elegida: -1 // la página
    property var cajas: []
    function soltar() { elegida = -1; cajas = [] }

    DocumentoPdf {
        id: doc
        objectName: "documentoPdf"
        archivo: raiz.archivo
        onArchivoChanged: raiz.volver()
        onCambio: { raiz.soltar(); if (pideClave) Qt.callLater(raiz.enfocar) }
        onCambioBusqueda: if (raiz.cual < 0 && hallados > 0) raiz.hallado(1)
    }
    Component.onDestruction: apuntar()

    Rectangle { anchors.fill: parent; color: tema.ventana }

    // ---------- Barra ----------

    Item {
        id: barra
        width: parent.width
        height: tema.tactil ? 50 : 40
        visible: doc.paginas > 0
        Row {
            anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
            spacing: 2
            Boton { objectName: "pdfIndice"; soloIcono: true; icono: "view-list-tree"; text: "Índice y páginas"; atajo: "I"; elegido: raiz.conIndice; onClicked: raiz.indice() }
            Boton { text: "−"; Accessible.name: "Alejar"; onClicked: raiz.ampliar(1 / 1.2) }
            Boton { text: "+"; Accessible.name: "Acercar"; onClicked: raiz.ampliar(1.2) }
            Boton { soloIcono: true; icono: "zoom-fit-width"; text: "Ajustar al ancho"; atajo: "0"; elegido: raiz.alAncho; onClicked: raiz.ajustar() }
        }
        Row {
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            spacing: 4
            Campo {
                id: numero
                objectName: "numeroPagina"
                width: 56
                horizontalAlignment: TextInput.AlignRight
                inputMethodHints: Qt.ImhDigitsOnly
                Accessible.name: "Página"
                Binding on text { value: raiz.pagina + 1; when: !numero.activeFocus }
                onAccepted: { raiz.ir((parseInt(text) || 1) - 1, 0); paginas.forceActiveFocus() }
                onSalir: paginas.forceActiveFocus()
            }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "/ " + doc.paginas; font.pixelSize: 14; color: tema.tenue; rightPadding: 4 }
            Boton { objectName: "pdfNotas"; soloIcono: true; icono: "draw-highlight"; text: "Ver sus anotaciones"; atajo: "V"; onClicked: raiz.anotacionesPedidas() }
            Boton { soloIcono: true; icono: "edit-find"; text: "Buscar"; atajo: "Ctrl+F"; elegido: raiz.conBuscador; onClicked: raiz.conBuscador ? raiz.cerrarBuscador() : raiz.buscar() }
        }
    }
    Item {
        id: fila
        anchors.top: barra.bottom
        width: parent.width
        height: visible ? campo.implicitHeight + 8 : 0
        visible: raiz.conBuscador
        Campo {
            id: campo
            objectName: "buscarPdf"
            busca: true
            anchors { left: parent.left; leftMargin: 8; right: cuantos.left; rightMargin: 8 }
            placeholderText: "Buscar en el PDF"
            onDisplayTextChanged: { raiz.cual = -1; doc.buscar(displayText) }
            Keys.onPressed: e => {
                if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Down || e.key === Qt.Key_Up) {
                    e.accepted = true
                    raiz.hallado(e.key === Qt.Key_Up || e.modifiers & Qt.ShiftModifier ? -1 : 1)
                }
            }
            Keys.onEscapePressed: raiz.cerrarBuscador()
        }
        Row {
            id: cuantos
            anchors { right: parent.right; rightMargin: 6; verticalCenter: campo.verticalCenter }
            spacing: 2
            Text {
                anchors.verticalCenter: parent.verticalCenter
                rightPadding: 6
                text: doc.hallados > 0 ? (raiz.cual + 1) + " de " + doc.hallados + (doc.buscando ? "…" : "") : campo.displayText.trim().length < 2 ? "" : doc.buscando ? "Buscando…" : "Nada"
                font.pixelSize: 13
                color: tema.tenue
            }
            Boton { soloIcono: true; icono: "go-up"; text: "Anterior"; onClicked: raiz.hallado(-1) }
            Boton { soloIcono: true; icono: "go-down"; text: "Siguiente"; onClicked: raiz.hallado(1) }
        }
    }

    // ---------- Páginas ----------

    Flickable {
        id: horizontal // con mucho zoom, también a lo ancho
        anchors { top: fila.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
        contentWidth: Math.max(width, raiz.anchoMayor * raiz.escala + 16)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        interactive: contentWidth > width
        ScrollBar.horizontal: ScrollBar {}

        ListView {
            id: paginas
            objectName: "paginasPdf"
            width: horizontal.contentWidth
            height: horizontal.height
            model: doc.paginas
            spacing: 8
            topMargin: 8
            bottomMargin: 8
            focus: true
            clip: true
            cacheBuffer: 0 // cada página pintada ocupa varios MB
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { parent: raiz; anchors { right: parent.right; top: horizontal.top; bottom: parent.bottom } }
            onContentYChanged: { const i = indexAt(1, contentY + height / 3); if (i >= 0) raiz.pagina = i; reposo.restart() }
            Timer { id: reposo; interval: 800; onTriggered: raiz.apuntar() }

            Keys.onPressed: e => {
                const ctrl = e.modifiers & Qt.ControlModifier, k = e.key
                e.accepted = true
                if (ctrl && k === Qt.Key_C) raiz.copiar()
                else if (ctrl && k === Qt.Key_F) raiz.buscar()
                else if (ctrl && k === Qt.Key_G) raiz.pedirPagina()
                else if (k === Qt.Key_Plus || k === Qt.Key_Equal) raiz.ampliar(1.2)
                else if (k === Qt.Key_Minus) raiz.ampliar(1 / 1.2)
                else if (ctrl) e.accepted = false
                else if (k === Qt.Key_0) raiz.ajustar()
                else if (k === Qt.Key_I) raiz.indice()
                else if (k === Qt.Key_V) raiz.anotacionesPedidas()
                else if (k === Qt.Key_Down) raiz.desplazar(60)
                else if (k === Qt.Key_Up) raiz.desplazar(-60)
                else if (k === Qt.Key_PageDown || k === Qt.Key_Space && !(e.modifiers & Qt.ShiftModifier)) raiz.desplazar(height * 0.9)
                else if (k === Qt.Key_PageUp || k === Qt.Key_Space) raiz.desplazar(-height * 0.9)
                else if (k === Qt.Key_Home) raiz.ir(0, 0)
                else if (k === Qt.Key_End) { raiz.ir(doc.paginas - 1, 0); raiz.desplazar(1e9) }
                else if (k === Qt.Key_Right) horizontal.contentX = Math.min(horizontal.contentWidth - horizontal.width, horizontal.contentX + 60)
                else if (k === Qt.Key_Left) horizontal.contentX = Math.max(0, horizontal.contentX - 60)
                else if (k === Qt.Key_Escape && (raiz.conBuscador || raiz.elegida >= 0)) { raiz.soltar(); raiz.cerrarBuscador() }
                else e.accepted = false
            }
            WheelHandler {
                acceptedModifiers: Qt.ControlModifier
                onWheel: e => raiz.ampliar(e.angleDelta.y > 0 ? 1.1 : 1 / 1.1)
            }

            delegate: Item {
                id: hoja
                required property int index
                readonly property size puntos: doc.tamanos[index] || Qt.size(595, 842)
                width: ListView.view.width
                height: Math.round(puntos.height * raiz.escala)
                PaginaPdf {
                    objectName: "pagina" + hoja.index
                    documento: doc
                    pagina: hoja.index
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.round(hoja.puntos.width * raiz.escala)
                    height: parent.height

                    Repeater { // lo hallado
                        model: { doc.hallados; return doc.marcasDe(hoja.index) }
                        Rectangle {
                            required property var modelData
                            x: modelData.x * raiz.escala
                            y: modelData.y * raiz.escala
                            width: modelData.w * raiz.escala
                            height: modelData.h * raiz.escala
                            color: modelData.n === raiz.cual ? "#ff8c00" : "#ffd400"
                            opacity: 0.4
                        }
                    }
                    Repeater { // a donde ha traído un enlace
                        model: raiz.senalado.pagina === hoja.index ? raiz.senalado.cajas : []
                        Rectangle {
                            required property var modelData
                            objectName: "senalado"
                            x: modelData.x * raiz.escala
                            y: modelData.y * raiz.escala
                            width: modelData.w * raiz.escala
                            height: modelData.h * raiz.escala
                            color: "#a0e060"
                            opacity: 0.4
                        }
                    }
                    Repeater { // lo seleccionado
                        model: raiz.elegida === hoja.index ? raiz.cajas : []
                        Rectangle {
                            required property var modelData
                            x: modelData.x * raiz.escala
                            y: modelData.y * raiz.escala
                            width: modelData.w * raiz.escala
                            height: modelData.h * raiz.escala
                            color: "#3daee9"
                            opacity: 0.35
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.IBeamCursor
                        property point desde
                        property bool eligiendo: false
                        // Con el dedo, arrastrar desplaza: se selecciona tras una pulsación larga.
                        preventStealing: !tema.tactil || eligiendo
                        function marca(x: real, y: real) {
                            raiz.cajas = doc.elegir(hoja.index, Qt.point(desde.x / raiz.escala, desde.y / raiz.escala), Qt.point(x / raiz.escala, y / raiz.escala))
                            raiz.elegida = hoja.index
                        }
                        onPressed: e => { paginas.forceActiveFocus(); raiz.soltar(); desde = Qt.point(e.x, e.y); eligiendo = !tema.tactil }
                        onPressAndHold: eligiendo = true
                        onPositionChanged: e => { if (eligiendo) marca(e.x, e.y) }
                        onReleased: eligiendo = false
                        onCanceled: eligiendo = false
                    }
                }
            }
        }
    }
    Boton { // copiar, con el dedo
        visible: tema.tactil && raiz.cajas.length > 0
        relleno: true
        text: "Copiar"
        anchors { bottom: parent.bottom; bottomMargin: 16; horizontalCenter: parent.horizontalCenter }
        onClicked: { raiz.copiar(); raiz.soltar() }
    }

    // ---------- Índice ----------

    MouseArea { // pulsar fuera lo cierra
        visible: raiz.conIndice
        anchors.fill: horizontal
        onClicked: raiz.indice()
    }
    Rectangle {
        visible: raiz.conIndice
        anchors { top: horizontal.top; bottom: parent.bottom; left: parent.left }
        width: Math.min(parent.width - (tema.tactil ? 48 : 0), 320)
        color: tema.ventana
        border.color: tema.borde
        MouseArea { anchors.fill: parent }
        Segmentos {
            id: fichas
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 6 }
            opciones: [{ texto: "Índice" }, { texto: "Páginas" }]
            actual: raiz.ficha
            onElegida: n => { prefs.poner("pdf-ficha", n); raiz.verFicha(n) }
        }
        Text {
            visible: raiz.ficha === 0 && doc.indice.length === 0
            anchors { left: parent.left; right: parent.right; top: fichas.bottom; margins: 16 }
            text: "Este PDF no trae índice."
            wrapMode: Text.Wrap
            font.pixelSize: 14
            color: tema.tenue
        }
        GridView {
            id: miniaturas
            objectName: "miniaturasPdf"
            visible: raiz.ficha === 1
            anchors { left: parent.left; right: parent.right; top: fichas.bottom; bottom: parent.bottom; margins: 6 }
            readonly property int columnas: Math.max(2, Math.floor(width / 140))
            cellWidth: Math.floor(width / columnas)
            cellHeight: Math.round((cellWidth - 16) * 1.4142) + 30
            model: raiz.conIndice && visible ? doc.paginas : 0
            cacheBuffer: 0 // solo las que se ven
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: raiz.irYCerrar(currentIndex)
            Keys.onEnterPressed: raiz.irYCerrar(currentIndex)
            Keys.onEscapePressed: raiz.indice()
            Keys.onTabPressed: raiz.verFicha(0)
            Keys.onPressed: e => {
                const salto = columnas * Math.max(1, Math.floor(height / cellHeight))
                if (e.key === Qt.Key_Home) currentIndex = 0
                else if (e.key === Qt.Key_End) currentIndex = count - 1
                else if (e.key === Qt.Key_PageDown) currentIndex = Math.min(count - 1, currentIndex + salto)
                else if (e.key === Qt.Key_PageUp) currentIndex = Math.max(0, currentIndex - salto)
                else if (e.key === Qt.Key_I) raiz.indice()
                else return
                e.accepted = true
            }
            delegate: Item {
                id: mini
                required property int index
                readonly property size puntos: doc.tamanos[index] || Qt.size(595, 842)
                readonly property real cabe: Math.min((width - 16) / puntos.width, (height - 30) / puntos.height)
                width: GridView.view.cellWidth
                height: GridView.view.cellHeight
                property bool listo: false // las que solo pasan de largo no se dibujan
                Timer { interval: 120; running: true; onTriggered: mini.listo = true }
                Rectangle { anchors.fill: parent; radius: 5; color: mini.GridView.isCurrentItem ? tema.marcado : "transparent" }
                Rectangle {
                    id: papel
                    x: (parent.width - width) / 2
                    y: 6 + (parent.height - 30 - height) / 2
                    width: Math.round(mini.puntos.width * mini.cabe)
                    height: Math.round(mini.puntos.height * mini.cabe)
                    color: "white"
                    Loader {
                        anchors.fill: parent
                        active: mini.listo
                        sourceComponent: PaginaPdf { documento: doc; pagina: mini.index }
                    }
                }
                Text {
                    anchors { bottom: parent.bottom; bottomMargin: 3; horizontalCenter: parent.horizontalCenter }
                    text: mini.index + 1
                    font.pixelSize: 12
                    font.bold: mini.index === raiz.pagina
                    color: mini.index === raiz.pagina ? tema.acento : tema.tenue
                }
                MouseArea { anchors.fill: parent; onClicked: raiz.irYCerrar(mini.index) }
            }
        }
        ListView {
            id: lista
            objectName: "indicePdf"
            visible: raiz.ficha === 0
            anchors { left: parent.left; right: parent.right; top: fichas.bottom; bottom: parent.bottom; margins: 4 }
            Keys.onTabPressed: raiz.verFicha(1)
            ScrollBar.vertical: ScrollBar {}
            model: raiz.conIndice ? doc.indice : []
            clip: true
            Keys.onReturnPressed: raiz.irAlIndice(currentIndex)
            Keys.onEnterPressed: raiz.irAlIndice(currentIndex)
            Keys.onEscapePressed: raiz.indice()
            Keys.onPressed: e => {
                if (e.key === Qt.Key_Home) currentIndex = 0
                else if (e.key === Qt.Key_End) currentIndex = count - 1
                else if (e.key === Qt.Key_PageDown) currentIndex = Math.min(count - 1, currentIndex + 10)
                else if (e.key === Qt.Key_PageUp) currentIndex = Math.max(0, currentIndex - 10)
                else if (e.key === Qt.Key_I) raiz.indice()
                else return
                e.accepted = true
            }
            highlightMoveDuration: 0
            delegate: Rectangle {
                required property int index
                required property var modelData
                width: ListView.view.width
                height: Math.max(tema.tactil ? 44 : 28, letrero.height + 8)
                radius: 5
                color: ListView.isCurrentItem ? tema.sobre : "transparent"
                Text {
                    id: letrero
                    x: 8 + modelData.nivel * 14
                    width: parent.width - x - 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.titulo
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 14
                    color: tema.texto
                }
                MouseArea { anchors.fill: parent; onClicked: raiz.irAlIndice(index) }
            }
        }
    }

    // ---------- No se puede ----------

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 360)
        spacing: 10
        visible: doc.error !== ""
        Text { width: parent.width; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; text: doc.error; font.pixelSize: 15; color: tema.texto }
        Campo {
            id: clave
            visible: doc.pideClave
            width: parent.width
            echoMode: TextInput.Password
            placeholderText: "Contraseña"
            onAccepted: doc.abrirCon(text)
        }
    }
}
