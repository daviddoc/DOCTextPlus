#include "visorpdf.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QPdfBookmarkModel>
#include <QRegularExpression>
#include <QPdfSelection>
#include <QQuickWindow>
#include <QSettings>
#include <qqml.h>

#include <cmath>

DocumentoPdf::DocumentoPdf(QObject *padre) : QObject(padre)
{
    m_pintor.setDocument(&m_doc);
    m_pintor.setRenderMode(QPdfPageRenderer::RenderMode::MultiThreaded);
    m_busca.setInterval(0);
    connect(&m_busca, &QTimer::timeout, this, &DocumentoPdf::seguirBuscando);
}

DocumentoPdf::~DocumentoPdf()
{
    m_pintor.setRenderMode(QPdfPageRenderer::RenderMode::SingleThreaded); // que el hilo termine antes de soltar el documento
}

void DocumentoPdf::ponerArchivo(const QString &a)
{
    if (a == m_archivo)
        return;
    m_archivo = a;
    m_clave.clear();
    cargar();
    emit cambioArchivo();
}

void DocumentoPdf::abrirCon(const QString &clave)
{
    m_clave = clave;
    cargar();
}

void DocumentoPdf::cargar()
{
    m_leida = -1;
    m_textoLeido.clear();
    buscar({});
    m_doc.close();
    m_datos.close();
    m_tamanos.clear();
    m_indice.clear();
    m_error.clear();
    m_elegido.clear();
    m_pideClave = false;
    if (!m_archivo.isEmpty()) {
        m_doc.setPassword(m_clave);
        if (m_archivo.startsWith(QLatin1String("content:"))) {
            QFile f(m_archivo);
            if (f.open(QIODevice::ReadOnly)) {
                m_datos.setData(f.readAll());
                m_datos.open(QIODevice::ReadOnly);
                m_doc.load(&m_datos);
            }
        } else {
            m_doc.load(m_archivo);
        }
        if (m_doc.status() == QPdfDocument::Status::Ready) {
            m_tamanos.reserve(m_doc.pageCount());
            for (int i = 0; i < m_doc.pageCount(); ++i)
                m_tamanos += m_doc.pagePointSize(i);
            leerIndice();
        } else if (m_doc.error() == QPdfDocument::Error::IncorrectPassword) {
            m_pideClave = true;
            m_error = m_clave.isEmpty() ? tr("Este PDF tiene contraseña.") : tr("La contraseña no es esa.");
        } else {
            m_error = QFileInfo::exists(m_archivo) || m_archivo.startsWith(QLatin1String("content:")) ? tr("No se puede leer este PDF.") : tr("El archivo ya no está ahí.");
        }
    }
    emit cambio();
}

void DocumentoPdf::leerIndice()
{
    QPdfBookmarkModel m;
    m.setDocument(&m_doc);
    const QHash<int, QByteArray> papeles = m.roleNames();
    int titulo = Qt::DisplayRole, pagina = -1;
    for (auto p = papeles.begin(); p != papeles.end(); ++p) {
        if (*p == "title")
            titulo = p.key();
        else if (*p == "page" || *p == "pageNumber")
            pagina = p.key();
    }
    const auto andar = [&](const auto &yo, const QModelIndex &de, int nivel) -> void {
        for (int i = 0; i < m.rowCount(de) && m_indice.size() < 4000; ++i) {
            const QModelIndex x = m.index(i, 0, de);
            m_indice += QVariantMap{{QStringLiteral("titulo"), m.data(x, titulo)}, {QStringLiteral("nivel"), nivel}, {QStringLiteral("pagina"), m.data(x, pagina)}};
            if (nivel < 8)
                yo(yo, x, nivel + 1);
        }
    };
    andar(andar, {}, 0);
}

// Letra a letra, para que las posiciones sigan valiendo.
static QString llano(const QString &t)
{
    QString r = t;
    for (QChar &c : r) {
        if (c.isSpace())
            c = u' ';
        else if (c.decompositionTag() == QChar::Canonical && c != u'ñ' && c != u'Ñ')
            c = c.decomposition().at(0);
        c = c.toLower();
    }
    return r;
}

void DocumentoPdf::buscar(const QString &texto)
{
    m_busca.stop();
    m_hallados.clear();
    m_buscado = llano(texto);
    m_porBuscar = 0;
    if (m_buscado.trimmed().size() > 1 && paginas() > 0)
        m_busca.start();
    emit cambioBusqueda();
}

void DocumentoPdf::seguirBuscando()
{
    for (int vez = 0; vez < 4 && m_porBuscar < paginas() && m_hallados.size() < 2000; ++vez, ++m_porBuscar) {
        const QString t = llano(m_doc.getAllText(m_porBuscar).text());
        for (qsizetype i = t.indexOf(m_buscado); i >= 0 && m_hallados.size() < 2000; i = t.indexOf(m_buscado, i + m_buscado.size())) {
            Hallado h{m_porBuscar, {}};
            const QPdfSelection s = m_doc.getSelectionAtIndex(m_porBuscar, int(i), int(m_buscado.size()));
            for (const QPolygonF &p : s.bounds())
                h.cajas += p.boundingRect();
            if (!h.cajas.isEmpty())
                m_hallados += h;
        }
    }
    if (m_porBuscar >= paginas() || m_hallados.size() >= 2000)
        m_busca.stop();
    emit cambioBusqueda();
}

