import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// El mismo panel para añadir y para editar: el asunto y cuatro datos. Lo que se escribe en el asunto
// («mañana 17:00 #radio @marta») pasa a su sitio al ir escribiéndolo; también se puede elegir tocando.
Popup {
    id: ficha

    required property var modelo
    property var colores: ({})
    property var iconos: ({})
    property int ln: -1
    property string clase: "tarea"
    property string dia: ""
    property string fin: ""
    property string hora: ""
    property string horaFin: ""
    property var dias: []
    property var proyectos: []
    property var personas: []
    property var subtareas: []
    property var nuevas: []      // las de una que aún no está
    property string categoria: ""
    property bool cuenta: false  // con cuenta atrás
    property bool elegida: false // la clase se ha elegido a mano
    property string panel: ""    // dia u hora
    property var borrador: null  // lo que se dejó a medias al añadir
    readonly property bool abajo: parent && parent.width < 700
    readonly property color tinte: colores[clase] || tema.acento
    signal hecho(var r)
    signal borrado(int ln)
    signal verTexto(int ln)

    function abrir(cual: int, datos: var) {
        ln = cual
        const d = Object.assign({}, modelo.datosDe(cual), cual < 0 ? datos : {})
        const b = cual < 0 && datos && !datos.texto && borrador ? borrador : d
        poner(b)
        original = JSON.stringify(ficha.datos())
        elegida = cual >= 0 || !!b.elegida
        panel = ""
        open()
    }
    function poner(d: var) {
        clase = d.clase || "tarea"
        dia = d.dia || ""
        fin = d.fin || ""
        hora = d.hora || ""
        horaFin = d.horaFin || ""
        dias = d.dias || []
        proyectos = d.proyectos || []
        personas = d.personas || []
        subtareas = d.subtareas || []
        nuevas = d.nuevas || []
        categoria = d.categoria || ""
        cuenta = !!d.cuenta
        asunto.text = d.texto || ""
        asunto.cursorPosition = asunto.length
    }
    function datos(): var {
        return { ln: ln, clase: clase, dia: dia, fin: fin, dias: dias, hora: hora, horaFin: horaFin, proyectos: proyectos, personas: personas, texto: asunto.text, nuevas: nuevas, categoria: clase === "tarea" ? categoria : "", cuenta: cuenta && dia !== "", elegida: elegida }
    }
    readonly property bool vacia: asunto.displayText.trim() === "" && proyectos.length === 0

    // Lo que ya se entiende sale del texto y se queda en su botón.
    function separar(acabado: bool) {
        const r = modelo.separar(asunto.text, acabado)
        if (!r.cambio)
            return
        if (r.dia !== "") {
            dia = r.dia
            fin = r.fin
            dias = r.dias
        }
        if (r.hora !== "") {
            hora = r.hora
            horaFin = r.horaFin
        }
        proyectos = proyectos.concat(r.proyectos.filter(x => !proyectos.includes(x)))
        personas = personas.concat(r.personas.filter(x => !personas.includes(x)))
        if (r.evento && !elegida)
            clase = "evento"
        escribir(r.texto)
    }
    function escribir(t: string) { // sin que el teclado de la pantalla vuelva a poner lo de antes
        asunto.text = t
        asunto.cursorPosition = asunto.length
        if (tema.tactil)
            Qt.inputMethod.reset()
    }
    function guardar() {
        Qt.inputMethod.commit()
        separar(true)
        subNueva.poner()
        if (vacia) {
            if (ln < 0)
                close()
            return
        }
        const d = datos()
        d.elegida = JSON.parse(original).elegida
        if (ln >= 0 && JSON.stringify(d) === original) {
            terminada = true
            close()
            return
        }
        const r = modelo.guardar(datos())
        if (r.ok) {
            borrador = null
            terminada = true
            close()
        }
        hecho(r)
    }
    property bool terminada: false
    property string original: "" // para no tocar el archivo si no se cambia nada
    function otra(clon: bool) { // duplicar, o lo contrario con el mismo proyecto
        const d = datos(), evento = d.clase === "evento", subs = subtareas.map(s => s.texto)
        guardar()
        if (!terminada)
            return
        d.ln = -1
        d.subtareas = []
        d.nuevas = clon ? subs : []
        if (!clon) {
            d.clase = evento ? "tarea" : "evento"
            d.texto = evento ? "Preparar: " + d.texto : d.texto
            d.categoria = ""
            d.cuenta = false
            d.fin = d.hora = d.horaFin = ""
        }
        d.elegida = true
        Qt.callLater(() => { abrir(-1, d); asunto.selectAll() })
    }
    // Las subtareas de una que ya está cambian la nota al momento.
    function enSub(que: string, texto: string, cual: int): bool {
        const r = modelo.accion(ln, que, texto, cual >= 0 ? String(cual) : "")
        if (r.ok)
            subtareas = modelo.datosDe(ln).subtareas
        else
            hecho(r)
        return r.ok
    }
    function cambiarSub(i: int, cual: int, texto: string) {
        if (ln >= 0)
            enSub("subtxt", texto, cual)
        else
            nuevas = nuevas.map((x, n) => n === i ? texto : x)
    }
    function quitarSub(i: int, cual: int) {
        if (ln >= 0)
            enSub("subdel", "", cual)
        else
            nuevas = nuevas.filter((x, n) => n !== i)
    }
    function elegirClase(c: string) {
        elegida = true
        clase = c
        if (c === "evento" && dia === "")
            dia = modelo.hoy
        if (c !== "evento")
            fin = ""
    }
    function ofrecer(marca: string) { // el botón escribe el «#» o la «@»
        panel = ""
        Qt.inputMethod.commit()
        const t = asunto.text.replace(/(^|\s)[#@][^\s#@]*$/, "$1")
        escribir(t + (t === "" || t.endsWith(" ") ? "" : " ") + marca)
        asunto.forceActiveFocus()
        if (tema.tactil)
            Qt.inputMethod.show()
    }
    function coger(s: var) {
        Qt.inputMethod.commit()
        const t = asunto.text.replace(/[#@][^\s#@]*$/, "")
        if (s.tipo === "proyecto") {
            if (!proyectos.includes(s.texto))
                proyectos = proyectos.concat([s.texto])
            escribir(t)
        } else if (s.tipo === "persona") {
            const p = s.texto.replace(/^@/, "")
            if (!personas.includes(p))
                personas = personas.concat([p])
            escribir(t)
        } else if (s.tipo === "fecha") {
            dia = s.texto
            fin = ""
            dias = []
            escribir(t)
        } else {
            escribir(t + s.texto + " ")
            if (s.tipo === "tipo" && !elegida)
                elegirClase("evento")
        }
        asunto.forceActiveFocus()
    }

    parent: T.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: abajo ? parent.height - height : Math.round(parent.height * 0.12)
    width: abajo ? parent.width : 580
    height: Math.min(implicitHeight, parent.height - (abajo ? 8 : 40))
    padding: 0
    topPadding: abajo ? 18 : 14
    bottomPadding: 12
    leftPadding: 14
    rightPadding: 14
    modal: true
    dim: true
    focus: true
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
    property bool descartar: false // Esc: sin guardar
    T.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, tema.claro ? 0.25 : 0.5) }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 110 } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 80 } }
    background: Rectangle {
        radius: 18
        color: tema.ventana
        border.color: ficha.abajo ? "transparent" : tema.borde
        Rectangle { visible: ficha.abajo; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 20; color: parent.color }
        Rectangle { visible: ficha.abajo; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 7 } width: 38; height: 4; radius: 2; color: tema.borde }
    }
    onAboutToShow: terminada = descartar = false
    onOpened: if (ln < 0 || !tema.tactil) { asunto.forceActiveFocus(); if (tema.tactil) Qt.inputMethod.show() }
    onAboutToHide: {
        if (terminada)
            return
        Qt.inputMethod.commit()
        if (ln < 0)
            borrador = vacia || descartar ? null : datos()
        else if (!descartar)
            Qt.callLater(guardar) // tocar fuera también guarda
    }

    component Dato: AbstractButton { // un dato con su dibujo
        id: dato
        property string icono: ""
        property bool puesto: false
        property bool abierto: false
        implicitHeight: tema.tactil ? 42 : 34
        implicitWidth: Math.min(nombre.implicitWidth + 46 + (puesto ? 22 : 0), 280)
        focusPolicy: Qt.NoFocus
        signal quitar()
        background: Rectangle { radius: 10; color: dato.hovered || dato.down ? tema.sobre : tema.cabecera; border.width: dato.abierto ? 2 : 0; border.color: tema.acento }
        contentItem: Item {
            Icono { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; nombre: dato.icono; color: dato.puesto ? tema.texto : tema.tenue }
            Text { id: nombre; anchors { left: parent.left; leftMargin: 34; right: parent.right; rightMargin: dato.puesto ? 28 : 10; verticalCenter: parent.verticalCenter } text: dato.text; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: tema.tactil ? 15 : 13; color: dato.puesto ? tema.texto : tema.tenue }
            Icono { visible: dato.puesto; anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter } width: 12; height: 12; nombre: "window-close"; color: tema.tenue }
            MouseArea { visible: dato.puesto; anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 32; onClicked: dato.quitar() }
        }
    }

    contentItem: Column {
        spacing: 8
        Rectangle { // qué es
            width: parent.width
            height: tema.tactil ? 46 : 36
            radius: 12
            color: tema.vista
            Row {
                anchors { fill: parent; margins: 3 }
                Repeater {
                    model: [["tarea", "Tarea"], ["evento", "Evento"], ["espera", "Espera"], ["difusion", "Difusión"]]
                    AbstractButton {
                        id: opcion
                        required property var modelData
                        readonly property bool esta: ficha.clase === modelData[0]
                        objectName: "clase-" + modelData[0]
                        width: parent.width / 4
                        height: parent.height
                        focusPolicy: Qt.NoFocus
                        background: Rectangle { radius: 9; color: opcion.esta ? ficha.colores[opcion.modelData[0]] : opcion.hovered ? tema.sobre : "transparent" }
                        contentItem: Item {
                            Row {
                                anchors.centerIn: parent
                                spacing: 6
                                Icono { anchors.verticalCenter: parent.verticalCenter; visible: opcion.width > 78; width: 16; height: 16; nombre: ficha.iconos[opcion.modelData[0]]; color: letra.color }
                                Text { id: letra; text: opcion.modelData[1]; font.pixelSize: tema.tactil ? 14 : 13; font.weight: Font.Medium; color: opcion.esta ? (tema.claro ? "#ffffff" : "#141618") : tema.tenue }
                            }
                        }
                        onClicked: ficha.elegirClase(modelData[0])
                    }
                }
            }
        }
        TextField {
            id: asunto
            objectName: "asuntoAgenda"
            width: parent.width
            height: 46
            font.pixelSize: tema.tactil ? 19 : 17
            color: tema.texto
            placeholderText: ficha.ln < 0 ? "Qué. Vale: mañana 17:00 #etiqueta @persona" : "Asunto"
            placeholderTextColor: tema.tenue
            selectionColor: tema.seleccion
            selectedTextColor: tema.texto
            selectByMouse: true
            leftPadding: 4
            background: Item {}
            // Solo lo ya escrito: tocar el texto mientras el teclado compone una palabra la estropea.
            onTextChanged: if (activeFocus && /\s$/.test(text)) sepa.restart()
            Timer { id: sepa; interval: 1; onTriggered: if (asunto.cursorPosition === asunto.length) ficha.separar(false) }
            readonly property string antes: displayText.slice(0, cursorPosition + (displayText.length - text.length))
            onAntesChanged: sugeridas.mirar()
            onAccepted: if (sugeridas.count > 0) ficha.coger(sugeridas.model[Math.max(0, sugeridas.marcada)]); else ficha.guardar()
            Keys.onTabPressed: e => { if (sugeridas.count > 0) ficha.coger(sugeridas.model[Math.max(0, sugeridas.marcada)]); else e.accepted = false }
            Keys.onDownPressed: e => { e.accepted = sugeridas.count > 0; if (e.accepted) sugeridas.entrar() }
            Keys.onEscapePressed: e => { e.accepted = sugeridas.count > 0; if (e.accepted) sugeridas.model = []; else ficha.descartar = true }
            function enfocarTodo() { forceActiveFocus() }
        }
        ListaBuscada { // etiquetas, personas y fechas
            id: sugeridas
            objectName: "sugeridasAgenda"
            readonly property int alto: tema.tactil ? 42 : 30
            buscador: asunto
            width: parent.width
            height: Math.min(count, tema.tactil ? 4 : 6) * alto
            visible: count > 0
            model: []
            function mirar() {
                const s = asunto.activeFocus && ficha.opened ? ficha.modelo.sugerir(asunto.antes) : []
                if (s.length === 0 && count === 0)
                    return
                model = s
                marcada = 0
            }
            onElegidaFila: i => ficha.coger(model[i])
            delegate: Component { Rectangle {
                id: una
                required property int index
                required property var modelData
                width: ListView.view.width
                height: sugeridas.alto
                radius: 7
                color: sugeridas.marcada === index ? tema.marcado : dedo.containsMouse ? tema.sobre : "transparent"
                Text { anchors { left: parent.left; leftMargin: 10; right: detalle.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: una.modelData.titulo; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: tema.tactil ? 15 : 14; color: una.modelData.tipo === "proyecto" ? ficha.colores.proyecto : tema.texto }
                Text { id: detalle; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: una.modelData.detalle; textFormat: Text.PlainText; font.pixelSize: 12; color: tema.tenue }
                MouseArea { id: dedo; anchors.fill: parent; hoverEnabled: !tema.tactil; onClicked: ficha.coger(una.modelData) }
            } }
        }
        Flow {
            width: parent.width
            spacing: 7
            visible: sugeridas.count === 0
            Dato {
                objectName: "datoDia"
                icono: "view-calendar"
                puesto: ficha.dia !== ""
                abierto: ficha.panel === "dia"
                text: ficha.dia === "" ? "Día" : ficha.dias.length > 1 ? ficha.dias.map(d => ficha.modelo.nombreDia(d).replace(/^\S+ /, "")).join(", ")
                    : ficha.modelo.nombreDia(ficha.dia) + (ficha.fin !== "" ? " a " + ficha.modelo.nombreDia(ficha.fin) : "")
                onClicked: ficha.panel = ficha.panel === "dia" ? "" : "dia"
                onQuitar: { ficha.dia = ficha.fin = ""; ficha.dias = []; if (ficha.clase === "evento") ficha.clase = "tarea" }
            }
            Dato {
                objectName: "datoHora"
                icono: "clock"
                puesto: ficha.hora !== ""
                abierto: ficha.panel === "hora"
                text: ficha.hora === "" ? "Hora" : ficha.hora + (ficha.horaFin !== "" ? " a " + ficha.horaFin : "")
                onClicked: ficha.panel = ficha.panel === "hora" ? "" : "hora"
                onQuitar: ficha.hora = ficha.horaFin = ""
            }
            Repeater {
                model: ficha.proyectos
                Dato {
                    required property string modelData
                    icono: "doc-etiqueta"
                    puesto: true
                    text: modelData.replace(/^#[-━]/, "").replace(/[·\-━_]+$/, "") || modelData
                    onClicked: ficha.ofrecer("#")
                    onQuitar: ficha.proyectos = ficha.proyectos.filter(x => x !== modelData)
                }
            }
            Dato { objectName: "datoEtiqueta"; visible: ficha.proyectos.length === 0; icono: "doc-etiqueta"; text: "Etiqueta"; onClicked: ficha.ofrecer("#") }
            Repeater {
                model: ficha.personas
                Dato {
                    required property string modelData
                    icono: "doc-persona"
                    puesto: true
                    text: modelData
                    onClicked: ficha.ofrecer("@")
                    onQuitar: ficha.personas = ficha.personas.filter(x => x !== modelData)
                }
            }
            Dato {
                objectName: "datoCategoria"
                visible: ficha.clase === "tarea" && ficha.modelo.categorias.length > 0
                icono: "doc-subtareas"
                puesto: ficha.categoria !== ""
                abierto: ficha.panel === "categoria"
                text: ficha.categoria || "Categoría"
                onClicked: ficha.panel = ficha.panel === "categoria" ? "" : "categoria"
                onQuitar: ficha.categoria = ""
            }
            Dato {
                objectName: "datoCuenta"
                visible: ficha.dia !== ""
                icono: "chronometer"
                puesto: ficha.cuenta
                text: "Cuenta atrás"
                onClicked: ficha.cuenta = !ficha.cuenta
                onQuitar: ficha.cuenta = false
            }
            Dato { objectName: "datoPersona"; visible: ficha.personas.length === 0; icono: "doc-persona"; text: "Persona"; onClicked: ficha.ofrecer("@") }
        }
        ListView { // los próximos días
            id: losDias
            width: parent.width
            height: tema.tactil ? 54 : 46
            visible: ficha.panel === "dia" && sugeridas.count === 0
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: visible ? ficha.modelo.dias(ficha.modelo.hoy, 120) : []
            onVisibleChanged: if (visible && ficha.dia > ficha.modelo.hoy) Qt.callLater(() => positionViewAtIndex(Math.min(count - 1, ficha.modelo.entre(ficha.modelo.hoy, ficha.dia)), ListView.Center))
            function rodarDeLado(cuanto: real): bool { contentX = Math.max(0, Math.min(contentX - cuanto, contentWidth - width)); return true }
            delegate: Component { AbstractButton {
                id: elDia
                required property var modelData
                readonly property bool esta: ficha.dia === modelData.dia
                width: 52
                height: losDias.height
                focusPolicy: Qt.NoFocus
                background: Rectangle { radius: 10; color: elDia.esta ? tema.acento : elDia.hovered ? tema.sobre : tema.cabecera; opacity: elDia.modelData.finde && !elDia.esta ? 0.6 : 1 }
                contentItem: Item {
                    Column {
                        anchors.centerIn: parent
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: elDia.modelData.hoy ? "hoy" : elDia.modelData.numero === 1 ? ficha.modelo.nombreMes(elDia.modelData.dia).slice(0, 3).toLowerCase() : elDia.modelData.letra; font.pixelSize: 12; color: elDia.esta ? tema.sobreAcento : elDia.modelData.festivo ? tema.negativo : tema.tenue }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: elDia.modelData.numero; font.pixelSize: 16; color: elDia.esta ? tema.sobreAcento : tema.texto }
                    }
                }
                onClicked: { ficha.dia = modelData.dia; ficha.dias = []; ficha.fin = ""; ficha.panel = "" }
            } }
        }
        Flow {
            width: parent.width
            spacing: 6
            visible: ficha.panel === "categoria" && sugeridas.count === 0
            Repeater {
                model: ficha.panel === "categoria" ? ficha.modelo.categorias : []
                Boton { required property string modelData; text: modelData; elegido: ficha.categoria === modelData; background: Rectangle { radius: 10; color: parent.elegido ? tema.marcado : parent.hovered ? tema.sobre : tema.cabecera } onClicked: { ficha.categoria = modelData; ficha.panel = "" } }
            }
        }
        component Horas: ListView {
            id: horas
            property string desde: ""
            property string puesta: ""
            property string delante: ""
            signal cogida(string h)
            width: parent.width
            height: tema.tactil ? 44 : 34
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: {
                const r = []
                for (let m = 8 * 60; m <= 22 * 60; m += 30)
                    r.push(String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0"))
                return r.filter(h => h > desde)
            }
            onVisibleChanged: if (visible) Qt.callLater(() => positionViewAtIndex(Math.max(0, model.indexOf(puesta) >= 0 ? model.indexOf(puesta) : desde === "" ? 2 : 0), ListView.Center))
            function rodarDeLado(cuanto: real): bool { contentX = Math.max(0, Math.min(contentX - cuanto, contentWidth - width)); return true }
            delegate: Component { AbstractButton {
                id: laHora
                required property string modelData
                width: horas.delante === "" ? 64 : 76
                height: horas.height
                focusPolicy: Qt.NoFocus
                background: Rectangle { radius: 10; color: horas.puesta === laHora.modelData ? tema.acento : laHora.hovered ? tema.sobre : tema.cabecera }
                contentItem: Text { text: horas.delante + laHora.modelData; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.pixelSize: 15; color: horas.puesta === laHora.modelData ? tema.sobreAcento : tema.texto }
                onClicked: horas.cogida(modelData)
            } }
        }
        Horas {
            visible: ficha.panel === "hora" && sugeridas.count === 0
            puesta: ficha.hora
            onCogida: h => { ficha.hora = h; if (ficha.horaFin !== "" && ficha.horaFin <= h) ficha.horaFin = ""; if (!ficha.elegida) ficha.clase = "evento"; if (ficha.clase === "evento" && ficha.dia === "") ficha.dia = ficha.modelo.hoy }
        }
        Horas {
            visible: ficha.panel === "hora" && ficha.hora !== "" && sugeridas.count === 0
            desde: ficha.hora
            puesta: ficha.horaFin
            delante: "a "
            onCogida: h => { ficha.horaFin = h; ficha.panel = "" }
        }
        Flickable { // las subtareas: se marcan, se cambian y se añaden aquí
            id: zonaSubs
            width: parent.width
            height: Math.min(contentHeight, tema.tactil ? 200 : 240)
            contentHeight: lasSubs.height
            visible: sugeridas.count === 0 && lasSubs.height > 0
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: lasSubs
                width: parent.width
                Repeater {
                    model: ficha.ln >= 0 ? ficha.subtareas : ficha.nuevas.map((t, i) => ({ ln: -1 - i, nivel: 1, hecha: false, texto: t }))
                    Item {
                        id: sub
                        required property int index
                        required property var modelData
                        readonly property bool lista: modelData.hecha
                        width: lasSubs.width
                        height: tema.tactil ? 42 : 32
                        HoverHandler { id: sobreSub }
                        AbstractButton {
                            id: caja
                            x: (sub.modelData.nivel - 1) * 22
                            width: 32
                            height: parent.height
                            enabled: ficha.ln >= 0
                            focusPolicy: Qt.NoFocus
                            contentItem: Item {
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 18; height: 18; radius: 5
                                    color: sub.lista ? tema.positivo : "transparent"
                                    border.width: sub.lista ? 0 : 2
                                    border.color: tema.tenue
                                    Text { anchors.centerIn: parent; visible: sub.lista; text: "✓"; font.pixelSize: 13; font.bold: true; color: "#ffffff" }
                                }
                            }
                            onClicked: ficha.enSub("subt", "", sub.modelData.ln)
                        }
                        TextField {
                            id: nombreSub
                            anchors { left: caja.right; right: botonesSub.left; verticalCenter: parent.verticalCenter }
                            leftPadding: 4
                            text: sub.modelData.texto
                            font.pixelSize: tema.tactil ? 15 : 14
                            color: sub.lista ? tema.tenue : tema.texto
                            selectionColor: tema.seleccion
                            selectedTextColor: tema.texto
                            selectByMouse: true
                            background: Rectangle { radius: 6; color: nombreSub.activeFocus ? tema.vista : "transparent" }
                            onAccepted: { cambiar(); subNueva.forceActiveFocus() }
                            onEditingFinished: cambiar()
                            Keys.onEscapePressed: e => { e.accepted = true; text = sub.modelData.texto; asunto.forceActiveFocus() }
                            function cambiar() {
                                const t = text.trim()
                                if (t !== "" && t !== sub.modelData.texto)
                                    Qt.callLater(ficha.cambiarSub, sub.index, sub.modelData.ln, t)
                            }
                        }
                        Row {
                            id: botonesSub
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            opacity: tema.tactil || sobreSub.hovered || nombreSub.activeFocus ? 1 : 0
                            Boton { visible: ficha.ln >= 0; text: "Añadir una dentro"; icono: "list-add"; soloIcono: true; implicitWidth: 34; onClicked: { subNueva.dentro = sub.modelData.ln; subNueva.forceActiveFocus() } }
                            Boton { text: "Quitar"; icono: "window-close"; soloIcono: true; implicitWidth: 34; onClicked: ficha.quitarSub(sub.index, sub.modelData.ln) }
                        }
                    }
                }
            }
        }
        TextField {
            id: subNueva
            objectName: "subNueva"
            property int dentro: -1 // la línea de la que será una parte
            visible: sugeridas.count === 0
            width: parent.width
            height: tema.tactil ? 42 : 32
            leftPadding: 36
            font.pixelSize: tema.tactil ? 15 : 14
            color: tema.texto
            placeholderText: dentro >= 0 ? "Dentro de «" + ((ficha.subtareas.find(s => s.ln === dentro) || { texto: "" }).texto) + "»" : "Añadir una subtarea"
            placeholderTextColor: tema.tenue
            selectByMouse: true
            background: Rectangle { radius: 6; color: subNueva.activeFocus ? tema.vista : "transparent"; Icono { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; nombre: "list-add"; color: tema.tenue } }
            function poner() {
                const t = text.trim()
                if (t === "")
                    return
                if (ficha.ln < 0) {
                    ficha.nuevas = ficha.nuevas.concat([t])
                } else if (!ficha.enSub("subadd", t, dentro)) {
                    return
                }
                dentro = -1
                clear()
                if (tema.tactil)
                    Qt.inputMethod.reset()
                Qt.callLater(() => zonaSubs.contentY = Math.max(0, zonaSubs.contentHeight - zonaSubs.height))
            }
            onAccepted: { Qt.inputMethod.commit(); if (text.trim() === "") ficha.guardar(); else poner() } // sin nada, Intro acaba
            Keys.onEscapePressed: e => { e.accepted = true; clear(); dentro = -1; asunto.forceActiveFocus() }
        }
        Item {
            width: parent.width
            height: tema.tactil ? 50 : 40
            Row {
                anchors { left: parent.left; bottom: parent.bottom }
                visible: ficha.ln >= 0
                Boton { text: "Duplicar"; icono: "doc-duplicar"; soloIcono: true; onClicked: ficha.otra(true) }
                Boton { text: ficha.clase === "evento" ? "+ Tarea" : "+ Evento"; onClicked: ficha.otra(false) }
                Boton { text: "Ver en el texto"; icono: "view-list-text"; soloIcono: true; onClicked: { const l = ficha.ln; ficha.close(); ficha.verTexto(l) } }
                Boton { text: "Borrar"; icono: "edit-delete"; soloIcono: true; onClicked: { const l = ficha.ln; ficha.terminada = true; ficha.close(); ficha.borrado(l) } }
            }
            Boton {
                objectName: "guardarAgenda"
                anchors { right: parent.right; bottom: parent.bottom }
                implicitWidth: 104
                text: ficha.ln < 0 ? "Añadir" : "Guardar"
                relleno: true
                enabled: !ficha.vacia || ficha.ln >= 0
                onClicked: ficha.guardar()
            }
        }
    }
}
