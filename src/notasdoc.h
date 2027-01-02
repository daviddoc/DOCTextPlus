#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

// El formato común de anotaciones de las aplicaciones DOC (DOCNOTAS, versión 1, revisión 3):
// «documento.ext.notas.md», junto al documento. Lee, escribe y combina. La referencia es «docnotas.js», de DOCPDF,
// y pruebas/casos-notas.json dice lo que tiene que salir, byte a byte. Sin disco ni interfaz.
namespace notasdoc {

// Lo que se guardó la última vez que se combinó una anotación. Lo tiene la aplicación, no el archivo.
struct Recuerdo {
    int h = 0, cat = 0;
    QString titulo, nota, repaso, padre, m;
    std::optional<QString> cita = QString(); // sin ella: vale la que tenga la aplicación
};

struct Nota {
    QString id, ancla, etiqueta, titulo, cita, nota, repaso, o, m, padre;
    int cat = 0;
    int h = 0;                 // nivel, si es un encabezado manual (solo al combinar)
    int sec = -2;              // en Documento::secciones; -1: en ninguna; -2: no se dice
    QStringList extra;         // datos del comentario que no se conocen
    QString libre;             // texto suelto que la sigue
    std::optional<double> y;   // altura en la página (solo al combinar)
    std::optional<Recuerdo> rec;
    QString tras;              // en EPUB sin el libro abierto: detrás de cuál va
    int linea = -1;            // al leer: en qué línea del archivo está
};

struct Seccion {
    int nivel = 1;
    bool manual = false;
    QString titulo, ancla, id, o, m, libre;
    QStringList extra;
    std::optional<double> y;
    int linea = -1;            // al leer: en qué línea del archivo está
};

struct Cabecera {
    QString docnotas, tipo, titulo, subtitulo, fuente, duracion, estructura, app, actualizado;
    QMap<QString, QString> categorias; // número → nombre
    QMap<QString, QString> borradas;   // id → cuándo
};

struct Documento {
    Cabecera cab;
    QStringList cabExtra;      // líneas de la cabecera que no se conocen
    QString titulo, libre;
    QList<Seccion> secciones;
    QList<Nota> notas;
};

// Lo que tiene la aplicación, para combinarlo con el archivo.
struct Datos {
    QString tipo, titulo, subtitulo, duracion, fuente, app, estructura;
    QMap<QString, QString> categorias, quitadas;
    // Al juntar dos archivos: lo que trae el otro (apartado 12.7).
    QMap<QString, QString> borradas, nombres;
    QString libre;
    QStringList cabExtra;
    std::optional<QList<Seccion>> secciones;
    QList<Nota> notas;
    bool abierto = true;       // falso si no se tiene el documento a la vista
    QDateTime ahora;
};

// Lo que la aplicación tiene que hacer en sus anotaciones para quedar igual que el archivo.
struct Cambiada {
    Nota nota;
    QString antes;             // el id que tenía
    std::optional<Recuerdo> arch; // el recuerdo que vale mientras el resultado no se haya escrito
    Recuerdo rec;
};
struct Cambios {
    QStringList quitar;
    int antiguas = 0;          // las que no se han cambiado porque el archivo se había quedado atrás
    QList<Cambiada> notas;
    QList<Nota> nuevas;
};
struct Resultado {
    Documento doc;
    Cambios cambios;
};

enum Error { Bien, Formato, Version };
Error leer(const QString &texto, Documento &doc);
QString escribir(const Documento &doc);
bool iguales(const QString &a, const QString &b); // salvo la fecha y la aplicación que lo escribió

QString idDe(const Nota &n, const QSet<QString> *usados = nullptr);
QString despues(const QDateTime &ahora, const QStringList &ms); // una hora posterior a todas esas

Resultado combinar(const Documento *previo, const Datos &datos);
// Un archivo leído, como «datos» para combinarlo con otro del mismo documento.
Datos comoDatos(const Documento &doc, const QString &app);
// Importar otro archivo de notas del mismo documento sin perder nada de ninguno de los dos.
Resultado importar(const Documento *previo, const Documento &otro, const QString &app, const QDateTime &ahora);
// Lo que exporta hoy DOCListen (.md o .vtt). «audio»: el nombre del archivo, que el .vtt no dice.
Datos deDocListen(const QString &texto, const QString &audio);

QString porCategoria(const Documento &doc);

// Para cambiar una anotación sin tocar nada más del archivo: su primera línea con esos datos, y la cabecera sola.
QString retocar(const QString &linea, const QString &id, int cat, const QString &repaso, const QString &m);
// La misma línea con otro título; vacío, sin él.
QString retitular(const QString &linea, const QString &titulo);
QString soloCabecera(const Documento &doc);

} // namespace notasdoc
