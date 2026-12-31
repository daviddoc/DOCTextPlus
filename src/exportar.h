#pragma once

#include "bloques.h"

#include <QObject>
#include <QPointer>
#include <QVariantMap>

#include <atomic>
#include <memory>

class Boveda;
class QThread;

// Sacar una nota a otro formato. Parte de los mismos trozos que la vista de lectura (ver bloques.h), siempre en claro.
namespace exportar {

struct Opciones {
    QString titulo, autor;
    bool conTitulo = true;     // el nombre de la nota, arriba (si no empieza ya por un título)
    bool propiedades = false;  // el YAML
    bool numeros = true;       // de página
    bool tumbada = false;      // todas las páginas; las tablas anchas la ponen solas
    double margen = 18;        // en mm
    double letra = 11;         // en puntos
    QString familia;           // la letra del texto
    QString idioma = QStringLiteral("es"), clave; // de un libro: la clave lo distingue de otros
    std::shared_ptr<std::atomic_bool> cancelar;
};

Colores enClaro();
// Lo que se va a sacar.
QList<Bloque> trozos(const QString &texto, const QString &ruta, Leyente l, const Opciones &o);

// Devuelven el error, o vacío. Pueden ir en otro hilo.
QString aPdf(const QList<Bloque> &b, const Opciones &o, const QString &archivo);
QString aHtml(const QList<Bloque> &b, const Opciones &o, const QString &archivo);
QString aWord(const QList<Bloque> &b, const Opciones &o, const QString &archivo);

struct Capitulo { // una nota de un libro
    QString ruta, titulo;
    QStringList carpetas; // dónde está, para el índice
    QString texto;
    bool leida = false;   // si no, se lee al llegar a ella
    QString archivo;      // para saber si se puede; vacío, no hace falta mirarlo
};
QString aEpub(const QList<Capitulo> &notas, const Leyente &l, const Opciones &o, const QString &archivo);

// Autor e índice, que Qt no sabe poner. Si el PDF no es como se espera, lo deja igual y devuelve falso.
struct Punto {
    int nivel;
    QString texto;
    int pagina;
    double y; // desde arriba, en puntos
    double alto; // de la página
};
bool completarPdf(const QString &archivo, const QString &autor, const QList<Punto> &indice);

} // namespace exportar

// Para la interfaz. Trabaja en otro hilo y avisa con «hecho».
class Exportador : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY cambio)
public:
    explicit Exportador(Boveda *boveda, QObject *padre = nullptr);
    ~Exportador() override;

    bool ocupado() const { return m_hilo != nullptr; }
    Q_INVOKABLE QString nombre(const QString &titulo, const QString &formato) const; // de archivo
    Q_INVOKABLE QString provisional(const QString &nombre) const; // un sitio de la app, para luego guardarlo o compartirlo
    // «datos»: ruta, texto, titulo, formato (pdf, docx, html o epub), carpeta (la ruta es de una), idioma, autor, conTitulo, propiedades, numeros, tumbada, margen y letra.
    Q_INVOKABLE void exportar(const QVariantMap &datos, const QString &destino);

signals:
    void cambio();
    void hecho(const QString &destino, const QString &error);

private:
    QPointer<Boveda> m_boveda;
    QThread *m_hilo = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancelar;
};
