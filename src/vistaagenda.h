#pragma once

#include "agenda.h"
#include "boveda.h"
#include "editor.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QPointer>
#include <QQuickPaintedItem>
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
    Q_PROPERTY(QString busca READ busca WRITE ponerBusca NOTIFY cambioFiltro) // solo lo que coincida, en todas las vistas
    Q_PROPERTY(QString desde READ desde WRITE ponerDesde NOTIFY cambioDesde) // el día elegido en la lista, que se ve aunque ya haya pasado o no tenga nada; vacío: hoy
    Q_PROPERTY(QString vista READ vista WRITE ponerVista NOTIFY cambioVista) // lista, semana, mes, ano o tablero; se recuerda
    Q_PROPERTY(QStringList categorias READ categorias NOTIFY cambio)
    Q_PROPERTY(QVariantList cuentas READ cuentas NOTIFY cambio) // ver «cuentasDe»
    Q_PROPERTY(QString hoy READ hoy NOTIFY cambio)
    Q_PROPERTY(int version READ version NOTIFY cambio) // cambia con el contenido
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambio)
    Q_PROPERTY(QVariantList raras READ raras NOTIFY cambio) // líneas que no se entienden bien: [{ ln, texto, motivo }]

public:
    enum Papel { Tipo = Qt::UserRole + 1, Titulo, Detalle, Dia, Ln, Que, Hora, HoraFin, Texto, Proyecto, Personas, Fecha, Tarde, Subtareas, Avance, Ultimo, Grupo };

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
    QString desde() const { return m_desde; }
    void ponerDesde(const QString &d);
    QString vista() const { return m_vista; }
    void ponerVista(const QString &v);
    QStringList categorias() const { return m_doc.categorias; }
    QVariantList cuentas() const { return cuentasDe(m_doc, m_hoy); }
    QString hoy() const { return m_hoy; }
    int version() const { return m_version; }
    int cuantas() const { return int(m_filas.size()); }
    QVariantList raras() const;

    Q_INVOKABLE void mirar(); // vuelve a leer el texto si ha cambiado

    // Unos días seguidos, para la tira y el mes: [{ dia, numero, letra, mes, hoy, finde, festivo, clases }].
    Q_INVOKABLE QVariantList dias(const QString &desde, int cuantos) const;
    // Para las otras vistas. Cada elemento lleva los mismos datos que una fila de la lista, y «plano», sin formato.
    Q_INVOKABLE QVariantList delDia(const QString &dia, bool conPeriodos = true) const;
    Q_INVOKABLE QVariantList periodos(const QString &desde, int dias) const; // los que tocan esos días
    // Columnas: [{ titulo, detalle, destino, clase, hoy, festivo, finde, filas }]. «destino»: lo que pide «soltar».
    Q_INVOKABLE QVariantList semana(const QString &lunes) const;
    Q_INVOKABLE QVariantList tablero() const;
    Q_INVOKABLE QVariantList mes(const QString &primero) const; // 42 días: los datos de «dias» y sus «filas»
    Q_INVOKABLE QVariantList ano(const QString &dia) const;     // 12 meses del curso: [{ dia, nombre, hueco, dias }], con los días para «DiasDelMes»
    Q_INVOKABLE QString tituloDe(const QString &vista, const QString &dia) const;
    Q_INVOKABLE QString mover(const QString &vista, const QString &dia, int pasos) const; // una semana, un mes o un curso más allá
    Q_INVOKABLE QString mas(const QString &dia, int cuantos) const { return agenda::mas(dia, cuantos); }
    Q_INVOKABLE QString lunes(const QString &dia) const { return agenda::lunes(dia); }
    Q_INVOKABLE int entre(const QString &a, const QString &b) const { return agenda::entre(a, b); }
    Q_INVOKABLE QString nombreMes(const QString &dia) const;
    Q_INVOKABLE QString nombreDia(const QString &dia) const; // «Hoy», «Mañana», «jue 31 dic»
    Q_INVOKABLE int filaDeDia(const QString &dia) const;     // la de su grupo, o la del siguiente; -1 si no hay
    Q_INVOKABLE int filaDe(int ln) const;
    Q_INVOKABLE QVariantList hallados() const;                          // las líneas de lo que pasa el filtro, por fechas
    Q_INVOKABLE int halladosEn(const QString &vista, const QString &dia) const; // cuántos de ellos se ven ahí
    Q_INVOKABLE int halladosAntes() const;                                      // los de antes de hoy
    Q_INVOKABLE int otroHallado(int ln, const QString &dia, int paso) const;    // el siguiente o el anterior al de esa línea, o a ese día; -1 si no hay
    Q_INVOKABLE int duena(int ln) const; // la tarea o el evento de una línea del texto, aunque sea una subtarea suya; -1 si no es de ninguno
    Q_INVOKABLE bool seVe(int ln) const; // es una tarea o un evento sin hacer: se puede enseñar aquí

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
    Q_INVOKABLE QVariantMap enVarias(const QVariantList &lineas, const QString &que, const QString &valor = {});
    Q_INVOKABLE QVariantMap atrasadasAHoy();
    // Arrastrar: «dia:2026-12-29», hoy, tarea, evento, espera, difusion o «cat:Nombre».
    Q_INVOKABLE QVariantMap soltar(int ln, const QString &destino);
    Q_INVOKABLE QVariantMap ponerCuenta(int ln, bool si);
    Q_INVOKABLE QVariantMap categoria(const QString &que, const QString &nombre, const QString &nuevo = {}, int paso = 0);
    Q_INVOKABLE int tareasDe(const QString &categoria) const;
    Q_INVOKABLE static QString sinCuenta(const QString &texto);
    Q_INVOKABLE void deshacer();

    // Lo que coincide, para el buscador de todo: primero lo que viene y luego lo pasado.
    static QList<Fila> hallar(const QString &texto, const QString &consulta, const QString &hoy, int nota);

    // Lo que lleva #countdown y no ha acabado: [{ ln, texto, proyecto, fin, queda, cuando, avance }]. Sin principio, «avance» es -1.
    static QVariantList cuentasDe(const agenda::Documento &d, const QString &hoy);

    static QDateTime ahoraFija; // para las pruebas

