#pragma once

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>

// Anotar desde DOCTextPlus. Escribe en el formato común sin rehacer lo que ya hay: añade las líneas de la anotación nueva.
namespace anotar {

struct Escrito { // lo que pone la persona
    QString titulo, texto;
    int cat = 0;
    QDateTime ahora;
};
struct Audio : Escrito {
    QString archivo;      // solo el nombre
    qint64 ms = 0, duracion = 0;
};
struct Capitulo {
    QString titulo;
    int nivel = 1, pagina = 1; // en un texto, la línea
    bool repetido = false;     // hay otro con ese título: también cuenta dónde está
};
struct Sitio : Escrito { // en un PDF o en un texto
    QString archivo, cita; // sin cita: una nota de la página o de la línea
    bool esTexto = false;
    int pagina = 1;        // desde 1; en un texto, la línea
    int hasta = 0;         // en un texto, la última línea
    bool conIndice = false;
    QList<Capitulo> capitulos; // los del índice en los que está, del de fuera al de dentro
    // De la misma página, lo que va por debajo: las anotaciones (su id) y las secciones (su título).
    // En un texto, de todo él: las líneas apuntadas pueden ser viejas.
    QSet<QString> debajo, seccionesDebajo;
};

// «previo»: el .notas.md que ya hay, o vacío. Devuelve el nuevo; si no se puede, vacío y el porqué.
QString audio(const QString &previo, const Audio &a, QString *error);
QString documento(const QString &previo, const Sitio &p, QString *error);

// Los nombres de las categorías: los de «.doctext/categorias.md» sobre los de siempre.
QStringList nombres(const QString &carpetaDeDatos);

} // namespace anotar
