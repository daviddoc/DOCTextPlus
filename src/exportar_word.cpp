#include "exportar_dentro.h"
#include "zip.h"

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QSaveFile>
#include <QSet>
#include <QSvgRenderer>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <cmath>
#include <utility>

namespace exportar {

namespace {

QString xml(const QString &s) // sin las letras que XML no admite
{
    QString r;
    r.reserve(s.size());
    for (const QChar c : s)
        if (c.unicode() >= 0x20 || c == QLatin1Char('\t') || c == QLatin1Char('\n'))
            if (c.unicode() < 0xFFFE)
                r += c;
    return r.toHtmlEscaped();
}
QString hexa(const QColor &c) { return c.name().mid(1).toUpper(); }
QColor claro(const QColor &c, double cuanto)
{
    const auto m = [&](int v) { return int(std::lround(255 - (255 - v) * cuanto)); };
    return QColor(m(c.red()), m(c.green()), m(c.blue()));
}

const char Espacios[] = "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
                        "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\" "
                        "xmlns:w14=\"http://schemas.microsoft.com/office/word/2010/wordml\" mc:Ignorable=\"w14\"";
const QString Cabeza = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n");
const QString Fija = QStringLiteral("<w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\" w:cs=\"Consolas\"/>");

// Lo que mide todo en Word: veinteavos de punto.
class Word
{
public:
    Word(const QList<Bloque> &b, const Opciones &o) : m_b(b), m_o(o), m_color(enClaro()), m_k(o.letra / Letra * 20) {}

