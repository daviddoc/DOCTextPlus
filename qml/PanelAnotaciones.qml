import QtQuick
import QtQuick.Controls.Basic
import DOCText

// Las anotaciones del documento que se tiene delante, del audio que suena o de cualquiera de la bóveda.
FocusScope {
    id: raiz

    required property var boveda
    property string deLaPestana: "" // el documento abierto, entero
    property string delAudio: ""    // lo que hay en el reproductor
    property bool anotable: false
    signal compartirPedido(string archivo)
    signal guardarPedido(string archivo)
    signal importarPedido(string archivo)
    signal anotarPedido(int que)
    signal sitioPedido(string archivo, string ancla, string cita)
    signal pestanaPedida(string archivo, int linea) // linea: -1, su vista; si no, el texto por ahí
    signal enlacePedido(string enlace)
    signal aviso(string texto, var deshacer, bool grave)
    signal salir()

    property int que: 0 // 0 documento, 1 audio, 2 todos
    property string elegido: "" // de «todos»
    readonly property string visto: que === 2 ? elegido : que === 1 ? delAudio : deLaPestana
    onDelAudioChanged: if (delAudio === "" && que === 1) que = 0
    Component.onCompleted: if (deLaPestana === "" && delAudio !== "") que = 1

    function ver(n: int) {
        que = n
        elegido = ""
        if (n === 2)
            panel.listar()
    }
    function verDe(archivo: string) { // el del audio, el de la pestaña o, si no es ninguno, el que sea
        que = archivo === delAudio ? 1 : archivo === deLaPestana ? 0 : 2
        elegido = que === 2 ? archivo : ""
        panel.mirar()
    }
    function mirar() { panel.mirar() } // puede que ahora sí haya
    function enfocar() {
        if (cuerpo.item)
            cuerpo.item.enfocar()
        else if (eligiendo)
            buscar.enfocarTodo()
    }
    function senalar(id: string) { if (cuerpo.item) cuerpo.item.senalar(id) }
    readonly property bool eligiendo: que === 2 && elegido === ""
    function corto(a: string): string { return a.slice(a.lastIndexOf("/") + 1) }

    FuenteDeAnotaciones {
        id: panel
        boveda: raiz.boveda
        archivo: raiz.visto
        onFallo: texto => raiz.aviso(texto, null, true)
    }
    VistaAnotaciones {
        id: anotadas
        suelta: true
        documento: panel.documento
        boveda: raiz.boveda
        activa: true
    }
    Connections {
        target: raiz.boveda
        enabled: raiz.que === 2
        function onCambioIndice() { panel.listar() }
    }

    Segmentos {
        id: fichas
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
        readonly property var cuales: raiz.delAudio !== "" ? [0, 1, 2] : [0, 2]
        opciones: cuales.map(n => ({ texto: ["Documento", "Audio", "Todos"][n] }))
        actual: cuales.indexOf(raiz.que)
        onElegida: i => { raiz.ver(cuales[i]); if (!tema.tactil) Qt.callLater(raiz.enfocar) }
    }
    Item {
        id: cabeza
        anchors { left: parent.left; right: parent.right; top: fichas.bottom; leftMargin: 8; rightMargin: 8; topMargin: visible ? 4 : 0 }
        visible: raiz.visto !== ""
        height: visible ? (tema.tactil ? 44 : 32) : 0
        Boton {
            id: atras
            visible: raiz.que === 2
            width: visible ? implicitWidth : 0
            soloIcono: true
            icono: "go-previous"
            text: "Todos los que tienen anotaciones"
            onClicked: { raiz.ver(2); raiz.enfocar() }
        }
        Text {
            anchors { left: atras.right; leftMargin: 4; right: nueva.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
            text: raiz.corto(raiz.visto)
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: tema.texto
        }
        Boton {
            id: nueva
            anchors.right: abrir.left
            visible: raiz.que === 1 || (raiz.que === 0 && raiz.anotable)
            width: visible ? implicitWidth : 0
            soloIcono: true
            icono: "document-edit"
            text: raiz.que === 1 ? "Anotar este momento" : "Anotar lo seleccionado (o por donde vas)"
            onClicked: raiz.anotarPedido(raiz.que)
        }
        Boton {
            id: abrir
            anchors.right: masCosas.left
            visible: anotadas.es
            width: visible ? implicitWidth : 0
            soloIcono: true
            icono: "document-open"
            text: "Abrirlas en una pestaña"
            onClicked: raiz.pestanaPedida(raiz.visto, -1)
        }
        Boton {
            id: masCosas
            anchors.right: parent.right
            soloIcono: true
            icono: "view-more-horizontal"
            text: "Repasar e importar"
            mudo: menu.visible
            onClicked: menu.popup(masCosas, masCosas.width - menu.width, masCosas.height)
        }
        Menus {
            id: menu
            tope: raiz.width
            Opcion { text: "Repasar las de repetir (" + anotadas.repetir + ")"; visible: anotadas.es; enabled: anotadas.repetir > 0; onTriggered: if (cuerpo.item) cuerpo.item.repasar(false) }
            Opcion { text: "Repasar todo lo pendiente"; visible: anotadas.es; onTriggered: if (cuerpo.item) cuerpo.item.repasar(true) }
            Opcion { text: "Importar notas…"; onTriggered: raiz.importarPedido(raiz.visto) }
        }
    }

    Item { // las de un documento de la nube
        id: aparte
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        visible: cuerpo.active && raiz.boveda.notasAparte(raiz.visto)
        height: visible ? Math.max(46, dice.implicitHeight + 12) : 0
        Rectangle { width: parent.width; height: 1; color: tema.borde; opacity: 0.6 }
        Text {
            id: dice
            anchors { left: parent.left; leftMargin: 10; right: llevar.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
            text: "Guardadas dentro de DOCTextPlus"
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: tema.tenue
        }
        Row {
            id: llevar
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            visible: Qt.platform.os === "android"
            Boton { soloIcono: true; icono: "document-save"; text: "Guardarlas en otro sitio"; onClicked: raiz.guardarPedido(raiz.visto) }
            Boton { soloIcono: true; icono: "document-share"; text: "Compartirlas"; onClicked: raiz.compartirPedido(raiz.visto) }
        }
    }
    Loader {
        id: cuerpo
        anchors { left: parent.left; right: parent.right; top: cabeza.bottom; bottom: aparte.top }
        active: anotadas.es && !raiz.eligiendo
        sourceComponent: Anotaciones {
            modelo: anotadas
            enPanel: true
            // El original es el de al lado, se llame como se llame dentro.
            onAbrirPedido: (archivo, ancla, cita) => raiz.sitioPedido(raiz.visto, ancla, cita)
            onTextoPedido: linea => raiz.pestanaPedida(raiz.visto, linea)
            onEnlacePedido: enlace => raiz.enlacePedido(enlace)
            onAviso: (texto, conDeshacer, grave) => raiz.aviso(texto, conDeshacer ? () => anotadas.deshacer() : null, grave)
            onSalir: raiz.salir()
        }
    }
    Text {
        visible: !cuerpo.active && !raiz.eligiendo
        anchors { left: parent.left; right: parent.right; top: cabeza.bottom; margins: 16 }
        wrapMode: Text.Wrap
        font.pixelSize: 14
        color: tema.tenue
        text: raiz.visto === "" ? "No hay ningún documento abierto."
            : panel.documento ? "Su archivo de notas no es del formato común."
            : raiz.que === 1 ? "Todavía no tiene anotaciones. Pulsa el lápiz para hacer la primera."
            : raiz.que === 0 && raiz.anotable ? "Todavía no tiene anotaciones. Selecciona un texto y anótalo, o pulsa el lápiz para anotar por donde vas." : "Todavía no tiene anotaciones."
    }

    Campo {
        id: buscar
        visible: raiz.eligiendo
        anchors { left: parent.left; right: parent.right; top: fichas.bottom; margins: 8 }
        busca: true
        resultados: todos
        placeholderText: "Buscar documentos anotados"
        onDisplayTextChanged: todos.primera()
        onSalir: raiz.salir()
    }
    ListaBuscada {
        id: todos
        objectName: "documentosAnotados"
        visible: raiz.eligiendo
        anchors { left: parent.left; right: parent.right; top: buscar.bottom; bottom: parent.bottom; margins: 8 }
        buscador: buscar
        model: {
            if (!raiz.eligiendo)
                return []
            const q = buscar.displayText.trim()
            if (q === "")
                return panel.lista
            return panel.lista.map(d => ({ d: d, p: raiz.boveda.puntos(q, d.nombre) })).filter(x => x.p >= 0).sort((a, b) => b.p - a.p).map(x => x.d)
        }
        onElegidaFila: i => { raiz.elegido = model[i].archivo; Qt.callLater(raiz.enfocar) }
        delegate: Rectangle {
            id: uno
            required property int index
            required property var modelData
            width: ListView.view.width
            height: letras.height + (tema.tactil ? 18 : 12)
            radius: 6
            color: todos.senalada === index ? tema.marcado : sobre.containsMouse ? tema.sobre : "transparent"
            Column {
                id: letras
                anchors { left: parent.left; leftMargin: 8; right: numero.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                Text { width: parent.width; text: uno.modelData.nombre; textFormat: Text.PlainText; elide: Text.ElideMiddle; font.pixelSize: 14; color: tema.texto }
                Text {
                    width: parent.width
                    text: [({ audio: "Audio", pdf: "PDF", epub: "EPUB", texto: "Texto" })[uno.modelData.tipo] || "", uno.modelData.carpeta, uno.modelData.repetir > 0 ? uno.modelData.repetir + " para repetir" : ""].filter(x => x !== "").join("  ·  ")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: tema.tenue
                }
            }
            Text { id: numero; anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                text: uno.modelData.cuantas; font.pixelSize: 13; color: tema.tenue }
            MouseArea { id: sobre; anchors.fill: parent; hoverEnabled: true; onClicked: todos.elegidaFila(uno.index, false) }
        }
        Text {
            visible: todos.count === 0
            x: 8; y: 8
            width: parent.width - 16
            wrapMode: Text.Wrap
            text: panel.listando ? "Buscando…" : buscar.displayText !== "" ? "Nada coincide" : "Ningún archivo de la bóveda tiene anotaciones."
            font.pixelSize: 14
            color: tema.tenue
        }
    }
}
