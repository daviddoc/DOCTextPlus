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
    signal crear(bool carpeta)
    property bool menuAbierto: false
    signal menuBoveda()
    signal paletaPedida()
    signal elegirBoveda()
    signal salir() // Esc: volver a la nota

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

    function irABuscar(texto: string) {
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
    function lanzar() { boveda.buscar(escrito.displayText) }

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
            Boton { text: "Abrir un archivo de fuera de la bóveda"; icono: "document-open"; soloIcono: true; onClicked: panel.abrirArchivo() }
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
                Campo {
                    id: escrito
                    busca: true
                    onLimpiado: { espera.stop(); panel.lanzar() }
                    onSalir: panel.salir()
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 6
                    placeholderText: "Buscar en todas las notas"
                    onDisplayTextChanged: { panel.alLlegar = false; espera.restart() }
                    resultados: encontradas
                    conIntro: false
                    onAccepted: {
                        if (espera.running || panel.boveda.buscando) {
                            panel.alLlegar = true
                            espera.stop()
                            panel.lanzar()
                        } else {
                            encontradas.elegirMarcada(false)
                        }
                    }
                    Timer { id: espera; interval: 200; onTriggered: panel.lanzar() }
                }
                Text {
                    visible: escrito.text === ""
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    text: "Da igual con tildes o sin ellas. También vale \"frase exacta\", #etiqueta y ruta:carpeta."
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
                    onElegida: (tipo, titulo, nota, linea, otra) => { if (nota >= 0) panel.abrirNota(nota, linea, otra) }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: tema.borde; opacity: 0.6 }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 2
            Boton { text: "Todas las órdenes"; icono: "dialog-scripts"; soloIcono: true; onClicked: panel.paletaPedida() }
            Boton { text: "Buscar en todas las notas"; icono: "edit-find"; soloIcono: true; onClicked: panel.irABuscar("") }
            Item { Layout.fillWidth: true }
            Boton { text: "Tema claro"; icono: "brightness-high"; soloIcono: true; activo: tema.claro; onClicked: tema.claro = true }
            Boton { text: "Tema oscuro"; icono: "redshift-status-on"; soloIcono: true; activo: !tema.claro; onClicked: tema.claro = false }
        }
    }

    Connections {
        target: panel.boveda
        function onAbierta() { escrito.clear() }
        function onCambioBuscando() {
            if (!panel.boveda.buscando && panel.alLlegar) {
                panel.alLlegar = false
                encontradas.elegirMarcada(false)
            }
        }
    }
}
