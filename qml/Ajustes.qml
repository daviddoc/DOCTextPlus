import QtQuick
import QtQuick.Controls.Basic

// Todos los ajustes, por apartados y con buscador. La lista es la misma que sale en la paleta.
Dialogo {
    id: dlg
    property var lista: []   // ver «losAjustes» en Main.qml
    property var boveda
    property var filas: []
    property int cambios: 0  // hay valores que no avisan cuando cambian
    anchura: 640
    y: parent ? Math.max(8, (parent.height - height) / 4) : 8
    titulo: "Ajustes"

    function llano(t: string): string { return t.normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase() }
    function pedir(texto: string) { open(); campo.text = texto; filtrar() }
    function filtrar() {
        const q = campo.displayText.trim(), r = []
        let grupo = ""
        for (const a of lista) {
            if (a.cuando && !a.cuando())
                continue
            // En la explicación, solo la palabra tal cual: con letras sueltas saldría casi todo.
            if (q !== "" && boveda.puntos(q, a.nombre) < 0 && !llano(a.grupo + " " + (a.nota || "")).includes(llano(q)))
                continue
            if (a.grupo !== grupo)
                r.push({ titulo: grupo = a.grupo })
            r.push(a)
        }
        filas = r
        vista.primera()
    }
    function valor(a: var): var { cambios; return a.valor ? a.valor() : undefined }
    function poner(a: var, v: var) { if (v !== a.valor()) a.poner(v); ++cambios }
    // Intro o clic en la fila; con las flechas de lado, al anterior o al siguiente.
    function usar(a: var, paso: int) {
        if (a.abrir) {
            if (paso === 0) {
                close()
                Qt.callLater(a.abrir)
            }
        } else if (a.opciones) {
            const n = a.opciones.length
            poner(a, (valor(a) + (paso || 1) + n) % n)
        } else if (a.colores) {
            const n = a.colores.length, i = a.colores.indexOf(valor(a))
            poner(a, a.colores[(i + (paso || 1) + n) % n])
        } else if (a.max !== undefined) {
            if (paso !== 0)
                poner(a, Math.max(a.min, Math.min(a.max, valor(a) + paso * (a.salto || 1))))
        } else {
            poner(a, paso === 0 ? !valor(a) : paso > 0)
        }
    }
    onAboutToShow: { campo.clear(); filtrar() }
    onOpened: if (!tema.tactil) campo.forceActiveFocus()

    Campo {
        id: campo
        objectName: "buscarAjuste"
        busca: true
        conIntro: displayText !== ""
        width: parent.width
        placeholderText: "Buscar un ajuste"
        resultados: vista
        onDisplayTextChanged: dlg.filtrar()
        onSalir: dlg.close()
    }
    ListaBuscada {
        id: vista
        objectName: "ajustes"
        buscador: campo
        width: parent.width
        height: Math.min(contentHeight, Math.max(160, (dlg.parent ? dlg.parent.height : 600) - (tema.tactil ? 210 : 230)))
        model: dlg.filas
        cacheBuffer: 2000 // son pocos: así la barra no salta
        elegible: i => dlg.filas[i] !== undefined && dlg.filas[i].titulo === undefined
        onElegidaFila: i => dlg.usar(dlg.filas[i], 0)
        Keys.onLeftPressed: if (elegible(marcada)) dlg.usar(dlg.filas[marcada], -1)
        Keys.onRightPressed: if (elegible(marcada)) dlg.usar(dlg.filas[marcada], 1)
        delegate: Item {
            id: fila
            required property int index
            required property var modelData
            readonly property bool cabeza: modelData.titulo !== undefined
            readonly property bool sino: !cabeza && !modelData.abrir && !modelData.opciones && !modelData.colores && modelData.max === undefined
            readonly property var ahora: cabeza ? undefined : dlg.valor(modelData)
            readonly property bool debajo: !!modelData.opciones && (width < 560 || modelData.opciones.length > 3) // las opciones, en su propio renglón
            width: ListView.view.width - 8
            height: cabeza ? (index === 0 ? 40 : 58) : textos.height + (debajo ? opciones.height + 8 : 0) + (modelData.colores ? 44 : 0) + (tema.tactil ? 24 : 16)
            Accessible.role: cabeza ? Accessible.Heading : sino ? Accessible.CheckBox : Accessible.Button
            Accessible.name: cabeza ? modelData.titulo : modelData.nombre + (modelData.opciones ? ", " + modelData.opciones[ahora] : "")
            Accessible.checked: sino && ahora === true
            Accessible.onPressAction: if (!cabeza) dlg.usar(modelData, 0)

            Text { // el apartado
                visible: fila.cabeza
                anchors { left: parent.left; leftMargin: 4; bottom: raya.top; bottomMargin: 6 }
                text: fila.modelData.titulo || ""
                font.pixelSize: 18
                font.bold: true
                color: tema.acento
            }
            Rectangle { id: raya; visible: fila.cabeza; anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 4 } height: 2; radius: 1; color: tema.acento; opacity: 0.45 }

            Rectangle {
                visible: !fila.cabeza
                anchors.fill: parent
                radius: 6
                color: vista.senalada === fila.index ? (vista.activeFocus ? tema.pulsado : tema.marcado) : raton.containsMouse ? tema.sobre : "transparent"
            }
            MouseArea { id: raton; anchors.fill: parent; enabled: !fila.cabeza; hoverEnabled: !tema.tactil; onClicked: { vista.marcada = fila.index; if (fila.sino || fila.modelData.abrir) dlg.usar(fila.modelData, 0) } }
            Column {
                id: textos
                visible: !fila.cabeza
                x: 10
                y: tema.tactil ? 12 : 8
                width: parent.width - 20 - (fila.debajo ? 0 : lado.width + 14)
                spacing: 2
                Text { width: parent.width; text: fila.modelData.nombre || ""; wrapMode: Text.Wrap; font.pixelSize: 15; color: tema.texto }
                Text { width: parent.width; visible: text !== ""; text: fila.modelData.nota || ""; wrapMode: Text.Wrap; font.pixelSize: 13; color: tema.tenue }
            }
            Item { // a la derecha, cómo está
                id: lado
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                width: fila.sino ? 44 : numero.visible ? numero.width : !!fila.modelData.opciones && !fila.debajo ? 290 : fila.modelData.abrir ? 16 : 0
                height: 32
                Rectangle {
                    visible: fila.sino
                    anchors.verticalCenter: parent.verticalCenter
                    width: 44; height: 24; radius: 12
                    color: fila.ahora ? tema.acento : tema.borde
                    Rectangle { x: fila.ahora ? 22 : 2; y: 2; width: 20; height: 20; radius: 10; color: "white" }
                }
                Icono { visible: !!fila.modelData.abrir; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; nombre: "go-next"; color: tema.tenue }
                Row {
                    id: numero
                    visible: fila.modelData.max !== undefined
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Boton { visible: fila.ahora !== fila.modelData.normal; text: "Normal"; onClicked: dlg.poner(fila.modelData, fila.modelData.normal) }
                    Boton { text: "−"; enabled: fila.ahora > fila.modelData.min; onClicked: dlg.usar(fila.modelData, -1) }
                    Text { anchors.verticalCenter: parent.verticalCenter; width: 26; horizontalAlignment: Text.AlignHCenter; text: numero.visible ? fila.ahora : ""; font.pixelSize: 15; font.bold: true; color: tema.texto }
                    Boton { text: "+"; enabled: fila.ahora < fila.modelData.max; onClicked: dlg.usar(fila.modelData, 1) }
                }
            }
            Row { // colores: el del texto, unos cuantos y uno propio
                visible: !!fila.modelData.colores
                x: 10
                y: textos.y + textos.height + 8
                spacing: 8
                Repeater {
                    model: fila.modelData.colores || []
                    Rectangle {
                        required property string modelData
                        width: 32; height: 32; radius: 16
                        color: modelData === "" ? tema.texto : modelData
                        border.width: fila.ahora === modelData ? 3 : 1
                        border.color: fila.ahora === modelData ? tema.acento : tema.borde
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData === "" ? "El del texto" : "Color " + modelData
                        MouseArea { anchors.fill: parent; onClicked: { vista.marcada = fila.index; dlg.poner(fila.modelData, parent.modelData) } }
                    }
                }
                Campo {
                    width: 110
                    height: 32
                    placeholderText: "#rrggbb"
                    text: fila.modelData.colores && !fila.modelData.colores.includes(fila.ahora) ? fila.ahora : ""
                    onTextEdited: if (/^#[0-9a-f]{6}$/i.test(text)) dlg.poner(fila.modelData, text.toLowerCase())
                }
            }
            Segmentos {
                id: opciones
                visible: !!fila.modelData.opciones
                x: fila.debajo ? 10 : parent.width - width - 10
                y: fila.debajo ? textos.y + textos.height + 8 : (parent.height - height) / 2
                width: fila.debajo ? parent.width - 20 : 290
                opciones: (fila.modelData.opciones || []).map(t => ({ texto: t }))
                actual: visible ? fila.ahora : -1
                onElegida: n => { vista.marcada = fila.index; dlg.poner(fila.modelData, n) }
            }
        }
    }
    Text { visible: dlg.filas.length === 0; text: "No hay ningún ajuste así."; font.pixelSize: 14; color: tema.tenue }
    botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlg.close() }
}
