#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// Tarjetas de estudio en un .csv, como en DOCText: con columnas de pregunta y respuesta (el de NotebookLM, uno propio…)
// o el que exportan Anki y NotebookLM, con líneas «#» delante y HTML dentro. Al cambiar algo solo se toca ese trozo del archivo.
namespace mazo {

enum Columna { Pregunta, Opciones, Correcta, Explicacion, Pista, Claves, Tambien, Tipo, Cuantas };
QString nombreDe(Columna c);

struct Campo { int a = 0, b = 0; QString valor; }; // dónde está escrito, con sus comillas
struct Renglon { int a = 0, b = 0; QList<Campo> campos; }; // sin el salto del final

struct Carta {
    QString id;    // por el texto de la pregunta: el de DOCText
    QString clave; // el id, y un número si hay otra igual
    QString pregunta, correcta, explicacion, pista, claves;
    QStringList opciones, tambien;
    int indice = -1; // la opción correcta
    int fila = 0;    // en Mazo::filas
};

struct Mazo {
    bool es = false, anki = false;
    QChar sep = u',';
    QStringList cabecera;
    int col[Cuantas] = {-1, -1, -1, -1, -1, -1, -1, -1};
    QList<Renglon> filas; // sin la cabecera
    QList<Carta> cartas;
    int de(const QString &clave) const;
    QString valor(int fila, int columna) const; // lo escrito en esa columna (de las de «cabecera»)
};

bool puedeSerlo(const QString &archivo, const QString &principio);
Mazo leer(const QString &texto);
QString normal(const QString &s); // para comparar respuestas
QString idDe(const QString &pregunta);
bool acierta(const Carta &c, const QString &escrita);

// Devuelven el texto entero ya cambiado.
QString cambiar(const QString &texto, const Mazo &m, int fila, int columna, const QString &valor);
QString cambiarOpciones(const QString &texto, const Mazo &m, int fila, const QStringList &opciones); // y la correcta, si era una que se ha reescrito
QString anadir(const QString &texto, const Mazo &m);
QString duplicar(const QString &texto, const Mazo &m, int fila);
QString borrar(const QString &texto, const Mazo &m, int fila);

// Repetición espaciada (SM-2 sencillo, como Anki). Estado: { e facilidad, i días, r aciertos seguidos, l fallos, d cuándo toca, v última vez }.
QJsonObject calificar(const QJsonObject &estado, int nota, qint64 ahora); // 1 otra vez, 2 difícil, 3 bien, 4 fácil
QString intervalo(const QJsonObject &estado, int nota, qint64 ahora);
enum Situacion { Nueva, Aprendiendo, Repasar, Aprendida };
Situacion situacion(const QJsonObject &estado, qint64 ahora);

} // namespace mazo
