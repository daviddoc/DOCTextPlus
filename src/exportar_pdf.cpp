#include "exportar.h"

#include <QAbstractTextDocumentLayout>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSvgRenderer>
#include <QTemporaryFile>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <functional>

namespace exportar {

QString sinEnlacesPropios(const QString &html);

namespace {

using RE = QRegularExpression;
constexpr double Letra = 16; // se maqueta como si la letra tuviera 16 puntos de pantalla, igual que al leer, y luego se escala

struct Letrero { // un texto ya compuesto, y dónde va dentro de su trozo
    std::unique_ptr<QTextDocument> doc;
    double x = 0, y = 0;
    QColor color;
};

struct Trozo {
    std::vector<Letrero> letreros;
    double alto = 0;
    bool junto = false;     // no se parte si cabe entero en una página
    QList<double> cortes;   // por dónde se puede partir
    std::function<void(QPainter &, double desde, double hasta)> fondo, encima;

    void medir()
    {
        struct Renglon { double a, b; };
        QList<Renglon> r;
        for (const Letrero &l : letreros) {
            l.doc->documentLayout()->documentSize();
            for (QTextBlock b = l.doc->begin(); b.isValid(); b = b.next()) {
                const double y = l.y + b.layout()->position().y();
                for (int i = 0; i < b.layout()->lineCount(); ++i) {
                    const QTextLine t = b.layout()->lineAt(i);
                    r += {y + t.y(), y + t.y() + t.naturalTextRect().height()};
                }
            }
        }
        for (const Renglon &x : std::as_const(r))
            if (x.a > 1 && std::none_of(r.cbegin(), r.cend(), [&](const Renglon &o) { return o.a < x.a - 0.5 && o.b > x.a + 0.5; }))
                cortes += x.a;
        std::sort(cortes.begin(), cortes.end());
        cortes.erase(std::unique(cortes.begin(), cortes.end(), [](double a, double b) { return std::abs(a - b) < 0.5; }), cortes.end());
    }
    // Hasta dónde se llega sin pasar de «limite». Lo mismo que «desde», si no conviene poner nada.
    double hasta(double desde, double limite) const
    {
        if (alto <= limite + 0.01)
            return alto;
        qsizetype k = -1;
        for (qsizetype i = 0; i < cortes.size() && cortes[i] <= limite; ++i)
            if (cortes[i] > desde + 0.5)
                k = i;
        if (k < 0)
            return desde;
        if (k == cortes.size() - 1 && k > 0 && cortes[k - 1] > desde + 0.5) // que no quede un renglón suelto en la otra
            --k;
        if (desde < 0.5 && k == 0 && cortes.size() > 1) // ni en esta
            return desde;
        return cortes[k];
    }
};

struct Plan { // cómo entra una tabla
    bool tumbada = false;
    double escala = 1;
    QList<QList<int>> columnas; // varias partes, si no cabe de una
    QList<QList<double>> anchos;
};

class Maqueta
{
public:
    Maqueta(const QList<Bloque> &b, const Opciones &o, const QString &archivo) : m_b(b), m_o(o), m_archivo(archivo), m_color(enClaro()), m_k(o.letra / Letra)
    {
        m_margen = o.margen * 72 / 25.4;
        const Tabla *t = nullptr;
        for (const Bloque &x : b)
            if (x.tabla && x.tabla.get() != t) {
                t = x.tabla.get();
                m_planes.insert(t, planDe(x));
            }
    }

    QString hacer(QList<Punto> *indice)
    {
        pasar(nullptr); // para saber cuántas páginas son
        m_total = m_pagina;
        if (cancelado())
            return QStringLiteral("Cancelado.");
        QPdfWriter w(m_archivo);
        w.setResolution(72);
        w.setTitle(m_o.titulo);
        w.setCreator(QStringLiteral("DOCText Plus"));
        pasar(&w);
        const bool bien = m_p.isActive() && m_p.end();
        *indice = m_indice;
        return cancelado() ? QStringLiteral("Cancelado.") : bien ? QString() : QStringLiteral("No se puede escribir el PDF.");
    }

private:
    static constexpr double Corto = 210 * 72 / 25.4, Largo = 297 * 72 / 25.4;
    bool cancelado() const { return m_o.cancelar && *m_o.cancelar; }
    double anchoPagina(bool tumbada) const { return tumbada ? Largo : Corto; }
    double altoPagina() const { return m_tumbada ? Corto : Largo; }
    double util(bool tumbada) const { return anchoPagina(tumbada) - 2 * m_margen; }
    double pie() const { return altoPagina() - m_margen; }

    // ---------- Páginas ----------

