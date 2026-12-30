import QtQuick

// Un panel: su barra con las pestañas y la ruta de la nota. El texto lo pone Paneles.qml en el hueco.
Item {
    id: panel

    required property var grupo
    property var sesion
    property var boveda
    property var vista: null        // la que se ve aquí
    property bool ancha: true
    property bool varios: false     // hay más paneles
    property bool conIzquierda: false // lleva el botón del panel izquierdo
    property bool conDerecha: false
    property bool izquierdaVista: false
    property bool derechaVista: false
    property bool menuAbierto: false
    property int modo: 0 // 0 editar, 1 las dos cosas, 2 leer
    readonly property bool sePuedeLeer: vista !== null && vista.ayudas.prosa && !vista.tienePropia
    readonly property bool esAgenda: vista !== null && vista.agenda.es
    readonly property bool esProcesos: vista !== null && vista.procesos.es && !esAgenda
    readonly property bool propia: esAgenda || esProcesos
    function verPropia(texto: bool) { enfocar(); vista.verTexto(texto); if (ancha) Qt.callLater(vista.enfocar) }
    signal modoPedido(int modo)
    readonly property alias barra: pestanas
    readonly property real arriba: barraEntera.height + ubicacion.height // donde empieza el texto

    signal alternarIzquierda()
    signal alternarDerecha()
    signal menuPedido(var boton)
    signal menuPestana(int pestana)
    signal cerrarPedido(int pestana)
    signal carpetaPulsada(string carpeta)
    signal seccionPulsada(int linea)
    signal arrastrada(int pestana, real x, real y)
    signal soltada(bool vale)

    function enfocar() { sesion.enfocar(grupo) }

    Rectangle {
        id: barraEntera
        width: parent.width
        height: tema.tactil ? 50 : 40
        color: tema.ventana
        TapHandler { onPressedChanged: if (pressed) panel.enfocar() }
        Rectangle { width: parent.width; height: 2; z: 2; color: tema.acento; visible: panel.varios && panel.grupo.enfocado }
        Row {
            id: izquierdos
            anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
            Boton { text: "Panel izquierdo"; icono: "sidebar-expand-left"; soloIcono: true; visible: panel.conIzquierda; activo: panel.izquierdaVista; onClicked: panel.alternarIzquierda() }
            Boton { text: "Atrás"; icono: "go-previous"; soloIcono: true; enabled: panel.grupo.puedeAtras; onClicked: { panel.enfocar(); panel.sesion.navegar(-1) } }
            Boton { text: "Adelante"; icono: "go-next"; soloIcono: true; visible: panel.ancha; enabled: panel.grupo.puedeAdelante; onClicked: { panel.enfocar(); panel.sesion.navegar(1) } }
        }
        Pestanas {
            id: pestanas
            anchors { left: izquierdos.right; leftMargin: 6; right: derechos.left; rightMargin: 6; top: parent.top; bottom: parent.bottom }
            grupo: panel.grupo
            apagada: panel.varios && !panel.grupo.enfocado
            onElegida: i => { panel.enfocar(); panel.sesion.activar(i) }
            onCerrarPedido: i => { panel.enfocar(); panel.cerrarPedido(i) }
            onMenuPedido: i => { panel.enfocar(); panel.menuPestana(i) }
            onArrastrada: (i, x, y) => panel.arrastrada(i, x, y)
            onSoltada: vale => panel.soltada(vale)
        }
        Row {
            id: derechos
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            Rectangle { // cómo se ve la nota: tres botones en un marco
                visible: panel.sePuedeLeer && panel.ancha && panel.width > 560
                width: modos.width + 6
                height: modos.height + 2
                anchors.verticalCenter: parent.verticalCenter
                radius: 8
                color: tema.vista
                border.color: tema.borde
                Row {
                    id: modos
                    anchors.centerIn: parent
                    Repeater {
                        model: [["document-edit", "Editar"], ["view-split-left-right", "Editar y leer"], ["view-visible", "Leer"]]
                        Boton {
                            required property int index
                            required property var modelData
                            text: modelData[1]
                            atajo: "Ctrl+E"
                            icono: modelData[0]
                            soloIcono: true
                            elegido: panel.modo === index
                            onClicked: { panel.enfocar(); panel.modoPedido(index) }
                        }
                    }
                }
            }
            Item { width: 6; height: 1; visible: panel.sePuedeLeer && panel.ancha }
            Boton { // si no hay sitio, uno que alterna
                visible: panel.sePuedeLeer && !(panel.ancha && panel.width > 560)
                text: panel.modo === 2 ? "Editar" : "Leer"
                icono: panel.modo === 2 ? "document-edit" : "view-visible"
                soloIcono: true
                onClicked: { panel.enfocar(); panel.modoPedido(panel.modo === 2 ? 0 : 2) }
            }
            Rectangle { // la agenda y los procesos: su texto o ellos
                visible: panel.propia && panel.ancha
                width: suyos.width + 6
                height: suyos.height + 2
                anchors.verticalCenter: parent.verticalCenter
                radius: 8
                color: tema.vista
                border.color: tema.borde
                Row {
                    id: suyos
                    anchors.centerIn: parent
                    Repeater {
                        model: [["document-edit", "Editar el texto"], panel.esProcesos ? ["table", "Procesos"] : ["view-calendar", "Agenda"]]
                        Boton {
                            required property int index
                            required property var modelData
                            text: modelData[1]
                            atajo: "Ctrl+E"
                            icono: modelData[0]
                            soloIcono: true
                            elegido: !!panel.vista && panel.vista.pideTexto === (index === 0)
                            onClicked: panel.verPropia(index === 0)
                        }
                    }
                }
            }
            Item { width: 6; height: 1; visible: panel.propia && panel.ancha }
            Boton {
                readonly property bool enTexto: !!panel.vista && panel.vista.pideTexto
                visible: panel.propia && !panel.ancha
                text: !enTexto ? "Editar el texto" : panel.esProcesos ? "Ver los procesos" : "Ver la agenda"
                icono: !enTexto ? "document-edit" : panel.esProcesos ? "table" : "view-calendar"
                soloIcono: true
                onClicked: panel.verPropia(!enTexto)
            }
            Boton { id: botonMenu; text: "Menú de la nota"; icono: "view-more-horizontal"; soloIcono: true; mudo: panel.menuAbierto; onClicked: { panel.enfocar(); panel.menuPedido(botonMenu) } }
            Boton { text: "Panel derecho"; icono: "sidebar-expand-right"; soloIcono: true; visible: panel.conDerecha; activo: panel.derechaVista; onClicked: panel.alternarDerecha() }
        }
    }
    Ubicacion {
        id: ubicacion
        property int version: 0 // el índice ha cambiado
        y: barraEntera.height
        width: parent.width
        height: visible ? implicitHeight : 0
        visible: panel.grupo.actual.ruta !== "" && panel.ancha
        ruta: panel.grupo.actual.ruta
        titulo: panel.grupo.actual.externa ? "↗ " + panel.grupo.actual.nombre : ""
        secciones: { version; return panel.vista ? panel.boveda.seccionesDe(ruta, panel.vista.linea) : [] }
        onCarpetaPulsada: carpeta => panel.carpetaPulsada(carpeta)
        onNotaPulsada: if (titulo === "") panel.carpetaPulsada(ruta)
        onSeccionPulsada: linea => { panel.enfocar(); panel.seccionPulsada(linea) }
        Connections {
            target: panel.boveda
            function onCambioIndice() { ++ubicacion.version }
        }
    }
}
