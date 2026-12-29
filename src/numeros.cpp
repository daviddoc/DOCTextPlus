#include "numeros.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPainter>
#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextLayout>

Numeros::Numeros(QQuickItem *padre)
    : QQuickPaintedItem(padre)
{
    connect(this, &Numeros::cambioColor, this, [this] { update(); });
}

void Numeros::ponerEditor(QQuickItem *editor)
{
    if (m_editor == editor)
        return;
    if (m_documento)
        m_documento->documentLayout()->disconnect(this);
    m_editor = editor;
    auto *d = editor ? editor->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_documento = d ? d->textDocument() : nullptr;
    if (m_documento) {
        connect(m_documento->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &Numeros::recolocar);
        connect(m_documento->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] { update(); });
    }
    emit cambioEditor();
    recolocar();
}

void Numeros::ponerArriba(double y)
{
    if (qFuzzyCompare(m_arriba + 1, y + 1))
        return;
    m_arriba = y;
    emit cambioArriba();
    update();
}

QFont Numeros::letra() const
{
    QFont f = m_editor ? m_editor->property("font").value<QFont>() : QFont();
    f.setPixelSize(qMax(9, f.pixelSize() - 2));
    return f;
}

double Numeros::relleno() const
{
    return m_editor ? m_editor->property("topPadding").toDouble() : 0;
}

void Numeros::recolocar()
{
    if (!m_documento || !m_editor)
        return;
    const int cifras = qMax(2, int(QString::number(m_documento->blockCount()).size()));
    const double ancho = QFontMetricsF(letra()).horizontalAdvance(QLatin1Char('0')) * cifras + 22;
    if (!qFuzzyCompare(ancho, m_ancho)) {
        m_ancho = ancho;
        emit cambioAncho();
    }
    const QTextBlock b = m_documento->findBlock(m_editor->property("cursorPosition").toInt());
    if (b.isValid()) {
        const QRectF r = m_documento->documentLayout()->blockBoundingRect(b);
        const double y = r.y() + relleno();
        if (b.blockNumber() != m_linea || !qFuzzyCompare(y + 1, m_lineaY + 1) || !qFuzzyCompare(r.height() + 1, m_lineaAlto + 1)) {
            m_linea = b.blockNumber();
            m_lineaY = y;
            m_lineaAlto = r.height();
            emit cambioLinea();
        }
    }
    update();
}

QTextBlock Numeros::bloqueEn(double y) const
{
    int a = 0, b = m_documento->blockCount() - 1;
    auto *capa = m_documento->documentLayout();
    while (a < b) {
        const int medio = (a + b) / 2;
        if (capa->blockBoundingRect(m_documento->findBlockByNumber(medio)).bottom() > y)
            b = medio;
        else
            a = medio + 1;
    }
    return m_documento->findBlockByNumber(a);
}

int Numeros::lineaEn(double y) const
{
    return m_documento ? bloqueEn(y - m_arriba - relleno()).blockNumber() : -1;
}

void Numeros::seleccionar(int desde, int hasta)
{
    if (!m_documento || !m_editor)
        return;
    const QTextBlock a = m_documento->findBlockByNumber(qMin(desde, hasta)), b = m_documento->findBlockByNumber(qMax(desde, hasta));
    if (!a.isValid() || !b.isValid())
        return;
    // Con su salto, para que al cortarla no quede un hueco.
    const int fin = qMin(b.position() + b.length(), m_documento->characterCount() - 1);
    QMetaObject::invokeMethod(m_editor, "select", Q_ARG(int, a.position()), Q_ARG(int, fin));
}

void Numeros::paint(QPainter *p)
{
    if (!m_documento || !m_editor)
        return;
    const double origen = m_arriba + relleno();
    auto *capa = m_documento->documentLayout();
    p->setFont(letra());
    for (QTextBlock b = bloqueEn(-origen); b.isValid(); b = b.next()) {
        const QRectF r = capa->blockBoundingRect(b);
        if (r.y() + origen > height())
            break;
        const QTextLayout *t = b.layout();
        const double base = t && t->lineCount() ? t->lineAt(0).y() + t->lineAt(0).ascent() : r.height() * 0.8;
        p->setPen(b.blockNumber() == m_linea ? m_colorActual : m_color);
        const QString n = QString::number(b.blockNumber() + 1);
        p->drawText(QPointF(width() - 10 - p->fontMetrics().horizontalAdvance(n), r.y() + origen + base), n);
    }
}
