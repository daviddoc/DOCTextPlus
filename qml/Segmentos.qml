import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Varias opciones en una barra; una está elegida.
Rectangle {
    id: barra
    property var opciones: [] // [{ texto, icono, solo }]; «solo»: el texto, en un letrero
    property int actual: 0
    property bool grandes: false // los iconos
    signal elegida(int cual)

    implicitHeight: tema.tactil ? 48 : grandes ? 38 : 32
    radius: 8
    color: tema.cabecera
    RowLayout {
        anchors { fill: parent; margins: 2 }
        spacing: 2
        Repeater {
            model: barra.opciones
            Rectangle {
                id: opcion
                required property int index
                required property var modelData
                readonly property bool esta: barra.actual === index
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData.texto
                Accessible.selected: esta
                Accessible.onPressAction: barra.elegida(index)
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1 // todas iguales
                radius: 6
                color: esta ? tema.vista : raton.containsMouse ? tema.sobre : "transparent"
                Row {
                    anchors.centerIn: parent
                    spacing: 6
                    Icono {
                        visible: !!opcion.modelData.icono
                        nombre: opcion.modelData.icono || ""
                        width: barra.grandes ? 24 : 16
                        height: width
                        anchors.verticalCenter: parent.verticalCenter
                        color: opcion.esta ? (barra.grandes ? tema.acento : tema.texto) : tema.tenue
                    }
                    Text {
                        visible: !opcion.modelData.solo
                        text: opcion.modelData.texto
                        width: Math.min(implicitWidth, opcion.width - 8 - (opcion.modelData.icono ? 22 : 0))
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        color: opcion.esta ? tema.texto : tema.tenue
                    }
                }
                ToolTip.visible: !!modelData.solo && raton.containsMouse
                ToolTip.delay: 500
                ToolTip.text: modelData.texto
                MouseArea { id: raton; anchors.fill: parent; hoverEnabled: true; onClicked: barra.elegida(opcion.index) }
            }
        }
    }
}