static QVariantMap caja(int n, const QRectF &r)
{
    return {{QStringLiteral("n"), n}, {QStringLiteral("x"), r.x()}, {QStringLiteral("y"), r.y()}, {QStringLiteral("w"), r.width()}, {QStringLiteral("h"), r.height()}};
}

QVariantList DocumentoPdf::marcasDe(int pagina) const
{
    QVariantList l;
    for (int i = 0; i < m_hallados.size(); ++i)
        if (m_hallados[i].pagina == pagina)
            for (const QRectF &r : m_hallados[i].cajas)
                l += caja(i, r);
    return l;
}

// Los guiones de cortar palabras: el normal y los que pone el propio PDF al final del renglón.
static bool esCorte(QChar c) { return c == u'-' || c == QChar(0x2010) || c == QChar(0x2011) || c == QChar(0x00AD) || c == QChar(0xFFFE) || c == QChar(0x0002); }

QString DocumentoPdf::cita() const
{
    static const QRegularExpression partida(QStringLiteral("(?:[\\x{FFFE}\\x{0002}\\x{00AD}]\\s*|(?<=\\p{Ll})[-\\x{2010}]\\s*[\\r\\n]+\\s*(?=\\p{Ll}))"));
    return QString(m_elegido).remove(partida).simplified();
}

QVariantMap DocumentoPdf::localizar(int pagina, const QString &cita, int lejos)
{
    const QString busca = llano(cita).simplified();
    if (busca.isEmpty())
        return {};
    // La pedida y, si no está, las de alrededor, cada vez más lejos (más de 30 tardaría demasiado).
    for (int d = 0; d <= 2 * lejos; ++d) {
        const int p = pagina + (d % 2 ? (d + 1) / 2 : -d / 2);
        if (p < 0 || p >= paginas())
            continue;
        if (p != m_leida) {
            m_textoLeido = llano(m_doc.getAllText(p).text());
            m_leida = p;
        }
        // Los saltos de línea y los espacios repetidos cuentan como uno; si así no está, sin espacios ni guiones:
        // dos programas pueden leer distinto el mismo PDF.
        for (const bool pegado : {false, true}) {
            const QString &t = m_textoLeido;
            QString junto, que;
            QList<int> donde;
            for (const QChar x : busca)
                if (!pegado || (x != u' ' && !esCorte(x)))
                    que += x;
            for (int i = 0; i < t.size(); ++i)
                if (pegado ? t[i] != u' ' && !esCorte(t[i]) : t[i] != u' ' || (!junto.isEmpty() && !junto.endsWith(u' '))) {
                    junto += t[i];
                    donde += i;
                }
            const auto en = que.isEmpty() ? -1 : junto.indexOf(que);
            if (en < 0)
                continue;
            const int desde = donde[en], hasta = donde[en + que.size() - 1];
            QVariantList cajas;
            for (const QPolygonF &b : m_doc.getSelectionAtIndex(p, desde, hasta - desde + 1).bounds())
                cajas += caja(0, b.boundingRect());
            return {{QStringLiteral("pagina"), p}, {QStringLiteral("cajas"), cajas}};
        }
    }
    return {};
}

