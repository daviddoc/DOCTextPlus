#pragma once

#include "enlaces.h"

#include <QAbstractListModel>

// Lo que va a cambiar en varias notas, para verlo antes y quitar lo que no se quiera.
class Reemplazos : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool buscando READ buscando NOTIFY cambio)
    Q_PROPERTY(QString error READ error NOTIFY cambio)       // la expresión no vale…
    Q_PROPERTY(bool demasiados READ demasiados NOTIFY cambio) // no están todos: no se puede aplicar
    Q_PROPERTY(int total READ total NOTIFY cambio)
    Q_PROPERTY(int cuantasNotas READ cuantasNotas NOTIFY cambio)
    Q_PROPERTY(int marcados READ marcados NOTIFY cambio)
    Q_PROPERTY(int notas READ notas NOTIFY cambio) // con algo marcado

public:
    struct Caso {
        Cambio cambio;
        int linea = 0;
        QString vista; // con marcas: uE001, el color de lo que se quita; uE002, el de lo que se pone
        bool si = true;
    };
    struct Grupo {
        QString ruta;
        QByteArray huella; // del texto de la nota cuando se buscó
        QString aviso;     // si no se va a poder tocar
        QList<Caso> casos;
    };
    enum Papel { Titulo = Qt::UserRole + 1, Detalle, Tipo, Marca, Ruta, Linea };

    using QAbstractListModel::QAbstractListModel;

    // Busca en un texto los cambios que le tocan y prepara cómo se enseñan.
    static QList<Caso> casosDe(const QString &texto, const QList<Cambio> &cambios);

    void poner(QList<Grupo> grupos, const QString &error = {}, bool demasiados = false);
    void ponerBuscando(bool si);
    const QList<Grupo> &grupos() const { return m_grupos; }

    bool buscando() const { return m_buscando; }
    QString error() const { return m_error; }
    bool demasiados() const { return m_demasiados; }
    int total() const { return m_total; }
    int cuantasNotas() const { return int(m_grupos.size()); }
    int marcados() const { return m_marcados; }
    int notas() const { return m_notas; }

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : int(m_filas.size()); }
    QVariant data(const QModelIndex &indice, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE void marcar(int fila); // o desmarcar; en una nota, todos los suyos
    Q_INVOKABLE bool elegible(int fila) const { return fila >= 0 && fila < m_filas.size(); }

signals:
    void cambio();

private:
    int marcaDe(const Grupo &g) const; // 0 ninguno, 1 todos, 2 algunos
    void contar();

    QList<Grupo> m_grupos;
    QList<std::pair<int, int>> m_filas; // grupo y caso; -1, la nota
    QString m_error;
    bool m_buscando = false, m_demasiados = false;
    int m_total = 0, m_marcados = 0, m_notas = 0;
};