    void otraPagina() { m_abierta = false; m_y = m_margen; }
    void abrirPagina()
    {
        if (m_abierta)
            return;
        m_abierta = true;
        m_y = m_margen;
        ++m_pagina;
        m_hayAlgo = false;
        if (!m_w)
            return;
        m_w->setPageLayout(QPageLayout(QPageSize(QPageSize::A4), m_tumbada ? QPageLayout::Landscape : QPageLayout::Portrait, QMarginsF(0, 0, 0, 0)));
        if (m_pagina == 1)
            m_p.begin(m_w);
        else
            m_w->newPage();
        if (m_o.numeros && m_p.isActive()) {
            QFont f(m_o.familia);
            f.setPixelSize(12);
            m_p.save();
            m_p.setFont(f);
            m_p.setPen(m_color.tenue);
            m_p.translate(0, altoPagina() - qMax(m_margen * 0.55, 14.0) - 6);
            m_p.scale(0.7, 0.7);
            m_p.drawText(QRectF(0, 0, anchoPagina(m_tumbada) / 0.7, 18), Qt::AlignCenter, QStringLiteral("%1 / %2").arg(m_pagina).arg(m_total));
            m_p.restore();
        }
    }
    void ponerTumbada(bool si)
    {
        if (si == m_tumbada)
            return;
        otraPagina();
        m_tumbada = si;
    }

    // ---------- Textos ----------

    struct Forma {
        int tamano = 16;
        bool negrita = false, cursiva = false, fija = false, separado = false, enCualquierSitio = false;
        Qt::Alignment lado = Qt::AlignLeft;
    };
    std::unique_ptr<QTextDocument> componer(const QString &html, double ancho, const Forma &f) const
    {
        auto d = std::make_unique<QTextDocument>();
        d->setUndoRedoEnabled(false);
        d->setDocumentMargin(0);
        d->setUseDesignMetrics(true);
        QFont l(f.fija ? QStringLiteral("DejaVu Sans Mono") : m_o.familia);
        l.setPixelSize(f.tamano);
        l.setBold(f.negrita);
        l.setItalic(f.cursiva);
        l.setHintingPreference(QFont::PreferNoHinting);
        d->setDefaultFont(l);
        QTextOption o(f.lado);
        o.setWrapMode(f.enCualquierSitio ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::WordWrap);
        d->setDefaultTextOption(o);
        const QString h = sinEnlacesPropios(html);
        d->setHtml(f.fija ? QStringLiteral("<div style=\"white-space:pre-wrap\">") + h + QStringLiteral("</div>")
                          : f.separado ? QStringLiteral("<div style=\"line-height:135%\">") + h + QStringLiteral("</div>") : h);
        d->setTextWidth(qMax(20.0, ancho));
        return d;
    }

    // ---------- Colocar ----------

    static double dentro(const Bloque &b)
    {
        double x = 0;
        for (const Capa &c : b.capas)
            x += c.ancho;
        return x;
    }
    bool viene(int i, int k) const // esa capa ya estaba en el trozo de antes
    {
        return i > 0 && k < m_b[i - 1].capas.size() && m_b[i - 1].capas[k].id == m_b[i].capas[k].id;
    }
    bool acaba(int i) const // con fondo, deja un poco de aire al final
    {
        const Bloque &b = m_b[i];
        for (int k = 0; k < b.capas.size(); ++k)
            if (b.capas[k].fondo && (i + 1 >= m_b.size() || k >= m_b[i + 1].capas.size() || m_b[i + 1].capas[k].id != b.capas[k].id))
                return true;
        return false;
    }
    // Rayas y fondos de citas y llamadas, entre esas dos alturas (en puntos).
    void rodear(int i, double y0, double y1, double hueco)
    {
        if (!m_w || i < 0)
            return;
        double x = m_margen;
        const Bloque &b = m_b[i];
        for (int k = 0; k < b.capas.size(); ++k) {
            const Capa &c = b.capas[k];
            if (c.color.isValid()) {
                const double a = viene(i, k) ? y0 - hueco : y0;
                if (c.fondo)
                    m_p.fillRect(QRectF(x, a, m_margen + util(m_tumbada) - x, y1 - a), mezcla(c.color, 0.1));
                m_p.fillRect(QRectF(x, a, 3 * m_k, y1 - a), c.fondo ? c.color : mezcla(c.color, 0.6));
            }
            x += c.ancho * m_k;
        }
    }
    static QColor mezcla(const QColor &c, double cuanto) // con el blanco del papel
    {
        const auto m = [&](int v) { return int(std::lround(255 - (255 - v) * cuanto)); };
        return QColor(m(c.red()), m(c.green()), m(c.blue()));
    }

