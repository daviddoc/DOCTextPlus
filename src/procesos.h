#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Las tablas de procesos de un .md: en cada fila un paso y en cada columna un centro o una actividad.
// Se leen y se cambian igual que en DOCText (web/agenda/src/procesos-core.js): cada cambio toca solo sus celdas.
//   ████████ hecho · ▒▒▒▒▒▒▒▒ no aplica · el código del paso, pendiente · cualquier otra cosa, un valor
namespace procesos {

enum ClaseFila { Cabecera, Guiones, Dato, Proceso, Sub, Paso, Rota };
enum ClaseColumna { Suya, Hueco, Leyenda, Descripcion };
enum Estado { Nada, Pendiente, Hecho, NoAplica, ConValor };
// De un paso: una casilla, las horas y la tarifa de un ponente, su desplazamiento, un importe o un texto.
enum Tipo { Casilla, Ensenanza, Desplazamiento, Importe, Texto };

struct Renglon {
    int linea = 0;
    QString antes, despues; // lo que hay fuera de la primera y la última «|»
    QStringList celdas;
    ClaseFila clase = Dato;
    QString codigo, desc, nombre; // «nombre»: el del proceso o subproceso
    bool dep = false;             // depende de otros
};
struct Columna {
    ClaseColumna clase = Suya;
    QString nombre;
    int ancho = 1;
};
struct Dato2 { QString codigo, texto; };
struct Entidad { // un centro o una actividad
    int col = 0;
    QString nombre;
    QList<int> extras; // las columnas de los otros ponentes
    QList<Dato2> datos;
    QString etiqueta;
    QList<int> columnas() const { return QList<int>{col} + extras; }
};
struct Bloque { // un proceso con sus pasos
    int fila = -1;
    QString nombre;
    QList<int> filas; // de subprocesos y pasos
};
struct Tabla {
    QString titulo;
    bool actividades = false;
    int inicio = 0, fin = 0, ancho = 8;
    QList<Renglon> filas;
    QList<Columna> cols;
    int leyenda = 0, desc = 0;
    QList<std::pair<int, QString>> errores; // línea y motivo
    QList<Entidad> entidades;

    Estado estado(int fila, int col) const;
    Tipo tipo(int fila) const;
    bool cerrada(int fila, int col) const; // ya no pide nada
    QList<Bloque> bloques() const;
    int bloquePonentes() const; // la fila de su proceso; -1 si no hay
    QString nombre(const Entidad &e) const;  // «ROBLE» o «ROBLE·cur·RADIO»
    QString ponente(int col) const;          // «Marta Ruiz», cortado como está en la tabla
    const Entidad *de(int col) const;        // de quién es una columna
};
struct Documento {
    QStringList lineas;
    QList<Tabla> tablas;
};

bool esProcesos(const QString &texto);
Documento leer(const QString &texto);
QList<std::pair<int, QString>> avisos(const Documento &d); // filas rotas y celdas descuadradas

struct Resultado {
    QString texto;
    QString error;
};
struct Cambio { int fila, col; Estado a; };
// Varias casillas de una vez. Las vacías y las que llevan un valor se quedan como están.
Resultado marcar(const Documento &d, int tabla, const QList<Cambio> &cuales);
// Una celda, con un estado o con un texto (que quepa).
Resultado ponerEstado(const Documento &d, int tabla, int fila, int col, Estado a);
Resultado ponerTexto(const Documento &d, int tabla, int fila, int col, const QString &texto);

// La estructura (organizar.cpp). «en» es la columna delante de la que va, la de un centro, una actividad o una
// separación; -1, su sitio habitual. «tras» y «antes» son filas de la tabla.
Resultado nuevoCentro(const Documento &d, const QString &etiqueta, const QStringList &valores, int en = -1);
Resultado nuevaActividad(const Documento &d, const QString &etiqueta, const QStringList &otros, int en = -1); // «otros»: los datos que siguen al tipo y al título
Resultado nuevoPonente(const Documento &d, int tabla, int col, int *donde = nullptr);
Resultado quitarColumna(const Documento &d, int tabla, int col); // de un centro, de una actividad con sus ponentes, o de otro ponente
Resultado moverEntidad(const Documento &d, int tabla, int col, int en);
Resultado renombrarEntidad(const Documento &d, int tabla, int col, const QString &nombre);
Resultado ponerHueco(const Documento &d, int tabla, int en);
Resultado quitarHueco(const Documento &d, int tabla, int en);
Resultado nuevoPaso(const Documento &d, int tabla, int tras, const QString &codigo, const QString &desc);
Resultado nuevaRaya(const Documento &d, int tabla, int tras, bool proceso, const QString &nombre); // un proceso o un subproceso
Resultado quitarFila(const Documento &d, int tabla, int fila);
int finDeBloque(const Tabla &t, int fila);          // un proceso va con lo suyo, y un subproceso también; sin incluirla
int dondeCae(const Tabla &t, int fila, int antes);  // dónde quedaría de verdad; -1 si no puede
Resultado moverFila(const Documento &d, int tabla, int fila, int antes);
Resultado editarFila(const Documento &d, int tabla, int fila, const QString &codigo, const QString &desc); // en un proceso, «desc» es su nombre
Resultado vaciar(const Documento &d, int tabla, const QList<int> &filas); // lo hecho vuelve a estar pendiente

// «Gastos en REFORACEN» es lo que se paga por las enseñanzas más los desplazamientos.
int filaDeGastos(const Tabla &t);                         // -1 si la tabla no la lleva
// La suma, «305,72»; «no» si ninguna de las dos cosas aplica; vacía mientras falte alguna.
QString sumaDeGastos(const Tabla &t, int col);
// Tras un cambio en lo que se suma: pone al día los gastos, salvo que se escribieran a mano («aviso» lo dice).
Resultado conGastos(const Documento &antes, int tabla, const Resultado &r, QString *aviso = nullptr);

struct Horas { double horas = 0; int tarifa = 0; };
bool leerHoras(const QString &texto, Horas *h); // «8h 60€»
QString importeDe(const Horas &h);              // «480,00»
QString escribirHoras(const Horas &h, int ancho);

QString norma(const QString &s); // sin tildes, espacios ni puntos, en mayúsculas
struct Etiqueta { QString centro, tipo, titulo; };
bool leerEtiqueta(const QString &s, Etiqueta *e);
bool hallarEtiqueta(const Documento &d, const QString &etiqueta, int *tabla, int *col);

} // namespace procesos
