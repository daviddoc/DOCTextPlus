import QtQuick
import QtQuick.Controls.Basic

// En qué formato y cómo. Recuerda lo último.
Dialogo {
    id: dlg
    property bool android: false
    property string ruta: ""
    property string texto: ""
    property string nombre: ""
    property string formato: "pdf"
    readonly property var formatos: ["pdf", "docx", "epub", "html"]
    readonly property bool conHoja: formato === "pdf" || formato === "docx"
    property bool carpeta: false // entera: un libro
    property int papel: 0
    property int margen: 1
    property int letra: 1
    signal exportado(var datos, bool compartir)

    titulo: "Exportar «" + nombre + "»"
    principal: botonExportar

    function pedir(cual: string, que: string, como: string, entera: bool) {
        carpeta = entera
        ruta = cual
        texto = que
        nombre = como
        const f = prefs.valor("exportar-como", "pdf")
        formato = entera ? "epub" : formatos.includes(f) ? f : "pdf"
        papel = prefs.valor("exportar-papel", 0)
        margen = prefs.valor("exportar-margen", 1)
        letra = prefs.valor("exportar-letra", 1)
        conTitulo.checked = prefs.valor("exportar-titulo", true)
        numeros.checked = prefs.valor("exportar-numeros", true)
        propiedades.checked = prefs.valor("exportar-propiedades", false)
        autor.text = prefs.valor("exportar-autor", "")
        idioma.text = prefs.valor("exportar-idioma", "es")
        open()
    }
    function hacer(compartir: bool) {
        Qt.inputMethod.commit()
        const idiomaPuesto = idioma.text.trim() || "es"
        const p = { como: carpeta ? prefs.valor("exportar-como", "pdf") : formato, idioma: idiomaPuesto, papel: papel, margen: margen, letra: letra, titulo: conTitulo.checked, numeros: numeros.checked, propiedades: propiedades.checked, autor: autor.text.trim() }
        for (const k in p)
            prefs.poner("exportar-" + k, p[k])
        close()
        exportado({ ruta: ruta, carpeta: carpeta, idioma: idiomaPuesto, texto: texto, titulo: nombre, formato: formato, autor: p.autor, conTitulo: p.titulo, propiedades: p.propiedades, numeros: p.numeros,
                    tumbada: papel === 1, margen: [10, 18, 25][margen], letra: [9.5, 11, 13][letra] }, compartir)
        texto = ""
    }
    onOpened: botonExportar.forceActiveFocus()

    component Rotulo: Text { font.pixelSize: 13; color: tema.tenue }
    component Eleccion: Column {
        id: eleccion
        property string rotulo: ""
        property alias opciones: barra.opciones
        property alias actual: barra.actual
        signal elegida(int cual)
        width: parent.width
        spacing: 4
        Rotulo { text: eleccion.rotulo; visible: text !== "" }
        Segmentos { id: barra; width: parent.width; onElegida: n => eleccion.elegida(n) }
    }

    Flickable {
        width: parent.width
        height: Math.min(contentHeight, dlg.parent ? dlg.parent.height - 210 : 400) // en el móvil tumbado se desplaza
        contentHeight: todo.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Column {
            id: todo
            width: parent.width
            spacing: 10
            Eleccion { visible: !dlg.carpeta; opciones: [{ texto: "PDF" }, { texto: "Word" }, { texto: "EPUB" }, { texto: "HTML" }]; actual: dlg.formatos.indexOf(dlg.formato); onElegida: n => dlg.formato = dlg.formatos[n] }
            Eleccion { visible: dlg.conHoja; rotulo: "Hoja A4"; opciones: [{ texto: "Vertical" }, { texto: "Horizontal" }]; actual: dlg.papel; onElegida: n => dlg.papel = n }
            Eleccion { visible: dlg.conHoja; rotulo: "Márgenes"; opciones: [{ texto: "Estrechos" }, { texto: "Normales" }, { texto: "Anchos" }]; actual: dlg.margen; onElegida: n => dlg.margen = n }
            Eleccion { visible: dlg.conHoja; rotulo: "Letra"; opciones: [{ texto: "Pequeña" }, { texto: "Normal" }, { texto: "Grande" }]; actual: dlg.letra; onElegida: n => dlg.letra = n }
            Text { visible: dlg.carpeta; width: parent.width; wrapMode: Text.Wrap; text: "Un libro (EPUB) con todas las notas de la carpeta y de las de dentro: cada nota, un capítulo. Los enlaces entre ellas funcionan."; font.pixelSize: 14; color: tema.tenue }
            Interruptor { id: conTitulo; visible: !dlg.carpeta; text: "Poner el nombre de la nota arriba" }
            Interruptor { id: numeros; visible: dlg.conHoja; text: "Numerar las páginas" }
            Interruptor { id: propiedades; text: "Incluir las propiedades" }
            Campo { id: autor; width: parent.width; placeholderText: "Autor (opcional)" }
            Column {
                visible: dlg.formato === "epub"
                width: parent.width
                spacing: 4
                Rotulo { text: "Idioma del libro (es, en, fr…)" }
                Campo { id: idioma; width: 90; maximumLength: 8 }
            }
        }
    }
    botones: [
        Boton { id: botonExportar; text: dlg.android ? "Guardar en…" : "Exportar…"; relleno: true; onClicked: dlg.hacer(false) },
        Boton { visible: dlg.android; text: "Compartir…"; onClicked: dlg.hacer(true) },
        Boton { text: "Cancelar"; onClicked: dlg.close() }
    ]
}