    // «i»: de qué trozo es (-1, el título de la nota). «x»: en puntos. «minimo»: lo que tiene que caber con él para empezar aquí.
    void colocar(int i, Trozo &t, double x, double escala, double hueco, double minimo, const std::function<void()> &alPasar = {})
    {
        t.medir();
        const double fin = i >= 0 && acaba(i) ? 8 * m_k : 0, pagina = pie() - m_margen;
        abrirPagina();
        double sep = m_hayAlgo ? hueco : 0;
        const double entero = t.alto * escala;
        const double pide = qMin(pagina, qMax(minimo, t.junto || entero <= 0 ? entero : 0));
        const bool entera = m_y + sep + entero + fin <= pie() + 0.01;
        if (m_hayAlgo && !entera && (m_y + sep + pide > pie() || (t.junto && entero + fin <= pagina) || t.hasta(0, (pie() - m_y - sep) / escala) <= 0))
            sep = pasar(alPasar);
        else if (m_hayAlgo && m_y + sep + pide > pie() + 0.01)
            sep = pasar(alPasar);
        double desde = 0;
        bool primero = true;
        while (true) {
            if (cancelado())
                return;
            abrirPagina();
            const double cabe = (pie() - m_y - sep) / escala;
            double h = t.hasta(desde, desde + cabe);
            if (h <= desde) { // nada encaja
                if (m_hayAlgo && desde < 0.5) {
                    sep = pasar(alPasar);
                    if (!m_hayAlgo || m_y + sep < pie() - 20)
                        continue;
                }
                h = qMin(t.alto, desde + qMax(cabe, 10.0));
            }
            const bool ultimo = h >= t.alto - 0.01;
            const double y0 = m_y + sep, y1 = y0 + (h - desde) * escala;
            const double aire = ultimo ? qMin(fin, qMax(0.0, pie() - y1)) : 0;
            if (primero && m_alColocar)
                m_alColocar(y0);
            if (m_w && m_p.isActive()) {
                rodear(i, y0, y1 + aire, sep);
                m_p.save();
                m_p.translate(x, y0);
                m_p.scale(escala, escala);
                m_p.translate(0, -desde);
                if (t.fondo)
                    t.fondo(m_p, desde, h);
                const bool partido = desde > 0 || !ultimo;
                for (const Letrero &l : t.letreros) {
                    m_p.save();
                    m_p.translate(l.x, l.y);
                    QAbstractTextDocumentLayout::PaintContext c;
                    c.palette.setColor(QPalette::Text, l.color);
                    if (partido) {
                        c.clip = QRectF(-20, desde - l.y + 0.3, l.doc->textWidth() + 40, h - desde - 0.6);
                        m_p.setClipRect(QRectF(-20, desde - l.y, l.doc->textWidth() + 40, h - desde));
                    }
                    l.doc->documentLayout()->draw(&m_p, c);
                    m_p.restore();
                }
                if (t.encima && desde <= 0)
                    t.encima(m_p, desde, h);
                m_p.restore();
            }
            m_y = y1 + aire;
            m_hayAlgo = true;
            if (ultimo)
                break;
            desde = h;
            primero = false;
            sep = pasar(alPasar);
        }
        m_alColocar = {};
    }
    double pasar(const std::function<void()> &alPasar)
    {
        otraPagina();
        abrirPagina();
        if (alPasar) // la cabecera de la tabla, otra vez
            alPasar();
        return 0;
    }

    // ---------- Cada trozo ----------

