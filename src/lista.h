#pragma once

#include <QAbstractListModel>

// Lista sencilla para la interfaz: notas, resultados, etiquetas…
struct Fila {
    QString titulo;
    QString detalle;
    QString tipo = QStringLiteral("nota"); // nota, linea, etiqueta, titulo, seccion o aviso
    int nota = -1;
    int linea = -1;
    int sangria = 0;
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

signals:
    void cambio();

private:
    QList<Fila> m_filas;
};
