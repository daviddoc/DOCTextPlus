#pragma once

#include <QList>
#include <QString>

#include <functional>

// Listas y títulos de Markdown: qué es cada línea y cómo cambian al sangrar, mover o numerar. Como en DOCText.
namespace listas {

using Leer = std::function<QString(int)>; // el texto de una línea, desde 0

// Lo que hay antes del texto de un elemento: «  - », «12. », «- [ ] ».
struct Marca {
    int sangria = 0;     // caracteres antes de la viñeta
    int columna = 0;     // lo mismo en columnas: el tabulador llega hasta la siguiente múltiplo de 4
    QString vineta;      // «-», «12.»
    int numero = -1;     // si está numerado
    QString hueco;       // lo que separa la viñeta del texto
    bool tarea = false;
    int total = 0;       // caracteres hasta el texto; 0: no es un elemento
    bool vale() const { return total > 0; }
};
Marca marca(const QString &linea);
int columnaInicial(const QString &linea);
int nivelTitulo(const QString &linea); // 1 a 6; 0 si no es un título
bool esValla(const QString &linea);    // ``` o ~~~
QString colgante(const QString &linea); // lo que va antes del texto, para alinear debajo lo que no cabe en la línea

struct Cambio {
    int linea = 0, desde = 0, hasta = 0;
    QString texto;
};
struct Tramo {
    int primera = -1, ultima = -1;
    bool vale() const { return primera >= 0; }
};

// La lista entera a la que pertenece una línea.
Tramo zona(const Leer &linea, int cuantas, int n);
// Los números que hay que cambiar. Cada nivel se cuenta aparte y empieza en el más bajo que tenga,
// salvo que «mandaElPrimero» diga que ese primer número se acaba de escribir a mano.
QList<Cambio> renumerar(const Leer &linea, Tramo zona, const std::function<bool(int)> &mandaElPrimero = {});

// Un elemento con todo lo que cuelga de él, y el de al lado en su mismo nivel.
Tramo elemento(const Leer &linea, int cuantas, int n);
Tramo hermano(const Leer &linea, int cuantas, Tramo e, int sentido);
// Mete o saca los elementos de esas líneas, con sus hijos. Falso: alguna no es de una lista.
bool sangrar(const Leer &linea, int cuantas, int desde, int hasta, bool dentro, int paso, bool tabulador, QList<Cambio> *cambios);
// Lo que queda en la línea al pulsar Intro en un elemento sin texto: sube un nivel o sale de la lista.
QString subir(const Leer &linea, int n);

// Hasta dónde llega lo que se puede plegar desde esa línea; -1 si nada. «titulo»: si esa línea es un título de verdad (no código).
int finPlegable(const Leer &linea, int cuantas, int n, const std::function<int(int)> &titulo);

// Tipo de una llamada («> [!aviso] Título»): su color. Sin valor si la línea no abre ninguna.
bool abreLlamada(const QString &linea, unsigned *color = nullptr);
bool esCita(const QString &linea);

} // namespace listas