    Forma formaDe(const Bloque &b) const
    {
        Forma f;
        switch (b.tipo) {
        case Bloque::Titulo: {
            static const double t[]{1.85, 1.45, 1.2, 1.08, 1, 1};
            f.tamano = int(std::lround(Letra * t[qBound(1, b.nivel, 6) - 1]));
            f.negrita = true;
            break;
        }
        case Bloque::Codigo: f.fija = f.enCualquierSitio = true; f.tamano = 13; break;
        case Bloque::Falta: f.cursiva = true; f.tamano = 15; break;
        case Bloque::Llamada: f.negrita = true; break;
        case Bloque::Nota: f.negrita = true; f.tamano = 14; break;
        default: f.separado = true;
        }
        return f;
    }
    Trozo trozoDe(const Bloque &b) const
    {
        Trozo t;
        const double ancho = util(m_tumbada) / m_k - dentro(b);
        if (b.tipo == Bloque::Raya) {
            t.alto = 17;
            t.junto = true;
            t.fondo = [ancho](QPainter &p, double, double) { p.fillRect(QRectF(0, 8, ancho, 1), QColor(0xc8, 0xcc, 0xd0)); };
            return t;
        }
        if (b.tipo == Bloque::Imagen)
            return imagen(b, ancho);
        double arriba = 0, abajo = 0, lado = 0;
        if (b.tipo == Bloque::Codigo) {
            arriba = b.nivel & 1 ? 10 : 0;
            abajo = b.nivel & 2 ? 10 : 0;
            lado = 12;
            const QColor c = m_color.codigo;
            t.fondo = [ancho, c](QPainter &p, double a, double z) { p.fillRect(QRectF(0, a, ancho, z - a), c); };
        } else if (b.tipo == Bloque::Llamada) {
            arriba = 8;
            abajo = 2;
        }
        Letrero l;
        l.x = lado;
        l.y = arriba;
        l.color = b.tipo == Bloque::Falta || b.tipo == Bloque::Nota || b.casilla == 1 || (b.tipo == Bloque::Titulo && b.nivel > 4) ? m_color.tenue
            : b.tipo == Bloque::Llamada && !b.capas.isEmpty()                                                                         ? b.capas.last().color.darker(125)
                                                                                                                                      : m_color.texto;
        l.doc = componer(b.html, ancho - 2 * lado, formaDe(b));
        t.alto = arriba + l.doc->size().height() + abajo;
        t.junto = b.tipo == Bloque::Titulo || b.tipo == Bloque::Llamada || b.tipo == Bloque::Nota;
        t.letreros.push_back(std::move(l));
        if (!b.cuenta.isEmpty() || !b.marca.isEmpty() || b.casilla >= 0) {
            const Colores c = m_color;
            const QString marca = b.marca, cuenta = b.cuenta, familia = m_o.familia;
            const int casilla = b.casilla;
            t.encima = [=](QPainter &p, double, double) {
                p.save();
                QFont f(familia);
                f.setPixelSize(cuenta.isEmpty() ? 16 : 12);
                p.setFont(f);
                if (!cuenta.isEmpty()) {
                    p.setPen(c.tenue);
                    p.drawText(QRectF(0, 6, ancho - 8, 18), Qt::AlignRight | Qt::AlignTop, cuenta);
                } else if (casilla >= 0) {
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(casilla ? c.acento : c.tenue, 1.2));
                    p.setBrush(casilla ? QBrush(c.acento) : QBrush(Qt::NoBrush));
                    p.drawRoundedRect(QRectF(-20, 4, 13, 13), 2.5, 2.5);
                    if (casilla) {
                        p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                        p.setBrush(Qt::NoBrush);
                        p.drawPolyline(QPolygonF({QPointF(-17, 10.6), QPointF(-14.6, 13.2), QPointF(-10, 7.6)}));
                    }
                } else {
                    p.setPen(c.acento);
                    p.drawText(QRectF(-60, 0, 53, 26), Qt::AlignRight | Qt::AlignTop, marca);
                }
                p.restore();
            };
        }
        return t;
    }
    Trozo imagen(const Bloque &b, double ancho) const
    {
        Trozo t;
        t.junto = true;
        const bool svg = b.html.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive);
        QSizeF s;
        if (svg) {
            QSvgRenderer r(b.html);
            s = r.isValid() ? QSizeF(r.defaultSize()) : QSizeF();
        } else {
            QImageReader r(b.html);
            r.setAutoTransform(true);
            s = r.size();
            if (r.transformation() & QImageIOHandler::TransformationRotate90)
                s.transpose();
        }
        if (s.isEmpty()) {
            Letrero l;
            Forma f;
            f.cursiva = true;
            f.tamano = 15;
            l.color = m_color.tenue;
            l.doc = componer(QStringLiteral("No se puede enseñar «%1»").arg(b.html.section(QLatin1Char('/'), -1).toHtmlEscaped()), ancho, f);
            t.alto = l.doc->size().height();
            t.letreros.push_back(std::move(l));
            return t;
        }
        double w = qMin(b.nivel > 0 ? double(b.nivel) : s.width(), ancho), h = w * s.height() / s.width();
        if (const double tope = (pie() - m_margen) / m_k - 10; h > tope) {
            w *= tope / h;
            h = tope;
        }
        t.alto = h;
        const QString archivo = b.html;
        const double puntos = m_k; // de lo que se maqueta al papel
        t.fondo = [=](QPainter &p, double, double) {
            if (svg) {
                QSvgRenderer r(archivo);
                r.render(&p, QRectF(0, 0, w, h));
                return;
            }
            QImageReader r(archivo);
            r.setAutoTransform(true);
            // A 220 puntos por pulgada sobra; una foto entera pesaría mucho más y se vería igual.
            const double px = w * puntos / 72 * 220;
            if (const QSize e = r.size(); s.width() > px * 1.2)
                r.setScaledSize((QSizeF(e) * (px / s.width())).toSize().expandedTo({1, 1}));
            const QImage i = r.read();
            if (!i.isNull())
                p.drawImage(QRectF(0, 0, w, h), i);
        };
        return t;
    }

