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
