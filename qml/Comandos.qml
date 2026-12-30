import QtQuick

// Todas las órdenes del programa: las usan la paleta, los atajos y los ajustes.
// Cada una: { id, nombre, atajo, hacer, cuando } y, si acaso, «estado» (cómo está ahora) y «otro» (un segundo atajo, fijo). Los «id» y los atajos son los de DOCText.
Item {
    id: comandos

    required property var teclas
    property var lista: []
    property bool enPausa: false // mientras se elige un atajo nuevo

    function atajoDe(c: var): string {
        const propio = teclas.cambiados[c.id]
        return propio !== undefined ? propio : (c.atajo || "")
    }
    function disponible(c: var): bool { return !c.cuando || !!c.cuando() }
    function buscar(id: string): var { return lista.find(c => c.id === id) || null }
    function bonito(c: var): string { return teclas.bonito(atajoDe(c)) }
    // La orden que ya usa ese atajo, o null.
    function duenaDe(atajo: string, salvo: string): var {
        return lista.find(c => c.id !== salvo && atajoDe(c) === atajo) || null
    }
    // El segundo atajo vale mientras no se le dé a otra orden.
    Instantiator {
        model: comandos.lista.filter(c => c.otro)
        delegate: Shortcut {
            required property var modelData
            sequence: modelData.otro
            enabled: !comandos.enPausa && comandos.duenaDe(modelData.otro, "") === null && comandos.disponible(modelData)
            onActivated: modelData.hacer()
        }
    }

    Instantiator {
        model: comandos.lista
        delegate: Shortcut {
            required property var modelData
            sequence: comandos.atajoDe(modelData)
            context: Qt.WindowShortcut
            enabled: !comandos.enPausa && sequence.toString() !== "" && comandos.disponible(modelData)
            onActivated: modelData.hacer()
        }
    }
}
