#include "hallador.h"
#include "ayudas.h"

#include <QAbstractTextDocumentLayout>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QSGRectangleNode>
#include <QTextBlock>
#include <QTextLayout>

#include <algorithm>

Hallador::Hallador(QQuickItem *padre)
    : QQuickItem(padre)
{
    setFlag(ItemHasContents);
    m_espera.setSingleShot(true);
    m_espera.setInterval(120);
    connect(&m_espera, &QTimer::timeout, this, [this] { alDia(); });
    connect(this, &Hallador::cambioVista, this, [this] { polish(); });
}

void Hallador::componentComplete()
{
    QQuickItem::componentComplete();
    auto *d = m_editor ? m_editor->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_doc = d ? d->textDocument() : nullptr;
    if (!m_doc)
        return;
    m_antes = numero("selectionStart");
    m_antesFin = numero("selectionEnd");
    connect(this, &Hallador::cambioBusca, this, &Hallador::buscar);
    connect(m_doc, &QTextDocument::contentsChanged, this, [this] {
        if (m_doc->revision() == m_revision)
            return; // no es texto: también avisa al seleccionar
        m_sucio = true;
        m_espera.start();
    });
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] { polish(); });
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] { polish(); });
    connect(m_editor, SIGNAL(selectionStartChanged()), this, SLOT(mirarCual()));
    connect(m_editor, SIGNAL(selectionEndChanged()), this, SLOT(mirarCual()));
    buscar();
}

void Hallador::buscar()
{
    m_sucio = false;
    m_espera.stop();
    m_hay.clear();
    if (!m_doc)
        return;
    m_revision = m_doc->revision();
    const Busca b{m_texto, m_pone, m_caso, m_palabra, m_regex};
    const QRegularExpression re = expresionDe(b, &m_error);
    if (re.isValid()) {
        QString t = m_doc->toRawText();
        t.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
        t.replace(QChar::LineSeparator, QLatin1Char('\n'));
        m_hay = hallar(t, re, b);
        if (limitado())
            m_hay.removeIf([a = m_ini.position(), f = m_fin.position()](const Cambio &c) { return c.desde < a || c.hasta > f; });
    }
    m_cual = -1;
    mirarCual();
    polish();
}

void Hallador::mirarCual()
{
    if (m_sucio || !m_editor)
        return;
    const int a = numero("selectionStart"), f = numero("selectionEnd");
    const auto it = std::lower_bound(m_hay.cbegin(), m_hay.cend(), a, [](const Cambio &c, int p) { return c.desde < p; });
    const int n = it != m_hay.cend() && it->desde == a && it->hasta == f && f > a ? int(it - m_hay.cbegin()) + 1 : 0;
    if (n == m_cual)
        return;
    m_cual = n;
    emit cambio();
}

int Hallador::ir(int paso, bool aqui)
{
    alDia();
    const int a = m_doc ? numero("selectionStart") : 0, f = m_doc ? numero("selectionEnd") : 0;
    const Cambio *este = nullptr, *primero = nullptr;
    const auto n = m_hay.size();
    for (qsizetype k = 0; k < n && !este; ++k) {
        const Cambio &c = m_hay[paso > 0 ? k : n - 1 - k];
        if (c.hasta == c.desde)
            continue;
        if (!primero)
            primero = &c;
        if (paso > 0 ? c.desde >= (aqui ? a : f) : c.hasta <= a)
            este = &c;
    }
    if (!este)
        este = primero;
    if (!este)
        return -1;
    const int desde = int(este->desde), hasta = int(este->hasta);
    QMetaObject::invokeMethod(m_editor, "select", Q_ARG(int, desde), Q_ARG(int, hasta));
    alDia();
    return m_doc->findBlock(desde).blockNumber();
}

