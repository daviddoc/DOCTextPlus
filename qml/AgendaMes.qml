import QtQuick

// Un mes entero, con lo de cada día escrito dentro. Para pantallas anchas.
Item {
    id: mes
    property var raiz
    property string dia: ""
    readonly property string primero: dia.slice(0, 8) + "01"
    readonly property var dias: { raiz.modelo.version; return raiz.modelo.mes(primero) }
    readonly property int filas: dias.length > 35 && dias[35].mes !== Number(primero.slice(5, 7)) ? 5 : 6
    readonly property int caben: Math.max(1, Math.floor((rejilla.alto - 32) / 21))
    Row {
        id: letras
        x: 8
        Repeater { model: ["Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo"]; Text { required property string modelData; width: rejilla.ancho; height: 26; leftPadding: 8; verticalAlignment: Text.AlignVCenter; text: rejilla.ancho > 90 ? modelData : modelData.slice(0, 3); font.pixelSize: 12; color: tema.tenue } }
    }
    Grid {
        id: rejilla
        readonly property real ancho: (mes.width - 16) / 7
        readonly property real alto: (mes.height - 26 - 8) / mes.filas
        x: 8
        anchors.top: letras.bottom
        columns: 7
        Repeater {
            model: mes.filas * 7
            Rectangle {
                id: celda
                required property int index
                readonly property var d: mes.dias[index] || ({ dia: "", numero: 0, filas: [] })
                readonly property bool fuera: d.mes !== Number(mes.primero.slice(5, 7))
                readonly property int vistas: d.filas.length > mes.caben ? mes.caben - 1 : d.filas.length
                Accessible.role: Accessible.Cell
                Accessible.name: d.numero + (d.hoy ? ", hoy" : "") + (d.festivo ? ", festivo" : "") + (d.filas.length > 0 ? ", " + d.filas.length + (d.filas.length === 1 ? " cosa" : " cosas") : "")
                Accessible.selected: d.dia === mes.raiz.dia
                Accessible.onPressAction: { mes.raiz.enfocar(); mes.raiz.elegido = d.dia }
                width: rejilla.ancho
                height: rejilla.alto
                color: suelta.containsDrag ? tema.marcado : d.dia === mes.raiz.dia ? tema.sobre : d.finde || d.festivo ? Qt.tint(tema.vista, Qt.rgba(tema.ventana.r, tema.ventana.g, tema.ventana.b, 0.6)) : "transparent"
                border.width: suelta.containsDrag ? 2 : 1
                border.color: suelta.containsDrag ? tema.acento : Qt.tint(tema.vista, Qt.rgba(tema.borde.r, tema.borde.g, tema.borde.b, 0.55))
                opacity: fuera ? 0.45 : 1
                clip: true
                MouseArea { anchors.fill: parent; onClicked: { mes.raiz.enfocar(); mes.raiz.elegido = celda.d.dia } onDoubleClicked: mes.raiz.anadirEn({ dia: celda.d.dia, clase: "dia", destino: "" }) }
                Rectangle {
                    x: 4; y: 3
                    width: 24; height: 22; radius: 11
                    color: celda.d.hoy ? tema.acento : "transparent"
                    Text { anchors.centerIn: parent; text: celda.d.numero; font.pixelSize: 13; font.weight: celda.d.hoy ? Font.Bold : Font.Normal; color: celda.d.hoy ? tema.sobreAcento : celda.d.festivo ? tema.negativo : tema.texto }
                }
                Row { // los periodos, una raya cada uno; al lado se ve cuáles son
                    x: 32
                    y: 12
                    spacing: 3
                    Repeater { model: Math.min(3, celda.d.periodos || 0); Rectangle { width: 14; height: 4; radius: 2; color: mes.raiz.colores.evento; opacity: 0.75 } }
                }
                Column {
                    y: 28
                    x: 3
                    width: parent.width - 6
                    spacing: 2
                    Repeater {
                        model: celda.d.filas.slice(0, celda.vistas)
                        Rectangle {
                            id: ficha
                            required property var modelData
                            readonly property color tinte: mes.raiz.colores[modelData.clase] || tema.acento
                            Accessible.role: Accessible.ListItem
                            Accessible.name: [modelData.plano, modelData.hora].filter(x => x).join(", ")
                            Accessible.onPressAction: mes.raiz.editar(modelData.ln)
                            width: parent.width
                            height: 19
                            radius: 5
                            opacity: mes.raiz.llevada !== null && mes.raiz.llevada.ln === modelData.ln ? 0.35 : 1
                            color: Qt.tint(tema.vista, Qt.rgba(tinte.r, tinte.g, tinte.b, raton.containsMouse ? 0.38 : 0.2))
                            border.width: mes.raiz.marcada === modelData.ln && mes.raiz.conTeclas ? 1 : 0
                            border.color: tema.acento
                            Rectangle { width: 3; height: parent.height; radius: 1; color: ficha.tinte }
                            Text {
                                anchors { fill: parent; leftMargin: 7; rightMargin: 3 }
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: (ficha.modelData.hora !== "" ? ficha.modelData.hora + " " : "") + ficha.modelData.plano
                                font.pixelSize: 12
                                color: ficha.modelData.tarde ? tema.negativo : tema.texto
                            }
                            MouseArea {
                                id: raton
                                property point donde
                                property bool cogida: false
                                anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onPressed: e => { donde = Qt.point(e.x, e.y); cogida = false }
                                onPositionChanged: e => {
                                    if (pressedButtons & Qt.LeftButton && !cogida && Math.abs(e.x - donde.x) + Math.abs(e.y - donde.y) > 9) {
                                        cogida = true
                                        mes.raiz.coger(ficha.modelData)
                                    }
                                }
                                onClicked: e => {
                                    if (cogida)
                                        return
                                    mes.raiz.enfocar()
                                    if (e.button === Qt.RightButton)
                                        mes.raiz.abrirMenu(ficha.modelData)
                                    else
                                        mes.raiz.editar(ficha.modelData.ln)
                                }
                            }
                        }
                    }
                    Text { visible: celda.d.filas.length > celda.vistas; leftPadding: 7; text: "+" + (celda.d.filas.length - celda.vistas); font.pixelSize: 12; color: tema.tenue }
                }
                DropArea { id: suelta; readonly property string destino: "dia:" + celda.d.dia; anchors.fill: parent; keys: ["agenda"] }
            }
        }
    }
}
