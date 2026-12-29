#pragma once

#include <QAbstractListModel>

// Lista sencilla para la interfaz: notas, resultados, etiquetas…
struct Fila {
    QString titulo;
    QString detalle;
    QString tipo = QStringLiteral("nota"); // nota, carpeta, linea, etiqueta, titulo, snippet, persona, seccion, rota o aviso
    int nota = -1;
    int linea = -1;
    int sangria = 0;

    bool operator==(const Fila &o) const
    {
        return nota == o.nota && linea == o.linea && sangria == o.sangria && tipo == o.tipo
            && titulo == o.titulo && detalle == o.detalle;
    }
};

class Lista : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambio)

public:
    enum Papel { Titulo = Qt::UserRole + 1, Detalle, Tipo, NumeroNota, Linea, Sangria };

    using QAbstractListModel::QAbstractListModel;

    int cuantas() const { return int(m_filas.size()); }
    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantas(); }
    QVariant data(const QModelIndex &indice, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;
    void poner(QList<Fila> filas);
    const QList<Fila> &filas() const { return m_filas; }
    Q_INVOKABLE bool elegible(int fila) const // si se puede ir a ella con el teclado
    {
        if (fila < 0 || fila >= m_filas.size())
            return false;
        const QString &t = m_filas[fila].tipo;
        return t != QLatin1String("seccion") && t != QLatin1String("aviso") && t != QLatin1String("rota");
    }

signals:
    void antes(); // justo antes de cambiar: la vista apunta por dónde iba
    void cambio();

private:
    QList<Fila> m_filas;
};
