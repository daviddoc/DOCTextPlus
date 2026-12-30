import QtQuick
import QtQuick.Controls.Basic

Switch {
    id: interruptor
    width: parent ? parent.width : implicitWidth
    padding: 0
    Accessible.name: text
    contentItem: Text {
        leftPadding: interruptor.indicator.width + 12
        text: interruptor.text
        wrapMode: Text.Wrap
        font.pixelSize: 15
        color: interruptor.enabled ? tema.texto : tema.tenue
        verticalAlignment: Text.AlignVCenter
    }
    indicator: Rectangle {
        y: (interruptor.height - height) / 2
        width: 44
        height: 24
        radius: 12
        color: interruptor.checked ? tema.acento : tema.borde
        Rectangle {
            x: interruptor.checked ? 22 : 2
            y: 2
            width: 20
            height: 20
            radius: 10
            color: "white"
        }
    }
}
