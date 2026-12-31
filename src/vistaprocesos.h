#pragma once

#include "boveda.h"
#include "editor.h"
#include "procesos.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>

#include <functional>

// Las tablas de procesos de una nota abierta. Como la agenda, no tiene copia propia: lee el texto del editor
// y cada cambio es una edición suya. Sus filas son las de la tabla que se ve (centros o actividades).
class VistaProcesos : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QObject *editor READ editor WRITE ponerEditor NOTIFY cambioEditor) // el TextEdit
    Q_PROPERTY(Editor *documento MEMBER m_documento NOTIFY cambioEditor)
    Q_PROPERTY(Boveda *boveda MEMBER m_boveda NOTIFY cambioEditor)
    Q_PROPERTY(bool es READ es NOTIFY cambioEs)
    Q_PROPERTY(bool activa READ activa WRITE ponerActiva NOTIFY cambioActiva)
    Q_PROPERTY(QString hoja READ hoja WRITE ponerHoja NOTIFY cambio) // cen o act
    Q_PROPERTY(bool dosHojas READ dosHojas NOTIFY cambio)
    Q_PROPERTY(bool ocultar READ ocultar WRITE ponerOcultar NOTIFY cambio) // los pasos hechos
    Q_PROPERTY(int version READ version NOTIFY cambio)
    Q_PROPERTY(QString columnas READ columnas NOTIFY cambio)          // una letra por columna: «c», «x» (otro ponente) o «g» (separación)
    Q_PROPERTY(QStringList titulos READ titulos NOTIFY cambio)        // el nombre de cada una
    Q_PROPERTY(QStringList subtitulos READ subtitulos NOTIFY cambio)  // en las actividades, tipo y título
    Q_PROPERTY(QVariantList raras READ raras NOTIFY cambio)           // [{ ln, texto, motivo }]

