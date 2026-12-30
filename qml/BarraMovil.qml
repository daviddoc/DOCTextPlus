import QtQuick

// Botones de escribir, encima del teclado del móvil. Se desplaza de lado. Cada botón es una orden de la paleta.
Rectangle {
    id: barra
    required property var comandos
    property var ids: []

    // Los que se pueden poner, y cómo se dibujan: un icono o unas letras.
    readonly property var posibles: [
        { id: "menu-barra", letra: "/" }, { id: "insertar-etiqueta", letra: "#" }, { id: "insertar-arroba", letra: "@" }, { id: "insertar-wikilink", letra: "[[ ]]" },
        { id: "negrita", icono: "format-text-bold" }, { id: "cursiva", icono: "format-text-italic" }, { id: "resaltar", icono: "draw-highlight" }, { id: "tachado", icono: "format-text-strikethrough" }, { id: "codigo", icono: "format-text-code" },
        { id: "casilla", icono: "view-task" }, { id: "lista-vinetas", icono: "format-list-unordered" }, { id: "lista-numerada", icono: "format-list-ordered" }, { id: "cita", letra: ">" },
        { id: "sangrar", icono: "format-indent-more" }, { id: "desangrar", icono: "format-indent-less" },
        { id: "deshacer", icono: "edit-undo" }, { id: "rehacer", icono: "edit-redo" }, { id: "cursor-izq", icono: "arrow-left" }, { id: "cursor-der", icono: "arrow-right" },
        { id: "encabezado-1", letra: "H1" }, { id: "encabezado-2", letra: "H2" }, { id: "encabezado-3", letra: "H3" },
        { id: "seleccionar-linea", icono: "edit-select-text" }, { id: "mover-linea-arriba", icono: "go-up" }, { id: "mover-linea-abajo", icono: "go-down" }, { id: "duplicar-linea", icono: "doc-duplicar" }, { id: "borrar-linea", icono: "edit-delete" },
        { id: "a-mayusculas", letra: "AA" }, { id: "a-minusculas", letra: "aa" }, { id: "a-oracion", letra: "Aa" }, { id: "a-camel", letra: "aA" },
        { id: "emojis", letra: "☺" }, { id: "cursor-arriba", letra: "I↑" }, { id: "cursor-abajo", letra: "I↓" }, { id: "seleccionar-siguiente", letra: "+ab" }, { id: "copiar-a-notas", icono: "edit-copy" },
        { id: "insertar-tabla", icono: "insert-table" }, { id: "adjuntar", icono: "mail-attachment" }, { id: "insertar-llamada", letra: "[!]" }, { id: "insertar-enlace", icono: "insert-link" }, { id: "plegar", letra: "…" },
        { id: "ajuste-linea", icono: "text-wrap" }, { id: "paleta", icono: "application-menu" }, { id: "abrir-rapido", icono: "document-open-folder" }, { id: "ocultar-teclado", icono: "input-keyboard-virtual-hide" }
    ]
    readonly property string deSiempre: "menu-barra insertar-etiqueta insertar-arroba insertar-wikilink negrita cursiva resaltar casilla lista-vinetas sangrar desangrar deshacer rehacer ajuste-linea cursor-izq cursor-der seleccionar-linea paleta abrir-rapido ocultar-teclado"
    function dibujo(id: string): var { return posibles.find(p => p.id === id) || null }

    implicitHeight: 50
    color: tema.cabecera
    Rectangle { width: parent.width; height: 1; color: tema.borde }
    Flickable {
        anchors { fill: parent; topMargin: 1 }
        contentWidth: fila.width
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Row {
            id: fila
            height: parent.height
            leftPadding: 4
            rightPadding: 4
            Repeater {
                model: barra.ids
                Item {
                    id: boton
                    required property string modelData
                    readonly property var orden: barra.comandos.buscar(modelData)
                    readonly property var pinta: barra.dibujo(modelData)
                    visible: orden !== null && pinta !== null
                    Accessible.role: Accessible.Button
                    Accessible.name: orden ? orden.nombre : ""
                    Accessible.onPressAction: toque.hacer()
                    width: 46
                    height: fila.height
                    Rectangle { anchors { fill: parent; margins: 3 } radius: 6; color: tema.pulsado; visible: toque.pressed }
                    Icono { visible: !!(boton.pinta && boton.pinta.icono); anchors.centerIn: parent; width: 22; height: 22; nombre: boton.pinta && boton.pinta.icono ? boton.pinta.icono : ""; color: tema.texto }
                    Text { visible: !!(boton.pinta && boton.pinta.letra); anchors.centerIn: parent; text: boton.pinta && boton.pinta.letra ? boton.pinta.letra : ""; font.pixelSize: text.length > 3 ? 14 : 17; font.bold: true; color: tema.texto }
                    // No se queda con el foco: el teclado sigue abierto.
                    MouseArea {
                        id: toque
                        anchors.fill: parent
                        readonly property bool repite: ["deshacer", "rehacer", "cursor-izq", "cursor-der"].includes(boton.modelData)
                        function hacer() { if (barra.comandos.disponible(boton.orden)) boton.orden.hacer() }
                        onClicked: if (!insistir.repetido) hacer()
                        onPressed: insistir.repetido = false
                        Timer {
                            id: insistir
                            property bool repetido: false
                            running: toque.pressed && toque.repite
                            interval: repetido ? 70 : 450
                            repeat: true
                            onTriggered: { repetido = true; toque.hacer() }
                        }
                    }
                }
            }
        }
    }
}
