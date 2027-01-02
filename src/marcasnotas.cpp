#include "marcasnotas.h"

#include "ayudas.h"
#include "texto.h"

#include <QAbstractTextDocumentLayout>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QSGRectangleNode>
#include <QTextBlock>
#include <QTextLayout>

MarcasNotas::MarcasNotas(QQuickItem *padre) : QQuickItem(padre)
{
    setFlag(ItemHasContents);
    m_espera.setSingleShot(true);
    m_espera.setInterval(250);
    connect(&m_espera, &QTimer::timeout, this, &MarcasNotas::situar);
    connect(this, &MarcasNotas::cambioVista, this, &QQuickItem::polish);
}

void MarcasNotas::ponerEditor(QQuickItem *e)
{
    if (e == m_editor)
        return;
    if (m_doc)
        m_doc->disconnect(this);
    m_editor = e;
    auto *d = e ? e->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_doc = d ? d->textDocument() : nullptr;
    if (m_doc)
        connect(m_doc, &QTextDocument::contentsChanged, this, [this] {
            if (!m_filas.isEmpty())
                m_espera.start();
        });
    if (e)
        for (const auto s : {&QQuickItem::widthChanged, &QQuickItem::heightChanged})
            connect(e, s, this, &QQuickItem::polish);
    emit cambioFuente();
    situar();
}

void MarcasNotas::ponerFilas(const QVariantList &f)
{
    if (f == m_filas)
        return;
    m_filas = f;
    emit cambioFuente();
    situar();
}

QVariantMap MarcasNotas::buscarEn(const QString &trozo, const QString &cita)
{
    const auto t = Localizador(trozo).parte(cita);
    return t.first < 0 ? QVariantMap() : QVariantMap{{QStringLiteral("desde"), t.first}, {QStringLiteral("hasta"), t.second}};
}

void MarcasNotas::situar()
{
    QVariantList tramos;
    m_sitios.clear();
    if (m_doc && !m_filas.isEmpty()) {
        QString texto = m_doc->toRawText(); // con los saltos como los entiende el resto
        texto.replace(QChar(0x2029), u'\n').replace(QChar(0x2028), u'\n');
        const Localizador l(texto);
        for (const QVariant &v : std::as_const(m_filas)) {
            const QVariantMap f = v.toMap();
            const QString cita = f.value(QStringLiteral("cita")).toString(), ancla = f.value(QStringLiteral("ancla")).toString();
            if (f.value(QStringLiteral("clase")) != QLatin1String("nota") || cita.isEmpty() || !ancla.startsWith(u'L'))
                continue;
            const auto t = l.tramo(ancla, cita);
            if (t.first < 0)
                continue;
            const int cat = f.value(QStringLiteral("cat")).toInt();
            m_sitios += {t.first, t.second, cat};
            tramos += QVariantMap{{QStringLiteral("id"), f.value(QStringLiteral("id"))}, {QStringLiteral("cat"), cat}, {QStringLiteral("cita"), cita},
                                  {QStringLiteral("linea"), l.lineaDe(t.first)}, {QStringLiteral("hasta"), l.lineaDe(qMax(t.first, t.second - 1))}};
        }
        std::sort(m_sitios.begin(), m_sitios.end(), [](const Tramo &a, const Tramo &b) { return a.desde < b.desde; });
    }
    if (tramos != m_tramos) {
        m_tramos = tramos;
        emit cambio();
    }
    polish();
}

void MarcasNotas::updatePolish()
{
    QList<std::pair<QRectF, int>> zonas;
    if (m_doc && m_editor && !m_sitios.isEmpty()) {
        const double arriba = m_editor->property("topPadding").toDouble(), izquierda = m_editor->property("leftPadding").toDouble();
        auto *capa = m_doc->documentLayout();
        for (QTextBlock b = Ayudas::bloqueEn(m_doc, m_desde - m_alto / 2 - arriba); b.isValid() && zonas.size() < 2000; b = b.next()) {
            if (!b.isVisible())
                continue;
            const QRectF r = capa->blockBoundingRect(b);
            if (r.y() + arriba > m_desde + m_alto * 1.5)
                break;
            const int p = b.position(), fin = p + b.length() - 1;
            for (const Tramo &t : std::as_const(m_sitios)) {
                if (t.desde > fin)
                    break;
                if (t.hasta <= p)
                    continue;
                const int a = qMax(t.desde, p) - p, z = qMin(t.hasta, fin) - p;
                for (int i = 0; i < b.layout()->lineCount(); ++i) {
                    const QTextLine l = b.layout()->lineAt(i);
                    const int la = l.textStart(), lz = la + l.textLength();
                    if (z <= la || a >= lz)
                        continue;
                    const double x = l.cursorToX(qMax(a, la)), x2 = l.cursorToX(qMin(z, lz));
                    zonas.append({QRectF(izquierda + b.layout()->position().x() + qMin(x, x2), arriba + r.y() + l.y(), qAbs(x2 - x), l.height()), t.cat});
                }
            }
        }
    }
    if (zonas != m_zonas) {
        m_zonas = zonas;
        update();
    }
}

QSGNode *MarcasNotas::updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *)
{
    delete viejo;
    if (m_zonas.isEmpty())
        return nullptr;
    auto *raiz = new QSGNode;
    for (const auto &z : std::as_const(m_zonas)) {
        QColor c(m_colores.value(z.second).toString());
        c.setAlphaF(0.3f);
        QSGRectangleNode *r = window()->createRectangleNode();
        r->setRect(z.first);
        r->setColor(c);
        raiz->appendChildNode(r);
    }
    return raiz;
}
