import QtQuick
import QtQuick.Controls.Basic

// Botones de la tabla en la que está el cursor. Flota encima de ella.
Rectangle {
    id: barra
    required property var ayudas
    required property var comandos
    property bool filtro: false
    property real tope: 400 // lo que hay de ancho
    signal hecho() // el teclado vuelve a la nota

    function abrirFiltro() {
        ayudas.filtrando = true
        filtro = true
        campo.forceActiveFocus()
        campo.selectAll()
    }
    function cerrarFiltro() {
        filtro = false
        campo.clear()
        ayudas.filtrando = false
        ayudas.filtrar("")
    }

    // Por orden de importancia: los que no quepan van al menú «Más».
    readonly property var botones: [
        { id: "tabla-fila-arriba", icono: "edit-table-insert-row-above" },
        { id: "tabla-fila-abajo", icono: "edit-table-insert-row-below" },
        { id: "tabla-col-izq", icono: "edit-table-insert-column-left" },
        { id: "tabla-col-der", icono: "edit-table-insert-column-right" },
        { id: "tabla-borrar-fila", icono: "edit-table-delete-row" },
        { id: "tabla-borrar-col", icono: "edit-table-delete-column" },
        { id: "tabla-ordenar", icono: "view-sort" },
        { id: "tabla-filtrar", icono: "view-filter" },
        { id: "tabla-copiar-excel", icono: "edit-copy" },
        { id: "alinear-tabla", icono: "format-justify-fill" },
        { id: "tabla-mover-fila-arriba", icono: "go-up" },
        { id: "tabla-mover-fila-abajo", icono: "go-down" },
        { id: "tabla-mover-col-izq", icono: "go-previous" },
        { id: "tabla-mover-col-der", icono: "go-next" },
        { id: "tabla-duplicar-fila", icono: "window-duplicate" },
        { id: "tabla-alinear-izq", icono: "format-justify-left" },
        { id: "tabla-alinear-centro", icono: "format-justify-center" },
        { id: "tabla-alinear-der", icono: "format-justify-right" },
        { id: "tabla-alinear-quitar", icono: "edit-clear" },
        { id: "tabla-ordenar-asc", icono: "view-sort-ascending" },
        { id: "tabla-ordenar-desc", icono: "view-sort-descending" },
        { id: "tabla-transponer", icono: "exchange-positions" }
    ].filter(b => comandos && comandos.buscar(b.id) && (b.id !== "tabla-filtrar" || ayudas.puedePlegar))
    readonly property int hueco: tema.tactil ? 44 : 32
    readonly property int caben: {
        const sitio = tope - 8 - (filtro ? 240 : 0)
        return hueco * botones.length <= sitio ? botones.length : Math.max(4, Math.floor(sitio / hueco) - 1)
    }

    width: Math.min(tope, contenido.width + 8)
    height: contenido.height + 6
    radius: 8
    color: tema.cabecera
    border.color: tema.borde
    HoverHandler { id: encima }
    readonly property alias ratonEncima: encima.hovered
    readonly property alias menuVisto: menuMas.visible

    Flickable {
        anchors { fill: parent; margins: 3; leftMargin: 4; rightMargin: 4 }
        contentWidth: contenido.width
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.HorizontalFlick
        Row {
            id: contenido
            Repeater {
                model: barra.botones.slice(0, barra.caben)
                Boton {
                    required property var modelData
                    readonly property var orden: barra.comandos ? barra.comandos.buscar(modelData.id) : null
                    text: orden ? orden.nombre.replace("Tabla: ", "") : ""
                    atajo: orden ? barra.comandos.bonito(orden) : ""
                    icono: modelData.icono
                    soloIcono: true
                    activo: modelData.id === "tabla-filtrar" && barra.filtro
                    onClicked: {
                        if (modelData.id === "tabla-filtrar" && barra.filtro) {
                            barra.cerrarFiltro()
                            barra.hecho()
                            return
                        }
                        orden.hacer()
                        if (modelData.id !== "tabla-filtrar")
                            barra.hecho()
                    }
                }
            }
            Boton { id: mas; visible: barra.caben < barra.botones.length; text: "Más"; icono: "view-more-horizontal"; soloIcono: true; mudo: menuMas.visible; onClicked: menuMas.popup(mas, 0, mas.height + 4) }
            Campo {
                id: campo
                visible: barra.filtro
                width: 170
                height: barra.hueco
                busca: true
                placeholderText: "Filtrar filas"
                onDisplayTextChanged: barra.ayudas.filtrar(displayText)
                onActiveFocusChanged: barra.ayudas.filtrando = activeFocus
                onSalir: { barra.cerrarFiltro(); barra.hecho() }
                Keys.onDownPressed: barra.hecho() // a la tabla
                Keys.onReturnPressed: barra.hecho()
                Keys.onEnterPressed: barra.hecho()
            }
            Text {
                visible: barra.filtro && text !== ""
                height: barra.hueco
                verticalAlignment: Text.AlignVCenter
                leftPadding: 8
                rightPadding: 6
                text: barra.ayudas.cuentaFiltro
                font.pixelSize: 12
                color: tema.tenue
            }
        }
    }
    Connections {
        target: barra.ayudas
        function onCambioFiltro() { // al salir de la tabla se quita solo
            if (!barra.ayudas.filtrada && barra.filtro && !campo.activeFocus) {
                barra.filtro = false
                campo.clear()
            }
        }
    }
    Menus {
        id: menuMas
        Repeater {
            model: barra.botones.slice(barra.caben)
            Opcion {
                required property var modelData
                readonly property var orden: barra.comandos.buscar(modelData.id)
                text: orden ? orden.nombre.replace("Tabla: ", "") : ""
                atajo: orden ? barra.comandos.bonito(orden) : ""
                onTriggered: { orden.hacer(); if (modelData.id !== "tabla-filtrar") barra.hecho() }
            }
        }
    }
}
