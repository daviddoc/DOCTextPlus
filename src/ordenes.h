#pragma once

#include <QHash>
#include <QList>
#include <QString>

// Órdenes que cambian un trozo de texto entero. Como en DOCText (web/src/core/texto.js).
namespace ordenes {

QString unirLineas(const QString &texto);       // todas en una; las vacías se saltan
QString unirParrafos(const QString &texto);     // cada párrafo en una línea
QString quitarVacias(const QString &texto);
// «az», «za», «fecha» o «fecha-desc». Cada elemento va con lo que tenga debajo más sangrado, y las líneas en blanco hacen de frontera.
QString ordenar(const QString &texto, const QString &modo, int anio = 0);
QString comillas(const QString &texto, bool espanolas); // «» o "". No toca código, enlaces ni propiedades

bool pareceDePdf(const QString &texto);
struct Duda { // una palabra partida que también podría llevar guion
    QString conGuion, sinGuion;
    bool unir = true;
};
struct Limpio {
    QString texto;
    QList<Duda> dudas;
};
// «decisiones»: qué hacer con cada duda, por su número (verdadero: unir sin guion).
Limpio limpiarPdf(const QString &texto, bool quitarPaginas = true, const QHash<int, bool> &decisiones = {});

// «texto» con «bloque» añadido, separado por una línea en blanco: al final, o al principio (detrás de las propiedades).
QString anadido(const QString &texto, const QString &bloque, bool alFinal);

int comparar(const QString &a, const QString &b); // alfabético: sin tildes ni mayúsculas, la ñ tras la n y los números por su valor

} // namespace ordenes