    // Lo que tiene que caber para que un título no se quede solo al final de la página.
    double pide(int i, int hondo = 0) const
    {
        if (i >= m_b.size() || hondo > 4)
            return 0;
        const Bloque &b = m_b[i];
        const double arriba = b.arriba * m_k;
        if (b.tipo == Bloque::Fila) {
            const Plan &p = m_planes[b.tabla.get()];
            const double e = m_k * p.escala;
            double h = arriba + fila(b, p, 0).alto * e;
            if (b.nivel == 0 && i + 1 < m_b.size() && m_b[i + 1].tabla == b.tabla)
                h += fila(m_b[i + 1], p, 0).alto * e;
            return h;
        }
        if (b.tipo == Bloque::Titulo || b.tipo == Bloque::Llamada || b.tipo == Bloque::Nota || b.tipo == Bloque::Imagen) {
            const double h = arriba + trozoDe(b).alto * m_k;
            return b.tipo == Bloque::Imagen ? h : h + pide(i + 1, hondo + 1);
        }
        return arriba + 44 * m_k;
    }

    // ---------- Tablas ----------

    Plan planDe(const Bloque &b) const
    {
        constexpr double Aire = 21;
        Tabla t = *b.tabla;
        const int n = int(t.justos.size());
        Plan p;
        p.tumbada = m_o.tumbada;
        QList<int> todas;
        double pide = 0, minimo = 0;
        for (int i = 0; i < n; ++i) {
            todas += i;
            pide += qMin(t.justos[i], qMax(t.minimos[i], qBound(90.0, t.justos[i] / 3, 180.0))) + Aire; // para leerla con comodidad
            minimo += qMin(t.justos[i], t.minimos[i]) + Aire;
        }
        const double de_pie = util(false) / m_k - dentro(b), de_lado = util(true) / m_k - dentro(b);
        const auto entera = [&](double sitio, double escala) {
            p.escala = qMin(1.0, escala);
            repartir(t, sitio / p.escala - 1);
            double suma = 0;
            for (double a : std::as_const(t.anchos))
                suma += a;
            if (suma > sitio / p.escala) // por si alguna palabra es muy larga
                for (double &a : t.anchos)
                    a *= sitio / p.escala / suma;
            p.columnas = {todas};
            p.anchos = {t.anchos};
        };
        // De pie, si basta con encoger un poco; si no, tumbada; y si tampoco, por partes.
        if (!m_o.tumbada && (de_pie / pide >= 0.8 || (n < 4 && de_pie / minimo >= 0.8))) {
            entera(de_pie, de_pie / pide >= 1 ? 1 : qMax(0.8, de_pie / pide));
            return p;
        }
        if (de_lado / pide >= 0.62) {
            p.tumbada = true;
            entera(de_lado, de_lado / pide);
            return p;
        }
        p.tumbada = true;
        p.escala = 0.7;
        const double sitio = de_lado / p.escala - 1;
        const auto ancho = [&](int i, double tope) { return qMin(t.justos[i], qMax(qMin(t.minimos[i], sitio * 0.5), tope)) + Aire; };
        // En cada parte se repite la columna que dice qué es cada fila: la primera, o la última si es la que lleva las explicaciones.
        const int guia = t.justos[n - 1] > t.justos[0] * 1.8 ? n - 1 : 0;
        const double primera = qMin(ancho(guia, 170), sitio * 0.35);
        QList<int> c;
        QList<double> a;
        double suma = primera;
        const auto cerrar = [&] {
            if (c.isEmpty())
                return;
            // Lo que sobra, a las que lo aprovechan.
            double falta = 0;
            for (int k = 0; k < c.size(); ++k)
                falta += t.justos[c[k]] + Aire - a[k];
            const double da = falta > 0 ? qMin(1.0, (sitio - suma) / falta) : 0;
            for (int k = 0; k < c.size(); ++k)
                a[k] += (t.justos[c[k]] + Aire - a[k]) * da;
            p.columnas += QList<int>{guia} + c;
            p.anchos += QList<double>{primera} + a;
            c.clear();
            a.clear();
            suma = primera;
        };
        for (int i = 0; i < n; ++i) {
            if (i == guia)
                continue;
            const double w = ancho(i, 130);
            if (!c.isEmpty() && suma + w > sitio)
                cerrar();
            c += i;
            a += w;
            suma += w;
        }
        cerrar();
        if (p.columnas.isEmpty()) // una sola columna
            entera(de_lado, 1);
        return p;
    }

