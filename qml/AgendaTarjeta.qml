import QtQuick
import QtQuick.Controls.Basic

// Una tarea o un evento. Tocarla la abre; tocar su hora o su dibujo la cambia de clase; se arrastra
// con el ratón, o con el dedo tras mantenerla pulsada. En la lista, el dedo también la desliza.
Item {
    id: fila
    property var raiz // Agenda
    property var f: null
    property bool compacta: false // en una columna
    readonly property string clase: f ? f.clase : "tarea"
    readonly property color tinte: raiz.colores[clase] || tema.acento
    readonly property bool senalada: !!f && raiz.marcada === f.ln && (raiz.acompana || (raiz.conTeclas && !tema.tactil))
    readonly property bool elegida: !!f && !!raiz.elegidas[f.ln]
    readonly property bool llevada: !!f && raiz.llevada !== null && raiz.llevada.ln === f.ln
    readonly property bool sinCabeza: compacta && !!f && f.hora === "" && f.proyecto === "" // el dibujo, junto al texto
    readonly property real alto: lleno.item ? lleno.item.alto : 0
    property real corrida: 0
    Accessible.role: Accessible.ListItem
    Accessible.name: !f ? "" : [{ tarea: "Tarea", evento: "Evento", difusion: "Difusión", espera: "En espera" }[clase] || "", f.plano, f.hora, f.fecha, f.proyecto, f.personas].filter(x => x).join(", ")
    Accessible.onPressAction: if (f) raiz.editar(f.ln)
    implicitHeight: (compacta ? alto + 14 : Math.max(tema.tactil ? 58 : 46, alto + 16)) + (compacta ? 6 : 4)
    opacity: llevada ? 0.35 : 1

    function limpio(s: string): string { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;") }
    function datos(conProyecto: bool): string {
        const p = []
        if (!f)
            return ""
        if (f.fecha !== "")
            p.push(f.tarde ? "<font color=\"" + tema.negativo + "\">" + limpio(f.fecha) + "</font>" : limpio(f.fecha))
        if (conProyecto && f.proyecto !== "")
            p.push("<font color=\"" + raiz.colores.proyecto + "\">" + limpio(f.proyecto) + "</font>")
        if (f.personas !== "")
            p.push(limpio(f.personas))
        if (f.subtareas !== "")
            p.push(f.subtareas + (compacta ? "" : f.subtareas === "0/1" || f.subtareas === "1/1" ? "\u00a0subtarea" : "\u00a0subtareas"))
        return p.join(" · ")
    }

    Rectangle { // lo que pasará al soltar
        anchors { fill: tarjeta }
        visible: fila.corrida !== 0
        radius: 10
        readonly property bool derecha: fila.corrida > 0
        color: derecha ? fila.raiz.colores[fila.clase === "evento" ? "tarea" : "evento"] : tema.negativo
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
        height: parent.height - (fila.compacta ? 6 : 4)
        radius: 10
        transform: Translate { x: fila.corrida }
        color: raton.containsMouse && !fila.senalada ? Qt.tint(base, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, 0.12)) : base
        readonly property color base: fila.elegida ? tema.marcado : fila.clase === "evento" ? fila.raiz.fondoEvento : fila.raiz.fondoFila
        border.width: fila.senalada || fila.elegida ? 2 : 0
        border.color: tema.acento
        Item { // la franja de color
            width: 5
            height: parent.height
            clip: true
            Rectangle { width: 20; height: parent.height; radius: 10; color: fila.tinte }
        }
        MouseArea {
            id: raton
            property point donde
            property bool cogida: false
            anchors.fill: parent
            hoverEnabled: !tema.tactil
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: !tema.tactil || fila.raiz.llevada !== null
            onPressed: e => { donde = Qt.point(e.x, e.y); cogida = false }
            onPositionChanged: e => {
                if (pressedButtons & Qt.LeftButton && !cogida && !tema.tactil && Math.abs(e.x - donde.x) + Math.abs(e.y - donde.y) > 9) {
                    cogida = true
                    fila.raiz.coger(fila.f)
                }
            }
            onPressAndHold: e => {
                if (tema.tactil && !cogida && fila.corrida === 0) {
                    cogida = true
                    fila.raiz.coger(fila.f)
                }
            }
            onClicked: e => {
                if (cogida)
                    return
                fila.raiz.enfocar()
                if (e.button === Qt.RightButton)
                    fila.raiz.abrirMenu(fila.f)
                else if ((e.modifiers & Qt.ControlModifier) || fila.raiz.cuantas > 0)
                    fila.raiz.alternar(fila.f.ln)
                else
                    fila.raiz.editar(fila.f.ln)
            }
        }
        Item { // la hora o el dibujo: tocarlo cambia entre tarea y evento
            id: canal
            objectName: "canal"
            x: 5
            width: fila.compacta ? cabeza.width + 14 : tema.tactil ? 58 : 52
            height: fila.compacta ? cabeza.height + (fila.sinCabeza ? 14 : 12) : parent.height
            Rectangle { anchors { fill: parent; margins: 3 } radius: 8; color: tema.pulsado; opacity: 0.7; visible: cambia.containsMouse || cambia.pressed }
            Loader { anchors.centerIn: parent; active: !fila.compacta; sourceComponent: horaODibujo }
            Item { // en una columna: en su primera línea
                id: cabeza
                visible: fila.compacta
                x: 7; y: 7
                height: 16
                width: horas.visible ? horas.width : 16
                Text { id: horas; visible: text !== ""; anchors.verticalCenter: parent.verticalCenter; text: fila.f && fila.f.hora !== "" ? fila.f.hora + (fila.f.horaFin !== "" ? "–" + fila.f.horaFin : "") : ""; font.pixelSize: 12; font.weight: Font.DemiBold; color: fila.tinte }
                Icono { visible: !horas.visible; width: 16; height: 16; nombre: fila.raiz.iconos[fila.clase] || ""; color: fila.tinte }
            }
            MouseArea {
                id: cambia
                anchors.fill: parent
                hoverEnabled: !tema.tactil
                acceptedButtons: Qt.LeftButton
                preventStealing: raton.preventStealing
                property point donde
                property bool cogida: false
                onPressed: e => { donde = Qt.point(e.x, e.y); cogida = false }
                onPositionChanged: e => {
                    if (pressed && !cogida && !tema.tactil && Math.abs(e.x - donde.x) + Math.abs(e.y - donde.y) > 9) {
                        cogida = true
                        fila.raiz.coger(fila.f)
                    }
                }
                onPressAndHold: if (tema.tactil && !cogida && fila.corrida === 0) { cogida = true; fila.raiz.coger(fila.f) }
                onClicked: if (!cogida) { fila.raiz.enfocar(); fila.raiz.convertir(fila.f.ln) }
                ToolTip.visible: containsMouse && !tema.tactil && fila.raiz.llevada === null
                ToolTip.delay: 700
                ToolTip.text: (fila.clase === "evento" ? "Pasar a tarea" : "Pasar a evento") + "  E"
            }
        }
        Loader { id: lleno; anchors.fill: parent; sourceComponent: fila.compacta ? deColumna : deLista }
    }
    DragHandler { // con el dedo: a la derecha la convierte, a la izquierda la borra
        target: null
        enabled: !fila.compacta && fila.raiz.llevada === null
        acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
        yAxis.enabled: false
        xAxis.enabled: true
        dragThreshold: 14
        onActiveTranslationChanged: if (active) fila.corrida = activeTranslation.x
        onActiveChanged: {
            if (active)
                return
            const x = fila.corrida, ln = fila.f ? fila.f.ln : -1
            vuelve.start()
            if (ln < 0 || fila.raiz.llevada !== null)
                return
            if (x > 90)
                Qt.callLater(fila.raiz.convertir, ln)
            else if (x < -90)
                Qt.callLater(fila.raiz.borrar, ln)
        }
        onCanceled: vuelve.start()
    }
    NumberAnimation { id: vuelve; target: fila; property: "corrida"; to: 0; duration: 150; easing.type: Easing.OutQuad }
    Component {
        id: deColumna
        Item {
            readonly property real alto: estrecho.height
            Text { // en una columna, de quién es
                visible: fila.compacta
                anchors { left: parent.left; leftMargin: canal.x + canal.width; right: parent.right; rightMargin: 8 }
                y: 7
                height: 16
                verticalAlignment: Text.AlignVCenter
                text: fila.f ? fila.f.proyecto : ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: fila.raiz.colores.proyecto
            }
            Column {
                id: estrecho
                visible: fila.compacta
                anchors { left: parent.left; leftMargin: 12; right: parent.right; rightMargin: 8 }
                y: 7
                spacing: 2
                Item { visible: !fila.sinCabeza; width: 1; height: 17 }
                Text {
                    width: parent.width
                    leftPadding: fila.sinCabeza ? 23 : 0
                    text: fila.compacta && fila.f ? fila.f.texto : ""
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    font.pixelSize: tema.tactil ? 15 : 13
                    color: tema.texto
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: fila.compacta ? fila.datos(false) : ""
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: tema.tenue
                }
            }
        }
    }
    Component {
        id: deLista
        Item {
            readonly property real alto: cuerpo.height
            Column {
                id: cuerpo
                visible: !fila.compacta
                anchors { left: parent.left; leftMargin: canal.x + canal.width + 4; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                spacing: 1
                Text {
                    width: parent.width
                    text: !fila.compacta && fila.f ? fila.f.texto : ""
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    font.pixelSize: fila.raiz.fuente
                    color: tema.texto
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: fila.compacta ? "" : fila.datos(true)
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: fila.raiz.menor
                    color: tema.tenue
                }
            }
        }
    }
    Component {
        id: horaODibujo
        Item {
            implicitWidth: 40
            implicitHeight: 36
                Column {
                    anchors.centerIn: parent
                    visible: !fila.compacta && !!fila.f && fila.f.hora !== ""
                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: fila.f ? fila.f.hora : ""; font.pixelSize: fila.raiz.menor + 1; font.weight: Font.DemiBold; color: fila.tinte }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; visible: text !== ""; text: fila.f ? fila.f.horaFin : ""; font.pixelSize: fila.raiz.menor; color: fila.tinte; opacity: 0.85 }
                }
                Icono { visible: !fila.compacta && !!fila.f && fila.f.hora === ""; anchors.centerIn: parent; width: 20; height: 20; nombre: fila.raiz.iconos[fila.clase] || ""; color: fila.tinte }
        }
    }
}