QVariantList DocumentoPdf::elegir(int pagina, const QPointF &desde, const QPointF &hasta, bool palabras)
{
    QVariantList l;
    m_elegido.clear();
    if (pagina < 0 || pagina >= paginas())
        return l;
    QPdfSelection s = m_doc.getSelection(pagina, desde, hasta);
    if ((!s.isValid() || s.text().isEmpty()) && desde != hasta) {
        // Qt pide que los dos extremos caigan en una letra. Si uno se queda fuera (pasado el final del renglón,
        // entre dos líneas…), vale el punto del texto que tenga más cerca; si los dos están lejos, nada.
        const auto lineas = m_doc.getAllText(pagina).bounds();
        double cerca = 1e9;
        const auto pegar = [&](const QPointF &p) {
            QPointF mejor = p;
            double menos = 1e9;
            for (const QPolygonF &l : lineas) {
                const QRectF r = l.boundingRect();
                if (r.width() < 2 || r.height() < 2)
                    continue;
                const QPointF q(qBound(r.left() + 1, p.x(), r.right() - 1), qBound(r.top() + r.height() * 0.3, p.y(), r.bottom() - r.height() * 0.3));
                const double dx = q.x() - p.x(), dy = q.y() - p.y(), d = dx * dx + 9 * dy * dy; // manda el renglón
                if (d < menos) {
                    menos = d;
                    mejor = q;
                }
            }
            cerca = qMin(cerca, menos);
            return mejor;
        };
        const QPointF a = pegar(desde), b = pegar(hasta);
        if (cerca < 64)
            s = m_doc.getSelection(pagina, a, b);
        if (s.isValid() && qMax(desde.x() - a.x(), hasta.x() - b.x()) > 1) { // pasado el final: también su última letra
            const QString t = m_doc.getAllText(pagina).text();
            int fin = s.endIndex();
            while (fin < t.size() && fin - s.endIndex() < 2 && !t[fin].isSpace())
                ++fin;
            if (fin < t.size() && t[fin].isSpace() && fin > s.endIndex())
                s = m_doc.getSelectionAtIndex(pagina, s.startIndex(), fin - s.startIndex());
        }
    }
    if (palabras) {
        if (!s.isValid() || s.text().isEmpty()) // un dedo quieto: lo que tenga debajo
            s = m_doc.getSelection(pagina, desde - QPointF(4, 0), hasta + QPointF(4, 0));
        if (s.isValid() && s.endIndex() > s.startIndex()) {
            const QString t = m_doc.getAllText(pagina).text();
            const auto letra = [&](int i) { return i >= 0 && i < t.size() && (t[i].isLetterOrNumber() || t[i].isMark() || esCorte(t[i])); };
            int a = s.startIndex(), b = qMin(int(t.size()), s.endIndex());
            while (letra(a) && letra(a - 1))
                --a;
            while (letra(b - 1) && letra(b))
                ++b;
            s = m_doc.getSelectionAtIndex(pagina, a, b - a);
        }
    }
    m_elegido = s.text();
    for (const QPolygonF &p : s.bounds())
        l += caja(0, p.boundingRect());
    return l;
}

bool DocumentoPdf::copiar() const
{
    if (m_elegido.isEmpty())
        return false;
    QGuiApplication::clipboard()->setText(m_elegido);
    return true;
}

static QString sitio(const QString &archivo)
{
    return QStringLiteral("pdf/") + QString::fromLatin1(QCryptographicHash::hash(archivo.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}
QVariantMap DocumentoPdf::lugar() const
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")).value(sitio(m_archivo)).toMap();
}
void DocumentoPdf::apuntarLugar(int pagina, double parte, double zoom) const
{
    if (!m_archivo.isEmpty() && paginas() > 0)
        QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")).setValue(sitio(m_archivo), QVariantMap{{QStringLiteral("pagina"), pagina}, {QStringLiteral("parte"), parte}, {QStringLiteral("zoom"), zoom}});
}

// ---------- Una página ----------

PaginaPdf::PaginaPdf(QQuickItem *padre) : QQuickPaintedItem(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(60); // al cambiar el zoom, no una vez por cada paso
    connect(&m_espera, &QTimer::timeout, this, &PaginaPdf::pedir);
}

void PaginaPdf::ponerDocumento(DocumentoPdf *d)
{
    if (d == m_documento)
        return;
    if (m_documento)
        m_documento->disconnect(this), m_documento->pintor()->disconnect(this);
    m_documento = d;
    if (d) {
        connect(d->pintor(), &QPdfPageRenderer::pageRendered, this, [this](int, QSize, const QImage &i, QPdfDocumentRenderOptions, quint64 cual) {
            if (cual != m_pedido || i.isNull())
                return;
            m_imagen = i;
            emit pintadaCambiada();
            update();
        });
        connect(d, &DocumentoPdf::cambio, this, [this] {
            m_imagen = {};
            m_tamano = {};
            update();
            m_espera.start();
        });
    }
    emit cambio();
    m_espera.start();
}

void PaginaPdf::ponerPagina(int p)
{
    if (p == m_pagina)
        return;
    m_pagina = p;
    m_imagen = {};
    m_tamano = {};
    emit cambio();
    update();
    m_espera.start();
}

void PaginaPdf::geometryChange(const QRectF &nueva, const QRectF &antes)
{
    QQuickPaintedItem::geometryChange(nueva, antes);
    if (nueva.size() != antes.size())
        m_espera.start();
}

void PaginaPdf::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    pedir();
}

void PaginaPdf::pedir()
{
    if (!m_documento || m_pagina < 0 || m_pagina >= m_documento->paginas() || width() < 1 || height() < 1)
        return;
    const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1;
    QSizeF t(width() * dpr, height() * dpr);
    if (const double puntos = t.width() * t.height(); puntos > 8e6) // con mucho zoom, algo menos fina
        t *= std::sqrt(8e6 / puntos);
    const QSize s = t.toSize();
    if (s == m_tamano)
        return;
    m_tamano = s;
    m_pedido = m_documento->pintor()->requestPage(m_pagina, s);
}

void PaginaPdf::paint(QPainter *p)
{
    p->fillRect(boundingRect(), Qt::white);
    if (!m_imagen.isNull()) {
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->drawImage(boundingRect(), m_imagen);
    }
}

void registrarVisorPdf()
{
    qmlRegisterType<DocumentoPdf>("DOCTextPdf", 1, 0, "DocumentoPdf");
    qmlRegisterType<PaginaPdf>("DOCTextPdf", 1, 0, "PaginaPdf");
}
