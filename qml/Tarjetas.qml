import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Un mazo de tarjetas: cómo va, estudiar, hacer un test y editarlas. Todo se puede hacer con el teclado.
FocusScope {
    id: raiz

    required property var modelo // VistaTarjetas
    property string titulo: ""
    property bool acompana: false // al lado está el texto
    readonly property bool ancha: width >= 760
    // Lo que se está haciendo: lo guarda Vista, para seguir al volver a la pestaña.
    // inicio | estudiar { cola, hechas, notas, vista, pista, previas } | test { fase, preguntas, i, aciertos, falladas, resp, pista } | editar { clave, antes }
    property var s: ({ modo: "inicio" })
    readonly property string modo: s.modo
    function con(o: var) { s = Object.assign({}, s, o) }
    onSChanged: sesion(s)
    signal sesion(var que)
    function retomar(que: var) {
        s = que
        if (modo === "editar")
            cargarFicha()
    }
    signal enfocada()
    signal aviso(string texto, bool conDeshacer, bool grave)

    function enfocar() {
        if (modo === "editar" && !(ficha.visible && !lista.visible) && !tema.tactil) // en el móvil saldría el teclado y taparía la lista
            buscar.forceActiveFocus()
        else if (modo === "test" && s.fase === "pregunta" && carta.opciones && carta.opciones.length === 0 && !s.resp)
            escrita.forceActiveFocus()
        else
            foco.forceActiveFocus()
    }
    onActiveFocusChanged: if (activeFocus) enfocada()

    // ---------- Lo que se ve ----------

    property int estados: 0 // cambia el progreso
    Connections { target: raiz.modelo; function onCambioEstados() { ++raiz.estados } }
    readonly property var resumen: { modelo.version; estados; return modelo.resumen() }
    readonly property string clave: modo === "estudiar" ? (s.cola[0] || "") : modo === "test" && s.fase === "pregunta" ? s.preguntas[s.i].clave : modo === "editar" ? s.clave : ""
    readonly property var carta: { modelo.version; return clave === "" ? {} : modelo.carta(clave) }
    onCartaChanged: if (clave !== "" && carta.clave === undefined && modo !== "editar") Qt.callLater(faltaUna) // la han borrado en el texto
    function faltaUna() {
        if (clave === "" || carta.clave !== undefined)
            return
        if (modo === "estudiar")
            con({ cola: s.cola.slice(1) })
        else if (modo === "test")
            siguiente()
    }
    function irAInicio() { guardarCampo(); s = { modo: "inicio" }; enfocar() }
    readonly property var letras: ["A", "B", "C", "D", "E", "F", "G", "H", "I", "J"]
    readonly property int grande: tema.tactil ? 19 : 18
    readonly property int normal: tema.tactil ? 16 : 15

    readonly property bool baja: height < 420 // el móvil tumbado
    function verRespuesta() { // la buena arriba del todo, si no cabe entera
        const o = opciones.count > 0 ? [...Array(opciones.count).keys()].map(i => opciones.itemAt(i)).find(x => x && x.estado === 1) : null
        const y = (o || respuesta).mapToItem(dentro, 0, 0).y - 8
        carril.contentY = Math.max(0, Math.min(y, carril.contentHeight - carril.height))
    }
    function ver() { con({ vista: true }); Qt.callLater(verRespuesta) }

    // ---------- Estudiar ----------

    function estudiar(adelantar: bool) {
        const c = modelo.cola(adelantar)
        if (c.length === 0)
            return
        s = { modo: "estudiar", cola: c, hechas: 0, notas: [0, 0, 0, 0, 0], vista: false, pista: false, previas: [] }
        enfocar()
    }
    function calificar(n: int) {
        if (clave === "" || !s.vista)
            return
        const suya = clave, antes = { cola: s.cola, hechas: s.hechas, notas: s.notas }, cola = s.cola.slice(1), notas = s.notas.slice()
        ++notas[n]
        if (n === 1)
            cola.splice(Math.min(cola.length, 3), 0, suya) // vuelve dentro de un rato
        antes.estado = modelo.calificar(suya, n)
        con({ cola: cola, hechas: s.hechas + 1, notas: notas, vista: false, pista: false, previas: s.previas.concat([antes]) })
        carril.contentY = 0
    }
    function volverUna() { // me he equivocado de botón
        if (modo !== "estudiar" || s.previas.length === 0)
            return
        const p = s.previas[s.previas.length - 1]
        modelo.descalificar(p.estado)
        con({ cola: p.cola, hechas: p.hechas, notas: p.notas, vista: true, pista: false, previas: s.previas.slice(0, -1) })
    }

    // ---------- Test ----------

    function prepararTest() { s = { modo: "test", fase: "config" }; enfocar() }
    function empezarTest(falladas: bool) {
        const n = modelo.ajuste("testCuantas", 0), p = modelo.preguntas(falladas ? 0 : parseInt(n) || 0, modelo.ajuste("testBarajarP", true), modelo.ajuste("testBarajarO", true), falladas)
        if (p.length === 0)
            return
        s = { modo: "test", fase: "pregunta", preguntas: p, i: 0, aciertos: 0, falladas: [], resp: null, pista: false }
        escrita.clear()
        carril.contentY = 0
        enfocar()
    }
    function responder(elegida: int, texto: string) {
        if (s.resp || clave === "")
            return
        const bien = elegida >= 0 && carta.indice >= 0 ? elegida === carta.indice : modelo.acierta(clave, elegida >= 0 ? carta.opciones[elegida] : texto)
        con({ resp: { elegida: elegida, texto: texto, bien: bien }, aciertos: s.aciertos + (bien ? 1 : 0), falladas: bien ? s.falladas : s.falladas.concat([clave]) })
        foco.forceActiveFocus()
        Qt.callLater(verRespuesta)
    }
    function siguiente() {
        if (s.i + 1 < s.preguntas.length) {
            con({ i: s.i + 1, resp: null, pista: false })
        } else {
            modelo.apuntarTest(s.aciertos, s.preguntas.length, s.falladas)
            con({ fase: "fin" })
        }
        escrita.clear()
        carril.contentY = 0
        enfocar()
    }

    // ---------- Editar ----------

    property var campos: []
    property bool cargando: false
    function editar(cual: string) { // vacío, la lista
        guardarCampo()
        s = { modo: "editar", clave: cual, antes: modo === "editar" ? s.antes || null : modo === "estudiar" ? s : null }
        modelo.filtrar(buscar.displayText) // cómo va cada una puede haber cambiado
        cargarFicha()
        if (cual === "" || ancha)
            Qt.callLater(enfocar)
    }
    function cargarFicha() {
        cargando = true
        campos = s.clave ? modelo.campos(s.clave) : []
        cargando = false
        ficha.contentY = 0
    }
    property var pendiente: null // { clave, columna, valor }
    function escribir(columna: int, valor: string) {
        if (cargando || modo !== "editar")
            return
        if (pendiente && pendiente.columna !== columna)
            guardarCampo()
        pendiente = { clave: s.clave, columna: columna, valor: valor }
        espera.restart()
    }
    Timer { id: espera; interval: 500; onTriggered: raiz.guardarCampo() }
    function guardarCampo() {
        espera.stop()
        const p = pendiente
        if (!p)
            return
        pendiente = null
        const r = modelo.poner(p.clave, p.columna, p.valor)
        if (!r.ok) {
            aviso(r.mensaje, false, true)
            return
        }
        if (r.clave === p.clave)
            return
        const a = s.antes ? Object.assign({}, s.antes, { cola: s.antes.cola.map(k => k === p.clave ? r.clave : k), previas: [] }) : null
        if (s.modo === "editar" && s.clave === p.clave)
            con({ clave: r.clave, antes: a })
    }
    function salirDeEditar() {
        Qt.inputMethod.commit()
        guardarCampo()
        if (s.clave && !s.antes && !ancha) {
            editar("")
        } else if (s.antes) {
            s = s.antes
            enfocar()
        } else {
            irAInicio()
        }
    }
    function contar(r: var) {
        if (r.mensaje)
            aviso(r.mensaje, false, !r.ok)
        if (r.ok)
            editar(r.clave)
    }
    function nueva() {
        guardarCampo()
        buscar.clear()
        contar(modelo.anadir())
        Qt.callLater(() => { // a escribir la pregunta
            const c = filasFicha.itemAt(0)
            if (c)
                c.empezar()
        })
    }
    function borrar() {
        guardarCampo()
        const r = modelo.borrar(s.clave)
        aviso(r.mensaje, r.ok, !r.ok)
        if (r.ok && s.antes)
            con({ antes: Object.assign({}, s.antes, { cola: s.antes.cola.filter(k => k !== s.clave), previas: [] }) })
        if (r.ok)
            editar("")
    }
    function seguir(cual: string) { // el cursor del texto está en ella
        if (cual === "" || modo !== "editar" || cual === s.clave || pendiente)
            return
        const n = modelo.filaDe(cual)
        s = { modo: "editar", clave: cual, antes: s.antes || null }
        cargarFicha()
        if (n >= 0)
            lista.marcada = n
    }
    Component.onDestruction: guardarCampo()

    // ---------- Teclas ----------

    Keys.onEscapePressed: e => {
        e.accepted = modo !== "inicio"
        if (modo === "editar")
            salirDeEditar()
        else if (modo !== "inicio")
            irAInicio()
    }
    Item {
        id: foco
        focus: true
        Keys.onPressed: e => {
            if (e.modifiers & Qt.ControlModifier) {
                if (e.key === Qt.Key_Z && raiz.modo === "estudiar") {
                    e.accepted = true
                    raiz.volverUna()
                }
                return
            }
            if (e.modifiers & (Qt.AltModifier | Qt.MetaModifier))
                return
            const k = e.key, si = k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space, n = k >= Qt.Key_1 && k <= Qt.Key_9 ? k - Qt.Key_0 : 0
            e.accepted = true
            if (k === Qt.Key_PageDown || k === Qt.Key_Down)
                carril.contentY = Math.min(carril.contentY + (k === Qt.Key_Down ? 50 : carril.height * 0.8), Math.max(0, carril.contentHeight - carril.height))
            else if (k === Qt.Key_PageUp || k === Qt.Key_Up)
                carril.contentY = Math.max(0, carril.contentY - (k === Qt.Key_Up ? 50 : carril.height * 0.8))
            else if (raiz.modo === "inicio" && si)
                raiz.estudiar(raiz.resumen.cola === 0)
            else if (raiz.modo === "inicio" && k === Qt.Key_T)
                raiz.prepararTest()
            else if (raiz.modo === "inicio" && k === Qt.Key_E)
                raiz.editar("")
            else if (raiz.modo === "estudiar" && raiz.clave === "" && si)
                raiz.irAInicio()
            else if (raiz.modo === "estudiar" && raiz.clave !== "" && k === Qt.Key_E)
                raiz.editar(raiz.clave)
            else if (raiz.modo === "estudiar" && k === Qt.Key_Z)
                raiz.volverUna()
            else if (raiz.modo === "estudiar" && !raiz.s.vista && (si || k === Qt.Key_H))
                si ? raiz.ver() : raiz.con({ pista: true })
            else if (raiz.modo === "estudiar" && raiz.s.vista && (n >= 1 && n <= 4 || si))
                raiz.calificar(si ? 3 : n)
            else if (raiz.modo === "test" && raiz.s.fase === "config" && si)
                raiz.empezarTest(false)
            else if (raiz.modo === "test" && raiz.s.fase === "fin" && si)
                raiz.s.falladas.length ? raiz.empezarTest(true) : raiz.irAInicio()
            else if (raiz.modo === "test" && raiz.s.fase === "pregunta" && raiz.s.resp && si)
                raiz.siguiente()
            else if (raiz.modo === "test" && raiz.s.fase === "pregunta" && !raiz.s.resp && k === Qt.Key_H)
                raiz.con({ pista: true })
            else if (raiz.modo === "test" && raiz.s.fase === "pregunta" && !raiz.s.resp) {
                const i = n > 0 ? n - 1 : k >= Qt.Key_A && k <= Qt.Key_G ? k - Qt.Key_A : -1, orden = raiz.s.preguntas[raiz.s.i].orden
                if (i >= 0 && i < orden.length)
                    raiz.responder(orden[i], "")
                else
                    e.accepted = false
            } else
                e.accepted = false
        }
    }

    // ---------- Piezas ----------

    component Parrafo: Text { width: parent ? parent.width : 0; wrapMode: Text.Wrap; textFormat: Text.PlainText; font.pixelSize: raiz.normal; color: tema.texto; lineHeight: 1.15 }
    component Barra: Rectangle { // de avance
        property real parte: 0
        property real otra: 0
        height: 6
        radius: 3
        color: tema.cabecera
        Rectangle { width: parent.width * Math.min(1, parent.parte + parent.otra); height: 6; radius: 3; color: tema.acento }
        Rectangle { width: parent.width * Math.min(1, parent.parte); height: 6; radius: 3; color: tema.positivo }
    }
    component Tinte: AbstractButton { // un botón de color, con su plazo debajo
        id: tinte
        property color tono: tema.acento
        property string debajo: ""
        implicitHeight: tema.tactil ? 64 : 52
        focusPolicy: Qt.NoFocus
        Accessible.name: text + (debajo ? ", " + debajo : "")
        background: Rectangle { radius: 8; color: Qt.tint(tema.ventana, Qt.rgba(tinte.tono.r, tinte.tono.g, tinte.tono.b, tinte.down ? 0.5 : tinte.hovered ? 0.36 : 0.24)); border.width: 1; border.color: Qt.rgba(tinte.tono.r, tinte.tono.g, tinte.tono.b, 0.7) }
        contentItem: Item {
            Column {
                anchors.centerIn: parent
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: tinte.text; font.pixelSize: 15; font.bold: true; color: tema.texto }
                Text { anchors.horizontalCenter: parent.horizontalCenter; visible: text !== ""; text: tinte.debajo; font.pixelSize: 12; color: tema.tenue }
            }
        }
    }
    component Opcion1: Rectangle { // una respuesta
        id: op
        property string letra: ""
        property string texto: ""
        property int estado: 0 // 1 la buena, 2 la mala
        property bool pulsable: false
        signal pulsada()
        width: parent ? parent.width : 0
        height: Math.max(tema.tactil ? 52 : 40, letrero.height + 18)
        radius: 8
        color: estado === 1 ? tema.fondoPositivo : estado === 2 ? tema.fondoNegativo : raton.containsMouse && pulsable ? tema.sobre : tema.vista
        border.width: 1
        border.color: estado === 1 ? tema.positivo : estado === 2 ? tema.negativo : tema.borde
        Accessible.role: Accessible.Button
        Accessible.name: letra + ". " + texto
        Accessible.onPressAction: if (pulsable) pulsada()
        Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: op.estado === 1 ? "✓" : op.estado === 2 ? "✗" : op.letra; font.pixelSize: 15; font.bold: true; color: op.estado === 1 ? tema.positivo : op.estado === 2 ? tema.negativo : tema.tenue }
        Text { id: letrero; x: 42; width: op.width - 56; anchors.verticalCenter: parent.verticalCenter; text: op.texto; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: raiz.normal; color: tema.texto }
        MouseArea { id: raton; anchors.fill: parent; enabled: op.pulsable; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: op.pulsada() }
    }

    Rectangle { anchors.fill: parent; color: tema.vista }

    // ---------- Arriba ----------

    Item {
        id: cabeza
        width: parent.width
        height: tema.tactil ? 52 : 44
        Boton {
            id: volver
            visible: raiz.modo !== "inicio"
            anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
            icono: "go-previous"
            text: raiz.modo === "editar" ? (raiz.s.antes ? "Estudiar" : raiz.s.clave && !raiz.ancha ? "Tarjetas" : "Inicio") : "Inicio"
            onClicked: raiz.modo === "editar" ? raiz.salirDeEditar() : raiz.irAInicio()
        }
        Text {
            anchors { left: volver.visible ? volver.right : parent.left; leftMargin: volver.visible ? 8 : centro.x; right: derecha.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: raiz.modo === "test" ? "Test" : raiz.modo === "editar" ? "Editar" : raiz.modo === "estudiar" ? "Estudiar" : raiz.titulo
            textFormat: Text.PlainText
            elide: Text.ElideRight
            font.pixelSize: 17
            font.bold: true
            color: tema.texto
        }
        Row {
            id: derecha
            anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            spacing: 4
            Text { visible: raiz.baja && avance.visible; anchors.verticalCenter: parent.verticalCenter; text: cuenta.text; font.pixelSize: 13; color: tema.tenue; rightPadding: 8 }
            Boton { visible: raiz.modo === "estudiar" && (raiz.s.previas || []).length > 0; soloIcono: true; icono: "edit-undo"; text: "Volver a la anterior"; atajo: "Z"; onClicked: raiz.volverUna() }
            Boton { visible: raiz.modo === "estudiar" && raiz.clave !== ""; soloIcono: true; icono: "document-edit"; text: "Editar esta tarjeta"; atajo: "E"; onClicked: raiz.editar(raiz.clave) }
            Boton { visible: raiz.modo === "editar"; icono: "list-add"; text: "Nueva"; onClicked: raiz.nueva() }
        }
    }
    Barra { // por dónde se va
        id: avance
        visible: raiz.clave !== "" && raiz.modo !== "editar"
        anchors { top: cabeza.bottom; left: centro.left; right: centro.right }
        parte: raiz.modo === "test" ? ((raiz.s.i || 0) + (raiz.s.resp ? 1 : 0)) / Math.max(1, (raiz.s.preguntas || []).length) : raiz.modo === "estudiar" ? (raiz.s.hechas || 0) / Math.max(1, (raiz.s.hechas || 0) + (raiz.s.cola || []).length) : 0
    }
    Text {
        id: cuenta
        visible: avance.visible && !raiz.baja
        anchors { top: avance.bottom; topMargin: 5; left: centro.left; right: centro.right }
        horizontalAlignment: Text.AlignRight
        font.pixelSize: 12
        color: tema.tenue
        text: raiz.modo === "test" ? (raiz.s.i || 0) + 1 + " de " + (raiz.s.preguntas || []).length + "  ·  ✓ " + (raiz.s.aciertos || 0) + "  ✗ " + (raiz.s.falladas || []).length : raiz.modo === "estudiar" ? (raiz.s.hechas || 0) + (raiz.s.hechas === 1 ? " hecha" : " hechas") + "  ·  quedan " + (raiz.s.cola || []).length : ""
    }
    Item { id: centro; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(parent.width - 32, 720); height: 1 } // la columna

    // ---------- Inicio, estudiar y test ----------

    Flickable {
        id: carril
        visible: raiz.modo !== "editar"
        anchors { top: cuenta.visible ? cuenta.bottom : avance.visible ? avance.bottom : cabeza.bottom; topMargin: 8; bottom: abajo.top; left: parent.left; right: parent.right }
        contentHeight: dentro.height + 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        TapHandler { onTapped: { raiz.enfocar(); if (raiz.modo === "estudiar" && raiz.clave !== "" && !raiz.s.vista) raiz.ver() } }

        Column {
            id: dentro
            x: centro.x
            width: centro.width
            spacing: 14

            // Inicio
            Grid {
                visible: raiz.modo === "inicio"
                width: parent.width
                columns: width > 480 ? 4 : 2
                spacing: 8
                Repeater {
                    model: [{ n: raiz.resumen.nuevas, t: "Nuevas", c: tema.acento }, { n: raiz.resumen.aprendiendo, t: "Aprendiendo", c: tema.negativo }, { n: raiz.resumen.repasar, t: "Para hoy", c: tema.neutro }, { n: raiz.resumen.aprendidas, t: "Aprendidas", c: tema.positivo }]
                    Rectangle {
                        required property var modelData
                        width: (parent.width - 8 * (parent.columns - 1)) / parent.columns
                        height: 74
                        radius: 8
                        color: tema.ventana
                        border.color: tema.borde
                        Accessible.role: Accessible.StaticText
                        Accessible.name: modelData.n + " " + modelData.t
                        Column {
                            anchors.centerIn: parent
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.n; font.pixelSize: 26; font.bold: true; color: modelData.n > 0 ? modelData.c : tema.tenue }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.t; font.pixelSize: 13; color: tema.tenue }
                        }
                    }
                }
            }
            Barra { visible: raiz.modo === "inicio"; width: parent.width; parte: raiz.resumen.aprendidas / Math.max(1, raiz.resumen.total); otra: raiz.resumen.repasar / Math.max(1, raiz.resumen.total) }
            Parrafo {
                visible: raiz.modo === "inicio"
                font.pixelSize: 13
                color: tema.tenue
                text: raiz.resumen.total + (raiz.resumen.total === 1 ? " tarjeta" : " tarjetas") + (raiz.resumen.hoy > 0 ? "  ·  hoy, " + raiz.resumen.hoy + (raiz.resumen.hoy === 1 ? " nueva" : " nuevas") : "") + (raiz.resumen.cola === 0 && raiz.resumen.total > 0 ? "  ·  Al día: hoy no queda ninguna." : "")
                    + (raiz.resumen.traido ? "\nHe traído tu progreso de DOCText. El suyo no se ha tocado." : "")
            }
            Flow {
                visible: raiz.modo === "inicio"
                width: parent.width
                spacing: 8
                Boton { relleno: true; enabled: raiz.resumen.cola > 0 || raiz.resumen.aprendidas > 0; text: raiz.resumen.cola > 0 ? "Estudiar (" + raiz.resumen.cola + ")" : "Repasar por adelantado"; onClicked: raiz.estudiar(raiz.resumen.cola === 0) }
                Boton { text: "Test"; icono: "view-task"; atajo: "T"; enabled: raiz.resumen.total > 0; onClicked: raiz.prepararTest() }
                Boton { text: "Editar"; icono: "document-edit"; atajo: "E"; onClicked: raiz.editar("") }
            }
            Rectangle {
                visible: raiz.modo === "inicio"
                width: parent.width
                height: ajustes.height + 28
                radius: 8
                color: tema.ventana
                Column {
                    id: ajustes
                    x: 14
                    y: 14
                    width: parent.width - 28
                    spacing: 12
                    Item {
                        width: parent.width
                        height: menos.height
                        Text { anchors.verticalCenter: parent.verticalCenter; text: "Nuevas por día"; font.pixelSize: 15; color: tema.texto }
                        Row {
                            id: contador
                            anchors.right: parent.right
                            readonly property int n: { raiz.estados; return raiz.modelo.ajuste("nuevasDia", 20) }
                            function poner(v: int) { raiz.modelo.ponerAjuste("nuevasDia", Math.max(0, Math.min(500, v))) }
                            Boton { id: menos; text: "−"; Accessible.name: "Menos nuevas por día"; autoRepeat: true; onClicked: contador.poner(contador.n - 5) }
                            Text { width: 44; height: menos.height; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: contador.n; font.pixelSize: 16; font.bold: true; color: tema.texto }
                            Boton { text: "+"; Accessible.name: "Más nuevas por día"; autoRepeat: true; onClicked: contador.poner(contador.n + 5) }
                        }
                    }
                    Interruptor { text: "En orden aleatorio"; checked: { raiz.estados; return raiz.modelo.ajuste("aleatorio", true) } onToggled: raiz.modelo.ponerAjuste("aleatorio", checked) }
                }
            }
            Parrafo { visible: raiz.modo === "inicio" && raiz.resumen.test.total > 0; text: visible ? "Último test: " + raiz.resumen.test.aciertos + " de " + raiz.resumen.test.total + " (" + Math.round(100 * raiz.resumen.test.aciertos / raiz.resumen.test.total) + " %), el " + raiz.resumen.test.dia : "" }
            Boton { visible: raiz.modo === "inicio" && (raiz.resumen.test.quedan || 0) > 0; text: "Repetir las falladas (" + (raiz.resumen.test.quedan || 0) + ")"; icono: "edit-redo"; onClicked: raiz.empezarTest(true) }
            Boton { visible: raiz.modo === "inicio" && raiz.resumen.nuevas < raiz.resumen.total; text: "Empezar de cero…"; icono: "edit-clear"; onClicked: { reinicio.active = true; reinicio.item.open() } }

            // La tarjeta
            Rectangle {
                visible: raiz.clave !== ""
                width: parent.width
                height: tarjeta.height + 36
                radius: 10
                color: tema.ventana
                border.color: tema.borde
                Column {
                    id: tarjeta
                    x: 18
                    y: 18
                    width: parent.width - 36
                    spacing: 12
                    Parrafo { objectName: "pregunta"; text: raiz.carta.pregunta || ""; font.pixelSize: raiz.grande; font.weight: Font.Medium }
                    Repeater {
                        id: opciones
                        model: raiz.modo === "test" && raiz.s.fase === "pregunta" && raiz.s.preguntas ? raiz.s.preguntas[raiz.s.i].orden : raiz.modo === "estudiar" ? (raiz.carta.opciones || []).map((o, i) => i) : []
                        Opcion1 {
                            required property int index
                            required property var modelData
                            objectName: "opcion" + index
                            readonly property bool abierta: raiz.modo === "test" ? !!raiz.s.resp : !!raiz.s.vista
                            letra: raiz.letras[index] || ""
                            texto: (raiz.carta.opciones || [])[modelData] || ""
                            estado: !abierta ? 0 : modelData === raiz.carta.indice ? 1 : raiz.modo === "test" && (raiz.s.resp || {}).elegida === modelData ? 2 : 0
                            pulsable: raiz.modo === "test" && !raiz.s.resp
                            onPulsada: raiz.responder(modelData, "")
                        }
                    }
                    Row { // sin opciones, se escribe
                        visible: raiz.modo === "test" && raiz.clave !== "" && (raiz.carta.opciones || []).length === 0
                        width: parent.width
                        spacing: 8
                        Campo { id: escrita; width: parent.width - comprobar.width - 8; readOnly: !!raiz.s.resp; placeholderText: "Escribe la respuesta"; onAccepted: raiz.s.resp ? raiz.siguiente() : raiz.responder(-1, text); onSalir: raiz.irAInicio() }
                        Boton { id: comprobar; text: "Comprobar"; enabled: !raiz.s.resp; anchors.verticalCenter: parent.verticalCenter; onClicked: { Qt.inputMethod.commit(); raiz.responder(-1, escrita.text) } }
                    }
                    Parrafo { visible: !!raiz.s.pista && !!raiz.carta.pista; text: "Pista: " + (raiz.carta.pista || ""); color: tema.neutro }
                    Rectangle { visible: respuesta.visible; width: parent.width; height: 1; color: tema.borde }
                    Column {
                        id: respuesta
                        objectName: "respuesta"
                        visible: raiz.clave !== "" && (raiz.modo === "test" ? !!raiz.s.resp : raiz.modo === "estudiar" && !!raiz.s.vista)
                        width: parent.width
                        spacing: 10
                        Parrafo { visible: raiz.modo === "test" && !!raiz.s.resp; font.bold: true; text: !visible ? "" : (raiz.s.resp || {}).bien ? "Correcto" : "No. La respuesta es: " + raiz.carta.correcta; color: visible && (raiz.s.resp || {}).bien ? tema.positivo : tema.negativo }
                        Parrafo { visible: raiz.modo === "estudiar" && (raiz.carta.indice === undefined || raiz.carta.indice < 0); text: raiz.carta.correcta || ""; font.pixelSize: raiz.grande; color: tema.positivo }
                        Parrafo { visible: text !== ""; text: raiz.carta.explicacion || "" }
                        Parrafo { visible: text !== ""; text: raiz.carta.claves || ""; color: tema.tenue }
                        Parrafo { visible: !!raiz.carta.tambien; text: "También vale: " + (raiz.carta.tambien || ""); color: tema.tenue; font.pixelSize: 13 }
                    }
                }
            }

            // Al acabar de estudiar
            Column {
                visible: raiz.modo === "estudiar" && raiz.clave === ""
                width: parent.width
                spacing: 12
                topPadding: 30
                Parrafo { horizontalAlignment: Text.AlignHCenter; text: "Por hoy, hecho"; font.pixelSize: 24; font.bold: true }
                Parrafo { horizontalAlignment: Text.AlignHCenter; color: tema.tenue; text: raiz.modo !== "estudiar" || !raiz.s.notas ? "" : raiz.s.hechas + (raiz.s.hechas === 1 ? " respuesta: " : " respuestas: ") + raiz.s.notas[1] + " otra vez, " + raiz.s.notas[2] + " difícil, " + raiz.s.notas[3] + " bien y " + raiz.s.notas[4] + " fácil" }
            }

            // Antes del test
            Column {
                visible: raiz.modo === "test" && raiz.s.fase === "config"
                width: parent.width
                spacing: 14
                Parrafo { text: "¿Cuántas preguntas?" }
                Segmentos {
                    readonly property var valores: [10, 20, 30, 50, 0]
                    width: parent.width
                    opciones: valores.map(v => ({ texto: v === 0 ? "Todas (" + raiz.resumen.total + ")" : "" + v }))
                    actual: { raiz.estados; const v = parseInt(raiz.modelo.ajuste("testCuantas", 0)) || 0; return Math.max(0, valores.indexOf(v)) }
                    onElegida: n => raiz.modelo.ponerAjuste("testCuantas", valores[n])
                }
                Interruptor { text: "Barajar las preguntas"; checked: { raiz.estados; return raiz.modelo.ajuste("testBarajarP", true) } onToggled: raiz.modelo.ponerAjuste("testBarajarP", checked) }
                Interruptor { text: "Barajar las opciones"; checked: { raiz.estados; return raiz.modelo.ajuste("testBarajarO", true) } onToggled: raiz.modelo.ponerAjuste("testBarajarO", checked) }
            }

            // Al acabar el test
            Column {
                visible: raiz.modo === "test" && raiz.s.fase === "fin"
                width: parent.width
                spacing: 10
                topPadding: 16
                Parrafo { horizontalAlignment: Text.AlignHCenter; font.pixelSize: 40; font.bold: true; text: raiz.s.fase === "fin" ? raiz.s.aciertos + " / " + raiz.s.preguntas.length : "" }
                Parrafo { horizontalAlignment: Text.AlignHCenter; color: tema.tenue; text: raiz.s.fase === "fin" ? Math.round(100 * raiz.s.aciertos / raiz.s.preguntas.length) + " % de aciertos" : "" }
                Parrafo { visible: parent.visible && (raiz.s.falladas || []).length > 0; text: "Falladas"; font.bold: true }
                Repeater {
                    model: raiz.modo === "test" && raiz.s.fase === "fin" ? raiz.s.falladas : []
                    Rectangle {
                        required property string modelData
                        readonly property var suya: raiz.modelo.carta(modelData)
                        width: parent.width
                        height: fallada.height + 20
                        radius: 8
                        color: tema.ventana
                        Column {
                            id: fallada
                            x: 12
                            y: 10
                            width: parent.width - 24
                            spacing: 4
                            Parrafo { text: suya.pregunta || "" }
                            Parrafo { text: "✓ " + (suya.correcta || ""); color: tema.positivo; font.pixelSize: 14 }
                        }
                    }
                }
            }
        }
    }

    // ---------- Los botones, siempre abajo ----------

    Item {
        id: abajo
        visible: raiz.modo === "estudiar" || raiz.modo === "test"
        anchors { bottom: parent.bottom; bottomMargin: visible ? 10 : 0; horizontalCenter: parent.horizontalCenter }
        width: centro.width
        height: visible ? Math.max(notas.visible ? notas.height : 0, sueltos.visible ? sueltos.height : 0) + (teclas.visible ? teclas.height + 6 : 0) : 0
        Row {
            id: notas
            visible: raiz.modo === "estudiar" && raiz.clave !== "" && raiz.s.vista
            width: parent.width
            spacing: 6
            Repeater {
                model: [{ t: "Otra vez", c: tema.negativo }, { t: "Difícil", c: tema.neutro }, { t: "Bien", c: tema.positivo }, { t: "Fácil", c: tema.acento }]
                Tinte {
                    required property int index
                    required property var modelData
                    objectName: "nota" + (index + 1)
                    width: (notas.width - 18) / 4
                    text: modelData.t
                    tono: modelData.c
                    debajo: { raiz.estados; return notas.visible ? raiz.modelo.intervalo(raiz.clave, index + 1) : "" }
                    onClicked: raiz.calificar(index + 1)
                }
            }
        }
        Row {
            id: sueltos
            visible: !notas.visible
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            readonly property bool enPregunta: raiz.modo === "test" && raiz.s.fase === "pregunta"
            Boton { visible: !!raiz.carta.pista && !raiz.s.pista && (raiz.modo === "estudiar" || (sueltos.enPregunta && !raiz.s.resp)); anchors.verticalCenter: parent.verticalCenter; text: "Pista"; atajo: "H"; onClicked: { raiz.con({ pista: true }); raiz.enfocar() } }
            Boton { visible: raiz.modo === "estudiar" && raiz.clave !== ""; relleno: true; text: "Ver la respuesta"; implicitWidth: 190; implicitHeight: tema.tactil ? 56 : 40; onClicked: raiz.ver() }
            Boton { visible: raiz.modo === "estudiar" && raiz.clave === ""; relleno: true; text: "Volver al inicio"; onClicked: raiz.irAInicio() }
            Boton { visible: raiz.modo === "test" && raiz.s.fase === "config"; relleno: true; text: "Empezar"; implicitWidth: 150; onClicked: raiz.empezarTest(false) }
            Boton { visible: sueltos.enPregunta && !!raiz.s.resp; relleno: true; implicitWidth: 170; implicitHeight: tema.tactil ? 56 : 40; text: visible && raiz.s.i + 1 < (raiz.s.preguntas || []).length ? "Siguiente" : "Ver el resultado"; onClicked: raiz.siguiente() }
            Boton { visible: raiz.modo === "test" && raiz.s.fase === "fin" && (raiz.s.falladas || []).length > 0; relleno: true; text: "Repetir las falladas"; onClicked: raiz.empezarTest(true) }
            Boton { visible: raiz.modo === "test" && raiz.s.fase === "fin"; text: "Otro test"; onClicked: raiz.prepararTest() }
        }
        Text {
            id: teclas
            visible: !tema.tactil && text !== ""
            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
            font.pixelSize: 12
            color: tema.tenue
            text: raiz.modo === "estudiar" && raiz.clave !== "" ? (raiz.s.vista ? "1 a 4: calificar  ·  Espacio: bien  ·  Z: volver  ·  E: editar" : "Espacio: ver la respuesta" + (raiz.carta.pista ? "  ·  H: pista" : "") + "  ·  E: editar  ·  Esc: salir")
                : sueltos.enPregunta ? (raiz.s.resp ? "Espacio: siguiente" : (raiz.carta.opciones || []).length ? "Números o letras: responder" + (raiz.carta.pista ? "  ·  H: pista" : "") + "  ·  Esc: salir" : "Intro: comprobar  ·  Esc: salir") : ""
        }
    }

    // ---------- Editar ----------

    Column {
        id: lado
        visible: raiz.modo === "editar" && (raiz.ancha || !raiz.s.clave)
        anchors { top: cabeza.bottom; bottom: parent.bottom; left: parent.left; margins: 8 }
        width: raiz.ancha ? Math.min(340, raiz.width * 0.4) : raiz.width - 16
        spacing: 6
        Campo {
            id: buscar
            busca: true
            width: parent.width
            placeholderText: "Buscar en las tarjetas"
            resultados: lista
            onDisplayTextChanged: { raiz.modelo.filtrar(displayText); lista.primera() }
            onSalir: raiz.salirDeEditar()
        }
        Filas {
            id: lista
            objectName: "listaTarjetas"
            width: parent.width
            height: parent.height - buscar.height - 6
            model: raiz.modelo.fichas
            buscador: buscar
            onElegida: (tipo, texto, nota, linea, otra) => {
                raiz.editar(raiz.modelo.claveEn(linea))
                Qt.callLater(() => { const c = filasFicha.itemAt(0); if (c && !tema.tactil) c.empezar() })
            }
        }
    }
    Rectangle { visible: lado.visible && raiz.ancha; anchors { left: lado.right; leftMargin: 8; top: cabeza.bottom; bottom: parent.bottom } width: 1; color: tema.borde }
    Text {
        visible: raiz.modo === "editar" && raiz.ancha && !raiz.s.clave
        anchors { left: lado.right; right: parent.right; verticalCenter: parent.verticalCenter }
        horizontalAlignment: Text.AlignHCenter
        text: "Elige una tarjeta"
        font.pixelSize: 15
        color: tema.tenue
    }
    Flickable {
        id: ficha
        visible: raiz.modo === "editar" && !!raiz.s.clave
        anchors { top: cabeza.bottom; bottom: parent.bottom; right: parent.right; left: lado.visible ? lado.right : parent.left; leftMargin: lado.visible ? 10 : 0 }
        contentHeight: formulario.height + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        function aLaVista(que: Item) {
            const y = que.mapToItem(formulario, 0, 0).y + formulario.y
            if (y < contentY)
                contentY = Math.max(0, y - 26)
            else if (y + Math.min(que.height, height) > contentY + height)
                contentY = Math.min(y - 26, y + que.height - height + 12)
        }
        Column {
            id: formulario
            x: 14
            y: 6
            width: Math.min(ficha.width - 28, 700)
            spacing: 14
            Repeater {
                id: filasFicha
                model: raiz.campos
                Column {
                    id: campo
                    required property int index
                    required property var modelData
                    readonly property bool elegir: modelData.clase === "respuesta" && (raiz.carta.opciones || []).length > 0
                    readonly property Item suyo: corto.active ? corto.item : largo.item
                    function empezar() {
                        if (corto.active) { corto.item.enfocarTodo() }
                        else if (largo.item) { largo.item.editor.forceActiveFocus(); largo.item.editor.selectAll() }
                    }
                    width: parent.width
                    spacing: 4
                    Text { text: campo.modelData.nombre + (campo.elegir ? ": toca la buena" : ""); font.pixelSize: 13; color: tema.tenue }
                    Loader {
                        id: largo
                        active: campo.modelData.clase !== "corto"
                        visible: active && !campo.elegir
                        width: parent.width
                        sourceComponent: CampoLargo {
                            implicitHeight: Math.max(campo.modelData.clase === "opciones" ? 110 : 62, Math.min(editor.implicitHeight + 4, 260))
                            Component.onCompleted: { text = campo.modelData.valor; listo = true }
                            property bool listo: false
                            onTextChanged: if (listo) raiz.escribir(campo.modelData.columna, text)
                            Connections { target: editor; function onActiveFocusChanged() { if (editor.activeFocus) ficha.aLaVista(campo); else raiz.guardarCampo() } }
                        }
                    }
                    Loader {
                        id: corto
                        active: campo.modelData.clase === "corto"
                        visible: active
                        width: parent.width
                        sourceComponent: Campo {
                            Component.onCompleted: text = campo.modelData.valor
                            onTextEdited: raiz.escribir(campo.modelData.columna, text)
                            onActiveFocusChanged: if (activeFocus) ficha.aLaVista(campo); else raiz.guardarCampo()
                            onSalir: raiz.salirDeEditar()
                        }
                    }
                    Repeater {
                        model: campo.elegir ? raiz.carta.opciones : []
                        Opcion1 {
                            required property int index
                            required property string modelData
                            letra: raiz.letras[index] || ""
                            texto: modelData
                            estado: raiz.carta.indice === index ? 1 : 0
                            pulsable: true
                            onPulsada: { raiz.guardarCampo(); raiz.escribir(campo.modelData.columna, modelData); raiz.guardarCampo() }
                        }
                    }
                }
            }
            Row {
                spacing: 8
                Boton { text: "Duplicar"; icono: "doc-duplicar"; onClicked: { raiz.guardarCampo(); raiz.contar(raiz.modelo.duplicar(raiz.s.clave)) } }
                Boton { text: "Borrar"; icono: "edit-delete"; onClicked: raiz.borrar() }
            }
        }
    }

    Loader {
        id: reinicio
        active: false
        sourceComponent: Dialogo {
            parent: raiz.Window.window ? raiz.Window.window.contentItem : raiz
            titulo: "Empezar de cero"
            mensaje: "Se olvida cómo va cada tarjeta de «" + raiz.titulo + "». Las tarjetas no cambian."
            principal: botonSi
            botones: [
                Boton { id: botonSi; relleno: true; text: "Empezar de cero"; onClicked: { raiz.modelo.reiniciar(); reinicio.item.close(); raiz.enfocar() } },
                Boton { text: "Cancelar"; onClicked: reinicio.item.close() }
            ]
        }
    }
}