    bool hacer(QIODevice *salida)
    {
        Zip z(salida);
        m_zip = &z;
        int n = 0;
        for (const Bloque &b : m_b)
            if (b.tipo == Bloque::Titulo) {
                ++n;
                if (const QString a = ancla(b.plano); !m_marcas.contains(a))
                    m_marcas.insert(a, n);
            }
        const Tabla *t = nullptr;
        for (const Bloque &b : m_b)
            if (b.tabla && b.tabla.get() != t) {
                t = b.tabla.get();
                Opciones o = m_o;
                o.margen = m_o.margen + 1; // un pelo de holgura: Word cuenta también las rayas
                m_planes.insert(t, planDe(b, o));
            }
        m_tumbada = quiereTumbada(0);
        if (m_o.conTitulo && !m_o.titulo.isEmpty() && (m_b.isEmpty() || m_b.first().tipo != Bloque::Titulo || m_b.first().nivel != 1))
            m_s += QStringLiteral("<w:p><w:pPr><w:pStyle w:val=\"Title\"/></w:pPr>") + tirada(m_o.titulo) + QStringLiteral("</w:p>");
        for (int i = 0; i < m_b.size(); ) {
            if (cancelado(m_o))
                return false;
            capas(i);
            if (m_cajas == 0 && quiereTumbada(i) != m_tumbada) {
                m_s += QStringLiteral("<w:p><w:pPr><w:spacing w:before=\"0\" w:after=\"0\" w:line=\"20\" w:lineRule=\"exact\"/>") + seccion() + QStringLiteral("</w:pPr></w:p>");
                m_tumbada = !m_tumbada;
            }
            i = trozo(i);
        }
        cerrarHasta(0);
        if (m_s.isEmpty() || m_s.endsWith(QLatin1String("</w:tbl>")))
            m_s += QStringLiteral("<w:p/>");
        // El documento y todo lo que lo acompaña.
        z.poner("word/document.xml", (Cabeza + QStringLiteral("<w:document ") + QLatin1String(Espacios) + QStringLiteral("><w:body>") + m_s + seccion() + QStringLiteral("</w:body></w:document>")).toUtf8());
        m_s.clear();
        z.poner("word/styles.xml", estilos().toUtf8());
        z.poner("word/numbering.xml", numeracion().toUtf8());
        z.poner("word/settings.xml", (Cabeza + QStringLiteral("<w:settings xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:zoom w:percent=\"100\"/><w:defaultTabStop w:val=\"708\"/><w:compat>"
                                                             "<w:compatSetting w:name=\"compatibilityMode\" w:uri=\"http://schemas.microsoft.com/office/word\" w:val=\"15\"/></w:compat></w:settings>")).toUtf8());
        const QString ns = QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships/");
        QString rel = Cabeza + QStringLiteral("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
        const auto une = [&](const QString &id, const char *tipo, const QString &a, bool fuera = false) {
            rel += QStringLiteral("<Relationship Id=\"%1\" Type=\"%2%3\" Target=\"%4\"%5/>").arg(id, ns, QLatin1String(tipo), xml(a), fuera ? QStringLiteral(" TargetMode=\"External\"") : QString());
        };
        une(QStringLiteral("rEst"), "styles", QStringLiteral("styles.xml"));
        une(QStringLiteral("rNum"), "numbering", QStringLiteral("numbering.xml"));
        une(QStringLiteral("rAju"), "settings", QStringLiteral("settings.xml"));
        if (m_o.numeros)
            une(QStringLiteral("rPie"), "footer", QStringLiteral("footer1.xml"));
        for (int i = 0; i < m_enlaces.size(); ++i)
            une(QStringLiteral("rE%1").arg(i), "hyperlink", m_enlaces[i], true);
        for (int i = 0; i < m_fotos.size(); ++i)
            une(QStringLiteral("rF%1").arg(i), "image", m_fotos[i]);
        z.poner("word/_rels/document.xml.rels", (rel + QStringLiteral("</Relationships>")).toUtf8());
        if (m_o.numeros) {
            const auto campo = [](const char *c) { return QStringLiteral("<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText xml:space=\"preserve\"> %1 </w:instrText></w:r><w:r><w:fldChar w:fldCharType=\"separate\"/></w:r><w:r><w:t>1</w:t></w:r><w:r><w:fldChar w:fldCharType=\"end\"/></w:r>").arg(QLatin1String(c)); };
            z.poner("word/footer1.xml", (Cabeza + QStringLiteral("<w:ftr ") + QLatin1String(Espacios) + QStringLiteral("><w:p><w:pPr><w:pStyle w:val=\"Footer\"/></w:pPr>") + campo("PAGE") + QStringLiteral("<w:r><w:t xml:space=\"preserve\"> / </w:t></w:r>") + campo("NUMPAGES") + QStringLiteral("</w:p></w:ftr>")).toUtf8());
        }
        const QString hoy = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ"));
        z.poner("docProps/core.xml", (Cabeza + QStringLiteral("<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"><dc:title>%1</dc:title><dc:creator>%2</dc:creator>"
                                                            "<dcterms:created xsi:type=\"dcterms:W3CDTF\">%3</dcterms:created><dcterms:modified xsi:type=\"dcterms:W3CDTF\">%3</dcterms:modified></cp:coreProperties>").arg(xml(m_o.titulo), xml(m_o.autor), hoy)).toUtf8());
        z.poner("_rels/.rels", (Cabeza + QStringLiteral("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"r1\" Type=\"%1officeDocument\" Target=\"word/document.xml\"/><Relationship Id=\"r2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/></Relationships>").arg(ns)).toUtf8());
        const auto parte = [](const char *a, const char *t) { return QStringLiteral("<Override PartName=\"/%1\" ContentType=\"application/vnd.openxmlformats-%2+xml\"/>").arg(QLatin1String(a), QLatin1String(t)); };
        z.poner("[Content_Types].xml", (Cabeza + QStringLiteral("<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
                                                              "<Default Extension=\"png\" ContentType=\"image/png\"/><Default Extension=\"jpg\" ContentType=\"image/jpeg\"/><Default Extension=\"gif\" ContentType=\"image/gif\"/>")
                                        + parte("word/document.xml", "officedocument.wordprocessingml.document.main") + parte("word/styles.xml", "officedocument.wordprocessingml.styles") + parte("word/numbering.xml", "officedocument.wordprocessingml.numbering")
                                        + parte("word/settings.xml", "officedocument.wordprocessingml.settings") + (m_o.numeros ? parte("word/footer1.xml", "officedocument.wordprocessingml.footer") : QString()) + parte("docProps/core.xml", "package.core-properties") + QStringLiteral("</Types>")).toUtf8());
        return z.cerrar();
    }

private:
    struct Abierta {
        int id;       // 0, de una lista
        bool numerada;
        int numero;
        int lista;    // cuál de numbering.xml
        bool caja;    // va en una tabla de una sola casilla
        double x;     // dónde empezaba lo de fuera
        double ancho;
    };
    static constexpr double Lista = 26, Cita = 16; // lo que se mete cada una

    int t(double puntos) const { return int(std::lround(puntos * m_k)); } // de los de maquetar a los de Word
    double util(bool tumbada) const { return ((tumbada ? Largo : Corto) - 2 * m_o.margen * 72 / 25.4) * 20 / m_k; }
    double sitio() const { return (m_abiertas.isEmpty() || !m_cajas ? util(m_tumbada) : m_ancho) - m_x; }

    // ---------- Páginas ----------

    bool quiereTumbada(int i, int hondo = 0) const
    {
        if (m_o.tumbada)
            return true;
        if (i >= m_b.size() || hondo > 4)
            return false;
        const Bloque &b = m_b[i];
        return b.tipo == Bloque::Fila ? m_planes[b.tabla.get()].tumbada : (b.tipo == Bloque::Titulo || b.tipo == Bloque::Nota) && quiereTumbada(i + 1, hondo + 1);
    }
    QString seccion() const
    {
        const int m = int(std::lround(m_o.margen * 1440 / 25.4));
        return QStringLiteral("<w:sectPr>") + (m_o.numeros ? QStringLiteral("<w:footerReference w:type=\"default\" r:id=\"rPie\"/>") : QString())
            + (m_tumbada ? QStringLiteral("<w:pgSz w:w=\"16838\" w:h=\"11906\" w:orient=\"landscape\"/>") : QStringLiteral("<w:pgSz w:w=\"11906\" w:h=\"16838\"/>"))
            + QStringLiteral("<w:pgMar w:top=\"%1\" w:right=\"%1\" w:bottom=\"%1\" w:left=\"%1\" w:header=\"%2\" w:footer=\"%2\" w:gutter=\"0\"/></w:sectPr>").arg(m).arg(m / 2);
    }

    // ---------- Texto ----------

    static QString tirada(const QString &s, const QString &como = {})
    {
        QString r;
        const QStringList partes = s.split(QChar(0x2028));
        for (int i = 0; i < partes.size(); ++i) {
            if (i)
                r += QStringLiteral("<w:br/>");
            const QStringList trozos = partes[i].split(QLatin1Char('\t'));
            for (int k = 0; k < trozos.size(); ++k) {
                if (k)
                    r += QStringLiteral("<w:tab/>");
                if (!trozos[k].isEmpty())
                    r += QStringLiteral("<w:t xml:space=\"preserve\">") + xml(trozos[k]) + QStringLiteral("</w:t>");
            }
        }
        return r.isEmpty() ? QString() : QStringLiteral("<w:r>") + (como.isEmpty() ? QString() : QStringLiteral("<w:rPr>") + como + QStringLiteral("</w:rPr>")) + r + QStringLiteral("</w:r>");
    }
    struct Aspecto {
        QColor color;       // el que ya lleva el párrafo: no se repite
        bool negrita = false, fija = false;
        int medios = 0;     // tamaño en medios puntos; 0, el del párrafo
    };
    QString letras(const QString &html, const Aspecto &a)
    {
        QTextDocument d;
        d.setUndoRedoEnabled(false);
        const QString h = sinPropios(html, true);
        d.setHtml(a.fija ? QStringLiteral("<div style=\"white-space:pre-wrap\">") + h + QStringLiteral("</div>") : h);
        QString r, enlace;
        const auto cierra = [&] {
            if (!enlace.isEmpty())
                r += QStringLiteral("</w:hyperlink>");
            enlace.clear();
        };
        for (QTextBlock b = d.begin(); b.isValid(); b = b.next()) {
            if (b != d.begin())
                r += QStringLiteral("<w:r><w:br/></w:r>");
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextCharFormat f = it.fragment().charFormat();
                const QString va = f.isAnchor() ? f.anchorHref() : QString();
                if (va != enlace) {
                    cierra();
                    if (va.startsWith(QLatin1Char('#'))) {
                        if (const int n = m_marcas.value(va.mid(1)); n > 0) {
                            r += QStringLiteral("<w:hyperlink w:anchor=\"_t%1\">").arg(n);
                            enlace = va;
                        }
                    } else if (!va.isEmpty()) {
                        auto n = m_enlaces.indexOf(va);
                        if (n < 0) {
                            n = m_enlaces.size();
                            m_enlaces += va;
                        }
                        r += QStringLiteral("<w:hyperlink r:id=\"rE%1\">").arg(n);
                        enlace = va;
                    }
                }
                QString p;
                const bool fija = f.fontFamilies().toStringList().value(0).contains(QLatin1String("Mono"));
                if (!enlace.isEmpty())
                    p += QStringLiteral("<w:rStyle w:val=\"Hyperlink\"/>");
                if (fija && !a.fija)
                    p += Fija;
                if (f.fontWeight() > QFont::Medium && !a.negrita)
                    p += QStringLiteral("<w:b/>");
                if (f.fontItalic())
                    p += QStringLiteral("<w:i/>");
                if (f.fontStrikeOut())
                    p += QStringLiteral("<w:strike/>");
                if (enlace.isEmpty() && f.hasProperty(QTextFormat::ForegroundBrush) && f.foreground().color() != a.color)
                    p += QStringLiteral("<w:color w:val=\"") + hexa(f.foreground().color()) + QStringLiteral("\"/>");
                if (a.medios || (fija && !a.fija))
                    p += QStringLiteral("<w:sz w:val=\"%1\"/>").arg(a.medios ? a.medios : int(std::lround(m_o.letra * 1.8)));
                if (f.hasProperty(QTextFormat::BackgroundBrush))
                    p += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"") + hexa(f.background().color()) + QStringLiteral("\"/>");
                r += tirada(it.fragment().text(), p);
            }
        }
        cierra();
        return r;
    }

