import QtQuick

// Borde entre un panel y el centro: se arrastra para cambiar el ancho; doble clic, el de siempre.
Item {
    id: tirador
    property string clave: ""
    property int defecto: 260
    property int sentido: 1 // 1: el panel está a la izquierda; -1: a la derecha
    property int tope: 600
    property int medida: prefs.valor(clave, defecto)

    width: 1
    z: 5
    Rectangle { anchors.fill: parent; color: tema.borde; opacity: 0.6 }
    Rectangle { anchors.centerIn: parent; width: 3; height: parent.height; color: tema.acento; visible: zona.containsMouse || zona.pressed }
    MouseArea {
        id: zona
        anchors { fill: parent; leftMargin: -4; rightMargin: -4 }
        hoverEnabled: true
        cursorShape: Qt.SplitHCursor
        preventStealing: true
        property real desde: 0
        property int era: 0
        onPressed: e => { desde = mapToItem(null, e.x, 0).x; era = tirador.medida }
        onPositionChanged: e => {
            if (pressed)
                tirador.medida = Math.max(180, Math.min(tirador.tope, era + tirador.sentido * (mapToItem(null, e.x, 0).x - desde)))
        }
        onReleased: prefs.poner(tirador.clave, tirador.medida)
        onDoubleClicked: { tirador.medida = tirador.defecto; prefs.poner(tirador.clave, tirador.medida) }
    }
}
