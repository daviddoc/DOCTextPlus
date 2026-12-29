import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Panel lateral: notas, búsqueda, etiquetas y ficha de la nota abierta.
Rectangle {
    id: panel

    required property var boveda
    property int notaActual: -1
    property string rutaActual: ""
    property int pestana: 0
    signal abrirNota(int nota, int linea)
    signal abrirRuta(string ruta, bool nueva)
    signal menuPedido(string ruta, bool carpeta)
    signal mover(string ruta, string carpeta)
    signal cambiarBoveda()

    function irANotas() {
        pestana = 0
        arbol.revelar()
        filtro.forceActiveFocus()
    }

    function irABuscar(texto: string) {
        pestana = 1
        if (texto !== "") {
            buscador.text = texto
            espera.stop()
            lanzar()
        }
        buscador.forceActiveFocus()
        buscador.selectAll()
    }

    function lanzar() {
        boveda.buscar(buscador.text)
    }

    function elegir(tipo: string, titulo: string, nota: int, linea: int) {
        if (tipo === "etiqueta")
            irABuscar(titulo)
        else if (nota >= 0)
            abrirNota(nota, linea)
    }

    color: tema.ventana

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: [["Notas", "view-list-tree"], ["Buscar", "edit-find"], ["Etiquetas", "tag"], ["Ficha", "documentinfo"]]
                Boton {
                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    implicitWidth: 60
                    text: modelData[0]
                    icono: modelData[1]
                    soloIcono: true
                    activo: panel.pestana === index
                    onClicked: panel.pestana = index
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: panel.pestana

            ColumnLayout {
                spacing: 0
                Campo {
                    id: filtro
                    Layout.fillWidth: true
                    Layout.margins: 8
                    placeholderText: "Filtrar notas"
                    onDisplayTextChanged: panel.boveda.filtrarNotas(displayText)
                }
                Arbol {
                    id: arbol
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: filtro.displayText === ""
                    modelo: panel.boveda.arbol
                    rutaActual: panel.rutaActual
                    conPermiso: panel.boveda.escribible
                    onAbrir: (ruta, nueva) => panel.abrirRuta(ruta, nueva)
                    onMenuPedido: (ruta, carpeta) => panel.menuPedido(ruta, carpeta)
                    onMover: (ruta, carpeta) => panel.mover(ruta, carpeta)
                }
                Filas {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: filtro.displayText !== ""
                    model: panel.boveda.notas
                    notaActual: panel.notaActual
                    onElegida: (tipo, titulo, nota, linea) => panel.elegir(tipo, titulo, nota, linea)
                }
            }
            ColumnLayout {
                spacing: 0
                Campo {
                    id: buscador
                    Layout.fillWidth: true
                    Layout.margins: 8
                    placeholderText: "Buscar en todas las notas"
                    onTextEdited: espera.restart()
                    onAccepted: { espera.stop(); panel.lanzar() }
                    Timer { id: espera; interval: 200; onTriggered: panel.lanzar() }
                }
                Text {
                    visible: buscador.text === ""
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    Layout.rightMargin: 14
                    text: "Da igual con tildes o sin ellas. También vale \"frase exacta\", #etiqueta y ruta:carpeta."
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    color: tema.tenue
                }
                Filas {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: panel.boveda.resultados
                    notaActual: panel.notaActual
                    opacity: panel.boveda.buscando ? 0.5 : 1
                    onElegida: (tipo, titulo, nota, linea) => panel.elegir(tipo, titulo, nota, linea)
                }
            }
            ColumnLayout {
                spacing: 0
                Campo {
                    id: filtroEtiquetas
                    Layout.fillWidth: true
                    Layout.margins: 8
                    placeholderText: "Filtrar etiquetas"
                    onDisplayTextChanged: panel.boveda.filtrarEtiquetas(displayText)
                }
                Filas {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: panel.boveda.etiquetas
                    onElegida: (tipo, titulo, nota, linea) => panel.elegir(tipo, titulo, nota, linea)
                }
            }
            Filas {
                model: panel.boveda.ficha
                notaActual: panel.notaActual
                onElegida: (tipo, titulo, nota, linea) => panel.elegir(tipo, titulo, nota, linea)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 48
            color: tema.cabecera
            Column {
                anchors { left: parent.left; leftMargin: 14; right: cambiar.left; verticalCenter: parent.verticalCenter }
                Text { width: parent.width; text: panel.boveda.nombre; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 13; font.bold: true; color: tema.texto }
                Text { width: parent.width; text: panel.boveda.resumen; textFormat: Text.PlainText; elide: Text.ElideRight; font.pixelSize: 12; color: tema.tenue }
            }
            Boton {
                id: cambiar
                enabled: panel.boveda.estado === "lista"
                anchors.right: parent.right
                visible: Qt.platform.os !== "android"
                width: visible ? implicitWidth : 0
                text: "Cambiar"
                onClicked: panel.cambiarBoveda()
            }
        }
    }

    Connections {
        target: panel.boveda
        function onAbierta() {
            filtro.clear()
            filtroEtiquetas.clear()
            buscador.clear()
        }
    }
}