    // ---------- Lo de alrededor ----------

    // Una cita que solo lleva párrafos es un párrafo con raya; si lleva más cosas, una casilla. Las llamadas, siempre casilla.
    bool enCaja(int i, int k) const
    {
        const Capa &c = m_b[i].capas[k];
        if (c.fondo)
            return true;
        for (int j = i; j < m_b.size() && k < m_b[j].capas.size() && m_b[j].capas[k].id == c.id; ++j)
            if (m_b[j].capas.size() > k + 1 || (m_b[j].tipo != Bloque::Texto && m_b[j].tipo != Bloque::Titulo && m_b[j].tipo != Bloque::Nota && m_b[j].tipo != Bloque::Propiedad && m_b[j].tipo != Bloque::Falta))
                return true;
        return false;
    }
    void cerrarHasta(qsizetype n)
    {
        while (m_abiertas.size() > n) {
            const Abierta a = m_abiertas.takeLast();
            m_x = a.x;
            m_ancho = a.ancho;
            if (!a.caja)
                continue;
            if (m_s.endsWith(QLatin1String("</w:tbl>")) || m_s.endsWith(QLatin1String("</w:tcPr>")))
                m_s += hilo(); // una casilla tiene que acabar en párrafo
            m_s += QStringLiteral("</w:tc></w:tr></w:tbl>");
            --m_cajas;
            m_s += hilo();
        }
    }
    static QString hilo() { return QStringLiteral("<w:p><w:pPr><w:spacing w:before=\"0\" w:after=\"0\" w:line=\"120\" w:lineRule=\"exact\"/></w:pPr></w:p>"); } // para que dos tablas seguidas no se junten

