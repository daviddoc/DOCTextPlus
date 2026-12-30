import QtQuick

// Un periodo: de quién es, cuánto queda y una barra con lo que ya ha pasado.
Item {
    id: periodo
    property var raiz
    property var f: null
    implicitHeight: 46
    Accessible.role: Accessible.ListItem
    Accessible.name: f ? "Periodo, " + [f.proyecto, f.texto, f.detalle].filter(x => x).join(", ") : ""
    Accessible.onPressAction: if (f) raiz.editar(f.ln)
    Rectangle { anchors { fill: parent; bottomMargin: 4 } radius: 10; color: periodo.f && periodo.raiz.marcada === periodo.f.ln && periodo.raiz.conTeclas ? tema.marcado : dedo.containsMouse ? tema.sobre : "transparent" }
    Text {
        id: rotulo
        anchors { left: parent.left; leftMargin: 8; right: cuanto.visible ? cuanto.left : parent.right; rightMargin: 8; top: parent.top; topMargin: 6 }
        text: periodo.f ? (periodo.f.proyecto !== "" ? "<font color=\"" + periodo.raiz.colores.proyecto + "\">" + periodo.f.proyecto.replace(/</g, "&lt;") + "</font>  " : "") + periodo.f.texto : ""
        textFormat: Text.StyledText
        elide: Text.ElideRight
        maximumLineCount: 1
        font.pixelSize: periodo.raiz.menor + 1
        color: tema.texto
    }
    Text { id: cuanto; anchors { right: parent.right; rightMargin: 8; baseline: rotulo.baseline } visible: periodo.width > 260; text: periodo.f ? periodo.f.detalle : ""; font.pixelSize: periodo.raiz.menor; color: tema.tenue }
    Rectangle {
        anchors { left: parent.left; leftMargin: 8; right: parent.right; rightMargin: 8; top: rotulo.bottom; topMargin: 6 }
        height: 5; radius: 3
        color: tema.borde
        Rectangle { height: parent.height; radius: 3; width: parent.width * (periodo.f ? periodo.f.avance : 0); color: periodo.raiz.colores.evento }
    }
    MouseArea {
        id: dedo
        anchors.fill: parent
        hoverEnabled: !tema.tactil
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: e => { periodo.raiz.enfocar(); if (e.button === Qt.RightButton) periodo.raiz.abrirMenu(periodo.f); else periodo.raiz.editar(periodo.f.ln) }
        onPressAndHold: periodo.raiz.abrirMenu(periodo.f)
    }
}
