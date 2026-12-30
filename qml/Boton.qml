import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: boton
    property bool activo: false
    property bool relleno: false
    property bool elegido: false // el de varios que está puesto
    property string icono: "" // nombre de un icono de Breeze
    property bool soloIcono: false
    property string atajo: ""
    property bool mudo: false // sin letrero (por ejemplo, con su menú abierto)
    implicitHeight: tema.tactil ? 46 : 32
    implicitWidth: soloIcono ? (tema.tactil ? 44 : 32) : etiqueta.implicitWidth + 24 + (icono !== "" ? 26 : 0)
    focusPolicy: Qt.NoFocus
    Accessible.name: text
    Accessible.checked: elegido
    opacity: enabled ? 1 : 0.35
    ToolTip.visible: soloIcono && hovered && !mudo && !down && text !== ""
    ToolTip.delay: 700
    ToolTip.text: text + (atajo === "" ? "" : atajo.length === 1 ? "  (tecla " + atajo + ")" : "  " + atajo)
    contentItem: Item {
        Icono {
            visible: boton.icono !== ""
            nombre: boton.icono
            color: boton.relleno ? tema.sobreAcento : boton.activo || boton.elegido ? tema.acento : boton.hovered || !boton.soloIcono ? tema.texto : tema.tenue
            anchors.verticalCenter: parent.verticalCenter
            x: boton.soloIcono ? (parent.width - width) / 2 : 10
        }
        Text {
            id: etiqueta
            anchors { fill: parent; leftMargin: boton.icono !== "" ? 34 : 6; rightMargin: 6 }
            visible: !boton.soloIcono
            text: boton.text
            textFormat: Text.PlainText
            font.pixelSize: 14
            font.bold: boton.relleno
            color: boton.relleno ? tema.sobreAcento : tema.texto
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
    background: Rectangle {
        radius: 6
        color: boton.relleno ? (boton.down ? tema.pulsado : tema.acento)
             : boton.down ? tema.pulsado : boton.elegido || (boton.activo && !boton.soloIcono) ? tema.marcado : boton.hovered ? tema.sobre : "transparent"
    }
}
