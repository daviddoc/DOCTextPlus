import QtQuick
import QtQuick.Controls.Basic

// La letra de las notas: las que hay en el equipo, escritas con ellas mismas.
Dialogo {
    id: dlg
    property var boveda
    property var todas: []
    property var filas: []
    anchura: 560
    titulo: "Letra de las notas"
    mensaje: "Con las marcadas «ancho fijo», las tablas se ven alineadas."

    function filtrar() {
        const q = campo.displayText.trim()
        filas = q === "" ? todas : todas.map(f => ({ f, n: boveda.puntos(q, f) })).filter(x => x.n >= 0).sort((a, b) => b.n - a.n).map(x => x.f)
        vista.primera()
    }
    onAboutToShow: { todas = tema.fuentes(); campo.clear(); filtrar() }
    onOpened: if (!tema.tactil) campo.forceActiveFocus()
    Campo {
        id: campo
        busca: true
        conIntro: displayText !== ""
        width: parent.width
        placeholderText: "Buscar una letra"
        resultados: vista
        onDisplayTextChanged: dlg.filtrar()
        onSalir: dlg.close()
    }
    ListaBuscada {
        id: vista
        objectName: "fuentes"
        buscador: campo
        width: parent.width
        height: Math.min(contentHeight, Math.max(160, (dlg.parent ? dlg.parent.height : 600) * 0.5))
        model: dlg.filas
        onElegidaFila: i => { tema.letraEditor = dlg.filas[i]; dlg.close() }
        delegate: Rectangle {
            id: fila
            required property int index
            required property string modelData
            readonly property bool puesta: tema.letraEditor === modelData
            width: ListView.view.width - 8
            height: tema.tactil ? 50 : 40
            radius: 6
            color: vista.senalada === index ? (vista.activeFocus ? tema.pulsado : tema.marcado) : raton.containsMouse ? tema.sobre : "transparent"
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData
            Accessible.onPressAction: vista.elegidaFila(index, false)
            Text { anchors { left: parent.left; leftMargin: 10; right: pie.left; rightMargin: 10; verticalCenter: parent.verticalCenter } text: fila.modelData; elide: Text.ElideRight; font.family: fila.modelData; font.pixelSize: 16; font.bold: fila.puesta; color: fila.puesta ? tema.acento : tema.texto }
            Text { id: pie; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: (tema.anchoFijo(fila.modelData) ? "ancho fijo" : "") + (fila.puesta ? "  ✓" : ""); font.pixelSize: 12; color: tema.tenue }
            MouseArea { id: raton; anchors.fill: parent; hoverEnabled: !tema.tactil; onClicked: vista.elegidaFila(fila.index, false) }
        }
    }
    Text { visible: dlg.filas.length === 0; text: "No hay ninguna así."; font.pixelSize: 14; color: tema.tenue }
    botones: Boton { text: "Cerrar"; relleno: true; onClicked: dlg.close() }
}
