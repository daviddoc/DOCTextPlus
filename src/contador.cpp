#include "contador.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextLayout>

namespace contador {

int maximo(const QString &tras)
{
    static const QRegularExpression re(QStringLiteral("^contador:\\s*(\\d{1,9})\\s*$"));
    const auto m = re.match(tras);
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}
int contar(const QString &s)
{
    int n = 0;
    for (const QChar c : s)
        n += !c.isLowSurrogate();
    return n;
}
int corte(const QString &s, int max)
{
    int i = 0;
    for (int k = 0; i < s.size() && k < max; ++k)
        i += s[i].isHighSurrogate() && i + 1 < s.size() ? 2 : 1;
    return i;
}
int nivel(int n, int max)
{
    const double r = max > 0 ? double(n) / max : n > 0 ? 2 : 0;
    return r > 1 ? 4 : r >= 0.9 ? 3 : r >= 0.8 ? 2 : r >= 0.6 ? 1 : 0;
}
QList<Bloque> bloques(const QTextDocument *d)
{
    static const QRegularExpression abre(QStringLiteral("^ {0,3}(`{3,}|~{3,})[ \\t]*(.*)$"));
    QList<Bloque> r;
    // Lo que abre una valla: el mismo signo, al menos tantas veces y nada más.
    const auto cierra = [](const QString &t, const QString &v) {
        const QString s = t.trimmed();
        return s.size() >= v.size() && s.count(v[0]) == s.size() && t.indexOf(v[0]) <= 3;
    };
    for (QTextBlock b = d->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (!t.contains(QLatin1String("```")) && !t.contains(QLatin1String("~~~")))
            continue;
        const auto m = abre.match(t);
        if (!m.hasMatch())
            continue;
        const QTextBlock primera = b;
        QTextBlock ultima = b;
        for (b = b.next(); b.isValid() && !cierra(b.text(), m.captured(1)); b = b.next())
            ultima = b;
        if (const int max = maximo(m.captured(2).trimmed()); max >= 0) {
            Bloque x;
            x.max = max;
            x.abre = primera.blockNumber();
            x.cierra = b.isValid() ? b.blockNumber() : ultima.blockNumber();
            x.desde = x.hasta = primera.position() + primera.length() - 1;
            if (ultima != primera) {
                x.desde = primera.next().position();
                x.hasta = ultima.position() + ultima.length() - 1;
                for (QTextBlock k = primera.next(); k.isValid() && k.blockNumber() <= ultima.blockNumber(); k = k.next())
                    x.n += contar(k.text()) + (k != ultima);
            }
            r += x;
        }
        if (!b.isValid())
            break;
    }
    return r;
}

} // namespace contador

using namespace contador;

static QString cuerpo(const QTextDocument *d, const Bloque &b)
{
    QTextCursor c(const_cast<QTextDocument *>(d));
    c.setPosition(b.desde);
    c.setPosition(b.hasta, QTextCursor::KeepAnchor);
    return c.selectedText().replace(QChar::ParagraphSeparator, u'\n').replace(QChar::LineSeparator, u'\n');
}

