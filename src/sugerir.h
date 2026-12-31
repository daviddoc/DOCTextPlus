#pragma once

#include "datos.h"
#include "indice.h"

#include <QDate>
#include <QList>
#include <QString>

// Lo que se ofrece al escribir «[[», «#», «@» o «/». No toca nada: solo dice qué se puede poner.
struct Sugerencia {
    QString titulo, detalle;
    QString tipo;      // nota, titulo, etiqueta, fecha, persona, llamada, bloque o snippet
    QString texto;     // lo que se escribe
    QString accion;    // o lo que se hace (ver Ayudas::formato)
    int atras = 0;     // cuánto antes del final queda el cursor
    bool cierra = false; // va dentro de [[ ]]: si ya están cerrados, no se repiten
};

struct Contexto {
    QString antes;           // la línea hasta el cursor
    QChar despues;           // la letra siguiente; nula al final
    bool pedido = false;     // se ha pedido a propósito, no por escribir
    int nota = -1;           // en la que se escribe
    QDate hoy = QDate::currentDate();
    QString hora;
    QString fecha; // cómo se escriben; vacío, 2026-12-31
    QList<Encabezado> titulos; // los de esa nota
};

struct Sugerencias {
    int desde = -1; // qué parte de «antes» se sustituye
    QList<Sugerencia> lista;
};

Sugerencias sugerir(const Contexto &c, const Indice *indice, const QList<Etiqueta> &etiquetas, const Datos &datos);

// Fechas dichas con palabras: «mañana», «viernes», «en 3 semanas», «15/3».
QList<std::pair<QString, QDate>> fechasPara(const QString &escrito, const QDate &hoy);
