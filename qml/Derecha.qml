import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Panel derecho: enlaces, esquema, etiquetas, snippets, personas y anotaciones.
Rectangle {
    id: panel

    required property var boveda
    property int cual: prefs.valor("derecha", 0)
    readonly property bool enAnotaciones: cual === 5
    property string deLaPestana: "" // el documento abierto, entero
    property string delAudio: ""
    property bool anotable: false
    signal compartirPedido(string archivo)
    signal guardarPedido(string archivo)
    signal importarPedido(string archivo)
    signal anotarPedido(int que) // 0 el PDF, 1 el audio
    function senalarAnotacion(id: string) { Qt.callLater(() => { if (anotaciones.item) anotaciones.item.senalar(id) }) }
    signal sitioPedido(string archivo, string ancla, string cita)
    signal pestanaPedida(string archivo, int linea)
    signal enlacePedido(string enlace)
    signal aviso(string texto, var deshacer, bool grave)
    function verAnotaciones(archivo: string) { ver(5); if (anotaciones.item) { anotaciones.item.verDe(archivo); if (!tema.tactil) anotaciones.item.enfocar() } }
    function mirarAnotaciones() { if (anotaciones.item) anotaciones.item.mirar() }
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
    function verYFiltrar(n: int) { ver(n); if (!tema.tactil) { if (enAnotaciones && anotaciones.item) anotaciones.item.enfocar(); else filtro.forceActiveFocus() } }
    function pedir() { if (!enAnotaciones) boveda.verFicha(cual, filtro.displayText) }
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
                       { texto: "Snippets", icono: "doc-barra", solo: true }, { texto: "Personas", icono: "doc-persona", solo: true }, { texto: "Anotaciones", icono: "draw-highlight", solo: true }]
            actual: panel.cual
            onElegida: n => panel.ver(n)
        }
        Campo {
            id: filtro
            visible: !panel.enAnotaciones
            busca: true
            resultados: filas
            onSalir: panel.salir()
            Layout.fillWidth: true
            Layout.margins: 8
            placeholderText: ["Buscar en los enlaces", "Buscar en el esquema", "Buscar etiquetas", "Buscar snippets", "Buscar personas", ""][panel.cual]
            onDisplayTextChanged: { panel.pedir(); filas.primera() }
        }
        Filas {
            id: filas
            visible: !panel.enAnotaciones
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
        Loader { // solo mientras se ve
            id: anotaciones
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: panel.enAnotaciones
            active: panel.enAnotaciones && panel.visible
            sourceComponent: PanelAnotaciones {
                boveda: panel.boveda
                deLaPestana: panel.deLaPestana
                delAudio: panel.delAudio
                anotable: panel.anotable
                onCompartirPedido: archivo => panel.compartirPedido(archivo)
                onImportarPedido: archivo => panel.importarPedido(archivo)
                onGuardarPedido: archivo => panel.guardarPedido(archivo)
                onAnotarPedido: que => panel.anotarPedido(que)
                onSitioPedido: (archivo, ancla, cita) => panel.sitioPedido(archivo, ancla, cita)
                onPestanaPedida: (archivo, linea) => panel.pestanaPedida(archivo, linea)
                onEnlacePedido: enlace => panel.enlacePedido(enlace)
                onAviso: (texto, deshacer, grave) => panel.aviso(texto, deshacer, grave)
                onSalir: panel.salir()
            }
        }
        Rectangle { visible: pie.visible; Layout.fillWidth: true; implicitHeight: 1; color: tema.borde; opacity: 0.6 }
        RowLayout {
            id: pie
            visible: panel.cual >= 2 && !panel.enAnotaciones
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