Contador::Contador(QObject *padre) : QObject(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(40);
    connect(&m_espera, &QTimer::timeout, this, &Contador::mirar);
    m_colocar.setSingleShot(true);
    m_colocar.setInterval(0);
    connect(&m_colocar, &QTimer::timeout, this, &Contador::recolocar);
}
void Contador::ponerEditor(QQuickItem *e)
{
    if (e == m_editor)
        return;
    m_editor = e;
    auto *q = e ? e->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_doc = q ? q->textDocument() : nullptr;
    if (m_doc) {
        connect(m_doc, &QTextDocument::contentsChanged, &m_espera, qOverload<>(&QTimer::start));
        connect(e, SIGNAL(cursorPositionChanged()), this, SLOT(elActual()));
    }
    m_espera.start();
}
void Contador::ponerExceso(bool si)
{
    if (si == m_exceso)
        return;
    m_exceso = si;
    recolocar();
}
void Contador::mirar()
{
    if (!m_doc)
        return;
    const bool habia = !m_bloques.isEmpty();
    m_bloques = bloques(m_doc);
    if (habia || !m_bloques.isEmpty()) {
        recolocar();
        elActual();
    }
}
void Contador::recolocar()
{
    if (!m_doc || !m_editor || (m_bloques.isEmpty() && m_etiquetas.isEmpty()))
        return;
    const double izquierda = m_editor->property("leftPadding").toDouble(), arriba = m_editor->property("topPadding").toDouble();
    const auto *capa = m_doc->documentLayout();
    QVariantList etiquetas, sobra;
    for (const Bloque &b : std::as_const(m_bloques)) {
        const QTextBlock f = m_doc->findBlockByNumber(b.cierra);
        if (!f.isValid())
            return; // el texto ya es otro: enseguida se vuelve a mirar
        if (f.isVisible() && f.layout()->lineCount() > 0) {
            const QTextLine l = f.layout()->lineAt(f.layout()->lineCount() - 1);
            const QRectF r = capa->blockBoundingRect(f);
            etiquetas += QVariantMap{{QStringLiteral("texto"), QStringLiteral("%1/%2").arg(b.n).arg(b.max)}, {QStringLiteral("nivel"), nivel(b.n, b.max)}, {QStringLiteral("x"), izquierda + r.x() + l.naturalTextRect().right() + 12},
                                     {QStringLiteral("y"), arriba + r.y() + l.y()}, {QStringLiteral("alto"), l.height()}};
        }
        if (!m_exceso || b.n <= b.max)
            continue;
        int va = 0;
        for (QTextBlock k = m_doc->findBlock(b.desde); k.isValid() && k.position() <= b.hasta; k = k.next()) {
            const int suyos = contar(k.text());
            if (va + suyos > b.max && k.isVisible()) {
                const int en = corte(k.text(), qMax(0, b.max - va));
                const QRectF r = capa->blockBoundingRect(k);
                for (int i = 0; i < k.layout()->lineCount() && sobra.size() < 400; ++i) {
                    const QTextLine l = k.layout()->lineAt(i);
                    if (l.textStart() + l.textLength() <= en)
                        continue;
                    const double x = l.cursorToX(qMax(en, l.textStart()));
                    sobra += QRectF(izquierda + r.x() + x, arriba + r.y() + l.y(), qMax(3.0, l.naturalTextRect().right() - x), l.height());
                }
            }
            va += suyos + 1;
        }
    }
    if (etiquetas != m_etiquetas || sobra != m_sobra) {
        m_etiquetas = etiquetas;
        m_sobra = sobra;
        emit cambio();
    }
}
void Contador::elActual()
{
    QVariantMap a;
    if (m_doc && m_editor && !m_bloques.isEmpty()) {
        const int linea = m_doc->findBlock(m_editor->property("cursorPosition").toInt()).blockNumber();
        const auto lejos = [linea](const Bloque &b) { return linea < b.abre ? b.abre - linea : linea > b.cierra ? linea - b.cierra : 0; };
        const Bloque *m = &m_bloques.constFirst();
        for (const Bloque &b : std::as_const(m_bloques))
            if (lejos(b) < lejos(*m))
                m = &b;
        a = {{QStringLiteral("texto"), QStringLiteral("%1/%2").arg(m->n).arg(m->max)}, {QStringLiteral("nivel"), nivel(m->n, m->max)}, {QStringLiteral("dentro"), lejos(*m) == 0}};
    }
    if (a != m_actual) {
        m_actual = a;
        emit cambioActual();
    }
}
void Contador::copiar(int cual) const
{
    if (m_doc && cual >= 0 && cual < m_bloques.size())
        QGuiApplication::clipboard()->setText(cuerpo(m_doc, bloques(m_doc).value(cual)));
}
