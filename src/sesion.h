#pragma once

#include "editor.h"
#include "reparto.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QRectF>

#include <functional>

class Sesion;

// Un panel: sus pestañas, y qué nota enseña, por dónde iba y por qué notas ha pasado cada una.
class Grupo : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(Editor *actual READ actual NOTIFY cambioActual) // nunca es nulo: sin nota, uno vacío
    Q_PROPERTY(int activa READ activa NOTIFY cambioActual)
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAtras READ puedeAtras NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAdelante READ puedeAdelante NOTIFY cambioPestanas)
    Q_PROPERTY(bool enfocado READ enfocado NOTIFY cambioFoco)
    Q_PROPERTY(QRectF zona READ zona NOTIFY cambioZona) // de 0 a 1
    Q_PROPERTY(int modo READ modo WRITE ponerModo NOTIFY cambioModo) // 0 editar, 1 las dos cosas, 2 leer

public:
    struct Lugar {
        QString ruta;
        int cursor = 0;
        double altura = 0; // -1: donde se vea el cursor
    };
    struct Pestana {
        Lugar aqui;
        QList<Lugar> atras, adelante;
        int id = 0; // para saber si es la misma
    };
    enum Papel { Titulo = Qt::UserRole + 1, Ruta, SinGuardar, Problema, Activa, Externa };

    Grupo(Sesion *sesion, int numero);

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantas(); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    Editor *actual() const;
    int activa() const { return m_activa; }
    int cuantas() const { return int(m_pestanas.size()); }
    bool puedeAtras() const { return m_activa >= 0 && !m_pestanas[m_activa].atras.isEmpty(); }
    bool puedeAdelante() const { return m_activa >= 0 && !m_pestanas[m_activa].adelante.isEmpty(); }
    bool enfocado() const;
    QRectF zona() const { return m_zona; }
    int numero() const { return m_numero; }
    int modo() const { return m_modo; }
    void ponerModo(int modo);

signals:
    void cambioActual();
    void cambioPestanas();
    void cambioFoco();
    void cambioZona();
    void cambioModo();

private:
    friend class Sesion;
    QString rutaActiva() const { return m_activa >= 0 ? m_pestanas[m_activa].aqui.ruta : QString(); }

    Sesion *m_sesion;
    int m_numero;
    QList<Pestana> m_pestanas;
    int m_activa = -1;
    int m_modo = 0;
    QRectF m_zona{0, 0, 1, 1};
};

// Un editor en pantalla. Cada nota abierta tiene uno; si se ve en varios paneles a la vez, uno más por panel.
class VistaNota : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Editor *documento READ documento CONSTANT)
    Q_PROPERTY(Grupo *grupo READ grupo NOTIFY cambioGrupo) // nulo: ahora no se ve
public:
    VistaNota(Editor *documento, bool espejo, QObject *padre) : QObject(padre), m_documento(documento), m_espejo(espejo) {}
    Editor *documento() const { return m_documento; }
    Grupo *grupo() const { return m_grupo; }
    // Se ha llevado la vista a otro sitio: no hay que devolverla a donde estaba.
    Q_INVOKABLE void sueltaLugar() { ++m_turno; }

signals:
    void cambioGrupo();
    void verCursor(); // que quede a la vista, esté donde esté

private:
    friend class Sesion;
    Editor *m_documento;
    bool m_espejo;
    QPointer<Grupo> m_grupo;
    QPointer<QObject> m_texto, m_flickable;
    QPointer<QTextDocument> m_doc;
    int m_turno = 0;
};

// Lista de objetos para un Repeater: los que siguen no se vuelven a crear.
class ListaObjetos : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int cuantos READ cuantos NOTIFY cambio)
public:
    ListaObjetos(const QByteArray &papel, QObject *padre) : QAbstractListModel(padre), m_papel(papel) {}
    int cuantos() const { return int(m_lista.size()); }
    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantos(); }
    QVariant data(const QModelIndex &i, int) const override { return i.isValid() && i.row() < m_lista.size() ? QVariant::fromValue(m_lista[i.row()]) : QVariant(); }
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole + 1, m_papel}}; }
    void anadir(QObject *o);
    void quitar(QObject *o);

