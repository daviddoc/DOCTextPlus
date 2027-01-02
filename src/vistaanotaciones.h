#pragma once

#include "editor.h"
#include "notasdoc.h"

#include <QPointer>
#include <QSet>
#include <QTimer>

class Boveda;

// Las anotaciones de un «.notas.md», para estudiarlas sin el original. Como la agenda, no tiene copia propia:
// lee el texto del editor. Aquí no se cambia nada.
class VistaAnotaciones : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *editor READ editor WRITE ponerEditor NOTIFY cambioEditor) // el TextEdit
    Q_PROPERTY(Editor *documento MEMBER m_documento WRITE ponerDocumento NOTIFY cambioEditor)
    Q_PROPERTY(Boveda *boveda MEMBER m_boveda NOTIFY cambioEditor)
    Q_PROPERTY(bool es READ es NOTIFY cambioEs)
    Q_PROPERTY(bool activa READ activa WRITE ponerActiva NOTIFY cambioActiva)
    Q_PROPERTY(QString titulo READ titulo NOTIFY cambio)
    Q_PROPERTY(QString fuente READ fuente NOTIFY cambio)   // el documento anotado
    Q_PROPERTY(QVariantList filas READ filas NOTIFY cambio)
    Q_PROPERTY(QVariantList categorias READ categorias NOTIFY cambio) // las que hay: { n, nombre, cuantas }
    Q_PROPERTY(int total READ total NOTIFY cambio)
    Q_PROPERTY(int repetir READ repetir NOTIFY cambio)
    Q_PROPERTY(bool filtrando READ filtrando NOTIFY cambio)
    Q_PROPERTY(bool haySecciones READ haySecciones NOTIFY cambio)

public:
    explicit VistaAnotaciones(QObject *padre = nullptr);

    QObject *editor() const { return m_editor; }
    void ponerEditor(QObject *e);
    void ponerDocumento(Editor *d);
    bool es() const { return m_es; }
    bool activa() const { return m_activa; }
    void ponerActiva(bool si);
    QString titulo() const;
    QString fuente() const { return m_doc.cab.fuente; }
    QVariantList filas() const { return m_filas; }
    QVariantList categorias() const;
    int total() const { return int(m_doc.notas.size()); }
    int repetir() const;
    bool filtrando() const { return !m_consulta.isEmpty() || !m_cats.isEmpty() || m_soloRepetir; }
    bool haySecciones() const { return !m_doc.secciones.isEmpty(); }

    // Lo que coincide con lo escrito, las categorías pedidas (ninguna: todas) y, si se pide, solo lo de repetir.
    Q_INVOKABLE void filtrar(const QString &texto, const QVariantList &cats, bool soloRepetir);
    Q_INVOKABLE void plegar(int seccion);
    Q_INVOKABLE void plegarTodo();
    Q_INVOKABLE int filaEn(int linea) const; // la que está en esa línea del texto o la anterior; -1 si ninguna
    Q_INVOKABLE void mirar();

signals:
    void cambioEditor();
    void cambioEs();
    void cambioActiva();
    void cambio();

private:
    QString nombreDe(int cat) const;
    void rellenar();

    QPointer<QObject> m_editor;
    QPointer<QTextDocument> m_texto;
    QPointer<Editor> m_documento;
    Boveda *m_boveda = nullptr;
    bool m_es = false, m_activa = false, m_sucio = true, m_soloRepetir = false;
    notasdoc::Documento m_doc;
    QStringList m_lineas;
    QHash<int, QString> m_nombres; // de .doctext/categorias.md
    QString m_consulta;
    QSet<int> m_cats;
    QSet<QString> m_plegadas;
    QVariantList m_filas;
    QTimer m_espera;
};
