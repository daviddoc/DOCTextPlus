#pragma once

#include <QByteArray>
#include <QString>

// Todo lo que toca los archivos de las notas pasa por aquí.

// Cómo está escrito el archivo, para devolverlo igual.
struct Formato {
    bool bom = false;
    bool crlf = false;
};

struct Contenido {
    bool existe = false;
    bool legible = false; // se ha podido leer entero
    bool utf8 = false;    // si no lo es, no se puede volver a guardar sin estropearlo
    QString texto;        // con saltos «\n»
    Formato formato;
    QByteArray huella;    // resumen de los bytes del archivo
    bool sinRespuesta = false; // está en una unidad de red que no contesta: no se sabe nada
};

Contenido leerNota(const QString &archivo);
Contenido contenidoDe(QByteArray datos); // lo mismo, con los bytes ya leídos
QByteArray codificar(const QString &texto, const Formato &formato);
QByteArray huellaDe(const QByteArray &datos);

// Escribe una copia temporal al lado, comprueba lo escrito y sustituye el archivo de una vez:
// si algo falla, el archivo anterior queda como estaba.
bool escribirSeguro(const QString &archivo, const QByteArray &datos, QString *error);

// Crea un archivo nuevo (y sus carpetas). Nunca pisa uno que ya exista.
bool crearArchivo(const QString &archivo, const QByteArray &datos, QString *error);

// Una nota o una carpeta entera, a la papelera del sistema. Falso si no hay dónde dejarla; entonces sigue en su sitio.
bool aLaPapelera(const QString &archivo);

// Nombre de nota válido en Windows, Linux y Android. Admite carpetas: «Carpeta/Nota». Vacío si no queda nada.
QString limpiarRuta(const QString &escrita);
