#pragma once

#include <QBuffer>
#include <QImage>
#include <QPdfDocument>
#include <QPdfPageRenderer>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariant>

// Un PDF abierto para leerlo. Va en una librería aparte («libvisorpdf.so» en Linux) que solo se carga
// al abrir el primero: el programa no necesita Qt PDF para arrancar.
class DocumentoPdf : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString archivo READ archivo WRITE ponerArchivo NOTIFY cambioArchivo)
    Q_PROPERTY(int paginas READ paginas NOTIFY cambio)
    Q_PROPERTY(QString error READ error NOTIFY cambio)
    Q_PROPERTY(bool pideClave READ pideClave NOTIFY cambio)
    Q_PROPERTY(QVariantList indice READ indice NOTIFY cambio)       // { titulo, nivel, pagina }
    Q_PROPERTY(QVariantList tamanos READ tamanos NOTIFY cambio)     // de cada página, en puntos
    Q_PROPERTY(int hallados READ hallados NOTIFY cambioBusqueda)
    Q_PROPERTY(bool buscando READ buscando NOTIFY cambioBusqueda)

public:
    explicit DocumentoPdf(QObject *padre = nullptr);
    ~DocumentoPdf() override;

    QString archivo() const { return m_archivo; }
    void ponerArchivo(const QString &a);
    int paginas() const { return m_tamanos.size(); }
    QString error() const { return m_error; }
    bool pideClave() const { return m_pideClave; }
    QVariantList indice() const { return m_indice; }
    QVariantList tamanos() const { return m_tamanos; }
    int hallados() const { return int(m_hallados.size()); }
    bool buscando() const { return m_busca.isActive(); }

    Q_INVOKABLE void abrirCon(const QString &clave);
    // Sin contar mayúsculas ni tildes. Va página a página, sin parar la pantalla.
    Q_INVOKABLE void buscar(const QString &texto);
    Q_INVOKABLE int paginaDe(int hallado) const { return hallado >= 0 && hallado < m_hallados.size() ? m_hallados[hallado].pagina : -1; }
    Q_INVOKABLE QVariantList marcasDe(int pagina) const; // { n, x, y, w, h }, en puntos
    // Dónde está una cita: en esa página o en la más cercana, hasta «lejos». { pagina, cajas }; vacío si no aparece.
    Q_INVOKABLE QVariantMap localizar(int pagina, const QString &cita, int lejos = 30);
    // Lo que hay entre dos puntos de una página (en puntos): sus cajas. El texto queda para copiarlo.
    Q_INVOKABLE QVariantList elegir(int pagina, const QPointF &desde, const QPointF &hasta, bool palabras = false); // «palabras»: enteras
    Q_INVOKABLE bool copiar() const;
    Q_INVOKABLE QString elegido() const { return m_elegido; }
    Q_INVOKABLE QString cita() const; // lo elegido, en una línea y sin las palabras partidas
    // Por dónde se iba la última vez.
    Q_INVOKABLE QVariantMap lugar() const;
    Q_INVOKABLE void apuntarLugar(int pagina, double parte, double zoom) const;

    QPdfPageRenderer *pintor() { return &m_pintor; }

signals:
    void cambioArchivo();
    void cambio();
    void cambioBusqueda();

private:
    struct Hallado {
        int pagina = 0;
        QList<QRectF> cajas;
    };
    void cargar();
    void seguirBuscando();
    void leerIndice();

    QPdfDocument m_doc;
    QPdfPageRenderer m_pintor;
    QBuffer m_datos; // los de otra app de Android
    QString m_archivo, m_error, m_elegido, m_clave, m_buscado;
    bool m_pideClave = false;
    QVariantList m_indice, m_tamanos;
    QList<Hallado> m_hallados;
    QTimer m_busca;
    int m_porBuscar = 0;
    int m_leida = -1; // la última página leída para localizar
    QString m_textoLeido;
};

// Una página en pantalla. Se dibuja en otro hilo y se suelta al dejar de verse.
class PaginaPdf : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(DocumentoPdf *documento READ documento WRITE ponerDocumento NOTIFY cambio)
    Q_PROPERTY(int pagina READ pagina WRITE ponerPagina NOTIFY cambio)
    Q_PROPERTY(bool pintada READ pintada NOTIFY pintadaCambiada)

public:
    explicit PaginaPdf(QQuickItem *padre = nullptr);
    DocumentoPdf *documento() const { return m_documento; }
    void ponerDocumento(DocumentoPdf *d);
    int pagina() const { return m_pagina; }
    void ponerPagina(int p);
    bool pintada() const { return !m_imagen.isNull(); }
    void paint(QPainter *p) override;

signals:
    void cambio();
    void pintadaCambiada();

protected:
    void geometryChange(const QRectF &nueva, const QRectF &antes) override;
    void componentComplete() override;

private:
    void pedir();
    QPointer<DocumentoPdf> m_documento;
    int m_pagina = -1;
    quint64 m_pedido = 0;
    QImage m_imagen;
    QSize m_tamano; // el pedido
    QTimer m_espera;
};

extern "C" Q_DECL_EXPORT void registrarVisorPdf();
