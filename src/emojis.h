#pragma once

#include <QAbstractListModel>

// Emojis y símbolos, con su nombre en español. Se leen al abrir el cuadro y se sueltan al cerrarlo.
class Emojis : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString grupo READ grupo WRITE ponerGrupo NOTIFY cambio) // «recientes», «0» a «9» o «simbolos»
    Q_PROPERTY(QString busca READ busca WRITE ponerBusca NOTIFY cambio)
    Q_PROPERTY(int cuantos READ cuantos NOTIFY cambio)
public:
    explicit Emojis(QObject *padre = nullptr);

    QString grupo() const { return m_grupo; }
    void ponerGrupo(const QString &g);
    QString busca() const { return m_busca; }
    void ponerBusca(const QString &s);
    int cuantos() const { return int(m_vistos.size()); }
    Q_INVOKABLE QString signo(int i) const { return i >= 0 && i < m_vistos.size() ? m_todos[m_vistos[i]].signo : QString(); }
    Q_INVOKABLE QString nombre(int i) const { return i >= 0 && i < m_vistos.size() ? m_todos[m_vistos[i]].nombre : QString(); }
    Q_INVOKABLE void usado(int i); // pasa al principio de los recientes

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantos(); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole + 1, "signo"}, {Qt::UserRole + 2, "nombre"}}; }

signals:
    void cambio();

private:
    struct Uno {
        QString signo, nombre, claves, grupo;
    };
    void mirar();
    QList<Uno> m_todos;
    QList<int> m_vistos;
    QStringList m_recientes;
    QString m_grupo, m_busca;
};