int Hallador::reemplazarEste()
{
    alDia();
    if (!puede())
        return -1;
    if (m_cual > 0) {
        buscar(); // con lo que se pone ahora
        const Cambio c = m_hay.value(m_cual - 1);
        cambiarTrozo(m_nota->documento(), int(c.desde), int(c.hasta), c.nuevo);
        m_editor->setProperty("cursorPosition", int(c.desde + c.nuevo.size()));
    }
    return ir(1);
}

int Hallador::reemplazarTodos()
{
    if (!puede())
        return 0;
    buscar();
    if (m_hay.isEmpty())
        return 0;
    const int n = cuantos();
    QTextDocument *d = m_nota->documento();
    QString t = m_doc->toRawText();
    t.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    t.replace(QChar::LineSeparator, QLatin1Char('\n'));
    cambiarTrozo(d, 0, d->characterCount() - 1, reemplazar(t, m_hay));
    alDia();
    return n;
}

bool Hallador::limitar(bool si)
{
    if (!m_doc)
        return false;
    m_ini = m_fin = {};
    if (si) {
        int a = numero("selectionStart"), f = numero("selectionEnd");
        if (a == f || m_cual > 0) { // lo que hay es un hallazgo, no lo que se eligió
            a = m_antes;
            f = qMin(m_antesFin, m_doc->characterCount() - 1);
        }
        if (f > a) {
            m_ini = m_fin = QTextCursor(m_doc);
            m_ini.setPosition(a);
            m_ini.setKeepPositionOnInsert(true);
            m_fin.setPosition(f);
        }
    }
    buscar();
    emit cambio();
    return limitado() == si;
}

void Hallador::updatePolish()
{
    QList<QRectF> zonas;
    if (m_doc && m_editor && !m_hay.isEmpty() && !m_sucio) {
        const double arriba = m_editor->property("topPadding").toDouble(), izquierda = m_editor->property("leftPadding").toDouble();
        auto *capa = m_doc->documentLayout();
        QTextBlock b = Ayudas::bloqueEn(m_doc, m_desde - m_alto / 2 - arriba);
        auto it = std::lower_bound(m_hay.cbegin(), m_hay.cend(), b.position(), [](const Cambio &c, int p) { return c.hasta <= p; });
        for (; b.isValid() && it != m_hay.cend() && zonas.size() < 3000; b = b.next()) {
            if (!b.isVisible())
                continue;
            const QRectF r = capa->blockBoundingRect(b);
            if (r.y() + arriba > m_desde + m_alto * 1.5)
                break;
            const int p = b.position(), fin = p + b.length() - 1;
            while (it != m_hay.cend() && it->hasta <= p)
                ++it;
            for (auto k = it; k != m_hay.cend() && k->desde <= fin; ++k) {
                const int a = int(qMax<qsizetype>(k->desde, p)) - p, z = int(qMin<qsizetype>(k->hasta, fin)) - p;
                for (int i = 0; i < b.layout()->lineCount(); ++i) {
                    const QTextLine l = b.layout()->lineAt(i);
                    const int la = l.textStart(), lz = la + l.textLength();
                    if (z <= la || a >= lz)
                        continue;
                    const double x = l.cursorToX(qMax(a, la)), x2 = l.cursorToX(qMin(z, lz));
                    zonas.append(QRectF(izquierda + b.layout()->position().x() + qMin(x, x2) - 1, arriba + r.y() + l.y(), qAbs(x2 - x) + 2, l.height()));
                }
            }
        }
    }
    if (zonas != m_zonas) {
        m_zonas = zonas;
        update();
    }
}

QSGNode *Hallador::updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *)
{
    delete viejo;
    if (m_zonas.isEmpty())
        return nullptr;
    auto *raiz = new QSGNode;
    for (const QRectF &z : std::as_const(m_zonas)) {
        QSGRectangleNode *r = window()->createRectangleNode();
        r->setRect(z);
        r->setColor(m_color);
        raiz->appendChildNode(r);
    }
    return raiz;
}
