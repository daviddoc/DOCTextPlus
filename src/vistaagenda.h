#pragma once

#include "agenda.h"
#include "boveda.h"
#include "editor.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QPointer>
#include <QTimer>

// La agenda de una nota abierta, para verla y cambiarla como lista. No tiene copia propia: lee el texto del editor
// y cada cambio es una edición suya, que se guarda y se deshace como si se hubiera escrito.
class VistaAgenda : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject *editor READ editor WRITE ponerEditor NOTIFY cambioEditor) // el TextEdit
    Q_PROPERTY(Editor *documento MEMBER m_documento NOTIFY cambioEditor)
    Q_PROPERTY(Boveda *boveda MEMBER m_boveda NOTIFY cambioEditor) // de donde salen etiquetas y personas
    Q_PROPERTY(bool es READ es NOTIFY cambioEs)                    // esta nota es una agenda
    Q_PROPERTY(bool activa READ activa WRITE ponerActiva NOTIFY cambioActiva) // se está viendo
    Q_PROPERTY(QString filtro READ filtro WRITE ponerFiltro NOTIFY cambioFiltro) // todo, tarea o evento
    Q_PROPERTY(QString busca READ busca WRITE ponerBusca NOTIFY cambioFiltro)
    Q_PROPERTY(QString hoy READ hoy NOTIFY cambio)
    Q_PROPERTY(int version READ version NOTIFY cambio) // cambia con el contenido
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambio)
    Q_PROPERTY(QVariantList raras READ raras NOTIFY cambio) // líneas que no se entienden bien: [{ ln, texto, motivo }]

public:
    enum Papel { Tipo = Qt::UserRole + 1, Titulo, Detalle, Dia, Ln, Que, Hora, HoraFin, Texto, Proyecto, Personas, Fecha, Tarde, Subtareas, Avance, Ultimo };

    explicit VistaAgenda(QObject *padre = nullptr);

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuantas(); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    QObject *editor() const { return m_editor; }
    void ponerEditor(QObject *e);
    bool es() const { return m_es; }
    bool activa() const { return m_activa; }
    void ponerActiva(bool si);
    QString filtro() const { return m_filtro; }
    void ponerFiltro(const QString &f);
    QString busca() const { return m_busca; }
    void ponerBusca(const QString &b);
    QString hoy() const { return m_hoy; }
    int version() const { return m_version; }
    int cuantas() const { return int(m_filas.size()); }
    QVariantList raras() const;

    Q_INVOKABLE void mirar(); // vuelve a leer el texto si ha cambiado

    // Unos días seguidos, para la tira y el mes: [{ dia, numero, letra, mes, hoy, finde, festivo, clases }].
    Q_INVOKABLE QVariantList dias(const QString &desde, int cuantos) const;
    Q_INVOKABLE QString mas(const QString &dia, int cuantos) const { return agenda::mas(dia, cuantos); }
    Q_INVOKABLE QString lunes(const QString &dia) const { return agenda::lunes(dia); }
    Q_INVOKABLE int entre(const QString &a, const QString &b) const { return agenda::entre(a, b); }
    Q_INVOKABLE QString nombreMes(const QString &dia) const;
    Q_INVOKABLE QString nombreDia(const QString &dia) const; // «Hoy», «Mañana», «jue 31 dic»
    Q_INVOKABLE int filaDeDia(const QString &dia) const;     // la de su grupo, o la del siguiente; -1 si no hay
    Q_INVOKABLE int filaDe(int ln) const;

    // Lo que hay en una línea, para editarlo; con -1, uno nuevo.
    Q_INVOKABLE QVariantMap datosDe(int ln) const;
    // Separa lo que ya se entiende de lo escrito: { cambio, texto, dia, fin, dias, hora, horaFin, proyectos, personas, evento }.
    // Mientras se escribe, solo lo que va antes del último espacio; al acabar, todo.
    Q_INVOKABLE QVariantMap separar(const QString &escrito, bool acabado) const;
    // Las mismas sugerencias que en una nota tras «#» o «@»: [{ titulo, detalle, tipo, texto }].
    Q_INVOKABLE QVariantList sugerir(const QString &antes) const;

    // Devuelven { ok, mensaje, ln }. Si no se puede, el mensaje dice por qué.
    Q_INVOKABLE QVariantMap guardar(const QVariantMap &datos); // el de «ln», o uno nuevo (varios, con «dias»)
    Q_INVOKABLE QVariantMap accion(int ln, const QString &que, const QString &valor = {}, const QString &otro = {});
    Q_INVOKABLE QVariantMap convertir(int ln); // de tarea a evento y al revés
    Q_INVOKABLE QVariantMap atrasadasAHoy();
    Q_INVOKABLE void deshacer();

    // Lo que coincide, para el buscador de todo: primero lo que viene y luego lo pasado.
    static QList<Fila> hallar(const QString &texto, const QString &consulta, const QString &hoy, int nota);

    static QDateTime ahoraFija; // para las pruebas

signals:
    void cambioEditor();
    void cambioEs();
    void cambioActiva();
    void cambioFiltro();
    void cambio();

private:
    struct Renglon {
        QString tipo; // grupo, elemento, ahora, periodo o nada
        QString titulo, detalle, dia, clase, hora, horaFin, texto, proyecto, personas, fecha, subs;
        int ln = -1;
        double avance = 0;
        bool tarde = false, ultimo = false;
        bool igual(const Renglon &o) const; // sin mirar la línea
    };
    static QDateTime ahora() { return ahoraFija.isValid() ? ahoraFija : QDateTime::currentDateTime(); }
    QString texto() const;
    void rehacer();
    void poner(QList<Renglon> filas);
    Renglon filaDe(const agenda::Elemento &e, bool conFecha) const;
    bool pasa(const agenda::Elemento &e) const;
    QStringList nombresDePersonas() const;
    QStringList tipos() const;
    QVariantMap aplicar(const agenda::Resultado &r, const QString &mensaje);
    QString impedimento(int ln = -1); // por qué no se puede cambiar; vacío si se puede

    QPointer<QObject> m_editor;
    QPointer<QTextDocument> m_texto;
    Editor *m_documento = nullptr;
    Boveda *m_boveda = nullptr;
    bool m_es = false, m_activa = false, m_sucio = true;
    QString m_filtro = QStringLiteral("todo"), m_busca, m_hoy, m_leido;
    agenda::Documento m_doc;
    QList<Renglon> m_filas;
    QTimer m_espera, m_minuto;
    int m_version = 0;
};
