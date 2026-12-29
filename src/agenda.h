#pragma once

#include <QDate>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

// La agenda en un .md: tareas, eventos, en espera y difusión. Se lee y se cambia igual que en DOCText
// (web/agenda/src/agenda-core.js y agenda-edits.js): cada cambio toca solo sus líneas.
// Las fechas van como «2026-12-29» y las horas como «16:00»; vacías si no hay.
namespace agenda {

enum Clase { Tarea, Evento, Espera, Difusion };

struct Elemento {
    int ln = -1; // su línea en el archivo, desde 0
    Clase clase = Tarea;
    bool hecha = false;
    QString hechaEl, dia, fin, hora, horaFin;
    bool incierta = false; // «?????»
    QStringList proyectos, personas; // con su «#»; sin la «@»
    QString texto;
    bool conRedes = false; // 📣
    QStringList redes;
    QStringList notas; // las líneas de debajo, más adentro
    QString categoria;

    bool periodo() const { return clase == Evento && !fin.isEmpty() && hora.isEmpty() && horaFin.isEmpty(); }
};

struct Documento {
    QList<Elemento> elementos;
    QList<std::pair<QString, QString>> tipos; // VISITA → color
    QStringList categorias;                   // las propias
    QStringList categoriasEscritas;           // la lista del archivo, tal cual: puede llevar también las de siempre
    QSet<QString> festivos;
    QString cursoDesde, cursoHasta;
    int avisoEspera = 7;
    const Elemento *enLinea(int ln) const;
};

// ---------- Fechas ----------
QString mas(const QString &dia, int dias);
int entre(const QString &a, const QString &b); // días de a hasta b
int semanaDe(const QString &dia);              // 0 lunes … 6 domingo
QString lunes(const QString &dia);
QString fold(const QString &s); // minúsculas y sin tildes, con la misma longitud
QString cabeceraSemana(const QString &lunes);

// ---------- Leer y escribir ----------
bool esAgenda(const QString &texto); // por lo que lleva dentro, no por su nombre
Documento leer(const QString &texto, const QString &hoy);
QString formatear(const Elemento &e);
QString claseDeSeccion(const QString &titulo); // tareas, espera, difusion, calendario, pasado o hecho

// Lo que pasa a decir el archivo y en qué línea ha quedado el elemento. Sin «vale», no hay nada que cambiar.
struct Resultado {
    bool vale = false;
    QString texto;
    int ln = -1;
};
struct Valor {
    QString texto = {}, texto2 = {};
    int ln = -1;
};
Resultado insertar(const QString &texto, const Elemento &e, const QStringList &notas, const QString &hoy);
// hoy, manana, lunes, semana, fecha, sinfecha, hora, tipo, hecha, desmarcar, duplicar, duplicaren, eliminar, cuenta,
// subadd, subt, subdel, subtxt
Resultado accion(const QString &texto, const Elemento &e, const QString &que, const Valor &v, const QString &hoy);
// Lo mismo a varias líneas, de una vez.
Resultado enVarias(const QString &texto, const QList<int> &lineas, const QString &que, const Valor &v, const QString &hoy);
// Deja el elemento con todos esos datos de una vez.
Resultado cambiar(const QString &texto, const Elemento &antes, const Elemento &ahora, const QString &hoy);
void ponerClase(Elemento &e, Clase c, const QString &hoy);

// Categorías propias: la lista «categorias:» de las propiedades y su apartado «## Nombre».
// que: crear, renombrar (a «nuevo»), borrar o mover («paso»: -1 o 1). Si no se puede, «error» dice por qué.
Resultado categoria(const QString &texto, const QString &que, const QString &nombre, const QString &nuevo, int paso, const QString &hoy, QString *error);
QString pegaDeCategoria(const QString &texto, const QString &nombre, const QString &actual, const QString &hoy); // vacío si vale

struct Subtarea {
    int ln = 0, fin = 0, sangria = 0, nivel = 1;
    bool hecha = false;
    QString texto;
};
QList<Subtarea> subtareas(const QString &texto, const Elemento &e);

// ---------- Escribir deprisa ----------
struct Rapido {
    Elemento e;
    QStringList dias; // si son varios («12, 14 y 21 abr»)
    bool conFecha = false, conHora = false;
};
// «mañana 17:00 #radio @marta Visita». «clase»: la elegida; -1, la que toque.
Rapido leerRapido(const QString &escrito, const QString &hoy, const QStringList &personas, const QStringList &tipos, int clase = -1);

// Un periodo escrito bajo cada uno de sus días sale una sola vez.
QString clavePeriodo(const Elemento &e);
QString corto(const QString &proyecto);  // sin «#-» ni los guiones del final
QString dudosa(const Elemento &e);       // por qué no se entiende bien; vacío si está bien
// Búsqueda como la de todos los buscadores: palabras (también a medias o salteadas), #etiqueta y @persona. Vale lo que las tenga todas.
bool coincide(const Elemento &e, const QString &consulta);
bool conCuenta(const Elemento &e);       // lleva #countdown

} // namespace agenda
