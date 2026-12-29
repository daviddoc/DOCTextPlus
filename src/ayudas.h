#pragma once

#include "boveda.h"
#include "editor.h"
#include "lista.h"
#include "listas.h"
#include "sugerir.h"
#include "tablas.h"

#include <QPointer>
#include <QQuickItem>
#include <QTextBlock>
#include <QTextCursor>
#include <QVariantList>



// Lo que ayuda a escribir Markdown en un editor: tablas que se alinean, listas que siguen y se numeran solas,
// plegado y dibujos de fondo (guías, llamadas). Hay uno por editor en pantalla.
// Los cambios de texto van siempre al documento principal de la nota, que es el que sabe deshacer.
class Ayudas : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *editor MEMBER m_editor)
    Q_PROPERTY(Editor *documento MEMBER m_nota)
    Q_PROPERTY(Boveda *fuente MEMBER m_fuente) // de donde salen las notas, etiquetas, personas y snippets
    Q_PROPERTY(bool guias MEMBER m_guias NOTIFY cambioAjustes)
    Q_PROPERTY(bool numerar MEMBER m_numerar NOTIFY cambioAjustes)     // las listas numeradas, solas
    Q_PROPERTY(QString sangria MEMBER m_sangria NOTIFY cambioAjustes)  // "2", "4" o "tab"
    Q_PROPERTY(QString nivel MEMBER m_nivel NOTIFY cambioAjustes)      // "no", "izquierda" o "final"
    Q_PROPERTY(QColor colorGuia MEMBER m_colorGuia NOTIFY cambioAjustes)
    Q_PROPERTY(QColor colorRama MEMBER m_colorRama NOTIFY cambioAjustes)
    Q_PROPERTY(double desde READ desde WRITE ponerDesde NOTIFY cambioVista) // lo que se ve, en el editor
    Q_PROPERTY(double alto READ alto WRITE ponerAlto NOTIFY cambioVista)
    Q_PROPERTY(bool puedePlegar READ puedePlegar CONSTANT)
    Q_PROPERTY(bool prosa READ prosa NOTIFY cambioProsa)
    Q_PROPERTY(bool enTabla READ enTabla NOTIFY cambioTabla)
    Q_PROPERTY(QRectF tabla READ tabla NOTIFY cambioTabla) // su sitio en el editor
    Q_PROPERTY(bool tapa READ tapa NOTIFY cambioTabla)     // hay texto justo encima
    Q_PROPERTY(bool filtrada READ filtrada NOTIFY cambioFiltro)
    Q_PROPERTY(bool filtrando MEMBER m_filtrando) // se está escribiendo el filtro
    Q_PROPERTY(QString cuentaFiltro READ cuentaFiltro NOTIFY cambioFiltro)
    Q_PROPERTY(QVariantList marcas READ marcas NOTIFY cambioMarcas) // [{ texto, x, y, alto, linea, plegado }]
    Q_PROPERTY(bool sugiriendo READ sugiriendo NOTIFY cambioSugerencias)
    Q_PROPERTY(Lista *sugerencias READ sugerencias CONSTANT)
    Q_PROPERTY(int marcada READ marcada NOTIFY cambioSugerencias)
    Q_PROPERTY(QRectF lugar READ lugar NOTIFY cambioSugerencias) // la letra desde la que se sugiere

public:
    explicit Ayudas(QQuickItem *padre = nullptr);
    ~Ayudas() override;

    double desde() const { return m_desde; }
    void ponerDesde(double y);
    double alto() const { return m_alto; }
    void ponerAlto(double a);
    static bool puedePlegar();
    bool prosa() const { return m_prosa; }
    bool enTabla() const { return m_tabla.isValid(); }
    QRectF tabla() const { return m_tabla; }
    bool tapa() const { return m_tapa; }
    bool filtrada() const { return !m_filtro.isEmpty(); }
    QString cuentaFiltro() const;
    QVariantList marcas() const { return m_marcas; }

    // Todas devuelven si han hecho algo.
    Q_INVOKABLE bool enTablaHacer(const QString &orden);
    Q_INVOKABLE bool copiarTabla(); // para Excel: lo seleccionado de la tabla o, si no hay nada, entera
    Q_INVOKABLE bool tablaElegida() const; // si hay una donde el cursor o en lo seleccionado
    Q_INVOKABLE void insertarTabla();
    Q_INVOKABLE bool csvEnTabla(); // lo seleccionado
    Q_INVOKABLE void filtrar(const QString &texto);
    Q_INVOKABLE void pegar(bool sinConvertir = false);
    Q_INVOKABLE void sangrar(bool dentro);
    Q_INVOKABLE void moverLineas(int sentido);
    Q_INVOKABLE bool plegar(int linea = -1); // o desplegar; sin línea, por el cursor
    Q_INVOKABLE void plegarTodo(bool si);
    Q_INVOKABLE bool hayTabla(int posicion) const;
    // negrita, cursiva, tachado, resaltar, codigo, titulo1…, casilla, vinetas, numerada, cita, enlace…
    Q_INVOKABLE bool formato(const QString &orden);
    Q_INVOKABLE void insertar(const QString &texto, int atras = 0); // en lugar de la selección
    Q_INVOKABLE void deshacer(bool rehacer = false);
    Q_INVOKABLE void moverCursor(int paso);
    bool sugiriendo() const { return m_sugiriendo; }
    Lista *sugerencias() { return &m_sugerencias; }
    int marcada() const { return m_marcada; }
    QRectF lugar() const { return m_lugar; }
    Q_INVOKABLE void mirarSugerencias(bool pedido = true);
    Q_INVOKABLE void elegirSugerencia(int cual);
    Q_INVOKABLE void cerrarSugerencias();
    void alinearYa(); // sin esperar a salir de la celda

    // Para quien dibuja el margen.
    static bool plegable(const QTextBlock &b);
    static bool plegado(const QTextBlock &b);
    static QTextBlock bloqueEn(const QTextDocument *d, double y);

