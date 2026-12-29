#pragma once

#include "editor.h"

#include <QAbstractListModel>

#include <functional>

// Notas abiertas. Cada nota tiene un solo documento, aunque esté en varias pestañas.
class Documentos : public QAbstractListModel
{
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : int(m_lista.size()); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole + 1, "documento"}}; }

    Editor *de(const QString &ruta) const;
    const QList<Editor *> &lista() const { return m_lista; }
    void anadir(Editor *e);
    void quitar(Editor *e);

private:
    QList<Editor *> m_lista;
};

// Pestañas: qué nota enseña cada una, por dónde iba y por qué notas ha pasado.
class Sesion : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(Editor *actual READ actual NOTIFY cambioActual) // nunca es nulo: sin nota, uno vacío
    Q_PROPERTY(int activa READ activa NOTIFY cambioActual)
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAtras READ puedeAtras NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAdelante READ puedeAdelante NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeReabrir READ puedeReabrir NOTIFY cambioPestanas)
    Q_PROPERTY(bool automatico READ automatico WRITE ponerAutomatico NOTIFY cambioAjustes)
    Q_PROPERTY(Documentos *documentos READ documentos CONSTANT)

public:
    struct Lugar {
        QString ruta;
        int cursor = 0;
        double altura = 0;
    };
    struct Pestana {
        Lugar aqui;
        QList<Lugar> atras, adelante;
    };
    enum Papel { Titulo = Qt::UserRole + 1, Ruta, SinGuardar, Problema, Activa };

    explicit Sesion(QObject *padre = nullptr);
    ~Sesion() override;

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantas(); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    Editor *actual() const;
    int activa() const { return m_activa; }
    int cuantas() const { return int(m_pestanas.size()); }
    bool puedeAtras() const { return m_activa >= 0 && !m_pestanas[m_activa].atras.isEmpty(); }
    bool puedeAdelante() const { return m_activa >= 0 && !m_pestanas[m_activa].adelante.isEmpty(); }
    bool puedeReabrir() const { return !m_cerradas.isEmpty(); }
    bool automatico() const { return m_entorno->automatico; }
    void ponerAutomatico(bool si);
    Documentos *documentos() { return &m_documentos; }
    std::shared_ptr<Entorno> entorno() const { return m_entorno; }

    // Cierra todo (sin preguntar) y prepara otra bóveda. «existe» dice si una ruta es de una nota.
    void ponerBoveda(const QString &raiz, bool permiso, bool memoria, std::shared_ptr<Historial> historial,
                     std::function<bool(const QString &)> existe);
    void ponerPermiso(bool si);
    void restaurar(); // las pestañas de la última vez
    void renombradas(const QHash<QString, QString> &rutas);
    void olvidar(const QStringList &rutas); // notas borradas: fuera sus pestañas

    // La interfaz avisa de que ya hay un TextEdit (dentro de un Flickable) para ese documento.
    Q_INVOKABLE void conectar(Editor *documento, QObject *textEdit, QObject *flickable);

    Q_INVOKABLE void abrir(const QString &ruta, bool nueva = false);
    Q_INVOKABLE void activar(int pestana);
    Q_INVOKABLE void siguiente(int paso);
    Q_INVOKABLE void navegar(int paso); // -1 atrás, 1 adelante
    Q_INVOKABLE void duplicar();
    Q_INVOKABLE void reabrir();
    Q_INVOKABLE void mover(int desde, int hasta);
    // Se puede llamar tal cual: si la nota no se deja soltar, no cierra y devuelve falso.
    Q_INVOKABLE bool cerrar(int pestana);
    Q_INVOKABLE QStringList rutasDe(const QList<int> &pestanas) const;
    // Primera nota (de esas, o de todas) que no se puede dejar sin decidir algo. Vacío si ninguna.
    Q_INVOKABLE QString atascada(const QStringList &rutas = {});
    Q_INVOKABLE void irA(const QString &ruta); // activa la pestaña que la tenga
    Q_INVOKABLE void apuntar(); // guarda las pestañas para la próxima vez

signals:
    void cambioActual();
    void cambioPestanas();
    void cambioAjustes();
    void aparte(const QString &titulo); // no se pudo guardar: la nota sigue en su pestaña
    void guardada(const QString &ruta);
    void cambiadaFuera(const QString &ruta);
    void creada(const QString &ruta);

protected:
    bool eventFilter(QObject *quien, QEvent *evento) override;

private:
    struct Vista {
        QPointer<QObject> texto, flickable;
    };
    int usos(const QString &ruta) const;
    Editor *asegurar(const QString &ruta);
    void soltar(const QString &ruta); // si ya no la usa ninguna pestaña
    void leerLugar();
    void ponerLugar();
    void rehacer(const std::function<void()> &cambio);
    void avisarEstado(const QString &ruta);

    std::shared_ptr<Entorno> m_entorno;
    std::unique_ptr<Editor> m_vacio;
    std::function<bool(const QString &)> m_existe;
    Documentos m_documentos;
    QHash<Editor *, Vista> m_vistas;
    QList<Pestana> m_pestanas;
    QList<Pestana> m_cerradas;
    int m_activa = -1;
    QTimer m_apuntar;
};
