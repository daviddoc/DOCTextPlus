import QtQuick
import QtQuick.Controls.Basic
import DOCText

// La agenda: tareas y eventos en una sola lista por días. En una pantalla estrecha, con la tira de la semana arriba
// y un botón para añadir abajo; en una ancha, con el mes al lado.
FocusScope {
    id: raiz

    required property var modelo // VistaAgenda
    property var boveda: null
    readonly property bool ancha: width >= 800
    property string elegido: "" // día señalado; vacío: hoy
    readonly property string dia: elegido !== "" && elegido >= modelo.hoy ? elegido : modelo.hoy
    property bool mesAbierto: false
    property string mesDe: "" // el que se ve; vacío: el del día señalado
    property int marcada: -1  // la línea de la fila con el teclado
    signal enfocada()
    signal buscarPedido(string texto)
    signal textoPedido(int linea) // verlo en el .md
    signal aviso(string texto, bool conDeshacer, bool grave)

    // Un color por clase; el de los periodos y eventos es el del tema.
    readonly property var colores: tema.claro ? ({ tarea: "#c98500", evento: "#2980b9", espera: "#7b5cd6", difusion: "#1a8f61", proyecto: "#8e44ad" })
                                              : ({ tarea: "#fdbc4b", evento: "#5cbdf0", espera: "#b3a4ff", difusion: "#3ddc97", proyecto: "#dcb3f0" })
    readonly property var iconos: ({ tarea: "view-task", evento: "view-calendar", espera: "chronometer", difusion: "document-share" })
    readonly property color fondoEvento: Qt.tint(tema.vista, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, tema.claro ? 0.13 : 0.2))
    readonly property color fondoFila: tema.ventana
    readonly property int fuente: tema.tactil ? 16 : 14
    readonly property int menor: tema.tactil ? 13 : 12

    function enfocar() { lista.forceActiveFocus() }
    function contar(r: var) {
        if (r.ln >= 0)
            marcada = r.ln
        if (r.mensaje !== "")
            aviso(r.mensaje, r.ok, !r.ok)
    }
    function anadir(texto: string) { ficha.abrir(-1, { dia: elegido > modelo.hoy ? elegido : "", texto: texto }) }
    function editar(ln: int) { marcada = ln; ficha.abrir(ln, null) }
    function convertir(ln: int) { contar(modelo.convertir(ln)) }
    function borrar(ln: int) {
        const i = modelo.filaDe(ln)
        contar(modelo.accion(ln, "eliminar"))
        marcarFila(i, 1)
    }
    function irADia(d: string) {
        elegido = d
        mesDe = ""
        const i = modelo.filaDeDia(d)
        if (i >= 0)
            lista.positionViewAtIndex(i, ListView.Beginning)
        else
            lista.positionViewAtEnd()
    }
    function marcarFila(desde: int, paso: int) {
        for (let i = desde; i >= 0 && i < lista.count; i += paso) {
            const ln = modelo.data(modelo.index(i, 0), lista.rolLn)
            if (ln >= 0) {
                marcada = ln
                lista.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }
    function mirarLn(ln: int) { // tras buscarla: a la vista y señalada
        marcada = ln
        const i = modelo.filaDe(ln)
        if (i >= 0)
            lista.positionViewAtIndex(i, ListView.Center)
    }

    Rectangle { anchors.fill: parent; color: tema.vista }

    // ---------- Arriba ----------

    Column {
        id: cabecera
        width: raiz.width - lado.width
        padding: 0
        Item {
            width: parent.width
            height: tema.tactil ? 48 : 44
            Boton {
                id: botonMes
                visible: !raiz.ancha
                anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
                text: raiz.modelo.nombreMes(raiz.mesDe !== "" ? raiz.mesDe : raiz.dia)
                implicitWidth: implicitContentWidth + 24
                contentItem: Row {
                    spacing: 5
                    leftPadding: 8
                    Text { text: botonMes.text; font.pixelSize: raiz.fuente; font.weight: Font.DemiBold; color: tema.texto; height: parent.height; verticalAlignment: Text.AlignVCenter }
                    Icono { nombre: raiz.mesAbierto ? "go-up" : "go-down"; width: 14; height: 14; color: tema.tenue; anchors.verticalCenter: parent.verticalCenter }
                }
                onClicked: { raiz.mesAbierto = !raiz.mesAbierto; raiz.mesDe = "" }
            }
            Boton {
                id: botonAnadir
                visible: raiz.ancha
                anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                text: "Añadir"
                icono: "list-add"
                relleno: true
                onClicked: raiz.anadir("")
            }
            Boton {
                id: botonBuscar
                anchors { right: parent.right; rightMargin: raiz.ancha ? 14 : 4; verticalCenter: parent.verticalCenter }
                text: "Buscar en todo"
                atajo: "/"
                icono: "edit-find"
                soloIcono: true
                onClicked: raiz.buscarPedido("")
            }
            Segmentos {
                anchors { right: botonBuscar.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
                width: Math.min(raiz.ancha ? 260 : 220, parent.width - (raiz.ancha ? botonAnadir.width : botonMes.width) - botonBuscar.width - 34)
                implicitHeight: tema.tactil ? 38 : 30
                opciones: [{ texto: "Todo" }, { texto: "Tareas" }, { texto: "Eventos" }]
                actual: ["todo", "tarea", "evento"].indexOf(raiz.modelo.filtro)
                onElegida: n => raiz.modelo.filtro = ["todo", "tarea", "evento"][n]
            }
        }
        Loader { // la semana, o el mes entero
            width: parent.width
            active: !raiz.ancha
            visible: active
            sourceComponent: raiz.mesAbierto ? mes : semanas
        }
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.5 }
        Rectangle { // líneas que no se entienden
            id: franjaRaras
            property bool abierta: false
            readonly property var cuales: raiz.modelo.raras
            visible: cuales.length > 0
            width: parent.width
            height: contenidoRaras.height
            color: tema.cabecera
            Column {
                id: contenidoRaras
                x: 14
                width: parent.width - 28
                AbstractButton {
                    width: parent.width
                    height: tema.tactil ? 40 : 28
                    focusPolicy: Qt.NoFocus
                    contentItem: Text {
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: tema.tenue
                        textFormat: Text.StyledText
                        text: "<font color=\"" + tema.negativo + "\">●</font>  " + (franjaRaras.cuales.length === 1 ? "1 línea que no entiendo bien" : franjaRaras.cuales.length + " líneas que no entiendo bien") + (franjaRaras.abierta ? "" : " · Ver")
                    }
                    onClicked: franjaRaras.abierta = !franjaRaras.abierta
                }
                Repeater {
                    model: franjaRaras.abierta ? franjaRaras.cuales.slice(0, 8) : []
                    Boton {
                        required property var modelData
                        width: contenidoRaras.width
                        implicitHeight: 44
                        contentItem: Column {
                            Text { width: parent.width; text: modelData.texto; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; color: tema.texto }
                            Text { width: parent.width; text: modelData.motivo; elide: Text.ElideRight; font.pixelSize: 12; color: tema.tenue }
                        }
                        onClicked: raiz.textoPedido(modelData.ln)
                    }
                }
            }
        }
    }

    // ---------- Días ----------

    component Dia: Item {
        id: casilla
        property var dato
        property bool apagado: false
        property bool conLetra: true
        readonly property bool esta: dato.dia === raiz.dia
        Rectangle { anchors { fill: parent; margins: 1 } radius: 12; color: casilla.esta ? tema.marcado : sobre.containsMouse ? tema.sobre : "transparent" }
        Column {
            anchors.centerIn: parent
            spacing: 1
            opacity: casilla.apagado ? 0.35 : 1
            Text { visible: casilla.conLetra; anchors.horizontalCenter: parent.horizontalCenter; text: casilla.dato.letra; font.pixelSize: 11; color: tema.tenue }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 28; height: 26; radius: 13
                color: casilla.dato.hoy ? tema.acento : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: casilla.dato.numero
                    font.pixelSize: tema.tactil ? 16 : 14
                    font.weight: casilla.dato.hoy ? Font.Bold : Font.Normal
                    color: casilla.dato.hoy ? tema.sobreAcento : casilla.dato.festivo ? tema.negativo : casilla.dato.finde ? tema.tenue : tema.texto
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                height: 5
                spacing: 3
                Repeater { model: casilla.dato.clases; Rectangle { required property string modelData; width: 5; height: 5; radius: 3; color: raiz.colores[modelData] } }
            }
        }
        MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: !tema.tactil; onClicked: { raiz.enfocada(); raiz.irADia(casilla.dato.dia) } }
    }

    Component {
        id: semanas
        ListView {
            id: tira
            height: 62
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: 150
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            model: 54 // desde la semana pasada, un año
            readonly property string primero: raiz.modelo.mas(raiz.modelo.lunes(raiz.modelo.hoy), -7)
            currentIndex: 1
            Component.onCompleted: positionViewAtIndex(poner(), ListView.SnapPosition)
            function poner(): int { return currentIndex = Math.max(0, Math.min(count - 1, Math.floor(raiz.modelo.entre(primero, raiz.dia) / 7))) }
            Connections { target: raiz; function onDiaChanged() { tira.poner() } }
            onMovementEnded: { const l = raiz.modelo.mas(primero, currentIndex * 7); raiz.mesDe = raiz.modelo.mas(l, 3) }
            delegate: Row {
                id: semana
                required property int index
                width: tira.width
                height: tira.height
                leftPadding: 6
                Repeater {
                    model: { raiz.modelo.version; return raiz.modelo.dias(raiz.modelo.mas(tira.primero, semana.index * 7), 7) }
                    Dia { required property var modelData; dato: modelData; width: (tira.width - 12) / 7; height: 58 }
                }
            }
        }
    }
    Component {
        id: mes
        Column {
            id: elMes
            readonly property string de: raiz.mesDe !== "" ? raiz.mesDe : raiz.dia
            readonly property string primero: de.slice(0, 8) + "01"
            bottomPadding: 6
            function pasar(n: int) { raiz.mesDe = raiz.modelo.mas(primero, n > 0 ? 32 : -1).slice(0, 8) + "01" }
            Item {
                width: parent.width
                height: 40
                visible: raiz.ancha || tema.tactil
                Text { visible: raiz.ancha; anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter } text: raiz.modelo.nombreMes(elMes.de); font.pixelSize: raiz.fuente; font.weight: Font.DemiBold; color: tema.texto }
                Row {
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    Boton { visible: elMes.de.slice(0, 7) !== raiz.modelo.hoy.slice(0, 7); text: "Hoy"; onClicked: raiz.irADia(raiz.modelo.hoy) }
                    Boton { text: "Mes anterior"; icono: "go-previous"; soloIcono: true; onClicked: elMes.pasar(-1) }
                    Boton { text: "Mes siguiente"; icono: "go-next"; soloIcono: true; onClicked: elMes.pasar(1) }
                }
            }
            Row {
                leftPadding: 6
                Repeater { model: ["L", "M", "X", "J", "V", "S", "D"]; Text { required property string modelData; width: (elMes.width - 12) / 7; horizontalAlignment: Text.AlignHCenter; text: modelData; font.pixelSize: 11; color: tema.tenue } }
            }
            Grid {
                columns: 7
                leftPadding: 6
                Repeater {
                    model: { raiz.modelo.version; return raiz.modelo.dias(raiz.modelo.lunes(elMes.primero), 42) }
                    Dia { required property var modelData; dato: modelData; conLetra: false; apagado: modelData.mes !== Number(elMes.primero.slice(5, 7)); width: (elMes.width - 12) / 7; height: tema.tactil ? 42 : 38 }
                }
            }
        }
    }

    Item { // el mes, al lado
        id: lado
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: raiz.ancha ? 290 : 0
        visible: raiz.ancha
        Rectangle { width: 1; height: parent.height; color: tema.borde }
        Loader { x: 4; y: 4; width: parent.width - 4; active: raiz.ancha; sourceComponent: mes }
    }

    // ---------- La lista ----------

    ListView {
        id: lista
        readonly property int rolLn: Qt.UserRole + 5
        objectName: "listaAgenda"
        anchors { top: cabecera.bottom; bottom: parent.bottom; left: parent.left; right: lado.left }
        readonly property int margen: Math.max(raiz.ancha ? 16 : 10, (width - 780) / 2)
        clip: true
        focus: true
        model: raiz.modelo
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false
        cacheBuffer: 400
        ScrollBar.vertical: ScrollBar {}
        footer: Item { width: 1; height: raiz.ancha ? 30 : 96 }
        displaced: Transition { NumberAnimation { properties: "y"; duration: 140; easing.type: Easing.OutQuad } }
        add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }

        TapHandler { onPressedChanged: if (pressed) { raiz.enfocada(); if (!ficha.opened) raiz.enfocar() } }
        onActiveFocusChanged: if (activeFocus) raiz.enfocada()
        function fila(): int { return raiz.modelo.filaDe(raiz.marcada) }
        Keys.onShortcutOverride: e => e.accepted = (!e.modifiers && (e.key === Qt.Key_Delete || e.key === Qt.Key_F2 || (e.text !== "" && "ne/t".includes(e.text)))) || (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier)
        Keys.onPressed: e => {
            const i = fila(), hay = i >= 0
            e.accepted = true
            if (e.key === Qt.Key_Z && e.modifiers === Qt.ControlModifier) {
                raiz.modelo.deshacer()
                raiz.aviso("", false, false) // el aviso con su «Deshacer» ya no vale
            } else if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) {
                e.accepted = false
            } else if (e.key === Qt.Key_Down) {
                raiz.marcarFila(i + 1, 1)
            } else if (e.key === Qt.Key_Up) {
                raiz.marcarFila(i - 1, -1)
            } else if (e.key === Qt.Key_PageDown) {
                raiz.marcarFila(Math.min(count - 1, Math.max(0, i) + 10), i + 10 < count ? 1 : -1)
            } else if (e.key === Qt.Key_PageUp) {
                raiz.marcarFila(Math.max(0, i - 10), i > 10 ? -1 : 1)
            } else if (e.key === Qt.Key_Home) {
                raiz.marcarFila(0, 1)
                positionViewAtBeginning()
            } else if (e.key === Qt.Key_End) {
                raiz.marcarFila(count - 1, -1)
            } else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_F2) && hay) {
                raiz.editar(raiz.marcada)
            } else if ((e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) && hay) {
                raiz.borrar(raiz.marcada)
            } else if (e.text === "e" && hay) {
                raiz.convertir(raiz.marcada)
            } else if (e.text === "n") {
                raiz.anadir("")
            } else if (e.text === "t") {
                raiz.irADia(raiz.modelo.hoy)
            } else if (e.text === "/") {
                raiz.buscarPedido("")
            } else {
                e.accepted = false
            }
        }

        delegate: Item {
            id: hueco
            required property int index
            required property string tipo
            required property string titulo
            required property string detalle
            required property string dia
            required property int ln
            required property string clase
            required property string hora
            required property string horaFin
            required property string texto
            required property string proyecto
            required property string personas
            required property string fecha
            required property bool tarde
            required property string subtareas
            required property real avance
            width: ListView.view ? ListView.view.width : 0
            height: dentro.height
            Loader {
                id: dentro
                readonly property var fila: hueco
                x: lista.margen
                width: hueco.width - lista.margen * 2
                sourceComponent: hueco.tipo === "elemento" ? unElemento : hueco.tipo === "grupo" ? unGrupo : hueco.tipo === "periodo" ? unPeriodo : hueco.tipo === "ahora" ? laHora : unaNada
            }
        }
    }

    Component {
        id: unGrupo
        Item {
            readonly property var f: parent ? parent.fila : null
            implicitHeight: 44
            Row {
                anchors { left: parent.left; leftMargin: 4; bottom: parent.bottom; bottomMargin: 7 }
                spacing: 8
                Text { id: nombreGrupo; text: f ? f.titulo : ""; textFormat: Text.PlainText; font.pixelSize: raiz.fuente + 1; font.weight: Font.DemiBold; color: f && f.clase === "dia" && f.dia === raiz.modelo.hoy ? tema.acento : tema.texto }
                Text { anchors.baseline: nombreGrupo.baseline; text: f ? f.detalle : ""; font.pixelSize: raiz.menor + 1; color: tema.tenue }
            }
            Boton {
                visible: !!f && f.clase === "atrasadas"
                anchors { right: parent.right; bottom: parent.bottom }
                text: "Pasar a hoy"
                onClicked: raiz.contar(raiz.modelo.atrasadasAHoy())
            }
        }
    }
    Component {
        id: unaNada
        Text { readonly property var f: parent ? parent.fila : null; text: f ? f.titulo : ""; leftPadding: 4; topPadding: 2; bottomPadding: 6; font.pixelSize: raiz.fuente; color: tema.tenue }
    }
    Component {
        id: laHora
        Item {
            readonly property var f: parent ? parent.fila : null
            implicitHeight: 20
            Text { id: laHoraTexto; anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter; verticalCenterOffset: -2 } text: f ? f.titulo : ""; font.pixelSize: 12; font.weight: Font.DemiBold; color: tema.negativo }
            Rectangle { anchors { left: laHoraTexto.right; leftMargin: 8; right: parent.right; verticalCenter: laHoraTexto.verticalCenter } height: 2; radius: 1; color: tema.negativo }
        }
    }
    Component {
        id: unPeriodo
        Item {
            id: periodo
            readonly property var f: parent ? parent.fila : null
            implicitHeight: 46
            Rectangle { anchors { fill: parent; bottomMargin: 4 } radius: 10; color: f && raiz.marcada === f.ln && lista.activeFocus ? tema.marcado : dedo.containsMouse ? tema.sobre : "transparent" }
            Text {
                id: rotulo
                anchors { left: parent.left; leftMargin: 8; right: cuanto.left; rightMargin: 8; top: parent.top; topMargin: 6 }
                text: f ? (f.proyecto !== "" ? "<font color=\"" + raiz.colores.proyecto + "\">" + f.proyecto.replace(/</g, "&lt;") + "</font>  " : "") + f.texto : ""
                textFormat: Text.StyledText
                elide: Text.ElideRight
                maximumLineCount: 1
                font.pixelSize: raiz.menor + 1
                color: tema.texto
            }
            Text { id: cuanto; anchors { right: parent.right; rightMargin: 8; baseline: rotulo.baseline } text: f ? f.detalle : ""; font.pixelSize: raiz.menor; color: tema.tenue }
            Rectangle {
                anchors { left: parent.left; leftMargin: 8; right: parent.right; rightMargin: 8; top: rotulo.bottom; topMargin: 6 }
                height: 5; radius: 3
                color: tema.borde
                Rectangle { height: parent.height; radius: 3; width: parent.width * (f ? f.avance : 0); color: raiz.colores.evento }
            }
            MouseArea { id: dedo; anchors.fill: parent; hoverEnabled: !tema.tactil; onClicked: raiz.editar(periodo.f.ln) }
        }
    }
    Component {
        id: unElemento
        Item {
            id: fila
            readonly property var f: parent ? parent.fila : null
            readonly property string clase: f ? f.clase : "tarea"
            readonly property color tinte: raiz.colores[clase] || tema.acento
            readonly property bool senalada: !!f && raiz.marcada === f.ln && lista.activeFocus && !tema.tactil
            property real corrida: 0
            implicitHeight: Math.max(tema.tactil ? 58 : 46, cuerpo.height + 16) + 4

            Rectangle { // lo que pasará al soltar
                anchors { fill: tarjeta }
                visible: fila.corrida !== 0
                radius: 10
                readonly property bool derecha: fila.corrida > 0
                color: derecha ? raiz.colores[fila.clase === "evento" ? "tarea" : "evento"] : tema.negativo
                opacity: Math.abs(fila.corrida) > 90 ? 1 : 0.55
                Text {
                    anchors { fill: parent; leftMargin: 18; rightMargin: 18 }
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: parent.derecha ? Text.AlignLeft : Text.AlignRight
                    text: parent.derecha ? (fila.clase === "evento" ? "A tarea" : "A evento") : "Borrar"
                    font.pixelSize: 15
                    font.bold: true
                    color: parent.derecha ? "#141618" : "#ffffff"
                }
            }
            Rectangle {
                id: tarjeta
                width: parent.width
                height: parent.height - 4
                radius: 10
                transform: Translate { x: fila.corrida }
                color: raton.containsMouse && !fila.senalada ? Qt.tint(base, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, 0.12)) : base
                readonly property color base: fila.clase === "evento" ? raiz.fondoEvento : raiz.fondoFila
                border.width: fila.senalada ? 2 : 0
                border.color: tema.acento
                Item { // la franja de color
                    width: 5
                    height: parent.height
                    clip: true
                    Rectangle { width: 20; height: parent.height; radius: 10; color: fila.tinte }
                }
                MouseArea { // tocar la fila la abre
                    id: raton
                    anchors.fill: parent
                    hoverEnabled: !tema.tactil
                    acceptedButtons: Qt.LeftButton
                    onClicked: { raiz.enfocar(); raiz.editar(fila.f.ln) }
                }
                Item { // la hora o el dibujo: tocarlo cambia entre tarea y evento
                    id: canal
                    objectName: "canal"
                    x: 5
                    width: tema.tactil ? 58 : 52
                    height: parent.height
                    Rectangle { anchors { fill: parent; margins: 3 } radius: 8; color: tema.pulsado; opacity: 0.7; visible: cambia.containsMouse || cambia.pressed }
                    Column {
                        anchors.centerIn: parent
                        visible: !!fila.f && fila.f.hora !== ""
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: fila.f ? fila.f.hora : ""; font.pixelSize: raiz.menor + 1; font.weight: Font.DemiBold; color: fila.tinte }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; visible: text !== ""; text: fila.f ? fila.f.horaFin : ""; font.pixelSize: raiz.menor; color: fila.tinte; opacity: 0.85 }
                    }
                    Icono { visible: !!fila.f && fila.f.hora === ""; anchors.centerIn: parent; width: 20; height: 20; nombre: raiz.iconos[fila.clase] || ""; color: fila.tinte }
                    MouseArea {
                        id: cambia
                        anchors.fill: parent
                        hoverEnabled: !tema.tactil
                        onClicked: { raiz.enfocar(); raiz.convertir(fila.f.ln) }
                        ToolTip.visible: containsMouse && !tema.tactil
                        ToolTip.delay: 700
                        ToolTip.text: (fila.clase === "evento" ? "Pasar a tarea" : "Pasar a evento") + "  E"
                    }
                }
                Column {
                    id: cuerpo
                    anchors { left: canal.right; leftMargin: 4; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    spacing: 1
                    Text {
                        width: parent.width
                        text: fila.f ? fila.f.texto : ""
                        textFormat: Text.StyledText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.pixelSize: raiz.fuente
                        color: tema.texto
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        textFormat: Text.StyledText
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pixelSize: raiz.menor
                        color: tema.tenue
                        function limpio(s: string): string { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;") }
                        text: {
                            const f = fila.f, p = []
                            if (!f)
                                return ""
                            if (f.fecha !== "")
                                p.push(f.tarde ? "<font color=\"" + tema.negativo + "\">" + limpio(f.fecha) + "</font>" : limpio(f.fecha))
                            if (f.proyecto !== "")
                                p.push("<font color=\"" + raiz.colores.proyecto + "\">" + limpio(f.proyecto) + "</font>")
                            if (f.personas !== "")
                                p.push(limpio(f.personas))
                            if (f.subtareas !== "")
                                p.push(f.subtareas + (f.subtareas === "0/1" || f.subtareas === "1/1" ? "\u00a0subtarea" : "\u00a0subtareas"))
                            return p.join(" · ")
                        }
                    }
                }
            }
            DragHandler { // con el dedo: a la derecha la convierte, a la izquierda la borra
                target: null
                acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
                yAxis.enabled: false
                xAxis.enabled: true
                dragThreshold: 14
                onActiveTranslationChanged: if (active) fila.corrida = activeTranslation.x
                onActiveChanged: {
                    if (active)
                        return
                    const x = fila.corrida, ln = fila.f.ln
                    vuelve.start()
                    if (x > 90)
                        Qt.callLater(raiz.convertir, ln)
                    else if (x < -90)
                        Qt.callLater(raiz.borrar, ln)
                }
                onCanceled: vuelve.start()
            }
            NumberAnimation { id: vuelve; target: fila; property: "corrida"; to: 0; duration: 150; easing.type: Easing.OutQuad }
        }
    }

    AbstractButton { // añadir, al alcance del pulgar
        id: mas
        objectName: "masAgenda"
        visible: !raiz.ancha
        anchors { right: parent.right; rightMargin: 18; bottom: parent.bottom; bottomMargin: 18 }
        width: 58
        height: 58
        focusPolicy: Qt.NoFocus
        background: Rectangle { radius: 18; color: mas.down ? tema.pulsado : tema.acento }
        contentItem: Item { Icono { anchors.centerIn: parent; width: 26; height: 26; nombre: "list-add"; color: tema.sobreAcento } }
        onClicked: raiz.anadir("")
    }

    AgendaFicha {
        id: ficha
        modelo: raiz.modelo
        colores: raiz.colores
        iconos: raiz.iconos
        onHecho: r => raiz.contar(r)
        onBorrado: ln => raiz.borrar(ln)
        onVerTexto: ln => raiz.textoPedido(ln)
        onClosed: if (!tema.tactil) raiz.enfocar()
    }
}