signals:
    void cambioAjustes();
    void cambioVista();
    void cambioProsa();
    void cambioTabla();
    void cambioFiltro();
    void cambioMarcas();
    void cambioPliegues();
    void cambioSugerencias();

protected:
    void componentComplete() override;
    bool eventFilter(QObject *quien, QEvent *evento) override;
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *) override;

private slots:
    void alMoverCursor();
    void alComponer();
    void alComponerPalabra();

private:
    struct Trazo {
        QRectF zona;
        QColor color;
        bool operator==(const Trazo &o) const { return zona == o.zona && color == o.color; }
    };
    QTextDocument *principal() const { return m_nota ? m_nota->documento() : nullptr; }
    bool soyPrincipal() const { return m_doc && m_doc == principal(); }
    bool editable() const;
    bool componiendo() const;
    listas::Leer lector() const;
    tablas::Tabla tablaEn(int posicion) const;
    QSet<int> filasOcultas(const tablas::Tabla &t) const;
    int inicio(int linea) const { return m_doc->findBlockByNumber(linea).position(); }
    int cursor() const { return m_editor->property("cursorPosition").toInt(); }
    int desdeSel() const { return m_editor->property("selectionStart").toInt(); }
    int hastaSel() const { return m_editor->property("selectionEnd").toInt(); }
    void elegir(int ancla, int cursor);
    // Cambia ese trozo de la nota; «junto»: se deshace a la vez que lo último.
    void cambiar(int desde, int hasta, const QString &nuevo, bool junto = false);
    bool poner(const tablas::Tabla &t, const tablas::Escrita &e, bool junto = false);
    void aplicar(const QList<listas::Cambio> &cambios, bool junto);

    void cambiado(int desde, int quitados, int puestos);
    void tras(); // después de cada cambio de texto
    void renumerar(int primera, int ultima, int *hasta, const QList<int> &aMano);
    void colgar(int primera, int ultima); // sangra lo que no cabe en la línea
    void alinearAlSalir(bool aunqueSiga);
    void verTodoLoDelCursor();
    void repasarVisibles();
    void mirarTabla();
    void dibujarEntera(bool si);
    bool intro(bool dentro);
    bool tabular(bool atras);
    bool fueraDeGuiones(const QKeyEvent *t);
    bool titulosDeMarcada();
    void cambiarLineas(const QList<listas::Cambio> &cambios);
    void poner(int desde, int hasta, const QString &texto, int atras);
    void envolver(const QString &marca);
    static bool enCodigoLinea(const QTextBlock &b);
    void moverSugerencia(int a);
    bool teclaDeSugerencias(int tecla);

    QPointer<QQuickItem> m_editor;
    QPointer<Editor> m_nota;
    QPointer<QTextDocument> m_doc;
    bool m_guias = false, m_numerar = true, m_prosa = false;
    QString m_sangria = QStringLiteral("2"), m_nivel = QStringLiteral("no");
    QColor m_colorGuia, m_colorRama;
    double m_desde = 0, m_alto = 0;
    double m_hechoDesde = 0, m_hechoHasta = -1; // lo que está dibujado

    bool m_propio = false;    // el cambio es de formato, no de texto
    bool m_pendiente = false; // hay cambios sin repasar
    bool m_todo = false, m_deFuera = false, m_recienAlineada = false, m_pulsado = false, m_tocando = false;
    int m_a = -1, m_b = -1;   // qué ha cambiado
    int m_cambios = 0;
    bool m_cifras = false;    // solo se han escrito o borrado cifras
    QTextCursor m_celda;      // la última celda en la que se ha escrito

    bool m_entera = false;
    bool m_hayPliegues = false, m_hayOcultos = false;
    QString m_filtro;
    bool m_filtrando = false;
    QTextCursor m_filtroEn;
    int m_vistas = 0, m_total = 0;

    QPointer<Boveda> m_fuente;
    Lista m_sugerencias;
    QList<Sugerencia> m_elegibles;
    bool m_plegada = false; // la llamada que se elija, plegada
    bool m_sugiriendo = false, m_junto = false;
    bool m_tecleado = false; // el cambio viene de escribir
    int m_marcada = 0, m_sugDesde = -1, m_callado = -1;
    QRectF m_lugar;

    QRectF m_tabla;
    bool m_tapa = false;
    int m_lineaCursor = -1;
    QVariantList m_marcas;
    QList<Trazo> m_trazos;
};