    Trozo fila(const Bloque &b, const Plan &p, int parte) const
    {
        Trozo t;
        t.junto = true;
        t.alto = 30;
        const QList<int> &cs = p.columnas[parte];
        const QList<double> an = p.anchos[parte];
        double x = 0;
        for (int k = 0; k < cs.size(); ++k) {
            const QString h = b.celdas.value(cs[k]), lado = b.tabla->lados.value(cs[k]);
            if (!h.isEmpty()) {
                Forma f;
                f.tamano = 15;
                f.negrita = b.nivel == 0;
                f.enCualquierSitio = true;
                f.lado = lado == QLatin1String("right") ? Qt::AlignRight : lado == QLatin1String("center") ? Qt::AlignHCenter : Qt::AlignLeft;
                Letrero l;
                l.x = x + 11;
                l.y = 5;
                l.color = m_color.texto;
                l.doc = componer(h, an[k] - 20, f);
                t.alto = qMax(t.alto, std::ceil(l.doc->size().height() + 11));
                t.letreros.push_back(std::move(l));
            }
            x += an[k];
        }
        const int nivel = b.nivel;
        const QColor raya(0xc8, 0xcc, 0xd0), cabecera = m_color.codigo;
        const double alto = t.alto;
        t.fondo = [=](QPainter &q, double a, double z) {
            if (nivel == 0 || nivel % 2 == 0)
                q.fillRect(QRectF(0, a, x, z - a), nivel ? QColor(0xf8, 0xf9, 0xfa) : cabecera);
            double c = 0;
            q.fillRect(QRectF(0, a, 0.8, z - a), raya);
            for (double w : an)
                q.fillRect(QRectF((c += w) - 0.8, a, 0.8, z - a), raya);
            q.fillRect(QRectF(0, a, x, 0.8), raya);
            q.fillRect(QRectF(0, (z >= alto ? alto : z) - 0.8, x, 0.8), raya);
        };
        return t;
    }
    int tabla(int i)
    {
        const std::shared_ptr<Tabla> esta = m_b[i].tabla;
        int fin = i;
        while (fin < m_b.size() && m_b[fin].tabla == esta)
            ++fin;
        const Plan &p = m_planes[esta.get()];
        const double e = m_k * p.escala, x = m_margen + dentro(m_b[i]) * m_k;
        for (int parte = 0; parte < p.columnas.size(); ++parte) {
            const auto cabecera = [&] {
                Trozo t = fila(m_b[i], p, parte);
                if (t.alto * e < (pie() - m_margen) * 0.4)
                    colocar(i, t, x, e, 0, 0);
            };
            double hueco = m_b[i].arriba * m_k;
            if (parte && m_hayAlgo) { // cada parte, en su página, salvo que quepa entera en lo que queda
                hueco = 14 * m_k;
                double alto = 0;
                for (int f = i; f < fin && alto < pie(); ++f)
                    alto += fila(m_b[f], p, parte).alto * e;
                if (m_y + hueco + alto > pie())
                    otraPagina();
            }
            for (int f = i; f < fin && !cancelado(); ++f) {
                Trozo t = fila(m_b[f], p, parte);
                const double minimo = f == i && f + 1 < fin ? (t.alto + fila(m_b[f + 1], p, parte).alto) * e : 0;
                colocar(f, t, x, e, f == i ? hueco : 0, minimo, f == i ? std::function<void()>() : cabecera);
            }
        }
        return fin;
    }
    bool quiereTumbada(int i, int hondo = 0) const // un título va con la tabla que lo sigue
    {
        if (m_o.tumbada)
            return true;
        if (i >= m_b.size() || hondo > 4)
            return false;
        const Bloque &b = m_b[i];
        return b.tipo == Bloque::Fila ? m_planes[b.tabla.get()].tumbada : (b.tipo == Bloque::Titulo || b.tipo == Bloque::Llamada || b.tipo == Bloque::Nota) && quiereTumbada(i + 1, hondo + 1);
    }

    // ---------- Todo ----------

    void pasar(QPdfWriter *w)
    {
        m_w = w;
        m_pagina = 0;
        m_abierta = m_hayAlgo = false;
        m_indice.clear();
        m_tumbada = quiereTumbada(0);
        m_y = m_margen;
        const auto apuntar = [this](int nivel, const QString &texto) {
            m_alColocar = [this, nivel, texto](double y) { m_indice += Punto{nivel, texto, m_pagina - 1, y, altoPagina()}; };
        };
        if (m_o.conTitulo && !m_o.titulo.isEmpty() && (m_b.isEmpty() || m_b.first().tipo != Bloque::Titulo || m_b.first().nivel != 1)) {
            Forma f;
            f.tamano = 30;
            f.negrita = true;
            Letrero l;
            l.color = m_color.texto;
            l.doc = componer(m_o.titulo.toHtmlEscaped(), util(m_tumbada) / m_k, f);
            Trozo t;
            t.alto = l.doc->size().height() + 8;
            t.letreros.push_back(std::move(l));
            colocar(-1, t, m_margen, m_k, 0, 0);
        }
        for (int i = 0; i < m_b.size() && !cancelado();) {
            const Bloque &b = m_b[i];
            ponerTumbada(quiereTumbada(i));
            if (b.tipo == Bloque::Fila) {
                i = tabla(i);
                continue;
            }
            Trozo t = trozoDe(b);
            if (b.tipo == Bloque::Titulo && !b.deOtra && !b.plano.trimmed().isEmpty())
                apuntar(b.nivel, b.plano.simplified());
            const bool conSigue = b.tipo == Bloque::Titulo || b.tipo == Bloque::Llamada || b.tipo == Bloque::Nota;
            colocar(i, t, m_margen + dentro(b) * m_k, m_k, b.arriba * m_k, conSigue ? pide(i) - b.arriba * m_k : 0);
            m_alColocar = {};
            ++i;
        }
        abrirPagina(); // una nota vacía también es una página
    }

