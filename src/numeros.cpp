#include "numeros.h"
#include "ayudas.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextLayout>

namespace {
constexpr double ANCHO_FLECHA = 16;
}

Numeros::Numeros(QQuickItem *padre)
    : QQuickPaintedItem(padre)
{
    connect(this, &Numeros::cambioColor, this, [this] { update(); });
    connect(this, &Numeros::cambioPartes, this, &Numeros::recolocar);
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
    const double total = (m_cifras ? ancho : 4) + (m_flechas ? ANCHO_FLECHA : 0);
    if (!qFuzzyCompare(total, m_ancho)) {
        m_ancho = total;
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

bool Numeros::enFlecha(double x, double y) const
{
    return m_flechas && m_documento && x >= width() - ANCHO_FLECHA - 2 && Ayudas::plegable(m_documento->findBlockByNumber(lineaEn(y)));
}

int Numeros::lineaEn(double y) const
{
    return m_documento ? Ayudas::bloqueEn(m_documento, y - m_arriba - relleno()).blockNumber() : -1;
}

double Numeros::lineaExacta(double y) const
{
    if (!m_documento)
        return 0;
    const double donde = y - m_arriba - relleno();
    const QTextBlock b = Ayudas::bloqueEn(m_documento, donde);
    const QRectF r = m_documento->documentLayout()->blockBoundingRect(b);
    return donde <= 0 || !b.isValid() ? 0 : b.blockNumber() + (r.height() > 0 ? qBound(0.0, (donde - r.y()) / r.height(), 0.999) : 0);
}

double Numeros::alturaDe(double linea) const
{
    if (!m_documento)
        return 0;
    const QTextBlock b = m_documento->findBlockByNumber(qBound(0, int(linea), m_documento->blockCount() - 1));
    const QRectF r = m_documento->documentLayout()->blockBoundingRect(b);
    return relleno() + r.y() + r.height() * (linea - int(linea));
}

int Numeros::posicionDe(int linea) const
{
    return m_documento ? m_documento->findBlockByNumber(qBound(0, linea, m_documento->blockCount() - 1)).position() : 0;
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
    for (QTextBlock b = Ayudas::bloqueEn(m_documento, -origen); b.isValid(); b = b.next()) {
        if (!b.isVisible())
            continue;
        const QRectF r = capa->blockBoundingRect(b);
        if (r.y() + origen > height())
            break;
        const QTextLayout *t = b.layout();
        const double base = t && t->lineCount() ? t->lineAt(0).y() + t->lineAt(0).ascent() : r.height() * 0.8;
        if (m_cifras) {
            p->setPen(b.blockNumber() == m_linea ? m_colorActual : m_color);
            const QString n = QString::number(b.blockNumber() + 1);
            p->drawText(QPointF(width() - (m_flechas ? ANCHO_FLECHA + 2 : 10) - p->fontMetrics().horizontalAdvance(n), r.y() + origen + base), n);
        }
        if (m_flechas && Ayudas::plegable(b)) {
            const bool cerrado = Ayudas::plegado(b);
            const double x = width() - ANCHO_FLECHA / 2 - 1, y = r.y() + origen + (t && t->lineCount() ? t->lineAt(0).y() + t->lineAt(0).height() / 2 : r.height() / 2);
            QPainterPath f;
            if (cerrado) {
                f.moveTo(x - 2.5, y - 5);
                f.lineTo(x + 2.5, y);
                f.lineTo(x - 2.5, y + 5);
            } else {
                f.moveTo(x - 5, y - 2.5);
                f.lineTo(x, y + 2.5);
                f.lineTo(x + 5, y - 2.5);
            }
            p->setRenderHint(QPainter::Antialiasing);
            p->setOpacity(cerrado ? 1 : 0.9);
            p->setPen(QPen(cerrado ? QColor(61, 174, 233) : m_color, 2));
            p->drawPath(f);
            p->setOpacity(1);
        }
    }
}
