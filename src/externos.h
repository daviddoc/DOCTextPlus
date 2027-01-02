#pragma once

#include "disco.h"

#include <QObject>

#include <QSemaphore>

#include <functional>
#include <memory>

// Archivos de fuera de la bóveda. Su «ruta» es la del archivo entera, o en Android la dirección «content://» que da la otra app.
// Las de las notas de la bóveda son relativas, así que no se confunden.
bool esExterna(const QString &ruta);
bool esDireccion(const QString &ruta); // «content://…»

// Leer y escribir cualquiera de las dos. «archivo»: la ruta entera de una nota de la bóveda, o la de un externo.
Contenido leerCualquiera(const QString &archivo);
bool escribirCualquiera(const QString &archivo, const QByteArray &datos, QString *error);

// Leer o escribir en una nube puede tardar: va en un hilo aparte, de uno en uno y por orden.
// Lo que devuelve el trabajo se hace al acabar, en el hilo principal.
class Encargo
{
public:
    // Espera un poco por si es rápido. Verdadero: ya está, y lo de después también.
    bool esperar(int ms);

private:
    friend std::shared_ptr<Encargo> encargar(std::function<std::function<void()>()> trabajo);
    void entregar();
    QSemaphore m_hecho;
    std::function<void()> m_fin;
    bool m_entregado = false;
};
std::shared_ptr<Encargo> encargar(std::function<std::function<void()>()> trabajo);
bool terminarEncargos(int ms); // al salir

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
    // Un PDF o un audio de otra aplicación: su ruta, si es del dispositivo; si no, una copia para verlo. Al acabar, «abierta».
    void traer(const QString &direccion);
    static bool esCopia(const QString &ruta); // de las que hace «traer»

    Q_INVOKABLE QString titulo(const QString &ruta) const; // para enseñarlo
    // Con el programa que tenga el sistema. Falso si no hay ninguno.
    Q_INVOKABLE bool abrirFuera(const QString &archivo);
    void traerAdjuntos(const QStringList &rutas); // los de una nube se copian antes aparte; al acabar, «adjuntos»
    static bool copiar(const QString &de, const QString &hasta, QString *error); // «de»: un archivo o una dirección. No pisa nada
    Q_INVOKABLE void recoger(); // lo que haya llegado de Android

    // Solo Android.
    Q_INVOKABLE bool hayDocfiles() const;
    Q_INVOKABLE void elegirArchivo(int con);
    Q_INVOKABLE void elegirCarpeta();
    Q_INVOKABLE bool tienePermiso() const;
    Q_INVOKABLE void pedirPermiso();
    Q_INVOKABLE void guardarComo(const QString &nombre, const QString &texto);
    Q_INVOKABLE void guardarArchivo(const QString &ruta, const QString &nombre); // pregunta dónde; al acabar, «exportada»
    Q_INVOKABLE void elegirAdjuntos();
    Q_INVOKABLE void compartirTexto(const QString &titulo, const QString &texto);
    Q_INVOKABLE void compartirCopia(const QString &nombre, const QString &texto); // como archivo
    Q_INVOKABLE void compartirArchivo(const QString &archivo);

    // Para las pruebas: hace de Android.
    struct Puente {
        std::function<bool(const QString &, QByteArray *)> leer;
        std::function<bool(const QString &, const QByteArray &, QString *)> escribir;
        std::function<bool(const QString &)> deja = {}; // si queda permiso para escribir
    };
    static Puente puente;

signals:
    void abierta(const QString &ruta);
    void carpeta(const QString &ruta);
    void permiso(bool vale);
    void guardada(const QString &ruta); // con «Guardar como»
    void exportada(const QString &nombre);
    void adjuntos(const QStringList &rutas);
    void texto(const QString &titulo, const QString &texto); // compartido desde otra app
    void esperando(const QString &aviso); // algo que va a tardar
    void fallo(const QString &texto);
};