    const QList<Bloque> &m_b;
    const Opciones &m_o;
    const QString m_archivo;
    const Colores m_color;
    const double m_k; // puntos de papel por cada uno de los de maquetar
    double m_margen = 0, m_y = 0;
    int m_pagina = 0, m_total = 0;
    bool m_tumbada = false, m_abierta = false, m_hayAlgo = false;
    QPdfWriter *m_w = nullptr;
    QPainter m_p;
    QList<Punto> m_indice;
    std::function<void(double)> m_alColocar;
    QHash<const Tabla *, Plan> m_planes;
};

QByteArray cadena(const QString &s) // en UTF-16, que vale para todo
{
    QByteArray h = "<FEFF";
    for (const QChar c : s)
        h += QByteArray::number(c.unicode(), 16).rightJustified(4, '0').toUpper();
    return h + '>';
}

} // namespace

bool completarPdf(const QString &archivo, const QString &autor, const QList<Punto> &indice)
{
    if (indice.isEmpty() && autor.isEmpty())
        return true;
    QFile f(archivo);
    if (!f.open(QIODevice::ReadWrite))
        return false;
    const qint64 largo = f.size();
    const uchar *m = f.map(0, largo);
    if (!m)
        return false;
    const QByteArray d = QByteArray::fromRawData(reinterpret_cast<const char *>(m), largo);
    const auto num = [](const QByteArray &s, const char *re) {
        const auto x = RE(QLatin1String(re)).match(QString::fromLatin1(s));
        return x.hasMatch() ? x.captured(1).toLongLong() : -1;
    };
    const auto fin = d.lastIndexOf("startxref"), cola = d.lastIndexOf("trailer");
    if (fin < 0 || cola < 0)
        return false;
    const qint64 tabla = num(d.mid(fin), "startxref\\s+(\\d+)");
    const QByteArray t = d.mid(cola, fin - cola);
    const qint64 cuantos = num(t, "/Size\\s+(\\d+)"), raiz = num(t, "/Root\\s+(\\d+)\\s+0\\s+R"), info = num(t, "/Info\\s+(\\d+)\\s+0\\s+R");
    if (tabla < 0 || tabla >= largo || cuantos < 1 || raiz < 1 || !d.mid(tabla, 4).startsWith("xref"))
        return false;
    // Dónde empieza cada objeto: renglones de veinte letras.
    const auto cabeza = RE(QStringLiteral("^xref\\s+0\\s+\\d+\\s*?\\n")).match(QString::fromLatin1(d.mid(tabla, 40)));
    if (!cabeza.hasMatch())
        return false;
    const auto cuerpo = [&](qint64 n) -> QByteArray { // lo de dentro de << >>
        const qint64 a = d.mid(tabla + cabeza.capturedLength() + n * 20, 10).toLongLong();
        if (a <= 0 || a >= largo || num(d.mid(a, 30), "^\\s*(\\d+)\\s+0\\s+obj") != n)
            return {};
        const auto z = d.indexOf("endobj", a), i = d.indexOf("<<", a);
        const auto j = z < 0 ? -1 : d.lastIndexOf(">>", z);
        return i < 0 || j < i ? QByteArray() : QByteArray(d.mid(i + 2, j - i - 2).constData(), j - i - 2);
    };
    const QByteArray catalogo = cuerpo(raiz);
    const qint64 arbol = num(catalogo, "/Pages\\s+(\\d+)\\s+0\\s+R");
    if (arbol < 1 || catalogo.contains("/Outlines"))
        return false;
    const QString hojas = QString::fromLatin1(cuerpo(arbol));
    QList<qint64> paginas;
    const auto hijos = RE(QStringLiteral("/Kids\\s*\\[([^\\]]*)\\]")).match(hojas);
    for (auto it = RE(QStringLiteral("(\\d+)\\s+0\\s+R")).globalMatch(hijos.captured(1)); it.hasNext();)
        paginas += it.next().captured(1).toLongLong();

    QList<Punto> puntos;
    for (const Punto &p : indice)
        if (p.pagina >= 0 && p.pagina < paginas.size())
            puntos += p;
    QList<std::pair<qint64, QByteArray>> nuevos;
    if (!puntos.isEmpty()) {
        const int n = int(puntos.size());
        const qint64 cima = cuantos, primero = cuantos + 1;
        QList<int> padre(n, -1), antes(n, -1), despues(n, -1), primer(n, -1), ultimo(n, -1), hijosDe(n, 0), pila;
        int a0 = -1, z0 = -1, sueltos = 0;
        for (int i = 0; i < n; ++i) {
            while (!pila.isEmpty() && puntos[pila.last()].nivel >= puntos[i].nivel)
                pila.removeLast();
            const int p = pila.isEmpty() ? -1 : pila.last();
            padre[i] = p;
            int &a = p < 0 ? a0 : primer[p], &z = p < 0 ? z0 : ultimo[p];
            if (z >= 0) {
                antes[i] = z;
                despues[z] = i;
            } else {
                a = i;
            }
            z = i;
            ++(p < 0 ? sueltos : hijosDe[p]);
            pila += i;
        }
        const auto ref = [&](int i) { return QByteArray::number(primero + i) + " 0 R"; };
        nuevos.append({cima, "/Type /Outlines /First " + ref(a0) + " /Last " + ref(z0) + " /Count " + QByteArray::number(sueltos)});
        for (int i = 0; i < n; ++i) {
            QByteArray o = "/Title " + cadena(puntos[i].texto) + " /Parent " + (padre[i] < 0 ? QByteArray::number(cima) + " 0 R" : ref(padre[i]));
            if (antes[i] >= 0)
                o += " /Prev " + ref(antes[i]);
            if (despues[i] >= 0)
                o += " /Next " + ref(despues[i]);
            if (primer[i] >= 0)
                o += " /First " + ref(primer[i]) + " /Last " + ref(ultimo[i]) + " /Count -" + QByteArray::number(hijosDe[i]);
            o += " /Dest [" + QByteArray::number(paginas[puntos[i].pagina]) + " 0 R /XYZ 0 " + QByteArray::number(qMax(0.0, puntos[i].alto - puntos[i].y + 6), 'f', 1) + " null]";
            nuevos.append({primero + i, o});
        }
        nuevos.append({raiz, catalogo + "\n/Outlines " + QByteArray::number(cima) + " 0 R /PageMode /UseOutlines\n"});
    }
    if (!autor.isEmpty() && info > 0)
        if (QByteArray i = cuerpo(info); !i.isEmpty()) {
            for (const char *vacio : {"/Author ()", "/Author <feff>", "/Author <FEFF>"}) // desde Qt 6.9, lo pone sin nada
                i.replace(vacio, "");
            if (!i.contains("/Author"))
                nuevos.append({info, i + "\n/Author " + cadena(autor) + '\n'});
        }
    std::sort(nuevos.begin(), nuevos.end(), [](const auto &a, const auto &b) { return a.first < b.first; });

    QByteArray s = "\n", x = "xref\n";
    qint64 tope = cuantos;
    for (const auto &[n, c] : std::as_const(nuevos)) {
        x += QByteArray::number(n) + " 1\n" + QByteArray::number(largo + s.size()).rightJustified(10, '0') + " 00000 n \n";
        s += QByteArray::number(n) + " 0 obj\n<<" + c + ">>\nendobj\n";
        tope = qMax(tope, n + 1);
    }
    const qint64 aqui = largo + s.size();
    s += x + "trailer\n<<\n/Size " + QByteArray::number(tope) + (info > 0 ? "\n/Info " + QByteArray::number(info) + " 0 R" : QByteArray()) + "\n/Root " + QByteArray::number(raiz) + " 0 R\n/Prev " + QByteArray::number(tabla) + "\n>>\nstartxref\n"
        + QByteArray::number(aqui) + "\n%%EOF\n";
    f.unmap(const_cast<uchar *>(m));
    return f.seek(largo) && f.write(s) == s.size() && f.flush();
}

QString aPdf(const QList<Bloque> &b, const Opciones &o, const QString &archivo)
{
    // Se hace aparte y se copia al final: si algo falla, lo que hubiera en el destino sigue como estaba.
    QTemporaryFile aparte;
    if (!aparte.open())
        return aparte.errorString();
    aparte.close();
    QList<Punto> indice;
    if (const QString e = Maqueta(b, o, aparte.fileName()).hacer(&indice); !e.isEmpty())
        return e;
    completarPdf(aparte.fileName(), o.autor, indice);
    QFile de(aparte.fileName());
    QSaveFile a(archivo);
    a.setDirectWriteFallback(true);
    if (!de.open(QIODevice::ReadOnly) || de.size() == 0)
        return QStringLiteral("No se ha podido preparar el PDF.");
    if (!a.open(QIODevice::WriteOnly))
        return a.errorString();
    while (!de.atEnd())
        if (const QByteArray x = de.read(256 * 1024); a.write(x) != x.size())
            return a.errorString();
    return a.commit() ? QString() : a.errorString();
}

} // namespace exportar
