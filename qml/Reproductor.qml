import QtQuick
import QtQuick.Controls.Basic
import DOCTextAudio

// El reproductor: una barra fija abajo que sigue sonando al cambiar de nota.
// Con el foco en ella: Espacio o K, ← → (5 s), J y L (saltos), < y > (velocidad), N (anotar), V (ver sus anotaciones), Esc (volver a la nota).
FocusScope {
    id: raiz

    signal salir()
    signal cerrado()
    signal aviso(string texto)
    signal anotacionesPedidas(string archivo)
    signal anotarPedido(var datos) // { archivo, ms, duracion, momento, seguir }

    readonly property string archivo: motor.archivo
    readonly property bool estrecho: width < 720
    property bool conLista: false
    property bool siguienteSolo: prefs.valor("audio-siguiente", true)
    property string repetir: prefs.valor("audio-repetir", "no") // no | todos | uno
    property int atras: prefs.valor("audio-atras", 10)
    property int adelante: prefs.valor("audio-adelante", 30)
    readonly property var velocidades: [0.5, 0.75, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2, 2.5, 3]

    implicitHeight: fila.height + (conLista ? extra.height : 0) + 1
    Accessible.name: "Reproductor de audio"

    function reproducir(archivo: string, desdeCero: bool) { motor.abrir(archivo, desdeCero) }
    function alternar() { motor.alternar() }
    function irA(segundos: int) { motor.irA(segundos * 1000) }
    function saltar(segundos: int) { motor.saltar(segundos * 1000) }
    function cambiarVelocidad(paso: int) {
        let i = velocidades.findIndex(v => v >= motor.velocidad - 0.001)
        if (i < 0)
            i = velocidades.length - 1
        if (velocidades[i] !== motor.velocidad && paso > 0)
            paso = 0
        ponerVelocidad(velocidades[Math.max(0, Math.min(velocidades.length - 1, i + paso))])
    }
    function ponerVelocidad(v: double) {
        motor.velocidad = v
        prefs.poner("audio-velocidad", motor.velocidad)
    }
    function otro(paso: int): bool {
        const l = motor.lista
        let j = l.indexOf(motor.archivo)
        if (j < 0)
            return false
        j += paso
        if (j < 0 || j >= l.length) {
            if (repetir !== "todos")
                return false
            j = (j + l.length) % l.length
        }
        motor.abrir(l[j], true)
        return true
    }
    function siguiente() { if (!otro(1)) aviso("Es el último audio de la carpeta.") }
    function anterior() { if (motor.posicion > 4000 || !otro(-1)) motor.irA(0) }
    function cerrar() { motor.cerrar(); cerrado() }
    // Se para mientras se escribe; «seguir» lo reanuda si sonaba y sigue siendo el mismo.
    function anotar() {
        if (motor.archivo === "")
            return
        const suyo = motor.archivo, sonaba = motor.sonando
        motor.pausar()
        anotarPedido({ archivo: suyo, ms: motor.posicion, duracion: motor.duracion, momento: motor.reloj(motor.posicion),
                       seguir: () => { if (sonaba && motor.archivo === suyo && !motor.sonando) motor.alternar() } })
    }

    function verNotas() { if (motor.archivo !== "") anotacionesPedidas(motor.archivo) }

    MotorAudio {
        id: motor
        objectName: "motorAudio"
        Component.onCompleted: {
            velocidad = Number(prefs.valor("audio-velocidad", "1")) // como texto: un 1 entero recortaría 1,25
            volumen = Number(prefs.valor("audio-volumen", "1"))
        }
        onTerminado: {
            if (raiz.repetir === "uno")
                abrir(archivo, true)
            else if (raiz.siguienteSolo)
                raiz.otro(1)
        }
        onCambioError: if (error !== "") raiz.aviso(error)
    }
    // En el móvil no suena en segundo plano.
    Connections {
        target: Qt.application
        enabled: Qt.platform.os === "android"
        function onStateChanged() { if (Qt.application.state !== Qt.ApplicationActive) motor.pausar() }
    }

    Keys.onPressed: e => {
        if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            return
        const k = e.key
        if (k === Qt.Key_Space || k === Qt.Key_K) alternar()
        else if (k === Qt.Key_Left) saltar(-5)
        else if (k === Qt.Key_Right) saltar(5)
        else if (k === Qt.Key_J) saltar(-atras)
        else if (k === Qt.Key_L) saltar(adelante)
        else if (k === Qt.Key_Less || k === Qt.Key_Comma) cambiarVelocidad(-1)
        else if (k === Qt.Key_Greater || k === Qt.Key_Period) cambiarVelocidad(1)
        else if (k === Qt.Key_N) anotar()
        else if (k === Qt.Key_V) verNotas()
        else if (k === Qt.Key_Escape) salir()
        else return
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: tema.ventana }
    Rectangle { width: parent.width; height: 1; color: raiz.activeFocus ? tema.acento : tema.borde }
    MouseArea { anchors.fill: parent; onClicked: raiz.forceActiveFocus() }

    component Salto: Boton {
        property int segundos
        implicitWidth: tema.tactil ? 48 : 42
    }

    component Anotar: Boton { objectName: "audioAnotar"; soloIcono: true; icono: "document-edit"; text: "Anotar este momento"; atajo: "N"; onClicked: raiz.anotar() }
    component VerNotas: Boton { objectName: "audioNotas"; soloIcono: true; icono: "draw-highlight"; text: "Ver sus anotaciones"; atajo: "V"; onClicked: raiz.verNotas() }
    Menus {
        id: velocidadesA
        Repeater {
            model: raiz.velocidades
            Opcion {
                required property double modelData
                text: String(modelData).replace(".", ",") + "×"
                puesta: Math.abs(modelData - motor.velocidad) < 0.001
                onTriggered: raiz.ponerVelocidad(modelData)
            }
        }
    }

    // En pantalla estrecha: la barra arriba y los botones debajo.
    Item {
        id: fila
        y: 1
        width: parent.width
        height: raiz.estrecho ? avance.height + botones.height + 6 : botones.height + 8
        Row {
            id: botones
            x: raiz.estrecho ? (parent.width - width) / 2 : 6
            y: raiz.estrecho ? avance.height + 2 : 4
            spacing: 2
            Boton { soloIcono: true; icono: "media-skip-backward"; text: "Anterior (o al principio)"; onClicked: raiz.anterior() }
            Salto { text: "−" + raiz.atras; Accessible.name: "Atrás"; onClicked: raiz.saltar(-raiz.atras) }
            Boton { objectName: "audioPlay"; soloIcono: true; icono: motor.sonando ? "media-playback-pause" : "media-playback-start"; text: motor.sonando ? "Pausar" : "Reproducir"; atajo: "Espacio"; activo: true; onClicked: raiz.alternar() }
            Salto { text: "+" + raiz.adelante; Accessible.name: "Adelante"; onClicked: raiz.saltar(raiz.adelante) }
            Boton { soloIcono: true; icono: "media-skip-forward"; text: "Siguiente"; onClicked: raiz.siguiente() }
            Anotar { visible: raiz.estrecho }
            VerNotas { visible: raiz.estrecho }
        }
        Row {
            id: derechos
            anchors { right: parent.right; rightMargin: 4; verticalCenter: botones.verticalCenter }
            visible: !raiz.estrecho
            spacing: 2
        }
        Item {
            id: ajuste // velocidad, lista y cerrar: a la derecha o junto a la barra
            parent: raiz.estrecho ? fila : derechos
            width: ultimos.width
            height: ultimos.height
            x: raiz.estrecho ? fila.width - width - 2 : 0
            y: raiz.estrecho ? 2 : 0
            Row {
                id: ultimos
                spacing: 0
                Boton {
                    objectName: "audioVelocidad"
                    text: String(motor.velocidad).replace(".", ",") + "×"
                    implicitWidth: tema.tactil ? 50 : 48
                    Accessible.name: "Velocidad"
                    onClicked: raiz.cambiarVelocidad(motor.velocidad >= 3 ? -99 : 1)
                    onPressAndHold: velocidadesA.popup(this, 0, -velocidadesA.implicitHeight)
                    // Con el dedo no hay botón derecho: sin decir que es el ratón, el toque contaba también aquí y deshacía el cambio.
                    TapHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; acceptedButtons: Qt.RightButton; onTapped: raiz.cambiarVelocidad(-1) }
                }
                Anotar { visible: !raiz.estrecho }
                VerNotas { visible: !raiz.estrecho }
                Boton { soloIcono: true; icono: "view-media-playlist"; text: "Lista y ajustes"; elegido: raiz.conLista; onClicked: raiz.conLista = !raiz.conLista }
                Boton { soloIcono: true; icono: "window-close"; text: "Cerrar el reproductor"; onClicked: raiz.cerrar() }
            }
        }
        Item {
            id: avance
            x: raiz.estrecho ? 8 : botones.x + botones.width + 12
            y: raiz.estrecho ? 2 : 2
            width: raiz.estrecho ? parent.width - x - ajuste.width - 6 : Math.max(80, parent.width - x - derechos.width - 16)
            height: raiz.estrecho ? ajuste.height : parent.height - 4
            Text {
                id: titulo
                anchors { left: parent.left; right: tiempo.left; rightMargin: 8; top: parent.top }
                text: motor.nombre(motor.archivo)
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: 12
                color: tema.texto
            }
            Text {
                id: tiempo
                anchors { right: parent.right; top: parent.top }
                text: motor.reloj(deslizador.pressed ? deslizador.value : motor.posicion) + " / " + motor.reloj(motor.duracion)
                font.pixelSize: 12
                color: tema.tenue
            }
            Slider {
                id: deslizador
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: Math.max(18, parent.height - titulo.height)
                focusPolicy: Qt.NoFocus
                from: 0
                to: Math.max(1, motor.duracion)
                Accessible.name: "Posición"
                Binding on value { value: motor.posicion; when: !deslizador.pressed }
                onPressedChanged: if (!pressed) motor.irA(value)
                background: Rectangle {
                    y: (deslizador.height - height) / 2
                    width: deslizador.width
                    height: 4
                    radius: 2
                    color: tema.borde
                    Rectangle { width: deslizador.visualPosition * parent.width; height: 4; radius: 2; color: tema.acento }
                }
                handle: Rectangle {
                    x: deslizador.visualPosition * (deslizador.width - width)
                    y: (deslizador.height - height) / 2
                    width: tema.tactil ? 16 : 12
                    height: width
                    radius: width / 2
                    color: tema.acento
                }
            }
        }
    }

    Column {
        id: extra
        visible: raiz.conLista
        anchors { left: parent.left; right: parent.right; top: fila.bottom; leftMargin: 6; rightMargin: 6 }
        bottomPadding: 6
        spacing: 4
        Flow {
            width: parent.width
            spacing: 4
            Boton { text: "Seguir con el siguiente"; elegido: raiz.siguienteSolo; onClicked: { raiz.siguienteSolo = !raiz.siguienteSolo; prefs.poner("audio-siguiente", raiz.siguienteSolo) } }
            Boton {
                text: "Repetir: " + ({ no: "no", todos: "la carpeta", uno: "este" })[raiz.repetir]
                elegido: raiz.repetir !== "no"
                onClicked: { raiz.repetir = ({ no: "todos", todos: "uno", uno: "no" })[raiz.repetir]; prefs.poner("audio-repetir", raiz.repetir) }
            }
            Boton { text: "Atrás " + raiz.atras + " s"; onClicked: { raiz.atras = ({ 5: 10, 10: 15, 15: 30 })[raiz.atras] || 5; prefs.poner("audio-atras", raiz.atras) } }
            Boton { text: "Adelante " + raiz.adelante + " s"; onClicked: { raiz.adelante = ({ 10: 15, 15: 30, 30: 60 })[raiz.adelante] || 10; prefs.poner("audio-adelante", raiz.adelante) } }
            Row {
                visible: !tema.tactil // en el móvil mandan sus botones
                spacing: 4
                Icono { nombre: "audio-volume-high"; color: tema.tenue; anchors.verticalCenter: parent.verticalCenter }
                Slider {
                    width: 120
                    height: 32
                    focusPolicy: Qt.NoFocus
                    value: motor.volumen
                    Accessible.name: "Volumen"
                    onMoved: { motor.volumen = value; prefs.poner("audio-volumen", value) }
                }
            }
        }
        ListView {
            id: audios
            objectName: "listaAudios"
            width: parent.width
            height: Math.min(count, 5) * (tema.tactil ? 42 : 28)
            clip: true
            model: raiz.conLista ? motor.lista : []
            currentIndex: motor.lista.indexOf(motor.archivo)
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property string modelData
                required property int index
                width: ListView.view.width
                height: tema.tactil ? 42 : 28
                radius: 5
                color: modelData === motor.archivo ? tema.marcado : sobre.containsMouse ? tema.sobre : "transparent"
                readonly property int resto: raiz.conLista && modelData !== motor.archivo ? motor.guardado(modelData) : 0
                Text {
                    anchors { left: parent.left; leftMargin: 8; right: por.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    text: motor.nombre(parent.modelData)
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    font.pixelSize: 13
                    color: tema.texto
                }
                Text {
                    id: por
                    anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    text: parent.resto > 0 ? "por " + motor.reloj(parent.resto) : ""
                    font.pixelSize: 12
                    color: tema.tenue
                }
                MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: true; onClicked: motor.abrir(parent.modelData, false) }
            }
        }
    }
}