    void capas(int i)
    {
        const Bloque &b = m_b[i];
        const bool punto = !b.marca.isEmpty() || b.casilla >= 0;
        qsizetype suyo = -1;
        for (qsizetype k = b.capas.size() - 1; punto && suyo < 0 && k >= 0; --k)
            if (!b.capas[k].id)
                suyo = k;
        const auto numerada = [&](qsizetype k) { return !b.capas[k].id && b.capas[k].ancho == 30; };
        qsizetype n = 0;
        while (n < m_abiertas.size() && n < b.capas.size() && n != suyo && m_abiertas[n].id == b.capas[n].id && (b.capas[n].id || m_abiertas[n].numerada == numerada(n)))
            ++n;
        const int numero = b.marca.isEmpty() ? 0 : b.marca.left(b.marca.size() - 1).toInt();
        if (n == suyo && n < m_abiertas.size() && !m_abiertas[n].id && m_abiertas[n].numerada == numerada(n) && (!m_abiertas[n].numerada || numero == m_abiertas[n].numero + 1)) {
            cerrarHasta(n + 1);
            m_abiertas[n].numero = numero;
            ++n;
        }
        cerrarHasta(n);
        for (; n < b.capas.size(); ++n) {
            Abierta a{b.capas[n].id, numerada(n), numero, 0, false, m_x, m_ancho};
            if (!a.id) {
                if (a.numerada && n == suyo) {
                    m_listas += qMax(0, numero);
                    a.lista = int(m_listas.size()) + 1; // la 1 es la de los puntos
                } else {
                    a.lista = 1;
                }
                m_x += Lista;
            } else if (enCaja(i, int(n))) {
                a.caja = true;
                const QColor c = b.capas[n].color;
                const int ancho = t(sitio());
                m_s += QStringLiteral("<w:tbl><w:tblPr><w:tblW w:w=\"%1\" w:type=\"dxa\"/><w:tblInd w:w=\"%2\" w:type=\"dxa\"/><w:tblBorders><w:left w:val=\"single\" w:sz=\"24\" w:space=\"0\" w:color=\"%3\"/></w:tblBorders><w:tblLayout w:type=\"fixed\"/>"
                                      "<w:tblCellMar><w:top w:w=\"60\" w:type=\"dxa\"/><w:left w:w=\"160\" w:type=\"dxa\"/><w:bottom w:w=\"40\" w:type=\"dxa\"/><w:right w:w=\"120\" w:type=\"dxa\"/></w:tblCellMar></w:tblPr><w:tblGrid><w:gridCol w:w=\"%1\"/></w:tblGrid><w:tr><w:tc><w:tcPr><w:tcW w:w=\"%1\" w:type=\"dxa\"/>")
                           .arg(ancho).arg(t(m_x)).arg(hexa(b.capas[n].fondo ? c : claro(c, 0.6)));
                if (b.capas[n].fondo)
                    m_s += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"") + hexa(claro(c, 0.1)) + QStringLiteral("\"/>");
                m_s += QStringLiteral("</w:tcPr>");
                m_ancho = sitio() - 280 / m_k;
                m_x = 0;
                m_eraLista = false;
                ++m_cajas;
            } else {
                m_x += Cita;
            }
            m_abiertas += a;
        }
    }
    int enListas() const // cuántas, desde la última casilla
    {
        int n = 0;
        for (const Abierta &a : m_abiertas)
            n = a.caja ? 0 : n + (a.id == 0);
        return n;
    }

    // ---------- Cada trozo ----------