public:
    enum Papel { Tipo = Qt::UserRole + 1, FilaT, Nombre, Codigo, Dep, Abierto, Clave, Celdas, Textos, Falta, ConDatos };

    explicit VistaProcesos(QObject *padre = nullptr);

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : int(m_filas.size()); }
    QVariant data(const QModelIndex &i, int papel) const override;
    QHash<int, QByteArray> roleNames() const override;

    QObject *editor() const { return m_editor; }
    void ponerEditor(QObject *e);
    bool es() const { return m_es; }
    bool activa() const { return m_activa; }
    void ponerActiva(bool si);
    QString hoja() const { return m_hoja; }
    void ponerHoja(const QString &h);
    bool dosHojas() const { return m_doc.tablas.size() > 1; }
    bool ocultar() const { return m_ocultar; }
    void ponerOcultar(bool si);
    int version() const { return m_version; }
    QString columnas() const;
    QStringList titulos() const;
    QStringList subtitulos() const;
    QVariantList raras() const;

    Q_INVOKABLE void mirar();
    // [{ col, nombre, detalle, etapa, hechos, total, tramos: [{ n, hecho }] }], los tramos del primero al último en el tiempo.
    Q_INVOKABLE QVariantList entidades() const;
    // Lo de un centro o una actividad: lo mismo y sus «bloques»: [{ clave, nombre, abierto, hechos, total, partes: [{ ponente, col, pasos }] }].
    Q_INVOKABLE QVariantMap ficha(int col);
    Q_INVOKABLE int vecina(int col, int pasos) const; // la entidad de al lado
    Q_INVOKABLE int duena(int col) const;             // la entidad de una columna
    // Un paso en todas las columnas: { nombre, codigo, clase, quedan, cuales: [{ col, nombre, estado, valor }] }.
    Q_INVOKABLE QVariantMap paso(int fila) const;
    // Para cambiar una celda: { nombre, de, clase (casilla, horas, desplazamiento, importe, texto o dato), estado, texto, ancho, horas, tarifa }.
    Q_INVOKABLE QVariantMap celda(int fila, int col) const;
    Q_INVOKABLE QVariantMap calcular(const QString &horas, int tarifa, int ancho) const; // { ok, texto, importe }
    Q_INVOKABLE static QString importe(const QString &escrito);                          // «300,00»; vacío si no lo es
    Q_INVOKABLE int lineaDe(int filaTabla) const { return tabla() ? tabla()->filas.value(filaTabla).linea : 0; }
    // Para seguir en el texto lo que se toca aquí, y al revés.
    Q_INVOKABLE QVariantMap zonaDe(int fila, int col) const; // { desde, largo } de una celda en el texto; -1 si no está
    Q_INVOKABLE QVariantMap celdaEn(int posicion);           // { hoja, fila, col }; -1 donde no haya
    Q_INVOKABLE QString sitio(const QString &hoja, int fila, int col) const; // «ROBLE › Informe final»
    Q_INVOKABLE int filaDe(int filaTabla) const;                                         // en la lista; -1 si está plegada

    // Plegar: a mano, hasta cerrar; de siempre, en los ajustes («a» desplegado, «p» plegado o vacío, según cómo vaya).
    Q_INVOKABLE void plegar(const QString &clave);
    Q_INVOKABLE void plegarTodo(bool si);
    Q_INVOKABLE void plegarEnFicha(const QString &clave);
    Q_INVOKABLE QVariantList bloques(const QString &hoja) const; // [{ clave, nombre, modo }]
    Q_INVOKABLE void ponerModo(const QString &hoja, const QString &clave, const QString &modo);

    // Devuelven { ok, mensaje }. Estados: «d» hecho, «p» vacía (pendiente), «n» no aplica; sin decirlo, el que sigue: vacía, hecho, no aplica. En varias, el que sigue al de la primera.
    Q_INVOKABLE QVariantMap marcar(const QVariantList &cuales, const QString &estado); // [{ fila, col }]
    Q_INVOKABLE QVariantMap marcarUna(int fila, int col, const QString &estado);
    Q_INVOKABLE QVariantMap ponerValor(int fila, int col, const QString &texto);
    Q_INVOKABLE void deshacer();

    // ---------- Organizar ----------
    // [{ clase: entidad o hueco, col, nombre, detalle, ponentes: [{ col, nombre }], fijo }]
    Q_INVOKABLE QVariantList columnasOrden() const;
    // [{ clase: proceso, sub o paso, fila, nombre, codigo, dep, conDatos }]
    Q_INVOKABLE QVariantList filasOrden() const;
    Q_INVOKABLE QStringList etiquetasLibres(const QString &escrito) const; // las que aún no están en la tabla que se ve
    Q_INVOKABLE QStringList personasLibres(int col, const QString &escrito) const;
    Q_INVOKABLE QString leida(const QString &etiqueta) const; // «ROBLE · cur · RADIO», o vacío si en esta tabla no vale
    Q_INVOKABLE QStringList otrosDatos() const;               // los que se pueden rellenar al añadir
    Q_INVOKABLE QVariantMap anadirEntidad(const QString &etiqueta, const QStringList &otros, int en);
    Q_INVOKABLE QVariantMap anadirPonente(int col, const QString &persona);
    Q_INVOKABLE QVariantMap quitarColumna(int col); // con sus ponentes; o uno de ellos, o una separación
    Q_INVOKABLE QString loQueSePierde(int col, int fila) const; // al quitar una columna o una fila; vacío si nada
    Q_INVOKABLE QVariantMap moverColumna(int col, int en); // un centro, una actividad o una separación
    Q_INVOKABLE QVariantMap ponerHueco(int en);
    Q_INVOKABLE QVariantMap renombrar(int col, const QString &nombre);
    Q_INVOKABLE QVariantMap anadirFila(int tras, const QString &clase, const QString &codigo, const QString &nombre);
    Q_INVOKABLE QVariantMap cambiarFila(int fila, const QString &codigo, const QString &nombre);
    Q_INVOKABLE QVariantMap moverFila(int fila, int antes);
    Q_INVOKABLE int dondeCae(int fila, int antes) const;
    Q_INVOKABLE QVariantMap quitarFila(int fila);
    Q_INVOKABLE QVariantList grupos() const; // para reiniciar el año: [{ nombre, detalle, filas, hechas }]
    Q_INVOKABLE QVariantMap vaciar(const QVariantList &filas);

    // Que se vea: despliega su bloque, en la tabla y en la ficha, y enseña los hechos si estaban ocultos.
    Q_INVOKABLE void descubrir(int fila);

    // Para el buscador de todo. «linea»: la de su paso, o Celda + tabla * 1000000 + fila * 1000 + columna.
    static constexpr int Celda = 1000000000;
    static QList<Fila> hallar(const QString &texto, const QString &consulta, int nota, const QStringList &personas);
    // Adónde lleva: { hoja, col, fila }; lo que no toque, -1.
    Q_INVOKABLE QVariantMap hallado(int linea) const;

