import QtQuick

// Dónde estás: carpetas, nota y encabezados de la sección del cursor. Cada trozo lleva a su sitio.
Rectangle {
    id: barra
    property string ruta: ""
    property string titulo: "" // si es un archivo de fuera: sin carpetas
    property var secciones: []
    signal carpetaPulsada(string carpeta)
    signal notaPulsada()
    signal seccionPulsada(int linea)

    readonly property var trozos: {
        if (ruta === "")
            return []
        const p = titulo !== "" ? [titulo] : ruta.split("/"), r = []
        for (let i = 0; i + 1 < p.length; ++i)
            r.push({ texto: p[i], tipo: "carpeta", dato: p.slice(0, i + 1).join("/") })
        r.push({ texto: p[p.length - 1].replace(/\.(md|markdown)$/i, ""), tipo: "nota", dato: "" })
        for (const s of secciones)
            r.push({ texto: s.texto, tipo: "seccion", dato: s.linea })
        return r
    }

    implicitHeight: 28
    color: tema.vista
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
    Flickable {
        id: carril
        anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
        contentWidth: fila.width
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Row {
            id: fila
            height: parent.height
            onWidthChanged: carril.contentX = Math.max(0, width - carril.width) // lo más concreto, a la vista
            Repeater {
                model: barra.trozos
                Row {
                    id: trozo
                    required property int index
                    required property var modelData
                    height: fila.height
                    Text {
                        visible: trozo.index > 0
                        anchors.verticalCenter: parent.verticalCenter
                        text: "›"
                        leftPadding: 5
                        rightPadding: 5
                        font.pixelSize: 13
                        color: tema.tenue
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, 320)
                        text: trozo.modelData.texto
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        font.bold: trozo.modelData.tipo === "nota"
                        font.underline: raton.containsMouse
                        color: trozo.modelData.tipo === "nota" || raton.containsMouse ? tema.texto : tema.tenue
                        MouseArea {
                            id: raton
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                const t = trozo.modelData
                                if (t.tipo === "carpeta")
                                    barra.carpetaPulsada(t.dato)
                                else if (t.tipo === "nota")
                                    barra.notaPulsada()
                                else
                                    barra.seccionPulsada(t.dato)
                            }
                        }
                    }
                }
            }
        }
    }
}
