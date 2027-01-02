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
    readonly property bool sePuedeLeer: vista !== null && !vista.enPdf && (vista.ayudas.prosa || vista.tienePropia)
    readonly property bool esAgenda: vista !== null && vista.agenda.es
    readonly property bool esProcesos: vista !== null && vista.procesos.es && !esAgenda
    readonly property bool esTarjetas: vista !== null && vista.tarjetas.es && !esAgenda && !esProcesos
    readonly property bool propia: esAgenda || esProcesos || esTarjetas
    readonly property string suya: esAgenda ? "agenda" : esProcesos ? "procesos" : esTarjetas ? "tarjetas" : ""
    readonly property var letreros: suya === "" ? ["Editar", "Editar y leer", "Leer"] : ["El texto", "El texto y " + (esAgenda ? "la agenda" : esProcesos ? "los procesos" : "las tarjetas"), esAgenda ? "La agenda" : esProcesos ? "Los procesos" : "Las tarjetas"]
    function verModo(m: int) { enfocar(); modoPedido(m); if (suya !== "" && ancha && !tema.tactil) Qt.callLater(vista.enfocar) }
    signal modoPedido(int modo)
    readonly property alias barra: pestanas
    readonly property real arriba: barraEntera.height + ubicacion.height // donde empieza el texto

    signal alternarIzquierda()
    signal alternarDerecha()
    signal menuPedido(var boton)
    signal menuPestana(int pestana, var debajo)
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
            onMenuPedido: (i, debajo) => { panel.enfocar(); panel.menuPestana(i, debajo) }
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
                        model: ["document-edit", "view-split-left-right", "view-visible"]
                        Boton {
                            required property int index
                            required property string modelData
                            text: panel.letreros[index]
                            atajo: "Ctrl+E"
                            icono: modelData
                            soloIcono: true
                            elegido: panel.modo === index
                            onClicked: panel.verModo(index)
                        }
                    }
                }
            }
            Item { width: 6; height: 1; visible: panel.sePuedeLeer && panel.ancha }
            Boton { // si no hay sitio, uno que alterna
                visible: panel.sePuedeLeer && !(panel.ancha && panel.width > 560)
                text: panel.letreros[panel.modo === 2 ? 0 : 2]
                icono: panel.modo === 2 ? "document-edit" : "view-visible"
                soloIcono: true
                onClicked: panel.verModo(panel.modo === 2 ? 0 : 2)
            }
            Boton { id: botonMenu; text: "Menú de la nota"; icono: "view-more-horizontal"; soloIcono: true; mudo: panel.menuAbierto; onClicked: { panel.enfocar(); panel.menuPedido(botonMenu) }
                Rectangle { // en el móvil, con el teclado abierto no se ve si está guardada
                    readonly property var nota: panel.vista ? panel.vista.documento : null
                    objectName: "puntoGuardar"
                    visible: tema.tactil && nota !== null && nota.sinGuardar
                    anchors { right: parent.right; top: parent.top; margins: 7 }
                    width: 10; height: 10; radius: 5
                    color: nota && (nota.error !== "" || nota.conflicto || nota.borradaFuera) ? tema.negativo : tema.neutro
                    border.width: 1
                    border.color: tema.ventana
                }
            }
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