    struct Parrafo {
        QString estilo;
        int antes = -1, despues = -1;
        bool conSigue = false;
        QString fondo; // relleno
        double masX = 0;
    };
    // El orden de lo de dentro lo fija Word.
    QString parrafo(const Bloque &b, const Parrafo &p, const QString &dentro)
    {
        QString r = QStringLiteral("<w:p><w:pPr>");
        if (!p.estilo.isEmpty())
            r += QStringLiteral("<w:pStyle w:val=\"") + p.estilo + QStringLiteral("\"/>");
        if (p.conSigue)
            r += QStringLiteral("<w:keepNext/>");
        const Abierta *lista = nullptr;
        for (const Abierta &a : std::as_const(m_abiertas))
            if (!a.id)
                lista = &a;
        const bool punto = lista && b.casilla < 0 && !b.marca.isEmpty();
        if (punto)
            r += QStringLiteral("<w:numPr><w:ilvl w:val=\"%1\"/><w:numId w:val=\"%2\"/></w:numPr>").arg(qBound(0, enListas() - 1, 8)).arg(lista->lista);
        if (!b.capas.isEmpty() && b.capas.last().id && !m_abiertas.last().caja)
            r += QStringLiteral("<w:pBdr><w:left w:val=\"single\" w:sz=\"18\" w:space=\"9\" w:color=\"") + hexa(claro(b.capas.last().color, 0.6)) + QStringLiteral("\"/></w:pBdr>");
        if (!p.fondo.isEmpty())
            r += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"") + p.fondo + QStringLiteral("\"/>");
        const int x = t(m_x + p.masX), cuelga = t(b.casilla >= 0 ? Lista : Lista - 5);
        if (b.casilla >= 0)
            r += QStringLiteral("<w:tabs><w:tab w:val=\"left\" w:pos=\"%1\"/></w:tabs>").arg(x);
        int antes = p.antes, despues = p.despues;
        const bool enLista = enListas() > 0;
        if (std::exchange(m_eraLista, enLista) && !enLista && antes < 0 && !p.estilo.startsWith(QLatin1String("Heading")))
            antes = 140; // al acabar una lista, aire
        if (enListas() && antes < 0 && despues < 0)
            despues = t(3);
        if (antes >= 0 || despues >= 0)
            r += QStringLiteral("<w:spacing") + (antes >= 0 ? QStringLiteral(" w:before=\"%1\"").arg(antes) : QString()) + (despues >= 0 ? QStringLiteral(" w:after=\"%1\"").arg(despues) : QString()) + QStringLiteral("/>");
        if (x > 0 || punto || b.casilla >= 0)
            r += QStringLiteral("<w:ind w:left=\"%1\"").arg(x) + (punto || b.casilla >= 0 ? QStringLiteral(" w:hanging=\"%1\"").arg(cuelga) : QString()) + QStringLiteral("/>");
        r += QStringLiteral("</w:pPr>");
        if (b.casilla >= 0) { // se marca con un clic
            const QString letra = b.casilla ? QStringLiteral("☑") : QStringLiteral("☐");
            r += QStringLiteral("<w:sdt><w:sdtPr><w:id w:val=\"%1\"/><w14:checkbox><w14:checked w14:val=\"%2\"/><w14:checkedState w14:val=\"2611\" w14:font=\"Segoe UI Symbol\"/><w14:uncheckedState w14:val=\"2610\" w14:font=\"Segoe UI Symbol\"/></w14:checkbox></w:sdtPr>"
                                "<w:sdtContent><w:r><w:rPr><w:rFonts w:ascii=\"Segoe UI Symbol\" w:hAnsi=\"Segoe UI Symbol\" w:eastAsia=\"Segoe UI Symbol\" w:cs=\"Segoe UI Symbol\"/></w:rPr><w:t>%3</w:t></w:r></w:sdtContent></w:sdt><w:r><w:tab/></w:r>")
                     .arg(100000 + ++m_casillas).arg(b.casilla).arg(letra);
        }
        return r + dentro + QStringLiteral("</w:p>");
    }

    int trozo(int i)
    {
        const Bloque &b = m_b[i];
        Parrafo p;
        Aspecto a;
        a.color = m_color.texto;
        switch (b.tipo) {
        case Bloque::Fila:
            return tabla(i);
        case Bloque::Titulo: {
            p.estilo = QStringLiteral("Heading%1").arg(b.nivel);
            a.negrita = true;
            QString l = letras(b.html, a);
            if (const int n = ++m_titulo; m_marcas.value(ancla(b.plano)) == n)
                l = QStringLiteral("<w:bookmarkStart w:id=\"%1\" w:name=\"_t%1\"/>").arg(n) + l + QStringLiteral("<w:bookmarkEnd w:id=\"%1\"/>").arg(n);
            m_s += parrafo(b, p, l);
            break;
        }
        case Bloque::Codigo: {
            p.estilo = QStringLiteral("Code");
            p.fondo = hexa(m_color.codigo);
            a.fija = true;
            p.antes = b.nivel & 1 ? 100 : 0;
            p.despues = b.nivel & 2 ? 140 : 0;
            if (!b.cuenta.isEmpty()) {
                Parrafo c = p;
                c.despues = 0;
                Bloque sola = b;
                m_s += parrafo(sola, c, tirada(b.cuenta, QStringLiteral("<w:color w:val=\"") + hexa(m_color.tenue) + QStringLiteral("\"/>")));
                p.antes = 0;
            }
            m_s += parrafo(b, p, letras(b.html, a));
            break;
        }
        case Bloque::Raya:
            m_s += QStringLiteral("<w:p><w:pPr><w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"1\" w:color=\"C8CCD0\"/></w:pBdr><w:spacing w:before=\"60\" w:after=\"180\"/>") + (m_x > 0 ? QStringLiteral("<w:ind w:left=\"%1\"/>").arg(t(m_x)) : QString()) + QStringLiteral("</w:pPr></w:p>");
            break;
        case Bloque::Imagen:
            m_s += parrafo(b, p, imagen(b));
            break;
        case Bloque::Falta:
            m_s += parrafo(b, p, tirada(sinFormato(b.html), QStringLiteral("<w:i/><w:color w:val=\"") + hexa(m_color.tenue) + QStringLiteral("\"/>")));
            break;
        case Bloque::Llamada: {
            const QColor c = b.capas.isEmpty() ? m_color.acento : b.capas.last().color.darker(125);
            p.conSigue = true;
            p.despues = 40;
            a.negrita = true;
            QString l = letras(b.html, a);
            // Todo en negrita y del color del aviso.
            l.replace(QStringLiteral("<w:r><w:t"), QStringLiteral("<w:r><w:rPr><w:b/><w:color w:val=\"") + hexa(c) + QStringLiteral("\"/></w:rPr><w:t"));
            m_s += parrafo(b, p, l);
            break;
        }
        case Bloque::Nota:
            p.conSigue = true;
            p.despues = 40;
            m_s += parrafo(b, p, tirada(sinFormato(b.html), QStringLiteral("<w:b/><w:color w:val=\"") + hexa(m_color.tenue) + QStringLiteral("\"/><w:sz w:val=\"%1\"/>").arg(int(std::lround(m_o.letra * 1.75)))));
            break;
        default:
            if (b.tipo == Bloque::Propiedad)
                p.despues = 0;
            if (b.casilla == 1)
                a.color = {};
            m_s += parrafo(b, p, letras(b.html, a));
        }
        return i + 1;
    }
    static QString sinFormato(const QString &html)
    {
        QTextDocument d;
        d.setHtml(html);
        return d.toPlainText();
    }

    // ---------- Imágenes ----------

    QString imagen(const Bloque &b)
    {
        const QString nombre = b.html.section(QLatin1Char('/'), -1);
        const auto nada = [&] { return tirada(QStringLiteral("No se puede enseñar «%1»").arg(nombre), QStringLiteral("<w:i/>")); };
        const bool svg = b.html.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive);
        QImageReader lee(b.html);
        lee.setAutoTransform(true);
        QSvgRenderer dibujo;
        QSizeF s;
        if (svg) {
            dibujo.load(b.html);
            s = dibujo.isValid() ? QSizeF(dibujo.defaultSize()) : QSizeF();
        } else {
            s = lee.size();
            if (lee.transformation() & QImageIOHandler::TransformationRotate90)
                s.transpose();
        }
        if (s.isEmpty())
            return nada();
        double w = qMin(b.nivel > 0 ? double(b.nivel) : s.width(), sitio()), h = w * s.height() / s.width();
        const double tope = ((m_tumbada ? Corto : Largo) - 2 * m_o.margen * 72 / 25.4) * 20 / m_k - 60;
        if (h > tope) {
            w *= tope / h;
            h = tope;
        }
        const double px = w * m_k / 1440 * 220; // lo que se nota al imprimir
        const QString clave = b.html + QLatin1Char('|') + QString::number(int(px));
        int cual = m_puestas.value(clave, -1);
        if (cual < 0) {
            QByteArray d;
            QString ext = QString::fromLatin1(lee.format()).toLower();
            if (ext == QLatin1String("jpeg"))
                ext = QStringLiteral("jpg");
            const bool vale = !svg && (ext == QLatin1String("jpg") || ext == QLatin1String("png") || ext == QLatin1String("gif"));
            if (vale && (ext == QLatin1String("gif") || (s.width() <= px * 1.5 && lee.transformation() == QImageIOHandler::TransformationNone))) {
                QFile f(b.html);
                if (f.open(QIODevice::ReadOnly))
                    d = f.readAll();
            } else {
                QImage i;
                if (svg) {
                    i = QImage(QSizeF(px, px * s.height() / s.width()).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
                    i.fill(Qt::transparent);
                    QPainter q(&i);
                    dibujo.render(&q);
                } else {
                    if (s.width() > px * 1.2)
                        lee.setScaledSize((QSizeF(lee.size()) * (px / s.width())).toSize().expandedTo({1, 1}));
                    i = lee.read();
                }
                if (ext != QLatin1String("jpg"))
                    ext = QStringLiteral("png");
                QBuffer buf(&d);
                buf.open(QIODevice::WriteOnly);
                if (i.isNull() || !i.save(&buf, ext == QLatin1String("jpg") ? "JPG" : "PNG", ext == QLatin1String("jpg") ? 90 : -1))
                    return nada();
            }
            if (d.isEmpty())
                return nada();
            cual = int(m_fotos.size());
            m_fotos += QStringLiteral("media/imagen%1.%2").arg(cual + 1).arg(ext);
            m_zip->poner("word/" + m_fotos.last().toUtf8(), d, false);
            m_puestas.insert(clave, cual);
        }
        const qint64 cx = qint64(w * m_k * 635), cy = qint64(h * m_k * 635);
        const int id = ++m_dibujos;
        return QStringLiteral("<w:r><w:drawing><wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\"><wp:extent cx=\"%1\" cy=\"%2\"/><wp:docPr id=\"%3\" name=\"Imagen %3\" descr=\"%4\"/><a:graphic xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\"><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
                              "<pic:pic xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><pic:nvPicPr><pic:cNvPr id=\"%3\" name=\"%4\"/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip r:embed=\"rF%5\"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill>"
                              "<pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"%1\" cy=\"%2\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>")
            .arg(QString::number(cx), QString::number(cy), QString::number(id), xml(nombre), QString::number(cual));
    }

    // ---------- Tablas ----------

    int tabla(int i)
    {
        const std::shared_ptr<Tabla> esta = m_b[i].tabla;
        int fin = i;
        while (fin < m_b.size() && m_b[fin].tabla == esta)
            ++fin;
        const Plan &p = m_planes[esta.get()];
        for (int parte = 0; parte < p.columnas.size(); ++parte) {
            const QList<int> &cs = p.columnas[parte];
            QList<int> an;
            double suma = 0;
            for (double a : p.anchos[parte])
                suma += a * p.escala;
            const double encoge = p.escala * qMin(1.0, sitio() / qMax(1.0, suma)); // dentro de una casilla hay menos sitio
            int total = 0;
            for (double a : p.anchos[parte]) {
                an += qMax(60, t(a * encoge));
                total += an.last();
            }
            const int medios = qMax(10, int(std::lround(m_o.letra * 15 / 16 * p.escala * 2)));
            const int lado = int(std::lround(150 * p.escala)), alto = int(std::lround(50 * p.escala));
            if (parte && !m_cajas && fin - i > 20) // cada parte, en su hoja
                m_s += QStringLiteral("<w:p><w:pPr><w:pageBreakBefore/><w:spacing w:before=\"0\" w:after=\"0\" w:line=\"20\" w:lineRule=\"exact\"/></w:pPr></w:p>");
            else if (m_s.endsWith(QLatin1String("</w:tbl>")))
                m_s += hilo();
            m_s += QStringLiteral("<w:tbl><w:tblPr><w:tblStyle w:val=\"TableGrid\"/><w:tblW w:w=\"%1\" w:type=\"dxa\"/><w:tblInd w:w=\"%2\" w:type=\"dxa\"/><w:tblLayout w:type=\"fixed\"/><w:tblCellMar><w:top w:w=\"%3\" w:type=\"dxa\"/><w:left w:w=\"%4\" w:type=\"dxa\"/><w:bottom w:w=\"%3\" w:type=\"dxa\"/><w:right w:w=\"%4\" w:type=\"dxa\"/></w:tblCellMar>"
                                  "<w:tblLook w:val=\"0020\" w:firstRow=\"1\" w:lastRow=\"0\" w:firstColumn=\"0\" w:lastColumn=\"0\" w:noHBand=\"1\" w:noVBand=\"1\"/></w:tblPr><w:tblGrid>")
                       .arg(total).arg(t(m_x)).arg(alto).arg(lado);
            for (int a : std::as_const(an))
                m_s += QStringLiteral("<w:gridCol w:w=\"%1\"/>").arg(a);
            m_s += QStringLiteral("</w:tblGrid>");
            for (int f = i; f < fin && !cancelado(m_o); ++f) {
                const Bloque &b = m_b[f];
                const bool cabecera = b.nivel == 0;
                m_s += QStringLiteral("<w:tr><w:trPr><w:cantSplit/>") + (cabecera ? QStringLiteral("<w:tblHeader/>") : QString()) + QStringLiteral("</w:trPr>");
                for (int k = 0; k < cs.size(); ++k) {
                    const QString l = esta->lados.value(cs[k]);
                    Aspecto a;
                    a.color = m_color.texto;
                    a.medios = medios;
                    QString dentro = b.celdas.value(cs[k]).isEmpty() ? QString() : letras(b.celdas[cs[k]], a);
                    m_s += QStringLiteral("<w:tc><w:tcPr><w:tcW w:w=\"%1\" w:type=\"dxa\"/>").arg(an[k]) + (cabecera ? QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"") + hexa(m_color.codigo) + QStringLiteral("\"/>") : QString())
                        + QStringLiteral("</w:tcPr><w:p><w:pPr><w:pStyle w:val=\"%1\"/>").arg(cabecera ? QStringLiteral("TableHeading") : QStringLiteral("TableText"))
                        + (l == QLatin1String("left") || l.isEmpty() ? QString() : QStringLiteral("<w:jc w:val=\"") + l + QStringLiteral("\"/>")) + QStringLiteral("<w:rPr><w:sz w:val=\"%1\"/></w:rPr></w:pPr>").arg(medios) + dentro + QStringLiteral("</w:p></w:tc>");
                }
                m_s += QStringLiteral("</w:tr>");
            }
            m_s += QStringLiteral("</w:tbl>") + hilo();
        }
        return fin;
    }

    // ---------- Estilos y listas ----------

    QString estilos() const
    {
        const int m = int(std::lround(m_o.letra * 2));
        const QString tinta = QStringLiteral("<w:color w:val=\"") + hexa(m_color.texto) + QStringLiteral("\"/>"), tenue = QStringLiteral("<w:color w:val=\"") + hexa(m_color.tenue) + QStringLiteral("\"/>");
        const auto estilo = [](const char *id, const char *nombre, const char *base, const QString &p, const QString &r, const char *sigue = nullptr) {
            return QStringLiteral("<w:style w:type=\"paragraph\"%1 w:styleId=\"%2\"><w:name w:val=\"%3\"/>").arg(QList<QByteArray>{"Code", "TableText", "TableHeading"}.indexOf(QByteArray(id)) < 0 ? QString() : QStringLiteral(" w:customStyle=\"1\""), QLatin1String(id), QString::fromUtf8(nombre))
                + (*base ? QStringLiteral("<w:basedOn w:val=\"%1\"/>").arg(QLatin1String(base)) : QString()) + (sigue ? QStringLiteral("<w:next w:val=\"%1\"/>").arg(QLatin1String(sigue)) : QString()) + QStringLiteral("<w:qFormat/>")
                + (p.isEmpty() ? QString() : QStringLiteral("<w:pPr>") + p + QStringLiteral("</w:pPr>")) + (r.isEmpty() ? QString() : QStringLiteral("<w:rPr>") + r + QStringLiteral("</w:rPr>")) + QStringLiteral("</w:style>");
        };
        QString s = Cabeza + QStringLiteral("<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:eastAsia=\"Calibri\" w:cs=\"Calibri\"/>%1<w:sz w:val=\"%2\"/><w:szCs w:val=\"%2\"/><w:lang w:val=\"es-ES\"/></w:rPr></w:rPrDefault>"
                                            "<w:pPrDefault><w:pPr><w:spacing w:after=\"140\" w:line=\"276\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>").arg(tinta).arg(m);
        s += QStringLiteral("<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>");
        s += QStringLiteral("<w:style w:type=\"character\" w:default=\"1\" w:styleId=\"DefaultParagraphFont\"><w:name w:val=\"Default Paragraph Font\"/><w:uiPriority w:val=\"1\"/><w:semiHidden/></w:style>");
        s += QStringLiteral("<w:style w:type=\"table\" w:default=\"1\" w:styleId=\"TableNormal\"><w:name w:val=\"Normal Table\"/><w:uiPriority w:val=\"99\"/><w:semiHidden/><w:tblPr><w:tblInd w:w=\"0\" w:type=\"dxa\"/><w:tblCellMar><w:top w:w=\"0\" w:type=\"dxa\"/><w:left w:w=\"108\" w:type=\"dxa\"/><w:bottom w:w=\"0\" w:type=\"dxa\"/><w:right w:w=\"108\" w:type=\"dxa\"/></w:tblCellMar></w:tblPr></w:style>");
        s += estilo("Title", "Title", "Normal", QStringLiteral("<w:keepNext/><w:spacing w:before=\"0\" w:after=\"200\" w:line=\"240\" w:lineRule=\"auto\"/>"), QStringLiteral("<w:b/><w:sz w:val=\"%1\"/>").arg(int(m * 1.9)), "Normal");
        static const double t[]{1.75, 1.4, 1.2, 1.08, 1, 1};
        for (int i = 0; i < 6; ++i)
            s += estilo(("Heading" + QByteArray::number(i + 1)).constData(), ("heading " + QByteArray::number(i + 1)).constData(), "Normal",
                        QStringLiteral("<w:keepNext/><w:keepLines/><w:spacing w:before=\"%1\" w:after=\"%2\" w:line=\"240\" w:lineRule=\"auto\"/><w:outlineLvl w:val=\"%3\"/>").arg(i < 2 ? 320 : 240).arg(i < 2 ? 120 : 80).arg(i),
                        QStringLiteral("<w:b/>%1<w:sz w:val=\"%2\"/>").arg(i > 3 ? tenue : QString()).arg(int(std::lround(m * t[i]))), "Normal");
        s += estilo("Code", "Código", "Normal", QStringLiteral("<w:spacing w:before=\"0\" w:after=\"0\" w:line=\"240\" w:lineRule=\"auto\"/>"), Fija + QStringLiteral("<w:sz w:val=\"%1\"/>").arg(int(std::lround(m * 0.86))));
        s += estilo("TableText", "Texto de tabla", "Normal", QStringLiteral("<w:spacing w:before=\"0\" w:after=\"0\" w:line=\"240\" w:lineRule=\"auto\"/>"), {});
        s += estilo("TableHeading", "Cabecera de tabla", "TableText", QStringLiteral("<w:keepNext/>"), QStringLiteral("<w:b/>"));
        s += estilo("Footer", "footer", "Normal", QStringLiteral("<w:spacing w:before=\"0\" w:after=\"0\"/><w:jc w:val=\"center\"/>"), tenue + QStringLiteral("<w:sz w:val=\"17\"/>"));
        s += QStringLiteral("<w:style w:type=\"character\" w:styleId=\"Hyperlink\"><w:name w:val=\"Hyperlink\"/><w:rPr><w:color w:val=\"%1\"/><w:u w:val=\"single\"/></w:rPr></w:style>").arg(hexa(m_color.enlace));
        s += QStringLiteral("<w:style w:type=\"table\" w:styleId=\"TableGrid\"><w:name w:val=\"Table Grid\"/><w:basedOn w:val=\"TableNormal\"/><w:tblPr><w:tblBorders>");
        for (const char *l : {"top", "left", "bottom", "right", "insideH", "insideV"})
            s += QStringLiteral("<w:%1 w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"C8CCD0\"/>").arg(QLatin1String(l));
        return s + QStringLiteral("</w:tblBorders></w:tblPr></w:style></w:styles>");
    }
    QString numeracion() const
    {
        QString s = Cabeza + QStringLiteral("<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
        const QString acento = QStringLiteral("<w:rPr><w:color w:val=\"") + hexa(m_color.acento) + QStringLiteral("\"/></w:rPr>");
        for (int cual = 0; cual < 2; ++cual) { // la de puntos y la de números
            s += QStringLiteral("<w:abstractNum w:abstractNumId=\"%1\"><w:multiLevelType w:val=\"hybridMultilevel\"/>").arg(cual);
            for (int n = 0; n < 9; ++n)
                s += QStringLiteral("<w:lvl w:ilvl=\"%1\"><w:start w:val=\"1\"/><w:numFmt w:val=\"%2\"/><w:lvlText w:val=\"%3\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"%4\" w:hanging=\"%5\"/></w:pPr>%6</w:lvl>")
                         .arg(QString::number(n), cual ? QStringLiteral("decimal") : QStringLiteral("bullet"), cual ? QStringLiteral("%%1.").arg(n + 1) : QStringList{QStringLiteral("•"), QStringLiteral("◦"), QStringLiteral("▪")}[qMin(n, 2)],
                              QString::number(t(Lista * (n + 1))), QString::number(t(Lista - 5)), acento);
            s += QStringLiteral("</w:abstractNum>");
        }
        s += QStringLiteral("<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>");
        for (int i = 0; i < m_listas.size(); ++i) { // cada lista numerada empieza en lo suyo
            s += QStringLiteral("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"1\"/>").arg(i + 2);
            for (int n = 0; n < 9; ++n)
                s += QStringLiteral("<w:lvlOverride w:ilvl=\"%1\"><w:startOverride w:val=\"%2\"/></w:lvlOverride>").arg(n).arg(m_listas[i]);
            s += QStringLiteral("</w:num>");
        }
        return s + QStringLiteral("</w:numbering>");
    }

    const QList<Bloque> &m_b;
    const Opciones &m_o;
    const Colores m_color;
    const double m_k;
    Zip *m_zip = nullptr;
    QString m_s;
    bool m_tumbada = false;
    double m_x = 0, m_ancho = 0;
    bool m_eraLista = false;
    int m_cajas = 0, m_titulo = 0, m_casillas = 0, m_dibujos = 0;
    QList<Abierta> m_abiertas;
    QList<int> m_listas; // por qué número empieza cada una
    QStringList m_enlaces, m_fotos;
    QHash<QString, int> m_marcas, m_puestas;
    QHash<const Tabla *, Plan> m_planes;
};

} // namespace

QString aWord(const QList<Bloque> &b, const Opciones &o, const QString &archivo)
{
    QSaveFile f(archivo);
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly))
        return f.errorString();
    const bool bien = Word(b, o).hacer(&f);
    if (cancelado(o)) {
        f.cancelWriting();
        return QStringLiteral("Cancelado.");
    }
    return bien && f.commit() ? QString() : f.errorString();
}

} // namespace exportar
