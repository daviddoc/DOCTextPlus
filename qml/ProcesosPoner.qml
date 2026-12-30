import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T

// Los cuadros de organizar los procesos: añadir, cambiar y quitar centros, actividades, ponentes y pasos, y reiniciar el año.
Item {
    id: poner
    property var raiz // Procesos
    property var orden // ProcesosOrden
    readonly property var modelo: raiz.modelo
    readonly property bool act: modelo.hoja === "act"

    function abrir(cual: Component, datos: var) {
        cuadro.sourceComponent = null
        cuadro.sourceComponent = cual
        Object.assign(cuadro.item, datos)
        cuadro.item.open()
    }
    // Va en su sitio, o detrás de la fila «tras» de «columnasOrden» si se elige.
    function entidad(tras: int) { abrir(cEntidad, { tras: modelo.columnasOrden()[tras] && modelo.columnasOrden()[tras].clase === "entidad" ? tras : -1 }) }
    function entidadDetras(tras: int) { entidad(tras); cuadro.item.detras = true }
    function ponente(col: int, de: string) { abrir(cPonente, { col: col, de: de }) }
    function nombre(d: var) { abrir(cNombre, { d: d }) }
    function fila(d: var) { if (d) abrir(cFila, { d: d }) }
    function cambiarFila(d: var) { abrir(cCambiarFila, { d: d }) }
    function reiniciar() { abrir(cReiniciar, {}) }
    function quitarColumna(col: int, nombre: string) {
        const d = modelo.columnasOrden().find(x => x.col === col)
        if (d && d.clase === "hueco")
            contar(modelo.quitarColumna(col))
        else
            abrir(cQuitar, { titulo: "Quitar " + nombre, pierde: modelo.loQueSePierde(col, -1), cosa: "Se borra su columna de la tabla" + (d && d.ponentes.length > 1 ? ", con las de sus ponentes" : ""), hacer: () => modelo.quitarColumna(col) })
    }
    function quitarFila(d: var) {
        const paso = d.clase === "paso"
        abrir(cQuitar, { titulo: "Quitar «" + (d.nombre || d.codigo) + "»", pierde: paso ? modelo.loQueSePierde(-1, d.fila) : "", cosa: paso ? "Se borra el paso en todas las columnas" : "Se borra solo el título: sus pasos se quedan, y pasan al apartado de encima", hacer: () => modelo.quitarFila(d.fila) })
    }
    function quitarPonente(d: var) { abrir(cQuitarPonente, { d: d }) }
    function contar(r: var): bool { return orden.opened ? orden.contar(r) : raiz.contar(r) }

    readonly property bool abierto: cuadro.item !== null && cuadro.item.visible
    Loader { id: cuadro }
    component Cuadro: Dialogo {
        parent: T.Overlay.overlay
        anchura: 460
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: { if (poner.orden.opened) poner.orden.volver(); else if (!tema.tactil) poner.raiz.enfocar(); Qt.callLater(() => { if (!visible) cuadro.sourceComponent = null }) }
        // Hace el cambio; si no se puede, se queda y dice por qué.
        function intentar(r: var): bool {
            problema = r.ok ? "" : r.mensaje
            if (r.ok) {
                poner.contar(r)
                close()
            }
            return r.ok
        }
    }
    component Rotulo: Text { width: parent ? parent.width : 0; font.pixelSize: 13; color: tema.tenue; wrapMode: Text.Wrap }
    component Elegir: ListaBuscada { // etiquetas o personas para elegir
        id: elegir
        width: parent ? parent.width : 0
        height: Math.min(contentHeight, tema.tactil ? 220 : 180)
        delegate: Rectangle {
            required property int index
            required property string modelData
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData
            Accessible.onPressAction: elegir.elegidaFila(index, false)
            width: ListView.view.width
            height: tema.tactil ? 42 : 30
            radius: 5
            color: elegir.senalada === index ? tema.pulsado : elRaton.containsMouse ? tema.sobre : "transparent"
            Text { anchors { fill: parent; leftMargin: 10; rightMargin: 10 } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData; font.pixelSize: 14; color: tema.texto }
            MouseArea { id: elRaton; anchors.fill: parent; hoverEnabled: true; onClicked: elegir.elegidaFila(index, false) }
        }
    }

    Component { // un centro o una actividad
        id: cEntidad
        Cuadro {
            id: d1
            property int tras: -1
            property bool detras: false
            readonly property var cols: poner.modelo.columnasOrden()
            readonly property string leida: poner.modelo.leida(marca())
            property var valores: []
            function marca(): string { // escrita a mano, el centro y el título van en mayúsculas, como en la tabla
                const t = etiqueta.displayText.trim()
                if (t === "" || (libres.model || []).includes(t))
                    return t
                return "#-" + t.replace(/^#?-?/, "").split("·").map((x, i) => i === 1 ? x : x.toUpperCase()).join("·")
            }
            titulo: poner.act ? "Añadir una actividad" : "Añadir un centro"
            principal: botonAnadir
            onOpened: etiqueta.forceActiveFocus()
            function hacer() {
                Qt.inputMethod.commit()
                const r = poner.modelo.anadirEntidad(marca(), valores, detras && cols[tras + 1] ? cols[tras + 1].col : -1)
                if (intentar(r) && r.col >= 0)
                    poner.raiz.mostrarColumna(r.col)
            }
            Rotulo { text: poner.act ? "Su etiqueta: #-CENTRO·tipo·TÍTULO. Las de la lista aún no están en la tabla." : "Su etiqueta. Las de la lista aún no están en la tabla." }
            Campo { id: etiqueta; objectName: "etiquetaNueva"; width: parent.width; busca: true; conIntro: false; resultados: libres; placeholderText: poner.act ? "Buscar, o escribir #-ROBLE·cur·RADIO" : "Buscar, o escribir #-ROBLE"; onAccepted: if (d1.leida !== "") d1.hacer(); else libres.elegirMarcada(false); onSalir: d1.close() }
            Elegir { id: libres; buscador: etiqueta; model: poner.modelo.etiquetasLibres(etiqueta.displayText); onElegidaFila: i => { etiqueta.text = model[i]; etiqueta.forceActiveFocus() } onModelChanged: primera() }
            Text { visible: text !== ""; width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: d1.leida; font.pixelSize: 15; font.weight: Font.DemiBold; color: tema.positivo }
            Repeater {
                model: poner.modelo.otrosDatos()
                Campo { required property int index; required property string modelData; width: parent.width; placeholderText: modelData + " (se puede dejar para luego)"; onDisplayTextChanged: { const v = d1.valores.slice(); while (v.length <= index) v.push(""); v[index] = displayText.trim(); d1.valores = v } onAccepted: d1.hacer() }
            }
            Segmentos {
                visible: d1.tras >= 0
                width: parent.width
                opciones: [{ texto: "En su sitio" }, { texto: "Detrás de " + (d1.cols[d1.tras] ? d1.cols[d1.tras].nombre : "") }]
                actual: d1.detras ? 1 : 0
                onElegida: n => d1.detras = n === 1
            }
            botones: [
                Boton { id: botonAnadir; text: "Añadir"; relleno: true; implicitWidth: 100; enabled: d1.leida !== ""; onClicked: d1.hacer() },
                Boton { text: "Cancelar"; onClicked: d1.close() }
            ]
        }
    }
    Component {
        id: cPonente
        Cuadro {
            id: d2
            property int col: -1
            property string de: ""
            titulo: "Añadir un ponente"
            mensaje: de
            onOpened: quien.forceActiveFocus()
            function hacer(p: string) { Qt.inputMethod.commit(); intentar(poner.modelo.anadirPonente(col, p)) }
            Campo { id: quien; objectName: "ponenteNuevo"; width: parent.width; busca: true; conIntro: false; resultados: personas; placeholderText: "Buscar una persona, o escribir su nombre"; onAccepted: if (personas.count > 0) personas.elegirMarcada(false); else if (displayText.trim() !== "") d2.hacer(displayText); onSalir: d2.close() }
            Elegir { id: personas; buscador: quien; model: d2.col < 0 ? [] : poner.modelo.personasLibres(d2.col, quien.displayText); onElegidaFila: i => d2.hacer(model[i]); onModelChanged: primera() }
            Rotulo { text: "En la tabla caben 8 letras del nombre y 8 del apellido." }
            botones: [
                Boton { text: "Añadir lo escrito"; visible: quien.displayText.trim() !== ""; onClicked: d2.hacer(quien.displayText) },
                Boton { text: "Sin nombre todavía"; onClicked: d2.hacer("") },
                Boton { text: "Cancelar"; onClicked: d2.close() }
            ]
        }
    }
    Component {
        id: cNombre
        Cuadro {
            id: d3
            property var d: ({ cabecera: "" })
            titulo: "Cambiar el nombre"
            mensaje: poner.act ? "El centro de " + (d.nombre || "") + ". El tipo y el título están en la tabla." : ""
            principal: guardar3
            onOpened: { campo3.text = d.cabecera; campo3.enfocarTodo() }
            function hacer() { Qt.inputMethod.commit(); intentar(poner.modelo.renombrar(d.col, campo3.text)) }
            Campo { id: campo3; objectName: "nombreColumna"; width: parent.width; inputMethodHints: Qt.ImhPreferUppercase; onAccepted: d3.hacer(); onSalir: d3.close() }
            Rotulo { text: "Las tareas y las notas con la etiqueta de antes no cambian solas: hazlo desde el panel de etiquetas." }
            botones: [
                Boton { id: guardar3; text: "Guardar"; relleno: true; implicitWidth: 100; enabled: campo3.displayText.trim() !== ""; onClicked: d3.hacer() },
                Boton { text: "Cancelar"; onClicked: d3.close() }
            ]
        }
    }
    Component { // un paso, un subproceso o un proceso, debajo de otro
        id: cFila
        Cuadro {
            id: d4
            property var d: ({ nombre: "", codigo: "" })
            property int clase: 0 // paso, subproceso o proceso
            property int tipo: 0  // casilla, texto, importe, horas o desplazamiento
            property bool dep: false
            readonly property var delante: [dep ? "'" : "", "=", "€_"][tipo] || ""
            readonly property int caben: 8 - delante.length
            readonly property string pensado: nombre4.displayText.normalize("NFD").replace(/[\u0300-\u036f]/g, "").toUpperCase().replace(/[^A-ZÑ0-9]+/g, "_").replace(/^_+/, "").slice(0, caben).replace(/_+$/, "")
            readonly property string codigo: tipo === 3 ? "8h 60€" : tipo === 4 ? "DESP▒▒▒▒" : delante + (codigo4.displayText.trim() || pensado)
            titulo: "Añadir debajo de «" + (d.nombre || d.codigo) + "»"
            principal: guardar4
            onOpened: nombre4.forceActiveFocus()
            function hacer() {
                Qt.inputMethod.commit()
                const r = poner.modelo.anadirFila(d.fila, ["paso", "sub", "proceso"][clase], codigo, nombre4.text)
                if (intentar(r))
                    Qt.callLater(poner.orden.irAFila, r.fila)
            }
            Segmentos { width: parent.width; opciones: [{ texto: "Paso" }, { texto: "Subproceso" }, { texto: "Proceso" }]; actual: d4.clase; onElegida: n => d4.clase = n }
            Campo { id: nombre4; objectName: "nombrePaso"; width: parent.width; placeholderText: d4.clase === 0 ? "Qué hay que hacer" : "Nombre"; onAccepted: d4.hacer(); onSalir: d4.close() }
            Rotulo { visible: d4.clase === 0; text: "Qué se marca en él" }
            Segmentos { visible: d4.clase === 0; width: parent.width; opciones: [{ texto: "Casilla" }, { texto: "Texto" }, { texto: "Importe" }].concat(poner.act ? [{ texto: "Horas" }, { texto: "Viaje" }] : []); actual: d4.tipo; onElegida: n => d4.tipo = n }
            Interruptor { visible: d4.clase === 0 && d4.tipo === 0; height: visible ? implicitHeight : 0; text: "Depende de otros"; checked: d4.dep; onToggled: d4.dep = checked }
            Campo { id: codigo4; objectName: "codigoPaso"; visible: d4.clase === 0 && d4.tipo < 3; width: parent.width; maximumLength: d4.caben; placeholderText: "Código, hasta " + d4.caben + " letras" + (d4.pensado !== "" ? ": " + d4.pensado : ""); onAccepted: d4.hacer(); onSalir: d4.close() }
            Rotulo { visible: d4.clase === 0; text: "En la tabla: " + d4.codigo + (d4.tipo === 1 ? ". El «=» señala que lleva un texto." : "") }
            botones: [
                Boton { id: guardar4; text: "Añadir"; relleno: true; implicitWidth: 100; enabled: d4.clase === 1 || nombre4.displayText.trim() !== ""; onClicked: d4.hacer() },
                Boton { text: "Cancelar"; onClicked: d4.close() }
            ]
        }
    }
    Component {
        id: cCambiarFila
        Cuadro {
            id: d5
            property var d: ({ nombre: "", codigo: "", clase: "" })
            readonly property bool paso: d.clase === "paso"
            titulo: paso ? "Cambiar el paso" : "Cambiar el nombre"
            principal: guardar5
            onOpened: { nombre5.text = d.nombre; codigo5.text = d.codigo; nombre5.enfocarTodo() }
            function hacer() { Qt.inputMethod.commit(); intentar(poner.modelo.cambiarFila(d.fila, codigo5.text, nombre5.text)) }
            Campo { id: nombre5; objectName: "nombreFila"; width: parent.width; placeholderText: d5.paso ? "Qué hay que hacer" : "Nombre"; onAccepted: d5.hacer(); onSalir: d5.close() }
            Campo { id: codigo5; visible: d5.paso; width: parent.width; maximumLength: 8; placeholderText: "Código"; onAccepted: d5.hacer(); onSalir: d5.close() }
            Rotulo { visible: d5.paso; text: "El código se cambia también en las casillas vacías. Con ' delante, depende de otros; con =, lleva un texto." }
            botones: [
                Boton { id: guardar5; text: "Guardar"; relleno: true; implicitWidth: 100; onClicked: d5.hacer() },
                Boton { text: "Cancelar"; onClicked: d5.close() }
            ]
        }
    }
    Component {
        id: cQuitar
        Cuadro {
            id: d6
            property string pierde: ""
            property string cosa: ""
            property var hacer: () => ({ ok: true, mensaje: "" })
            mensaje: cosa + (pierde !== "" ? ": " + pierde + "." : ".") + " Se puede deshacer."
            principal: si6
            onOpened: si6.forceActiveFocus()
            botones: [
                Boton { id: si6; text: "Quitar"; relleno: true; implicitWidth: 100; onClicked: d6.intentar(d6.hacer()) },
                Boton { text: "Cancelar"; onClicked: d6.close() }
            ]
        }
    }
    Component {
        id: cQuitarPonente
        Cuadro {
            id: d7
            property var d: ({ ponentes: [], nombre: "" })
            titulo: "Quitar un ponente"
            mensaje: d.nombre + ". Se borra su columna, y se puede deshacer."
            Repeater {
                model: d7.d.ponentes.filter(p => p.extra)
                Boton { required property var modelData; width: parent.width; text: modelData.nombre + (perdidas !== "" ? " · " + perdidas : ""); readonly property string perdidas: poner.modelo.loQueSePierde(modelData.col, -1); icono: "edit-delete"; onClicked: d7.intentar(poner.modelo.quitarColumna(modelData.col)) }
            }
            Rotulo { text: "El primero no se quita: se pone «no aplica» en sus casillas." }
            botones: Boton { text: "Cancelar"; onClicked: d7.close() }
        }
    }
    Component {
        id: cReiniciar
        Cuadro {
            id: d8
            readonly property var grupos: poner.modelo.grupos()
            property var elegidos: ({})
            readonly property int cuantas: grupos.reduce((n, g, i) => n + (elegidos[i] ? g.hechas : 0), 0)
            function alternar(i: int) { const e = Object.assign({}, elegidos); if (e[i]) delete e[i]; else e[i] = true; elegidos = e }
            anchura: 560
            titulo: "Reiniciar el año: " + (poner.act ? "actividades" : "centros")
            mensaje: "Elige qué vuelve a estar vacío, en todas las columnas. Lo que no aplica, los textos y los importes se quedan."
            onOpened: forceActiveFocus()
            Flickable {
                width: parent.width
                height: Math.min(contentHeight, d8.parent ? d8.parent.height * 0.5 : 300)
                contentHeight: losGrupos.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Column {
                    id: losGrupos
                    width: parent.width - 10
                    Repeater {
                        model: d8.grupos
                        AbstractButton {
                            id: uno
                            required property int index
                            required property var modelData
                            readonly property bool puesto: !!d8.elegidos[index]
                            width: losGrupos.width
                            height: 50
                            enabled: modelData.hechas > 0
                            opacity: enabled ? 1 : 0.45
                            background: Rectangle { radius: 8; color: uno.hovered ? tema.sobre : "transparent" }
                            contentItem: Item {
                                Rectangle {
                                    id: caja
                                    x: 6; width: 20; height: 20; radius: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: uno.puesto ? tema.acento : "transparent"
                                    border.width: uno.puesto ? 0 : 1.5
                                    border.color: tema.tenue
                                    Text { anchors.centerIn: parent; visible: uno.puesto; text: "✓"; font.pixelSize: 14; font.bold: true; color: tema.sobreAcento }
                                }
                                Column {
                                    anchors { left: caja.right; leftMargin: 12; right: n.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                                    Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: uno.modelData.nombre; font.pixelSize: 15; color: tema.texto }
                                    Text { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: uno.modelData.detalle; font.pixelSize: 12; color: tema.tenue }
                                }
                                Text { id: n; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: uno.modelData.hechas === 0 ? "nada hecho" : uno.modelData.hechas === 1 ? "1 hecha" : uno.modelData.hechas + " hechas"; font.pixelSize: 13; color: tema.tenue }
                            }
                            onClicked: d8.alternar(index)
                        }
                    }
                }
            }
            botones: [
                Boton { text: d8.cuantas === 0 ? "Vaciar" : d8.cuantas === 1 ? "Vaciar 1 casilla" : "Vaciar " + d8.cuantas + " casillas"; relleno: true; enabled: d8.cuantas > 0; onClicked: d8.intentar(poner.modelo.vaciar([].concat(...d8.grupos.filter((g, i) => d8.elegidos[i]).map(g => g.filas)))) },
                Boton { text: "Elegir todo"; onClicked: { const e = {}; d8.grupos.forEach((g, i) => { if (g.hechas > 0) e[i] = true }); d8.elegidos = e } },
                Boton { text: "Cancelar"; onClicked: d8.close() }
            ]
        }
    }
}
