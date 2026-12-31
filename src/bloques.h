#pragma once

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

// Una nota partida en trozos para leerla: párrafos, títulos, filas de tabla… Cada uno se dibuja por su cuenta,
// y solo los que se ven. El Markdown lo entiende md4c; lo propio de Obsidian se añade aquí.
struct Tabla {
    QList<double> justos;  // lo que ocupa cada columna sin partir nada
    QList<double> minimos; // su palabra más larga
    QList<double> anchos;  // los que tocan ahora
    QStringList lados;     // «left», «center» o «right»
    int filas = 0;
};

struct Capa { // lo que rodea a un trozo por la izquierda: una lista, una cita, una llamada…
    int ancho = 0;
    QColor color;       // de la raya; sin color, no hay
    bool fondo = false;
    int id = 0;
    bool operator==(const Capa &o) const { return ancho == o.ancho && color == o.color && fondo == o.fondo && id == o.id; }
};

struct Bloque {
    enum Tipo { Texto, Titulo, Codigo, Fila, Raya, Imagen, Falta, Llamada, Nota, Propiedad };
    Tipo tipo = Texto;
    QString html;      // o el código, o la ruta de la imagen
    QString plano;     // código sin colores; destino de una nota incrustada
    int linea = 0, fin = 0; // en la nota, desde 0
    int nivel = 0;     // del título; ancho pedido de una imagen; fila de la tabla
    int arriba = 0;    // separación con el de antes
    QList<Capa> capas;
    QString marca;     // «•», «1.»
    QString cuenta;    // de un bloque contador: «120/280»
    int apuro = 0;     // y cómo va (ver contador::nivel)
    int casilla = -1;  // 0 sin marcar, 1 marcada
    bool deOtra = false; // viene de una nota incrustada: no se puede marcar
    int pliegue = -1;  // de una llamada que se pliega: cuál
    bool cerrada = false;
    std::shared_ptr<Tabla> tabla;
    QStringList celdas; // de una fila
    bool igual(const Bloque &o) const; // sin mirar en qué línea está
};

struct Colores {
    QColor texto, tenue, acento, enlace, positivo, neutro, negativo, codigo, resaltado;
};

struct Leyente { // cómo se busca lo que la nota nombra
    struct Destino {
        bool existe = false;
        QString ruta, encabezado;
    };
    std::function<Destino(const QString &destino, const QString &desde)> nota;
    std::function<QString(const QString &destino, const QString &desde)> adjunto; // archivo; vacío si no está
    std::function<QString(const QString &ruta)> texto;
    std::function<double(const QString &)> medir; // con la letra de las tablas
    Colores colores;
};

QList<Bloque> partirEnBloques(const QString &texto, const QString &ruta, const Leyente &l);
void repartir(Tabla &t, double ancho); // sus columnas en ese ancho
QString colorear(const QString &codigo, const QString &lenguaje, const Colores &c); // a HTML