signals:
    void cambio();

private:
    QByteArray m_papel;
    QList<QObject *> m_lista;
};

// Las notas abiertas. Cada una tiene un solo documento, aunque esté en varias pestañas o paneles.
class Documentos
{
public:
    Editor *de(const QString &ruta) const;
    const QList<Editor *> &lista() const { return m_lista; }
    int rowCount() const { return int(m_lista.size()); }

private:
    friend class Sesion;
    QList<Editor *> m_lista;
};

// Todo lo abierto: los paneles y sus notas. Lo que no dice de qué panel es, va con el que tiene el foco.
class Sesion : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Editor *actual READ actual NOTIFY cambioActual)
    Q_PROPERTY(int activa READ activa NOTIFY cambioActual)
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAtras READ puedeAtras NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeAdelante READ puedeAdelante NOTIFY cambioPestanas)
    Q_PROPERTY(bool puedeReabrir READ puedeReabrir NOTIFY cambioPestanas)
    Q_PROPERTY(bool automatico READ automatico WRITE ponerAutomatico NOTIFY cambioAjustes)
    Q_PROPERTY(Grupo *grupo READ grupo NOTIFY cambioActual) // el que tiene el foco
    Q_PROPERTY(ListaObjetos *grupos READ grupos CONSTANT)
    Q_PROPERTY(ListaObjetos *vistas READ vistas CONSTANT)
    Q_PROPERTY(QVariantList separadores READ separadores NOTIFY cambioReparto)

public:
    using Lugar = Grupo::Lugar;
    using Pestana = Grupo::Pestana;

    explicit Sesion(QObject *padre = nullptr);
    ~Sesion() override;

    Editor *actual() const { return m_foco->actual(); }
    int activa() const { return m_foco->activa(); }
    int cuantas() const { return m_foco->cuantas(); }
    bool puedeAtras() const { return m_foco->puedeAtras(); }
    bool puedeAdelante() const { return m_foco->puedeAdelante(); }
    bool puedeReabrir() const { return !m_cerradas.isEmpty(); }
    bool automatico() const { return m_entorno->automatico; }
    void ponerAutomatico(bool si);
    Grupo *grupo() const { return m_foco; }
    QList<Grupo *> listaGrupos() const; // en orden
    ListaObjetos *grupos() { return &m_grupos; }
    ListaObjetos *vistas() { return &m_vistas; }
    QVariantList separadores() const;
    Documentos *documentos() { return &m_documentos; }
    std::shared_ptr<Entorno> entorno() const { return m_entorno; }

    // Cierra todo lo de la bóveda (sin preguntar) y prepara otra. Los archivos de fuera siguen abiertos. «existe» dice si una ruta es de una nota.
    void ponerBoveda(const QString &raiz, bool permiso, bool memoria, std::shared_ptr<Historial> historial,
                     std::function<bool(const QString &)> existe);
    void ponerPermiso(bool si);
    void restaurar(); // las pestañas y los paneles de la última vez
    void renombradas(const QHash<QString, QString> &rutas);
    void olvidar(const QStringList &rutas); // notas borradas: fuera sus pestañas

    // La interfaz avisa de que ya hay un TextEdit (dentro de un Flickable) para esa vista.
    Q_INVOKABLE void conectar(VistaNota *vista, QObject *textEdit, QObject *flickable);

    Q_INVOKABLE void abrir(const QString &ruta, bool nueva = false);
    Q_INVOKABLE void activar(int pestana);
    Q_INVOKABLE void siguiente(int paso);
    Q_INVOKABLE void navegar(int paso); // -1 atrás, 1 adelante
    Q_INVOKABLE void duplicar();
    Q_INVOKABLE void reabrir();
    Q_INVOKABLE void mover(int desde, int hasta);
    // Se puede llamar tal cual: si la nota no se deja soltar, no cierra y devuelve falso.
    Q_INVOKABLE bool cerrar(int pestana);
    Q_INVOKABLE bool sinGuardar(int pestana); // esa nota tiene algo pendiente
    Q_INVOKABLE QStringList rutasDe(const QList<int> &pestanas) const; // las que dejarían de estar abiertas
    // Primera nota (de esas, o de todas) que no se puede dejar sin decidir algo. Vacío si ninguna.
    Q_INVOKABLE QString atascada(const QStringList &rutas = {});
    Q_INVOKABLE bool abierta(const QString &ruta) const { return usos(ruta) > 0; } // en alguna pestaña
    // Al pasar a otra app: escribe los archivos de fuera que esperan a ese momento y apunta lo demás.
    void alSalir();
    void soltarDormidas(qint64 rato = 180000);
    Q_INVOKABLE void irA(const QString &ruta); // activa la pestaña que la tenga
    Q_INVOKABLE void apuntar(); // guarda las pestañas para la próxima vez

    // Paneles. Lados: 0 izquierda, 1 derecha, 2 arriba, 3 abajo.
    Q_INVOKABLE void enfocar(Grupo *grupo);
    Q_INVOKABLE void enfocarSiguiente(int paso);
    // Con «pestana», se la lleva al panel nuevo; sin ella (-1), la nota queda en los dos.
    Q_INVOKABLE void dividir(Grupo *grupo, int lado, Grupo *de = nullptr, int pestana = -1);
    Q_INVOKABLE void llevar(Grupo *de, int pestana, Grupo *a, int hueco);
    Q_INVOKABLE void llevarAlSiguiente();
    Q_INVOKABLE void juntar(); // todas las pestañas en el panel del foco
    Q_INVOKABLE void moverSeparador(int cual, double a);