signals:
    void cambioEditor();
    void cambioEs();
    void cambioActiva();
    void cambioFiltro();
    void cambioDesde();
    void cambioVista();
    void cambio();

private:
    struct Renglon {
        QString tipo; // grupo, elemento, ahora, periodo o nada
        QString titulo, detalle, dia, clase, hora, horaFin, texto, proyecto, personas, fecha, subs, grupo;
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
    QVariantMap mapa(const agenda::Elemento &e, bool conFecha) const;
    QList<agenda::Elemento> cosasDe(const QString &dia) const; // en orden, sin los periodos
    QList<agenda::Elemento> periodosDe(const QString &desde, const QString &hasta) const;
    Renglon filaPeriodo(const agenda::Elemento &e) const;
    bool pasa(const agenda::Elemento &e) const;
    QList<const agenda::Elemento *> losHallados() const;
    QStringList nombresDePersonas() const;
    QStringList tipos() const;
    QVariantMap aplicar(const agenda::Resultado &r, const QString &mensaje);
    QString impedimento(int ln = -1); // por qué no se puede cambiar; vacío si se puede

    QPointer<QObject> m_editor;
    QPointer<QTextDocument> m_texto;
    Editor *m_documento = nullptr;
    Boveda *m_boveda = nullptr;
    bool m_es = false, m_activa = false, m_sucio = true;
    QString m_vista, m_filtro = QStringLiteral("todo"), m_desde, m_busca, m_hoy, m_leido;
    agenda::Documento m_doc;
    QList<Renglon> m_filas;
    QTimer m_espera, m_minuto;
    int m_version = 0;
};

// Los días de un mes, con más color cuantas más cosas tengan.
class DiasDelMes : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString dias MEMBER m_dias NOTIFY cambio)
    Q_PROPERTY(int hueco MEMBER m_hueco NOTIFY cambio) // casillas vacías antes del 1
    Q_PROPERTY(bool oscuro MEMBER m_oscuro NOTIFY cambio) // para volver a dibujar con otro tema

public:
    explicit DiasDelMes(QQuickItem *padre = nullptr);
    void paint(QPainter *p) override;

signals:
    void cambio();

private:
    QString m_dias;
    int m_hueco = 0;
    bool m_oscuro = true;
};
