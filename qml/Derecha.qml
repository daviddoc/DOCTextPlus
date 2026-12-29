import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Panel derecho: enlaces, esquema, etiquetas, snippets y personas.
Rectangle {
    id: panel

    required property var boveda
    property int cual: prefs.valor("derecha", 0)
    signal abrirNota(int nota, int linea, bool nueva)
    signal buscarEtiqueta(string etiqueta)
    signal salir()
    signal irALinea(int linea) // de la nota abierta
    signal insertarSnippet(int cual)
    signal insertarPersona(int cual)
    signal editar(int tipo, int cual) // tipo: 0 snippets, 1 personas; cual: -1, uno nuevo
    signal abrirArchivo(string nombre)
    signal menuTitulo(int linea) // del esquema
    signal renombrarEtiqueta(string etiqueta) // con su «#»

    function ver(n: int) {
        cual = n
        prefs.poner("derecha", n)
        filtro.clear()
        pedir()
    }
    function verYFiltrar(n: int) { ver(n); if (!tema.tactil) filtro.forceActiveFocus() }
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
            grandes: true
            opciones: [{ texto: "Enlaces", icono: "doc-cadena", solo: true }, { texto: "Esquema", icono: "doc-esquema", solo: true }, { texto: "Etiquetas", icono: "doc-etiqueta", solo: true },
                       { texto: "Snippets", icono: "doc-barra", solo: true }, { texto: "Personas", icono: "doc-persona", solo: true }]
            actual: panel.cual
            onElegida: n => panel.ver(n)
        }
        Campo {
            id: filtro
            busca: true
            resultados: filas
            onSalir: panel.salir()
            Layout.fillWidth: true
            Layout.margins: 8
            placeholderText: ["Buscar en los enlaces", "Buscar en el esquema", "Buscar etiquetas", "Buscar snippets", "Buscar personas"][panel.cual]
            onDisplayTextChanged: { panel.pedir(); filas.primera() }
        }
        Filas {
            id: filas
            buscador: filtro
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: panel.boveda.ficha
            conEtiquetas: panel.boveda.escribible
            onElegida: (tipo, titulo, nota, linea, otra) => {
                if (tipo === "etiqueta")
                    panel.buscarEtiqueta(titulo)
                else if (tipo === "titulo")
                    panel.irALinea(linea)
                else if (tipo === "snippet")
                    panel.insertarSnippet(linea)
                else if (tipo === "persona")
                    panel.insertarPersona(linea)
                else if (nota >= 0)
                    panel.abrirNota(nota, linea, otra)
            }
            onMenuPedido: (tipo, linea) => { if (tipo === "titulo") panel.menuTitulo(linea) }
            onEditar: (tipo, linea, titulo) => { if (tipo === "etiqueta") panel.renombrarEtiqueta(titulo); else panel.editar(tipo === "snippet" ? 0 : 1, linea) }
        }
        Rectangle { visible: pie.visible; Layout.fillWidth: true; implicitHeight: 1; color: tema.borde; opacity: 0.6 }
        RowLayout {
            id: pie
            visible: panel.cual >= 2
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 2
            Boton { visible: panel.cual > 2; text: panel.cual === 3 ? "Nuevo" : "Nueva"; icono: "list-add"; enabled: panel.boveda.datos.escribible; onClicked: panel.editar(panel.cual - 3, -1) }
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 6
                text: "En " + panel.boveda.datos.donde
                elide: Text.ElideRight
                font.pixelSize: 12
                color: tema.tenue
            }
            Boton {
                readonly property string archivo: { panel.boveda.datos.carpeta; return panel.cual === 2 ? "etiquetas.md" : panel.boveda.datos.nombreArchivo(panel.cual === 3 ? 0 : 1) }
                text: "Abrir " + archivo
                icono: "document-edit"
                soloIcono: true
                enabled: panel.boveda.datos.escribible
                onClicked: panel.abrirArchivo(archivo)
            }
        }
    }
    Connections {
        target: panel.boveda
        function onAbierta() { filtro.clear(); panel.pedir() }
    }
}
