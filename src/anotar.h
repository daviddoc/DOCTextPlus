#pragma once

#include <QDateTime>
#include <QString>

// Anotar desde DOCTextPlus. Escribe en el formato común sin rehacer lo que ya hay: añade las líneas de la anotación nueva.
namespace anotar {

struct Audio {
    QString archivo;      // solo el nombre
    qint64 ms = 0, duracion = 0;
    QString titulo, texto; // lo que escribe la persona
    int cat = 0;
    QDateTime ahora;
};

// «previo»: el .notas.md que ya hay, o vacío. Devuelve el nuevo; si no se puede, vacío y el porqué.
QString audio(const QString &previo, const Audio &a, QString *error);

// Los nombres de las categorías: los de «.doctext/categorias.md» sobre los de siempre.
QStringList nombres(const QString &carpetaDeDatos);

} // namespace anotar
