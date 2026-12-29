import QtQuick
import QtQuick.Controls.Basic
import DOCText

// El curso, mes a mes: cuanto más color, más cosas ese día. Tocar un día lleva a su mes.
Flickable {
    id: ano
    property var raiz
    property string dia: ""
    readonly property var meses: { raiz.modelo.version; return raiz.modelo.ano(dia) }
    readonly property int columnas: Math.max(1, Math.min(4, Math.floor(width / (tema.tactil ? 190 : 235))))
    readonly property real ancho: (width - 16) / columnas
    readonly property real casilla: Math.min(34, (ancho - 20) / 7)
    contentHeight: meses12.height + (raiz.ancha ? 20 : 90)
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ScrollBar {}
    Grid {
        id: meses12
        x: 8
        y: 6
        columns: ano.columnas
        Repeater {
            model: ano.meses
            Item {
                id: mes
                required property var modelData
                width: ano.ancho
                height: 30 + ano.casilla * 6 + 12
                Text { x: 10; height: 28; verticalAlignment: Text.AlignVCenter; text: mes.modelData.nombre; font.pixelSize: ano.raiz.fuente; font.weight: Font.DemiBold; color: tema.texto }
                DiasDelMes {
                    visible: mes.y + mes.height > ano.contentY && mes.y < ano.contentY + ano.height // los que se ven, y de una vez: son 365
                    x: 10
                    y: 30
                    width: ano.casilla * 7
                    height: ano.casilla * 6
                    dias: mes.modelData.dias
                    hueco: mes.modelData.hueco
                    oscuro: !tema.claro
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: e => {
                        const i = Math.floor((e.y - 30) / ano.casilla) * 7 + Math.floor((e.x - 10) / ano.casilla) - mes.modelData.hueco
                        ano.raiz.verMes(e.y > 30 && i >= 0 && i < mes.modelData.dias.length ? ano.raiz.modelo.mas(mes.modelData.dia, i) : mes.modelData.dia)
                    }
                }
            }
        }
    }
}