signals:
    void cambioEditor();
    void cambioEs();
    void cambioActiva();
    void cambio();

private:
    struct Renglon {
        QString tipo, nombre, codigo, clave, celdas; // dato, proceso, sub o paso
        QStringList textos;
        int fila = -1, falta = 0;
        bool dep = false, abierto = false, conDatos = false;
        bool operator==(const Renglon &o) const
        {
            return fila == o.fila && falta == o.falta && dep == o.dep && conDatos == o.conDatos && abierto == o.abierto && tipo == o.tipo && nombre == o.nombre && codigo == o.codigo && clave == o.clave && celdas == o.celdas && textos == o.textos;
        }
    };
    const procesos::Tabla *tabla() const { return m_tabla >= 0 && m_tabla < m_doc.tablas.size() ? &m_doc.tablas[m_tabla] : nullptr; }
    QString texto() const { return m_texto ? m_texto->toPlainText() : QString(); }
    void elegirTabla();
    void rehacer();
    void poner(QList<Renglon> filas);
    bool abierto(const QString &clave) const;
    QString modo(const QString &hoja, const QString &clave) const;
    // Qué bloques se abren solos: los que están a medias o, si no hay, por el que se va.
    static QSet<QString> aMedias(const procesos::Tabla &t, const QList<int> &cols);
    static QVariantMap resumen(const procesos::Tabla &t, const procesos::Entidad &e);
    QVariantMap aplicar(const procesos::Resultado &r, const QString &mensaje);
    QVariantMap cambiar(const std::function<procesos::Resultado()> &hacer, const QString &mensaje); // si se puede escribir
    QString impedimento();

    QPointer<QObject> m_editor;
    QPointer<QTextDocument> m_texto;
    Editor *m_documento = nullptr;
    Boveda *m_boveda = nullptr;
    bool m_es = false, m_activa = false, m_sucio = true, m_ocultar = false;
    QString m_hoja = QStringLiteral("cen"), m_leido;
    int m_tabla = -1, m_version = 0, m_fichaDe = -1;
    procesos::Documento m_doc;
    QList<Renglon> m_filas;
    QHash<QString, bool> m_aMano, m_aManoFicha; // lo plegado y desplegado a mano
    QSet<QString> m_solos, m_solosFicha;        // lo que se abrió solo: no se cierra al ir marcando
    QString m_solosDe, m_solosFichaDe;
    QTimer m_espera;
};

// Una fila de casillas, dibujada de una vez: en la tabla puede haber cientos.
class FilaDeCasillas : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString celdas MEMBER m_celdas NOTIFY cambio)
    Q_PROPERTY(QStringList textos MEMBER m_textos NOTIFY cambio)
    Q_PROPERTY(QString columnas MEMBER m_columnas NOTIFY cambio)
    Q_PROPERTY(QString elegidas MEMBER m_elegidas NOTIFY cambio) // «1» en las que lo están
    Q_PROPERTY(int foco MEMBER m_foco NOTIFY cambio)
    Q_PROPERTY(int sobre MEMBER m_sobre NOTIFY cambio)
    Q_PROPERTY(qreal ancho MEMBER m_ancho NOTIFY cambio) // de una columna
    Q_PROPERTY(bool dep MEMBER m_dep NOTIFY cambio)
    Q_PROPERTY(bool oscuro MEMBER m_oscuro NOTIFY cambio)

public:
    static constexpr double Separacion = 24;
    explicit FilaDeCasillas(QQuickItem *padre = nullptr);
    void paint(QPainter *p) override;
    Q_INVOKABLE int columnaEn(qreal x) const; // -1 si no hay
    Q_INVOKABLE qreal xDe(int col) const;

signals:
    void cambio();

private:
    QString m_celdas, m_columnas, m_elegidas;
    QStringList m_textos;
    int m_foco = -1, m_sobre = -1;
    qreal m_ancho = 76;
    bool m_dep = false, m_oscuro = true;
};
