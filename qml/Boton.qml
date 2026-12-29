import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: boton
    property bool activo: false
    property bool relleno: false
    property string icono: "" // nombre de un icono de Breeze
    property bool soloIcono: false
    implicitHeight: 48
    implicitWidth: soloIcono ? 42 : etiqueta.implicitWidth + 28 + (icono !== "" ? 28 : 0)
    focusPolicy: Qt.NoFocus
    opacity: enabled ? 1 : 0.4
    ToolTip.visible: soloIcono && hovered && text !== ""
    ToolTip.delay: 700
    ToolTip.text: text
    contentItem: Item {
        implicitHeight: 24
        Icono {
        id: dibujo
        visible: boton.icono !== ""
        nombre: boton.icono
        color: boton.relleno ? tema.sobreAcento : boton.activo ? tema.acento : tema.texto
        anchors.verticalCenter: parent.verticalCenter
        x: boton.soloIcono ? (parent.width - width) / 2 : 10
      }
      Text {
        id: etiqueta
        anchors { fill: parent; leftMargin: boton.icono !== "" ? 28 : 0 }
        visible: !boton.soloIcono
        text: boton.text
        font.pixelSize: 15
        font.bold: boton.activo || boton.relleno
        color: boton.relleno ? tema.sobreAcento : boton.activo ? tema.acento : tema.texto
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
      }
    }
    background: Rectangle {
        radius: boton.relleno ? 6 : 0
        color: boton.relleno ? (boton.down ? tema.pulsado : tema.acento)
             : boton.down ? tema.pulsado : boton.hovered ? tema.sobre : "transparent"
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 2
            color: tema.acento
            visible: boton.activo
        }
    }
}
