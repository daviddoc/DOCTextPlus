import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Panel derecho: enlaces, esquema y etiquetas.
Rectangle {
    id: panel

    required property var boveda
    property int cual: prefs.valor("derecha", 0)
    signal abrirNota(int nota, int linea)
    signal buscarEtiqueta(string etiqueta)
    signal salir()
    signal irALinea(int linea) // de la nota abierta

    function ver(n: int) {
        cual = n
        prefs.poner("derecha", n)
        filtro.clear()
        pedir()
    }
    function pedir() { boveda.verFicha(cual, filtro.displayText) }
    Component.onCompleted: pedir()

    color: tema.ventana
    ColumnLayout {
        anchors { fill: parent; topMargin: 8 }
        spacing: 0
        Segmentos {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            opciones: [{ texto: "Enlaces" }, { texto: "Esquema" }, { texto: "Etiquetas" }]
            actual: panel.cual
            onElegida: n => panel.ver(n)
        }
        Campo {
            id: filtro
            busca: true
            onSalir: panel.salir()
            Layout.fillWidth: true
            Layout.margins: 8
            placeholderText: ["Filtrar enlaces…", "Filtrar el esquema…", "Filtrar etiquetas…"][panel.cual]
            onDisplayTextChanged: panel.pedir()
        }
        Filas {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: panel.boveda.ficha
            onElegida: (tipo, titulo, nota, linea) => {
                if (tipo === "etiqueta")
                    panel.buscarEtiqueta(titulo)
                else if (tipo === "titulo")
                    panel.irALinea(linea)
                else if (nota >= 0)
                    panel.abrirNota(nota, linea)
            }
        }
    }
    Connections {
        target: panel.boveda
        function onAbierta() { filtro.clear(); panel.pedir() }
    }
}
