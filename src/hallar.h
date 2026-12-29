#pragma once

#include "enlaces.h"

#include <QRegularExpression>

// Buscar y reemplazar, como en DOCText (web/src/core/findreplace.js y tags.js). Aquí no hay parecidos: solo lo que coincide.
struct Busca {
    QString texto, pone;
    bool caso = false;    // distinguir mayúsculas
    bool palabra = false; // completa
    bool regex = false;
};

// Sin texto, o si no es válida (y entonces «error» dice por qué), una expresión no válida.
QRegularExpression expresionDe(const Busca &b, QString *error = nullptr);
// Todo lo que coincide y lo que quedaría en su lugar. Con más de «tope», solo las primeras.
QList<Cambio> hallar(const QString &texto, const QRegularExpression &re, const Busca &b, int tope = 20000);

// Aplica los cambios. Las tablas que estaban alineadas y se tocan, quedan alineadas.
QString reemplazar(const QString &texto, const QList<Cambio> &cambios);

QString etiquetaLimpia(const QString &escrita); // sin «#»; vacía si no vale como etiqueta
bool esDeEtiqueta(const QString &una, const QString &madre); // ella misma o de las de dentro (madre/hija)
QList<Cambio> cambiosDeEtiqueta(const QString &texto, const QString &vieja, const QString &nueva);
