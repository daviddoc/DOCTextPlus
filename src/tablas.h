#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// Tablas Markdown: leerlas, cambiarlas y escribirlas con las columnas alineadas. Funciona igual que en DOCText.
namespace tablas {

using Leer = std::function<QString(int)>; // el texto de una línea, desde 0

struct Tabla {
    int primera = -1, ultima = -1;  // sus líneas en la nota
    QList<QStringList> filas;       // la 0 es el encabezado; la de guiones no está
    QStringList lados;              // de cada columna: "", "l", "c" o "r"
    int fila = 0, columna = 0;      // la celda del cursor
    bool vale() const { return primera >= 0; }
    int columnas() const { return int(lados.size()); }
};

// Una tabla escrita y dónde queda el cursor, contando desde su principio.
struct Escrita {
    QString texto;
    int ancla = 0, cursor = 0;
    bool vale = false;
};

bool esFila(const QString &linea);
QStringList partir(const QString &linea);
int columnaEn(const QString &linea, int caracter);

// La tabla que hay en esa línea, si la hay. Hacen falta un encabezado y su fila de guiones.
Tabla leer(const Leer &linea, int cuantas, int n, int caracter);
// La misma tabla, alineada. «caracter» es por dónde va el cursor en la línea «n»: sigue en la misma letra de su celda.
Escrita alinear(const Leer &linea, const Tabla &t, int n, int caracter);
// «elegidas»: filas que abarca la selección. «ocultas»: las que tapa el filtro. Sin «vale», no había nada que hacer.
Escrita operar(const QString &orden, Tabla t, QList<int> elegidas = {}, bool filtrada = false);
Escrita celdaSiguiente(Tabla t, int paso, const QSet<int> &ocultas = {}); // Tab
Escrita filaSiguiente(Tabla t, const QSet<int> &ocultas = {});            // Intro
Escrita rellenar(Tabla t, const QList<QStringList> &filas);               // pegar encima
QString nueva(QList<QStringList> filas);                                  // la primera es el encabezado

QString sinFormato(const QString &celda); // sin **, ==, [[ ]]…
QString paraExcel(const Tabla &t);        // tabulado
QString paraExcelHtml(const Tabla &t);    // con su formato
Tabla parte(const Tabla &t, int fila0, int fila1, int col0, int col1); // filas: 0, el encabezado
QList<QStringList> deTabulado(const QString &texto, QChar separador = QLatin1Char('\t'));
QList<QStringList> deCsv(const QString &texto); // vacío si no lo parece
QList<QStringList> deHtml(const QString &html); // la primera tabla que haya

bool cuadra(const QString &linea, const QString &filtro); // si esa fila se ve con ese filtro

} // namespace tablas
