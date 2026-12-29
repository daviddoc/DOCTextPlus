#pragma once

#include "disco.h"

#include <QObject>

#include <functional>

// Archivos de fuera de la bóveda. Su «ruta» es la del archivo entera, o en Android la dirección «content://» que da la otra app.
// Las de las notas de la bóveda son relativas, así que no se confunden.
bool esExterna(const QString &ruta);
bool esDireccion(const QString &ruta); // «content://…»

// Leer y escribir cualquiera de las dos. «archivo»: la ruta entera de una nota de la bóveda, o la de un externo.
Contenido leerCualquiera(const QString &archivo);
bool escribirCualquiera(const QString &archivo, const QByteArray &datos, QString *error);

class Externos : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool android READ android CONSTANT)
public:
    explicit Externos(QObject *padre = nullptr);
    ~Externos() override;

    static bool android();
    // Cómo se llama el archivo. En Android la dirección no lo dice: lo cuenta la otra app y se apunta.
    static QString nombre(const QString &ruta);
    static void apuntar(const QString &ruta, const QString &nombre, bool escribe);
    static bool escribible(const QString &ruta);
    // Si esa dirección es de un archivo del dispositivo, su ruta; vacío si no se sabe.
    static QString rutaReal(const QString &direccion);

    Q_INVOKABLE QString titulo(const QString &ruta) const; // para enseñarlo
    // Con el programa que tenga el sistema. Falso si no hay ninguno.
    Q_INVOKABLE bool abrirFuera(const QString &archivo);
    static bool copiar(const QString &de, const QString &hasta, QString *error); // «de»: un archivo o una dirección. No pisa nada
    Q_INVOKABLE void recoger(); // lo que haya llegado de Android

    // Solo Android.
    Q_INVOKABLE bool hayDocfiles() const;
    Q_INVOKABLE void elegirArchivo(int con);
    Q_INVOKABLE void elegirCarpeta();
    Q_INVOKABLE bool tienePermiso() const;
    Q_INVOKABLE void pedirPermiso();
    Q_INVOKABLE void guardarComo(const QString &nombre, const QString &texto);
    Q_INVOKABLE void elegirAdjuntos();
    Q_INVOKABLE void compartirTexto(const QString &titulo, const QString &texto);
    Q_INVOKABLE void compartirCopia(const QString &nombre, const QString &texto); // como archivo
    Q_INVOKABLE void compartirArchivo(const QString &archivo);

    // Para las pruebas: hace de Android.
    struct Puente {
        std::function<bool(const QString &, QByteArray *)> leer;
        std::function<bool(const QString &, const QByteArray &, QString *)> escribir;
    };
    static Puente puente;

signals:
    void abierta(const QString &ruta);
    void carpeta(const QString &ruta);
    void permiso(bool vale);
    void guardada(const QString &ruta); // con «Guardar como»
    void adjuntos(const QStringList &rutas);
    void fallo(const QString &texto);
};
