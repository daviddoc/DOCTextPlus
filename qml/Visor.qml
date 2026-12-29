import QtQuick
import QtQuick.Controls.Basic

// Una imagen de la bóveda, a toda la ventana. Un clic la pone a su tamaño real o entera; Esc cierra.
Popup {
    id: visor
    property string archivo: "" // la ruta entera
    property string ruta: ""    // la de la bóveda; vacía si no es de ella
    property bool real: false
    property bool compartible: false
    signal fuera(string archivo)
    signal copiar(string ruta)
    signal compartir(string archivo)
    signal comoTexto(string archivo)

    function ver(cual: string, suya: string) {
        archivo = cual
        ruta = suya
        real = false
        open()
    }
    x: 0
    y: 0
    width: parent.width
    height: parent.height
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    onClosed: foto.source = "" // suelta la memoria
    onAboutToShow: foto.source = "file://" + (archivo.startsWith("/") ? "" : "/") + archivo.split("/").map(encodeURIComponent).join("/")
    background: Rectangle { color: tema.vista; opacity: 0.97 }

    Rectangle {
        id: arriba
        width: parent.width
        height: tema.tactil ? 52 : 44
        z: 1
        color: tema.cabecera
        Text {
            anchors { left: parent.left; leftMargin: 14; right: ordenes.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
            text: visor.archivo.slice(visor.archivo.lastIndexOf("/") + 1) + (foto.sourceNatural !== "" ? "   ·   " + foto.sourceNatural : "")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: 14
            color: tema.texto
        }
        Row {
            id: ordenes
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            Boton { visible: /\.svg$/i.test(visor.archivo); text: "Editar como texto"; icono: "document-edit"; soloIcono: true; onClicked: { visor.close(); visor.comoTexto(visor.archivo) } }
            Boton { visible: visor.ruta !== ""; text: "Copiar el enlace"; icono: "insert-link"; soloIcono: true; onClicked: visor.copiar(visor.ruta) }
            Boton { visible: visor.compartible; text: "Compartir"; icono: "document-share"; soloIcono: true; onClicked: visor.compartir(visor.archivo) }
            Boton { text: "Abrir con otro programa"; icono: "document-open"; soloIcono: true; onClicked: visor.fuera(visor.archivo) }
            Boton { text: "Cerrar"; icono: "window-close"; soloIcono: true; onClicked: visor.close() }
        }
    }
    Flickable {
        id: zona
        anchors { fill: parent; topMargin: arriba.height }
        clip: true
        contentWidth: Math.max(width, foto.width)
        contentHeight: Math.max(height, foto.height)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ScrollBar.horizontal: ScrollBar {}
        Image {
            id: foto
            property size natural: Qt.size(0, 0)
            readonly property string sourceNatural: status === Image.Ready ? implicitWidth + " × " + implicitHeight : ""
            readonly property real cabe: status === Image.Ready ? Math.min(1, (zona.width - 16) / Math.max(1, implicitWidth), (zona.height - 16) / Math.max(1, implicitHeight)) : 1
            anchors.centerIn: parent
            width: implicitWidth * (visor.real ? 1 : cabe)
            height: implicitHeight * (visor.real ? 1 : cabe)
            asynchronous: true
            cache: false
            mipmap: true
            fillMode: Image.PreserveAspectFit
        }
        TapHandler { onTapped: visor.real = !visor.real }
    }
    Text {
        anchors.centerIn: parent
        visible: foto.status !== Image.Ready
        text: foto.status === Image.Error ? "No se puede enseñar esta imagen aquí." : "Abriendo…"
        font.pixelSize: 15
        color: tema.tenue
    }
}
