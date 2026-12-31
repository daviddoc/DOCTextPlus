#pragma once

#include <QDate>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <functional>

// Los datos que se llevan de un sitio a otro, en una carpeta «.doctext»: etiquetas base, snippets y personas.
// Los archivos y su formato son los de DOCText.
namespace datos {

struct Snippet {
    QString nombre, texto;
    int primera = 0, fin = 0; // sus líneas en el archivo, sin contar «fin»
};

struct Personas {
    QStringList campos;
    QList<QStringList> filas;
    QString antes, despues; // lo que rodea a la tabla
    bool csv = false;
};

struct Persona { // para el «@»
    QString nombre, insertar, detalle;
    int fila = 0;
};

QStringList leerEtiquetas(const QString &texto);
QList<Snippet> leerSnippets(const QString &texto);
QString escribirSnippet(const QString &nombre, const QString &texto); // su trozo del archivo
QString fechaEscrita(const QDate &f, const QString &formato); // «dd/MM/yyyy»; sin formato, 2026-12-31
QString expandir(const QString &texto, const QDate &hoy, const QString &formato = {}); // {{date}}
Personas leerPersonas(const QString &texto);
Personas leerPersonasCsv(const QString &texto);
QString escribirPersonas(const Personas &p);
int columna(const QStringList &campos, const char *cual); // nombre, centro, cargo, correo, telefono o insertar; -1 si no está
QList<Persona> paraArroba(const Personas &p);

} // namespace datos

class Datos : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString carpeta READ carpeta NOTIFY cambio)       // la que se usa ahora
    Q_PROPERTY(QString donde READ donde NOTIFY cambio)           // para enseñarlo
    Q_PROPERTY(bool escribible READ escribible NOTIFY cambio)
    Q_PROPERTY(QString elegida READ elegida NOTIFY cambio)
public:
    enum Tipo { Snippets, Personas };
    Q_ENUM(Tipo)

    using QObject::QObject;

    // Busca los datos: en la bóveda, junto al programa, en la carpeta elegida o en este equipo. Solo relee lo que ha cambiado.
    void mirar(const QString &boveda, bool escribible);
    void mirar() { mirar(m_boveda, m_permiso); }

    QString carpeta() const { return m_carpeta; }
    QString donde() const { return m_donde; }
    bool escribible() const { return m_escribible; }
    static QString elegida();
    Q_INVOKABLE void elegir(const QString &carpeta); // vacía: ninguna

    const QStringList &etiquetas() const { return m_etiquetas; }
    const QList<datos::Snippet> &snippets() const { return m_snippets; }
    const datos::Personas &personas() const { return m_personas; }
    const QList<datos::Persona> &arroba() const { return m_arroba; }

    // La ficha de uno (o, con -1, una vacía): [{ nombre, valor, largo }].
    Q_INVOKABLE QVariantList ficha(int tipo, int cual) const;
    // Devuelven el error, o vacío si ha ido bien.
    Q_INVOKABLE QString guardar(int tipo, int cual, const QStringList &valores);
    Q_INVOKABLE QString borrar(int tipo, int cual);
    QString renombrarEtiqueta(const QString &vieja, const QString &nueva); // y las de dentro
    QString textoEtiquetas() const { return m_textos.value(QStringLiteral("etiquetas.md")); }
    QString ponerEtiquetas(const QString &texto); // el archivo entero
    // El archivo entero, creado si hace falta. Vacío si no se puede (y «error» dice por qué).
    QString archivo(const QString &nombre, QString *error);
    Q_INVOKABLE QString nombreArchivo(int tipo) const { return tipo == Snippets ? QStringLiteral("snippets.md") : m_personas.csv ? QStringLiteral("personas.csv") : QStringLiteral("personas.md"); }

    // La interfaz avisa si el archivo está abierto con cambios sin guardar.
    std::function<bool(const QString &archivo)> ocupado;

signals:
    void cambio();
    void escrito(const QString &archivo, const QString &antes); // lo que había, para el historial

private:
    QString escribir(const QString &nombre, const std::function<QString(const QString &)> &hacer);

    QString m_boveda, m_carpeta, m_donde;
    bool m_permiso = false, m_escribible = false, m_mirado = false;
    QHash<QString, QString> m_firmas; // fecha y tamaño de cada archivo leído
    QHash<QString, QString> m_textos;
    QStringList m_etiquetas;
    QList<datos::Snippet> m_snippets;
    datos::Personas m_personas;
    QList<datos::Persona> m_arroba;
};
