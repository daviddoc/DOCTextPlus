import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Panel izquierdo: la bóveda, sus archivos y la búsqueda.
Rectangle {
    id: panel

    required property var boveda
    property string rutaActual: ""
    property int pestana: 0
    readonly property alias arbol: arbol
    signal abrirNota(int nota, int linea, bool nueva)
    signal abrirArchivo()
    signal abrirAgenda(int linea)
    signal abrirProceso(int linea)
    property bool cuentasVistas: prefs.valor("cuentas-vistas", true)
    signal crear(bool carpeta)
    property bool menuAbierto: false
    signal menuBoveda()
    signal paletaPedida()
    signal elegirBoveda()
    signal salir() // Esc: volver a la nota
    // Buscar y reemplazar en todas
    property var busqueda: null // { caso, palabra, regex }, las mismas que en la nota
    property bool reemplazando: false
    signal abrirEn(string ruta, int linea, bool nueva)
    signal aplicarPedido()
    signal deshacerPedido()

    function irANotas() {
        pestana = 0
        arbol.enfocar()
        arbol.mostrar(arbol.marcada)
    }

    // Una carpeta, abierta y a la vista, con el teclado en ella.
    function irACarpeta(ruta: string) {
        pestana = 0
        boveda.arbol.mostrar(ruta)
        boveda.arbol.desplegar(ruta)
        arbol.senalar(ruta)
        arbol.forceActiveFocus()
    }

    function irAReemplazar(texto: string) {
        irABuscar(texto)
        ponerReemplazar(true)
        if (escrito.text !== "")
            pone.enfocarTodo()
    }
    function ponerReemplazar(si: bool) {
        reemplazando = si
        espera.stop()
        if (si)
            boveda.buscar("")
        else
            boveda.buscarCambios("", "", false, false, false, "")
        lanzar()
    }
    readonly property string buscado: escrito.displayText
    function olvidar() { escrito.limpiar() }
    readonly property bool sinPoner: pone.displayText === ""
    function irABuscar(texto: string) {
        if (reemplazando && texto !== "")
            ponerReemplazar(false)
        pestana = 1
        if (texto !== "") {
            escrito.text = texto
            espera.stop()
            lanzar()
        }
        escrito.forceActiveFocus()
        escrito.selectAll()
    }

    property bool alLlegar: false // se ha pulsado Intro antes de que haya resultados
    function lanzar() {
        if (reemplazando)
            boveda.buscarCambios(escrito.displayText, pone.displayText, busqueda.caso, busqueda.palabra, busqueda.regex, carpeta.displayText)
        else
            boveda.buscar(escrito.displayText)
    }
    function repetir() { espera.restart() }

    color: tema.ventana

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            Layout.leftMargin: 8
            spacing: 0
            Rectangle { // la bóveda
                Accessible.role: Accessible.ButtonMenu
                Accessible.name: "Bóveda " + panel.boveda.nombre
                Accessible.onPressAction: panel.menuBoveda()
                Layout.fillWidth: true
                implicitHeight: tema.tactil ? 44 : 32
                radius: 6
                color: sobre.containsMouse ? tema.sobre : "transparent"
                Rectangle { id: cuadro; x: 8; width: 10; height: 10; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: tema.acento }
                Text {
                    id: letrero
                    anchors { left: cuadro.right; leftMargin: 8; verticalCenter: parent.verticalCenter }
                    width: Math.min(implicitWidth, parent.width - 48)
                    text: panel.boveda.nombre
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    font.bold: true
                    color: tema.texto
                }
                Icono { anchors { left: letrero.right; leftMargin: 6; verticalCenter: parent.verticalCenter } width: 14; height: 14; nombre: "go-down"; color: tema.tenue }
                MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: true; onClicked: panel.menuBoveda() }
                ToolTip.visible: sobre.containsMouse && !panel.menuAbierto
                ToolTip.delay: 700
                ToolTip.text: panel.boveda.resumen
            }
            Boton { text: "Nueva nota"; icono: "document-new"; soloIcono: true; enabled: panel.boveda.escribible; onClicked: panel.crear(false) }
            Boton { text: "Nueva carpeta"; icono: "folder-new"; soloIcono: true; enabled: panel.boveda.escribible; onClicked: panel.crear(true) }
            Boton { text: "Abrir un archivo de fuera de la bóveda"; icono: "document-open-folder"; soloIcono: true; onClicked: panel.abrirArchivo() }
        }
        Segmentos {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 6
            opciones: [{ texto: "Archivos", icono: "folder" }, { texto: "Buscar", icono: "edit-find" }]
            actual: panel.pestana
            onElegida: n => { if (n === 1) panel.irABuscar(""); else panel.irANotas() }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: panel.pestana

            Arbol {
                id: arbol
                Column { // aún no hay bóveda
                    parent: arbol
                    anchors.centerIn: parent
                    width: parent.width - 32
                    spacing: 12
                    visible: panel.boveda.suelta
                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: "Sin bóveda. Puedes abrir archivos sueltos, o elegir una carpeta con tus notas."
                        font.pixelSize: 14
                        color: tema.tenue
                    }
                    Boton { anchors.horizontalCenter: parent.horizontalCenter; text: "Elegir una bóveda…"; relleno: true; onClicked: panel.elegirBoveda() }
                    Boton { anchors.horizontalCenter: parent.horizontalCenter; text: "Abrir un archivo…"; onClicked: panel.abrirArchivo() }
                }
                modelo: panel.boveda.arbol
                rutaActual: panel.rutaActual
                conPermiso: panel.boveda.escribible
            }
            ColumnLayout {
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 6
                    spacing: 2
                    Boton {
                        text: panel.reemplazando ? "Solo buscar" : "Reemplazar en todas las notas"
                        atajo: panel.reemplazando ? "" : "Ctrl+Mayús+H"
                        icono: panel.reemplazando ? "go-down" : "go-next"
                        soloIcono: true
                        implicitWidth: tema.tactil ? 40 : 26
                        onClicked: { panel.ponerReemplazar(!panel.reemplazando); escrito.forceActiveFocus() }
                    }
                    Campo {
                        id: escrito
                        objectName: "buscarEnTodas"
                        busca: true
                        onLimpiado: { espera.stop(); panel.lanzar() }
                        onSalir: panel.salir()
                        Layout.fillWidth: true
                        placeholderText: panel.reemplazando ? "Buscar exactamente esto" : "Buscar en todo: texto, # o @"
                        onDisplayTextChanged: { panel.alLlegar = false; espera.restart() }
                        resultados: panel.reemplazando ? cambios : encontradas
                        conIntro: false
                        onAccepted: {
                            if (panel.reemplazando) {
                                pone.enfocarTodo()
                            } else if (espera.running || panel.boveda.buscando) {
                                panel.alLlegar = true
                                espera.stop()
                                panel.lanzar()
                            } else {
                                encontradas.elegirMarcada(false)
                            }
                        }
                        Timer { id: espera; interval: panel.reemplazando ? 300 : 200; onTriggered: panel.lanzar() }
                    }
                }
                ColumnLayout { // reemplazar
                    visible: panel.reemplazando
                    Layout.fillWidth: true
                    Layout.leftMargin: 32
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 6
                    spacing: 6
                    Campo {
                        id: pone
                        objectName: "ponerEnTodas"
                        Layout.fillWidth: true
                        placeholderText: "Reemplazar con"
                        resultados: cambios
                        conIntro: false
                        onAccepted: cambios.entrar()
                        onDisplayTextChanged: espera.restart()
                        onSalir: escrito.enfocarTodo()
                    }
                    Campo {
                        id: carpeta
                        objectName: "carpetaDeTodas"
                        busca: true
                        Layout.fillWidth: true
                        placeholderText: "Solo en la carpeta… (todas)"
                        resultados: cambios
                        conIntro: false
                        onAccepted: cambios.entrar()
                        onDisplayTextChanged: espera.restart()
                        onSalir: escrito.enfocarTodo()
                    }
                    Row {
                        spacing: 2
                        Repeater {
                            model: [["caso", "Aa", "Distinguir mayúsculas y minúsculas"], ["palabra", "[ab]", "Palabra completa"], ["regex", ".*", "Expresión regular ($1, $2… en lo nuevo)"]]
                            Boton {
                                required property var modelData
                                text: modelData[1]
                                elegido: !!panel.busqueda && panel.busqueda[modelData[0]]
                                onClicked: { panel.busqueda.poner(modelData[0], !elegido); panel.lanzar() }
                                ToolTip.visible: hovered && !down
                                ToolTip.delay: 700
                                ToolTip.text: modelData[2]
                            }
                        }
                    }
                    Text {
                        readonly property var m: panel.boveda.reemplazos
                        Layout.fillWidth: true
                        visible: text !== ""
                        wrapMode: Text.Wrap
                        font.pixelSize: 13
                        color: m.error !== "" || m.demasiados ? tema.negativo : tema.tenue
                        text: panel.boveda.cambiando ? panel.boveda.avance : escrito.displayText === "" ? "" : m.error !== "" ? m.error : m.buscando ? "Buscando…"
                            : m.demasiados ? "Más de 10.000: afina la búsqueda o elige una carpeta." : m.cuantasNotas === 0 ? "Nada" : ""
                    }
                    Boton {
                        readonly property var m: panel.boveda.reemplazos
                        objectName: "aplicarEnTodas"
                        Layout.fillWidth: true
                        visible: m.total > 0
                        relleno: true
                        enabled: m.marcados > 0 && !m.demasiados && !m.buscando && !espera.running && !panel.boveda.cambiando && panel.boveda.escribible
                        text: (panel.sinPoner ? "Quitar " : "Reemplazar ") + m.marcados + " en " + m.notas + (m.notas === 1 ? " nota" : " notas")
                        onClicked: panel.aplicarPedido()
                    }
                    Boton {
                        visible: panel.boveda.puedeDeshacerCambios
                        Layout.fillWidth: true
                        text: "Deshacer " + panel.boveda.ultimoCambio
                        icono: "edit-undo"
                        onClicked: panel.deshacerPedido()
                    }
                }
                Text {
                    visible: escrito.text === "" && !panel.reemplazando
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    text: "Da igual con tildes o sin ellas. También vale \"frase exacta\", #etiqueta, @persona y ruta:carpeta, y juntarlos."
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    color: tema.tenue
                }
                Filas {
                    id: encontradas
                    buscador: escrito
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: panel.boveda.resultados
                    notaActual: panel.boveda.notaActual
                    opacity: panel.boveda.buscando ? 0.5 : 1
                    visible: !panel.reemplazando
                    onElegida: (tipo, titulo, nota, linea, otra) => {
                        if (tipo === "completa") {
                            escrito.text = panel.boveda.completar(escrito.displayText, titulo)
                            escrito.cursorPosition = escrito.length
                            escrito.forceActiveFocus()
                        } else if (tipo === "agenda") {
                            panel.abrirAgenda(linea)
                        } else if (tipo === "proceso") {
                            panel.abrirProceso(linea)
                        } else if (nota >= 0) {
                            panel.abrirNota(nota, linea, otra)
                        }
                    }
                }
                Cambios {
                    id: cambios
                    objectName: "cambios"
                    buscador: escrito
                    visible: panel.reemplazando
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: panel.boveda.reemplazos
                    opacity: panel.boveda.reemplazos.buscando || panel.boveda.cambiando ? 0.5 : 1
                    enabled: !panel.boveda.cambiando
                    onElegido: (ruta, linea, otra) => panel.abrirEn(ruta, linea, otra)
                }
            }
        }

        ColumnLayout { // las cuentas atrás de la agenda
            id: cuentas
            readonly property var cuales: panel.boveda.cuentas
            visible: panel.pestana === 0 && cuales.length > 0
            Layout.fillWidth: true
            spacing: 0
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: tema.borde; opacity: 0.6 }
            AbstractButton {
                id: abreCuentas
                Accessible.name: "Cuentas atrás, " + cuentas.cuales.length
                Layout.fillWidth: true
                implicitHeight: tema.tactil ? 40 : 30
                focusPolicy: Qt.NoFocus
                background: Rectangle { color: abreCuentas.hovered ? tema.sobre : "transparent" }
                contentItem: Item {
                    Icono { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; nombre: panel.cuentasVistas ? "go-down" : "go-next"; color: tema.tenue }
                    Text { x: 32; anchors.verticalCenter: parent.verticalCenter; text: "Cuentas atrás"; font.pixelSize: 13; font.weight: Font.Medium; color: tema.tenue }
                    Text { anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } text: cuentas.cuales.length; font.pixelSize: 12; color: tema.tenue }
                }
                onClicked: { panel.cuentasVistas = !panel.cuentasVistas; prefs.poner("cuentas-vistas", panel.cuentasVistas) }
            }
            ListView {
                visible: panel.cuentasVistas
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.bottomMargin: 6
                implicitHeight: Math.min(3.5, count) * 50
                spacing: 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: cuentas.cuales
                delegate: AgendaCuenta { required property var modelData; c: modelData; width: ListView.view.width; onClicked: panel.abrirAgenda(modelData.ln) }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: tema.borde; opacity: 0.6 }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 2
            Boton { text: "Todas las órdenes"; icono: "application-menu"; soloIcono: true; onClicked: panel.paletaPedida() }
            Boton { text: "Buscar en todas las notas"; icono: "edit-find"; soloIcono: true; onClicked: panel.irABuscar("") }
            Item { Layout.fillWidth: true }
            Boton { text: "Tema claro"; icono: "doc-sol"; soloIcono: true; activo: tema.claro; onClicked: tema.claro = true }
            Boton { text: "Tema oscuro"; icono: "doc-luna"; soloIcono: true; activo: !tema.claro; onClicked: tema.claro = false }
        }
    }

    Connections {
        target: panel.boveda
        function onAbierta() { escrito.clear(); pone.clear(); carpeta.clear() }
        function onCambiosHechos() { if (panel.reemplazando) panel.repetir() }
        function onCambioBuscando() {
            if (!panel.boveda.buscando && panel.alLlegar) {
                panel.alLlegar = false
                encontradas.elegirMarcada(false)
            }
        }
    }
}
