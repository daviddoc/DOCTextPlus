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
    QStringList despues;  // las mismas, con las rutas nuevas en su sitio
    Nombres nombresAntes;
    Nombres nombresDespues;
    QString raiz;         // para comprobar si existe un adjunto
    QString carpetaAntes, carpetaDespues; // si lo que se muda es una carpeta entera

    QString archivoAntes, archivoDespues; // o un archivo que no es una nota
    bool porNombre = false;    // «archivoAntes» es el que se encuentra solo por su nombre
    bool nombreLibre = true;   // el nombre nuevo no lo tiene ningún otro
    int anotaciones = -1;      // la nota «documento.ext.notas.md» que acompaña a lo que se muda
    QString fuenteAntes, fuenteDespues; // el nombre del documento, que ella guarda en «fuente»

    // «desde» y «hasta»: una nota (con extensión) o una carpeta.
    Mudanza(const QStringList &rutas, const QString &desde, const QString &hasta, const QString &raizBoveda);
    // Un adjunto o un archivo de texto.
    static Mudanza deArchivo(const QStringList &rutas, const QString &desde, const QString &hasta, const QString &raizBoveda, bool porNombre, bool nombreLibre);

    bool seMuda(int nota) const { return antes[nota] != despues[nota]; }
    QString nueva(const QString &ruta) const; // dónde queda un archivo cualquiera
    bool esElArchivo(const QString &destino, const QString &carpeta) const; // si un enlace escrito así lleva a él
    bool existe(const QString &ruta) const;   // en su sitio de antes o en el de después
};

QList<Cambio> cambiosDeEnlaces(const QString &texto, int nota, const Mudanza &m);
QString aplicar(const QString &texto, const QList<Cambio> &cambios);