signals:
    void cambioActual();
    void cambioPestanas();
    void cambioAjustes();
    void cambioReparto();
    void aparte(const QString &titulo); // no se pudo guardar: la nota sigue en su pestaña
    void guardada(const QString &ruta);
    void cambiadaFuera(const QString &ruta);
    void creada(const QString &ruta);
    void textoCambiado(const QString &ruta); // de fuera de la bóveda o sin guardar: el índice no lo sabe
    void soltada(); // se ha cerrado alguna nota: hay memoria que devolver

protected:
    bool eventFilter(QObject *quien, QEvent *evento) override;

private:
    friend class Grupo;
    int usos(const QString &ruta) const;
    bool existe(const QString &ruta) const;
    Editor *asegurar(const QString &ruta);
    void quitarVista(VistaNota *v);
    void soltarSobrantes();
    void soltar(Editor *e);
    bool vistaVisible(const Editor *e) const;
    VistaNota *vistaDe(const Grupo *g) const;
    void repartirVistas();
    void recolocar(); // las zonas de los paneles
    void leerLugares();
    void ponerLugar(Grupo *g);
    bool cursorVisible(const Grupo *g) const;
    // Todo cambio de pestañas o paneles pasa por aquí.
    void cambiar(const std::function<void()> &cambio);
    void avisarEstado(const QString &ruta);
    Grupo *crearGrupo(int modo = 0);

    std::shared_ptr<Entorno> m_entorno;
    std::unique_ptr<Editor> m_vacio;
    std::function<bool(const QString &)> m_existe;
    Documentos m_documentos;
    QList<VistaNota *> m_listaVistas;
    ListaObjetos m_vistas{"vista", nullptr}, m_grupos{"grupo", nullptr};
    QHash<int, Grupo *> m_porNumero;
    Grupo *m_foco = nullptr;
    Reparto m_reparto;
    QList<Pestana> m_cerradas;
    int m_sigNumero = 1, m_sigId = 1;
    QTimer m_apuntar, m_dormir;
    QElapsedTimer m_reloj;
    QHash<const Editor *, qint64> m_desde; // las que no se ven, y desde cuándo
};
