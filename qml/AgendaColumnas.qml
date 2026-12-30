import QtQuick
import QtQuick.Controls.Basic

// Columnas de tarjetas: los días de la semana o el tablero.
Flickable {
    id: tabla
    property var raiz
    property var columnas: []
    property int minima: 150
    property bool dias: false     // un día vacío del fin de semana se queda en una columna estrecha
    property bool deUnaEnUna: false // en el móvil
    property bool conNueva: false // la última, para añadir categorías
    readonly property int hueco: 8
    readonly property var pequenas: columnas.map(c => dias && c.finde && !c.hoy && c.filas.length === 0)
    readonly property int estrechas: pequenas.filter(x => x).length
    readonly property real ancho: deUnaEnUna ? Math.min(330, width * 0.84)
        : Math.max(minima, (width - hueco * (columnas.length + 1) - estrechas * 58 - (conNueva ? 58 : 0)) / Math.max(1, columnas.length - estrechas))
    contentWidth: tira.width + hueco
    contentHeight: height
    interactive: contentWidth > width && raiz.llevada === null
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.HorizontalFlick
    clip: true
    ScrollBar.horizontal: ScrollBar { policy: tabla.contentWidth > tabla.width && !tema.tactil ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
    function rodarDeLado(cuanto: real): bool {
        if (contentWidth <= width)
            return false
        contentX = Math.max(0, Math.min(contentX - cuanto, contentWidth - width))
        return true
    }
    onMovementEnded: if (deUnaEnUna) { ajuste.to = Math.max(0, Math.min(contentWidth - width, Math.round(contentX / (ancho + hueco)) * (ancho + hueco))); ajuste.start() }
    NumberAnimation { id: ajuste; target: tabla; property: "contentX"; duration: 160; easing.type: Easing.OutQuad }

    function aLaVista(col: int, fila: int) {
        const c = losDias.itemAt(col)
        if (!c)
            return
        if (c.x < contentX)
            contentX = c.x - hueco
        else if (c.x + c.width > contentX + width)
            contentX = c.x + c.width + hueco - width
        c.ver(fila)
    }

    Row {
        id: tira
        x: tabla.hueco
        height: tabla.height
        spacing: tabla.hueco
        Repeater {
            id: losDias
            model: tabla.columnas.length // las columnas se quedan; cambia lo de dentro
            Item {
                id: columna
                required property int index
                readonly property var c: tabla.columnas[index] || ({ titulo: "", detalle: "", destino: "", dia: "", clase: "", filas: [] })
                readonly property bool pequena: !!tabla.pequenas[index]
                readonly property var filas: c.filas
                function ver(i: int) { lista.positionViewAtIndex(i, ListView.Contain) }
                width: pequena ? 58 : tabla.ancho
                height: tira.height
                onFilasChanged: {
                    const y = lista.contentY
                    lista.model = filas
                    lista.forceLayout()
                    lista.contentY = Math.max(lista.originY, Math.min(y, lista.originY + lista.contentHeight - lista.height))
                }
                Rectangle {
                    anchors { fill: parent; topMargin: 6; bottomMargin: 8 }
                    radius: 12
                    color: suelta.containsDrag ? tema.marcado : columna.c.hoy ? Qt.tint(tema.vista, Qt.rgba(tema.acento.r, tema.acento.g, tema.acento.b, 0.07)) : Qt.tint(tema.vista, Qt.rgba(tema.ventana.r, tema.ventana.g, tema.ventana.b, 0.45))
                    border.width: suelta.containsDrag ? 2 : 1
                    border.color: suelta.containsDrag || columna.c.hoy ? tema.acento : Qt.tint(tema.vista, Qt.rgba(tema.borde.r, tema.borde.g, tema.borde.b, 0.5))
                }
                MouseArea { // en lo vacío, dos toques añaden
                    anchors.fill: parent
                    onClicked: tabla.raiz.enfocar()
                    onDoubleClicked: tabla.raiz.anadirEn(columna.c)
                }
                Item {
                    id: cabeza
                    width: parent.width
                    height: 44
                    y: 6
                    Rectangle { visible: !tabla.dias && columna.c.clase !== "dia"; x: 12; anchors.verticalCenter: parent.verticalCenter; width: 9; height: 9; radius: 5; color: tabla.raiz.colores[columna.c.clase] || tabla.raiz.colores.tarea }
                    Column {
                        visible: columna.pequena
                        anchors.centerIn: parent
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: columna.c.titulo.slice(0, 3); font.pixelSize: 12; color: tema.tenue }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: columna.c.detalle.split(" ")[0]; font.pixelSize: 14; color: columna.c.festivo ? tema.negativo : tema.tenue }
                    }
                    Text {
                        id: titulo
                        visible: !columna.pequena
                        x: tabla.dias || columna.c.clase === "dia" ? 12 : 28
                        width: Math.min(implicitWidth, parent.width - x - 70)
                        anchors.verticalCenter: parent.verticalCenter
                        text: columna.c.titulo
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: tabla.raiz.fuente
                        font.weight: Font.DemiBold
                        color: columna.c.hoy ? tema.acento : columna.c.finde ? tema.tenue : tema.texto
                    }
                    Text { visible: !columna.pequena; anchors { left: titulo.right; leftMargin: 7; baseline: titulo.baseline } text: columna.c.detalle; font.pixelSize: 12; color: columna.c.festivo ? tema.negativo : tema.tenue }
                    Boton {
                        visible: !columna.pequena
                        anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                        text: "Añadir aquí"
                        icono: "list-add"
                        soloIcono: true
                        implicitWidth: 32
                        implicitHeight: 32
                        onClicked: tabla.raiz.anadirEn(columna.c)
                    }
                    MouseArea { // una categoría propia se cambia desde su nombre
                        anchors { left: parent.left; right: titulo.right; top: parent.top; bottom: parent.bottom }
                        enabled: columna.c.clase.startsWith("cat:")
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: tabla.raiz.abrirCategorias(columna.c.titulo)
                    }
                }
                ListView {
                    id: lista
                    visible: !columna.pequena
                    anchors { top: cabeza.bottom; bottom: parent.bottom; bottomMargin: 10; left: parent.left; right: parent.right; leftMargin: 7; rightMargin: 7 }
                    clip: true
                    interactive: contentHeight > height && tabla.raiz.llevada === null
                    boundsBehavior: Flickable.StopAtBounds
                    footer: Item { width: 1; height: tabla.raiz.ancha ? 0 : 76 }
                    delegate: Loader {
                        id: una
                        required property var modelData
                        width: ListView.view ? ListView.view.width : 0
                        sourceComponent: modelData.tipo === "periodo" ? periodo : tarjeta
                        Component { id: periodo; AgendaPeriodo { raiz: tabla.raiz; f: una.modelData } }
                        Component { id: tarjeta; AgendaTarjeta { raiz: tabla.raiz; f: una.modelData; compacta: true } }
                    }
                }
                DropArea {
                    id: suelta
                    readonly property string destino: columna.c.destino
                    readonly property var rueda: lista
                    readonly property var ruedaX: tabla
                    anchors.fill: parent
                    keys: ["agenda"]
                }
            }
        }
        AbstractButton {
            id: nueva
            visible: tabla.conNueva
            y: 6
            width: 50
            height: tira.height - 14
            focusPolicy: Qt.NoFocus
            background: Rectangle { radius: 12; color: nueva.hovered ? tema.sobre : "transparent"; border.color: tema.borde }
            contentItem: Item { Icono { anchors.horizontalCenter: parent.horizontalCenter; y: 12; width: 20; height: 20; nombre: "list-add"; color: tema.tenue } }
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: "Categorías"
            Accessible.name: "Categorías"
            onClicked: tabla.raiz.abrirCategorias("")
        }
    }
}
