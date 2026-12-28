#pragma once

#include "nombres.h"

#include <QList>
#include <QString>

// Qué hay que cambiar en el texto de una nota cuando otra (o ella misma) se renombra o se mueve.
struct Cambio {
    qsizetype desde = 0;
    qsizetype hasta = 0;
    QString nuevo;
};

struct Mudanza {
    QStringList antes;    // rutas de todas las notas
    QStringList despues;  // las mismas, con la nueva ruta en su sitio
    int movida = -1;
    Nombres nombresAntes;
    Nombres nombresDespues;
    QString raiz;         // para comprobar si existe un adjunto

    Mudanza(const QStringList &rutas, int nota, const QString &rutaNueva, const QString &raizBoveda);
};

QList<Cambio> cambiosDeEnlaces(const QString &texto, int nota, const Mudanza &m);
QString aplicar(const QString &texto, const QList<Cambio> &cambios);
