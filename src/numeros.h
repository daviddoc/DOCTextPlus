#pragma once

#include <QPointer>
#include <QQuickPaintedItem>
#include <QTextDocument>

// Números de línea de un TextEdit. Solo dibuja los que se ven, y dice dónde está la línea del cursor.
class Numeros : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *editor READ editor WRITE ponerEditor NOTIFY cambioEditor)
    Q_PROPERTY(double arriba READ arriba WRITE ponerArriba NOTIFY cambioArriba) // dónde empieza el editor, en este elemento
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY cambioColor)
    Q_PROPERTY(QColor colorActual MEMBER m_colorActual NOTIFY cambioColor)
    Q_PROPERTY(bool cifras MEMBER m_cifras NOTIFY cambioPartes)
    Q_PROPERTY(bool flechas MEMBER m_flechas NOTIFY cambioPartes) // las de plegar
    Q_PROPERTY(double ancho READ ancho NOTIFY cambioAncho) // el que necesita
    Q_PROPERTY(int linea READ linea NOTIFY cambioLinea)    // la del cursor, desde 0
    Q_PROPERTY(double lineaY READ lineaY NOTIFY cambioLinea) // en el editor
    Q_PROPERTY(double lineaAlto READ lineaAlto NOTIFY cambioLinea)

public:
    explicit Numeros(QQuickItem *padre = nullptr);

    QQuickItem *editor() const { return m_editor; }
    void ponerEditor(QQuickItem *editor);
    double arriba() const { return m_arriba; }
    void ponerArriba(double y);
    double ancho() const { return m_ancho; }
    int linea() const { return m_linea; }
    double lineaY() const { return m_lineaY; }
    double lineaAlto() const { return m_lineaAlto; }

    void paint(QPainter *p) override;

    Q_INVOKABLE void recolocar(); // el cursor o el texto han cambiado
    Q_INVOKABLE bool enFlecha(double x, double y) const; // en este elemento
    Q_INVOKABLE int lineaEn(double y) const;
    // Para ir a la par con la vista de lectura: la línea con decimales, y su altura en el editor.
    Q_INVOKABLE double lineaExacta(double y) const;
    Q_INVOKABLE double alturaDe(double linea) const;
    Q_INVOKABLE int posicionDe(int linea) const;
    Q_INVOKABLE void seleccionar(int desde, int hasta); // líneas enteras

signals:
    void cambioEditor();
    void cambioArriba();
    void cambioColor();
    void cambioPartes();
    void cambioAncho();
    void cambioLinea();

private:
    QFont letra() const;
    double relleno() const; // el de arriba del TextEdit

    QPointer<QQuickItem> m_editor;
    QPointer<QTextDocument> m_documento;
    double m_arriba = 0, m_ancho = 0, m_lineaY = 0, m_lineaAlto = 0;
    int m_linea = 0;
    bool m_cifras = true, m_flechas = false;
    QColor m_color, m_colorActual;
};
