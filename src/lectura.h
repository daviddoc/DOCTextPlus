#pragma once

#include "bloques.h"
#include "boveda.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QSize>
#include <QTimer>

// La nota para leerla, trozo a trozo (ver bloques.h). Sigue los cambios del texto y solo toca las filas que cambian.
class Lectura : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(Boveda *boveda MEMBER m_boveda WRITE ponerBoveda NOTIFY cambioFuente)
    Q_PROPERTY(Editor *documento MEMBER m_nota WRITE ponerDocumento NOTIFY cambioFuente)
    Q_PROPERTY(double ancho MEMBER m_ancho WRITE ponerAncho NOTIFY cambioAncho) // el que hay para las tablas
    Q_PROPERTY(int letra MEMBER m_letra WRITE ponerLetra NOTIFY cambioAncho)
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambioFilas)
public:
    enum Papel { Tipo = Qt::UserRole + 1, Html, Plano, Nivel, Arriba, Capas, Marca, Casilla, Otra, Pliegue, Cerrada, Celdas, Anchos, Lados, Tabla_, Ultima, Tamano, Cuenta, Apuro };

    explicit Lectura(QObject *padre = nullptr);

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantas(); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    void ponerBoveda(Boveda *b);
    void ponerDocumento(Editor *e);
    void ponerAncho(double a);
    void ponerLetra(int l);
    int cuantas() const { return int(m_filas.size()); }

    // Entre lo que se lee y las líneas de la nota, con decimales para ir a la par.
    Q_INVOKABLE double lineaDe(int fila, double parte) const;
    Q_INVOKABLE QPointF filaDe(double linea) const; // x: la fila; y: qué parte de ella

    Q_INVOKABLE bool marcar(int fila);  // la casilla; falso si no se puede escribir
    Q_INVOKABLE void plegar(int fila);  // una llamada
    Q_INVOKABLE void desplegarHasta(int linea); // que esa línea no esté dentro de una plegada
    Q_INVOKABLE void copiar(const QString &texto) const;
    Q_INVOKABLE void actualizar();

signals:
    void cambioFuente();
    void cambioAncho();
    void cambioFilas();

private:
    void luego();
    void repartirTablas();
    QString claveDe(int bloque) const;
    QList<Bloque> visibles() const;
    void poner(const QList<Bloque> &nuevas);
    bool sigue(int fila, int capa) const; // esa capa viene de la fila de antes

    QPointer<Boveda> m_boveda;
    QPointer<Editor> m_nota;
    QPointer<QTextDocument> m_doc;
    double m_ancho = 600;
    int m_letra = 16;
    QList<Bloque> m_todas, m_filas;
    QHash<QString, bool> m_plegadas; // lo que se ha tocado a mano
    QHash<QString, QString> m_incrustadas; // texto de las notas incrustadas, para no releerlo a cada letra
    mutable QHash<QString, QSize> m_tamanos;
    QTimer m_espera;
};
