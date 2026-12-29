#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QStringList>

// Árbol de carpetas y notas, ya desplegado en filas. Solo existen las filas que se ven.
class Arbol : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Papel { Nombre = Qt::UserRole + 1, Ruta, EsCarpeta, Nivel, Abierta };

    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : int(m_filas.size()); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Rutas relativas. Las carpetas incluyen las vacías.
    void poner(const QStringList &notas, const QStringList &carpetas);
    void ponerAbiertas(const QStringList &abiertas) { m_abiertas = QSet<QString>(abiertas.cbegin(), abiertas.cend()); }
    QStringList abiertas() const { return m_abiertas.values(); }
    void renombrada(const QString &desde, const QString &hasta); // una carpeta: sigue desplegada

    Q_INVOKABLE void alternar(const QString &carpeta);
    Q_INVOKABLE void desplegar(const QString &carpeta);
    Q_INVOKABLE void plegarTodo();
    Q_INVOKABLE int mostrar(const QString &ruta); // despliega hasta ella y devuelve su fila

    // Para moverse con el teclado. Filas: de 0 en adelante; -1 si no hay.
    Q_INVOKABLE int filaDe(const QString &ruta) const;
    Q_INVOKABLE QString rutaEn(int fila) const { return fila >= 0 && fila < m_filas.size() ? m_filas[fila].ruta : QString(); }
    Q_INVOKABLE bool esCarpetaEn(int fila) const { return fila >= 0 && fila < m_filas.size() && m_filas[fila].carpeta; }
    Q_INVOKABLE bool abiertaEn(int fila) const { return fila >= 0 && fila < m_filas.size() && m_filas[fila].abierta; }
    // La fila que queda en su sitio si se quita esa (con lo que lleva dentro).
    Q_INVOKABLE QString vecina(const QString &ruta) const;
    // Siguiente fila, a partir de esa, con una palabra que empiece así.
    Q_INVOKABLE int buscar(const QString &texto, int desde) const;

signals:
    void antes();
    void cambio();
    void cambioAbiertas();

private:
    struct Fila {
        QString ruta;
        bool carpeta = false;
        int nivel = 0;
        bool abierta = false;
        bool operator==(const Fila &o) const { return ruta == o.ruta && carpeta == o.carpeta && nivel == o.nivel && abierta == o.abierta; }
    };
    void rehacer();
    void anadir(const QString &carpeta, int nivel, QList<Fila> &filas) const;

    QHash<QString, QStringList> m_carpetasEn, m_notasEn;
    QSet<QString> m_abiertas;
    QList<Fila> m_filas;
};
