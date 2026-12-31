#include "bloques.h"
#include "contador.h"
#include "listas.h"
#include "texto.h"

#include "../externo/md4c/md4c.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cstring>

namespace {

using RE = QRegularExpression;

// «apuntes.pdf#page=5» es el PDF; en lo demás, la «#» puede ser del nombre.
QString sinPagina(const QString &destino)
{
    const auto p = destino.indexOf(QLatin1String(".pdf#"), 0, Qt::CaseInsensitive);
    return p < 0 ? destino : destino.left(p + 4);
}

struct Tramo { // texto con el mismo formato
    enum Clase { Normal, Codigo, Salto, Imagen, Incrustada };
    Clase clase = Normal;
    QString texto;
    QString destino; // enlace: «nota:…», «etiqueta:…» o una dirección
    bool negrita = false, cursiva = false, tachado = false, marcado = false, roto = false;
    int linea = 0;
    bool mismo(const Tramo &o) const
    {
        return clase == o.clase && destino == o.destino && negrita == o.negrita && cursiva == o.cursiva && tachado == o.tachado && marcado == o.marcado && roto == o.roto;
    }
};
using Tramos = QList<Tramo>;

QString color(const QColor &c) { return c.name(); }

const RE &reEtiqueta()
{
    static const RE re(QStringLiteral(R"((?<![\p{L}\p{N}_#/&\\])#(?!\d+(?![^\s\x{2000}-\x{206F}'!"#$%&()*+,.:;<=>?@^`{|}~\[\]\\]))[^\s\x{2000}-\x{206F}'!"#$%&()*+,.:;<=>?@^`{|}~\[\]\\]+)"));
    return re;
}

// «300» o «300x200» es el tamaño; lo demás, el texto.
int anchoPedido(const QString &opciones)
{
    static const RE re(QStringLiteral("^(\\d+)(?:x\\d+)?$"));
    for (const QString &p : opciones.split(QLatin1Char('|')))
        if (const auto m = re.match(p.trimmed()); m.hasMatch())
            return m.captured(1).toInt();
    return 0;
}

class Partidor
{
public:
    Partidor(const Leyente &l, const QString &ruta, QList<Bloque> &salida, int hondo, int *ids)
        : m_l(l), m_ruta(ruta), m_salida(salida), m_hondo(hondo), m_ids(ids) {}

    QList<Capa> capas;
    int lineaFija = -1; // de una nota incrustada: todo cuenta como esa línea
    QSet<QString> abiertas; // para no incrustarse a sí misma

    void partir(const QString &texto)
    {
        QString cuerpo = texto;
        m_tope = int(texto.count(QLatin1Char('\n')));
        int saltadas = 0;
        static const RE propiedades(QStringLiteral("^---\\n([\\s\\S]*?)\\n?---(?:\\n|$)"));
        if (const auto m = propiedades.match(texto, 0, RE::NormalMatch, RE::AnchorAtOffsetMatchOption); m.hasMatch()) {
            const QStringList l = m.captured(1).split(QLatin1Char('\n'));
            const Capa caja{12, m_l.colores.tenue, false, nuevoId()};
            capas += caja;
            for (int i = 0; i < l.size(); ++i) {
                const auto dos = l[i].indexOf(QLatin1Char(':'));
                if (l[i].trimmed().isEmpty())
                    continue;
                Bloque b;
                b.tipo = Bloque::Propiedad;
                b.linea = b.fin = i + 1;
                b.html = dos > 0 ? QStringLiteral("<span style=\"color:%1\">%2</span>&nbsp;&nbsp;%3").arg(color(m_l.colores.tenue), l[i].left(dos).trimmed().toHtmlEscaped(), l[i].mid(dos + 1).trimmed().toHtmlEscaped())
                                 : l[i].trimmed().toHtmlEscaped();
                soltar(b, 0);
            }
            capas.removeLast();
            saltadas = int(m.captured().count(QLatin1Char('\n')));
            cuerpo = texto.mid(m.capturedLength());
        }
        m_datos = cuerpo.toUtf8();
        marcarEnlaces();
        m_saltos.clear();
        for (int i = 0; i < m_datos.size(); ++i)
            if (m_datos[i] == '\n')
                m_saltos += i;
        m_primera = saltadas;
        m_linea = saltadas;
        MD_PARSER p{};
        p.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_WIKILINKS | MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML;
        p.enter_block = [](MD_BLOCKTYPE t, void *d, void *yo) { static_cast<Partidor *>(yo)->entrar(t, d); return 0; };
        p.leave_block = [](MD_BLOCKTYPE t, void *d, void *yo) { static_cast<Partidor *>(yo)->salir(t, d); return 0; };
        p.enter_span = [](MD_SPANTYPE t, void *d, void *yo) { static_cast<Partidor *>(yo)->entrarEn(t, d); return 0; };
        p.leave_span = [](MD_SPANTYPE t, void *d, void *yo) { static_cast<Partidor *>(yo)->salirDe(t, d); return 0; };
        p.text = [](MD_TEXTTYPE t, const MD_CHAR *s, MD_SIZE n, void *yo) { static_cast<Partidor *>(yo)->escribir(t, s, n); return 0; };
        md_parse(m_datos.constData(), MD_SIZE(m_datos.size()), &p, this);
    }

private:
    // md4c no entiende «![[» ni «[[nota\|alias]]» dentro de una tabla: se cambian por marcas de lo mismo de largo.
    static constexpr char Mete = 1, Barra = 2;
    void marcarEnlaces()
    {
        for (qsizetype i = m_datos.indexOf("[["); i >= 0; i = m_datos.indexOf("[[", i + 2)) {
            if (i > 0 && m_datos[i - 1] == '!' && (i < 2 || m_datos[i - 2] != '\\'))
                m_datos[i - 1] = Mete;
            for (qsizetype j = i + 2; j + 1 < m_datos.size() && m_datos[j] != ']' && m_datos[j] != '\n'; ++j)
                if (m_datos[j] == '\\' && m_datos[j + 1] == '|')
                    m_datos[j] = m_datos[j + 1] = Barra;
        }
    }
    static QString sinMarcas(QString s)
    {
        s.replace(QLatin1Char(Mete), QLatin1Char('!'));
        return s.replace(QString(2, QLatin1Char(Barra)), QStringLiteral("\\|"));
    }
    static inline const QString m_barraEnTabla = QStringLiteral("|");

    struct Nivel {
        bool numerada;
        int numero;
        QString cierre;
        bool junta;
    };

    int nuevoId() { return ++*m_ids; }
    int lineaDe(qsizetype posicion) const { return m_primera + int(std::lower_bound(m_saltos.begin(), m_saltos.end(), posicion) - m_saltos.begin()); }

    // md4c no dice dónde está una raya: es la primera línea que lo parece desde aquí.
    int lineaDeRaya() const
    {
        static const RE re(QStringLiteral("^[ \\t>]*(?:(?:[-*+]|\\d+[.)])[ \\t]+)*([-*_])[ \\t]*(?:\\1[ \\t]*){2,}\\r?$"));
        for (int i = qMax(0, m_linea - m_primera); i <= m_saltos.size(); ++i) {
            const qsizetype a = i ? m_saltos[i - 1] + 1 : 0, b = i < m_saltos.size() ? m_saltos[i] : m_datos.size();
            if (m_primera + i > m_raya && b - a < 200 && re.match(QString::fromUtf8(m_datos.mid(a, b - a))).hasMatch())
                return m_raya = m_primera + i;
        }
        return m_linea;
    }

    void soltar(Bloque b, int arriba)
    {
        if (lineaFija < 0) { // en orden y dentro de la nota
            const int ultima = m_tope;
            b.linea = qBound(m_suelo, b.linea, qMax(m_suelo, ultima));
            b.fin = qBound(b.linea, b.fin, qMax(b.linea, ultima));
        }
        b.capas = capas;
        b.arriba = arriba;
        if (!m_marca.isEmpty() || m_casilla >= 0) {
            b.marca = std::exchange(m_marca, {});
            b.casilla = std::exchange(m_casilla, -1);
            if (b.casilla >= 0)
                b.linea = m_lineaCasilla;
        }
        if (lineaFija >= 0) {
            b.linea = b.fin = lineaFija;
            b.deOtra = true;
        }
        b.fin = qMax(b.fin, b.linea);
        m_suelo = b.linea;
        m_salida += b;
    }
    int hueco() const { return m_listas.isEmpty() ? 10 : m_listas.last().junta ? 3 : 7; }

    static QString deAtributo(const MD_ATTRIBUTE &a) { return QString::fromUtf8(a.text, qsizetype(a.size)); }

    void entrar(MD_BLOCKTYPE t, void *d)
    {
        switch (t) {
        case MD_BLOCK_QUOTE:
            capas += Capa{16, m_l.colores.tenue, false, nuevoId()};
            m_citaNueva = true;
            break;
        case MD_BLOCK_UL:
            sinTexto();
            m_listas += Nivel{false, 0, {}, bool(static_cast<MD_BLOCK_UL_DETAIL *>(d)->is_tight)};
            break;
        case MD_BLOCK_OL: {
            sinTexto();
            const auto *o = static_cast<MD_BLOCK_OL_DETAIL *>(d);
            m_listas += Nivel{true, int(o->start), QString(QLatin1Char(o->mark_delimiter)), bool(o->is_tight)};
            break;
        }
        case MD_BLOCK_LI: {
            const auto *li = static_cast<MD_BLOCK_LI_DETAIL *>(d);
            Nivel &n = m_listas.last();
            const QStringList puntos{QStringLiteral("•"), QStringLiteral("◦"), QStringLiteral("▪")};
            int hondo = -1;
            for (const Nivel &x : std::as_const(m_listas))
                hondo += !x.numerada;
            m_marca = n.numerada ? QString::number(n.numero++) + n.cierre : puntos[qBound(0, hondo, 2)];
            capas += Capa{n.numerada ? 30 : 24, {}, false, 0};
            if (li->is_task) {
                m_casilla = li->task_mark == ' ' ? 0 : 1;
                m_lineaCasilla = lineaDe(li->task_mark_offset);
                m_linea = m_lineaCasilla;
            }
            break;
        }
        case MD_BLOCK_HR: {
            sinTexto();
            Bloque b;
            b.tipo = Bloque::Raya;
            b.linea = b.fin = m_linea = lineaDeRaya();
            soltar(b, 6);
            break;
        }
        case MD_BLOCK_H:
            m_nivel = int(static_cast<MD_BLOCK_H_DETAIL *>(d)->level);
            empezar();
            break;
        case MD_BLOCK_CODE: {
            const auto *c = static_cast<MD_BLOCK_CODE_DETAIL *>(d);
            m_lenguaje = deAtributo(c->lang);
            m_maximo = contador::maximo(deAtributo(c->info).trimmed());
            m_valla = c->fence_char != 0;
            m_enCodigo = true;
            empezar();
            break;
        }
        case MD_BLOCK_P:
            empezar();
            break;
        case MD_BLOCK_TABLE:
            sinTexto();
            m_tabla = std::make_shared<Tabla>();
            break;
        case MD_BLOCK_TR:
            m_celdas.clear();
            m_planas.clear();
            empezar();
            break;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            const MD_ALIGN a = static_cast<MD_BLOCK_TD_DETAIL *>(d)->align;
            if (m_tabla->lados.size() <= m_celdas.size())
                m_tabla->lados += a == MD_ALIGN_RIGHT ? QStringLiteral("right") : a == MD_ALIGN_CENTER ? QStringLiteral("center") : QStringLiteral("left");
            m_tramos.clear();
            break;
        }
        default:
            break;
        }
    }

    void salir(MD_BLOCKTYPE t, void *)
    {
        switch (t) {
        case MD_BLOCK_QUOTE:
            sinTexto();
            capas.removeLast();
            m_citaNueva = false;
            break;
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
            m_listas.removeLast();
            break;
        case MD_BLOCK_LI:
            // En una lista sin huecos, md4c no abre párrafo: el texto llega suelto.
            sinTexto();
            if (!m_marca.isEmpty()) {
                Bloque b;
                b.linea = b.fin = m_linea;
                soltar(b, hueco());
            }
            capas.removeLast();
            break;
        case MD_BLOCK_H: {
            Bloque b;
            b.tipo = Bloque::Titulo;
            b.nivel = m_nivel;
            m_nivel = 0;
            parrafo(b, m_salida.isEmpty() ? 4 : 18);
            break;
        }
        case MD_BLOCK_P:
            sinTexto();
            break;
        case MD_BLOCK_CODE: {
            m_enCodigo = false;
            while (m_codigo.endsWith(QLatin1Char('\n')))
                m_codigo.chop(1);
            // Los largos, por partes: así solo se dibuja lo que se ve.
            const QStringList l = m_codigo.split(QLatin1Char('\n'));
            const int primera = m_desde >= 0 ? m_desde : m_linea + 1;
            constexpr int Trozo = 60;
            for (int i = 0; i < l.size(); i += Trozo) {
                Bloque b;
                b.tipo = Bloque::Codigo;
                b.plano = i == 0 ? m_codigo : QString();
                b.html = colorear(l.mid(i, Trozo).join(QLatin1Char('\n')), m_lenguaje, m_l.colores);
                if (m_maximo >= 0) {
                    const QString s = l.mid(i, Trozo).join(QLatin1Char('\n'));
                    const int n = contador::contar(m_codigo), en = l.size() <= Trozo ? contador::corte(s, m_maximo) : int(s.size());
                    b.html = s.left(en).toHtmlEscaped();
                    if (en < s.size())
                        b.html += QStringLiteral("<span style=\"background-color:%1\">").arg(m_l.colores.negativo.name()) + s.mid(en).toHtmlEscaped() + QStringLiteral("</span>");
                    if (i == 0) {
                        b.cuenta = QStringLiteral("%1/%2").arg(n).arg(m_maximo);
                        b.apuro = contador::nivel(n, m_maximo);
                    }
                }
                b.linea = i == 0 && m_valla ? primera - 1 : primera + i;
                b.fin = qMin(primera + i + Trozo, primera + int(l.size())) - 1;
                b.nivel = (i == 0 ? 1 : 0) | (i + Trozo >= l.size() ? 2 : 0); // si es la primera y si es la última
                soltar(b, i == 0 ? 10 : 0);
            }
            m_linea = primera + int(l.size());
            m_codigo.clear();
            break;
        }
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            arreglar(m_tramos);
            QString plano;
            for (const Tramo &x : std::as_const(m_tramos))
                plano += x.clase == Tramo::Salto ? QStringLiteral("\n") : x.texto;
            if (std::any_of(m_tramos.cbegin(), m_tramos.cend(), [](const Tramo &x) { return x.clase == Tramo::Codigo; }))
                plano += QString(plano.size() / 5 + 1, QChar(0xA0)); // la letra del código es más ancha
            m_celdas += html(m_tramos);
            m_planas += plano;
            m_tramos.clear();
            break;
        }
        case MD_BLOCK_TR: {
            for (int i = 0; i < m_planas.size(); ++i) {
                if (m_tabla->justos.size() <= i) {
                    m_tabla->justos += 24;
                    m_tabla->minimos += 24;
                }
                for (const QString &l : m_planas[i].split(QLatin1Char('\n'))) {
                    // Una letra de más en la cabecera, que va en negrita.
                    const double extra = m_tabla->filas ? 1 : 1.08;
                    m_tabla->justos[i] = qMax(m_tabla->justos[i], m_l.medir(l) * extra);
                    for (const QString &p : l.split(QLatin1Char(' ')))
                        m_tabla->minimos[i] = qMax(m_tabla->minimos[i], m_l.medir(p) * extra);
                }
            }
            Bloque b;
            b.tipo = Bloque::Fila;
            b.nivel = m_tabla->filas++;
            b.linea = b.fin = m_desde >= 0 ? m_desde : m_linea + 1;
            b.tabla = m_tabla;
            b.celdas = m_celdas;
            soltar(b, b.nivel == 0 ? 10 : 0);
            m_linea = b.linea;
            break;
        }
        case MD_BLOCK_TABLE:
            for (double &m : m_tabla->minimos)
                m = qMin(m, 260.0);
            m_tabla.reset();
            break;
        default:
            break;
        }
    }

    void empezar()
    {
        if (m_marca.isEmpty() || !m_tramos.isEmpty())
            sinTexto();
        m_tramos.clear();
        m_codigo.clear();
        m_desde = -1;
    }
    // El texto que haya pendiente es un párrafo.
    void sinTexto()
    {
        if (m_tabla || m_enCodigo || m_nivel || m_tramos.isEmpty())
            return;
        parrafo({}, hueco());
    }

    void entrarEn(MD_SPANTYPE t, void *d)
    {
        switch (t) {
        case MD_SPAN_EM: ++m_cursiva; break;
        case MD_SPAN_STRONG: ++m_negrita; break;
        case MD_SPAN_DEL: ++m_tachado; break;
        case MD_SPAN_CODE: m_codigoEnLinea = true; break;
        case MD_SPAN_A: {
            const auto *a = static_cast<MD_SPAN_A_DETAIL *>(d);
            QString h = deAtributo(a->href);
            h.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            static const RE fuera(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));
            m_destino = fuera.match(h).hasMatch() ? h : h.startsWith(QLatin1String("www.")) ? QStringLiteral("https://") + h : QStringLiteral("nota:") + QUrl::fromPercentEncoding(h.toUtf8());
            break;
        }
        case MD_SPAN_IMG:
            m_imagen = deAtributo(static_cast<MD_SPAN_IMG_DETAIL *>(d)->src);
            m_enImagen = true;
            m_opciones.clear();
            break;
        case MD_SPAN_WIKILINK: {
            QString destino = deAtributo(static_cast<MD_SPAN_WIKILINK_DETAIL *>(d)->target).trimmed();
            if (const auto p = destino.indexOf(QLatin1Char(Barra)); p >= 0) {
                m_alias = destino.mid(p + 2);
                destino.truncate(p);
            }
            destino = destino.trimmed();
            if (!m_tramos.isEmpty() && m_tramos.last().clase == Tramo::Normal && m_tramos.last().texto.endsWith(QLatin1Char(Mete))) {
                m_tramos.last().texto.chop(1);
                m_imagen = destino;
                m_enImagen = m_incrustando = true;
                m_opciones.clear();
                break;
            }
            m_destino = QStringLiteral("nota:") + destino;
            m_roto = (!tipoDeAdjunto(sinPagina(destino)).isEmpty() || !m_l.nota(destino, m_ruta).existe) && m_l.adjunto(destino, m_ruta).isEmpty();
            break;
        }
        default: break;
        }
    }

    void salirDe(MD_SPANTYPE t, void *)
    {
        switch (t) {
        case MD_SPAN_EM: --m_cursiva; break;
        case MD_SPAN_STRONG: --m_negrita; break;
        case MD_SPAN_DEL: --m_tachado; break;
        case MD_SPAN_CODE: m_codigoEnLinea = false; break;
        case MD_SPAN_A:
            m_destino.clear();
            break;
        case MD_SPAN_IMG:
        case MD_SPAN_WIKILINK:
            if (m_enImagen) {
                Tramo x;
                x.clase = m_incrustando ? Tramo::Incrustada : Tramo::Imagen;
                x.destino = m_imagen;
                x.texto = m_opciones;
                x.linea = m_linea;
                m_tramos += x;
                m_enImagen = m_incrustando = false;
            }
            m_destino.clear();
            m_alias.clear();
            m_roto = false;
            break;
        default: break;
        }
    }

    void escribir(MD_TEXTTYPE t, const char *s, MD_SIZE n)
    {
        if (s >= m_datos.constData() && s < m_datos.constData() + m_datos.size()) {
            m_linea = lineaDe(s - m_datos.constData());
            if (m_desde < 0)
                m_desde = m_linea - (m_enCodigo ? int(m_codigo.count(QLatin1Char('\n'))) : 0); // antes puede haber líneas vacías
        }
        QString texto = QString::fromUtf8(s, qsizetype(n));
        if (!m_alias.isEmpty())
            texto = m_alias;
        else if (m_enCodigo || m_codigoEnLinea || !m_destino.isEmpty())
            texto = sinMarcas(texto);
        else
            texto.replace(QString(2, QLatin1Char(Barra)), m_barraEnTabla);
        if (m_enCodigo) {
            m_codigo += texto;
            return;
        }
        if (m_enImagen) {
            m_opciones += texto;
            return;
        }
        Tramo x;
        x.negrita = m_negrita > 0;
        x.cursiva = m_cursiva > 0;
        x.tachado = m_tachado > 0;
        x.destino = m_destino;
        x.roto = m_roto;
        x.linea = m_linea;
        if (t == MD_TEXT_BR || t == MD_TEXT_SOFTBR) {
            x.clase = Tramo::Salto;
        } else if (t == MD_TEXT_ENTITY) {
            // Las habituales; las demás se dejan como están.
            static const QHash<QString, QString> e{{QStringLiteral("&amp;"), QStringLiteral("&")}, {QStringLiteral("&lt;"), QStringLiteral("<")}, {QStringLiteral("&gt;"), QStringLiteral(">")},
                                                   {QStringLiteral("&quot;"), QStringLiteral("\"")}, {QStringLiteral("&nbsp;"), QString(QChar(0xA0))}, {QStringLiteral("&apos;"), QStringLiteral("'")}};
            if (texto.startsWith(QLatin1String("&#"))) {
                bool vale = false;
                const bool hexa = texto.size() > 2 && texto[2].toLower() == QLatin1Char('x');
                const uint c = texto.mid(hexa ? 3 : 2).chopped(1).toUInt(&vale, hexa ? 16 : 10);
                x.texto = vale && c > 0 && c < 0x110000 ? QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1) : texto;
            } else {
                x.texto = e.value(texto, texto);
            }
        } else {
            if (m_codigoEnLinea)
                x.clase = Tramo::Codigo;
            x.texto = texto;
        }
        if (!m_tramos.isEmpty() && x.clase != Tramo::Salto && m_tramos.last().mismo(x))
            m_tramos.last().texto += x.texto;
        else
            m_tramos += x;
    }

    // <br>, ==resaltado== y #etiquetas: md4c no los conoce.
    void arreglar(Tramos &tramos) const
    {
        static const RE br(QStringLiteral("<br\\s*/?>"), RE::CaseInsensitiveOption);
        Tramos r;
        bool marcado = false;
        // ¿Hay otro «==» que cierre, sin salir del párrafo?
        const auto cierra = [&](qsizetype i, qsizetype desde) {
            for (; i < tramos.size(); ++i, desde = 0)
                if (tramos[i].clase == Tramo::Normal)
                    if (const auto p = tramos[i].texto.indexOf(QLatin1String("=="), desde); p > 0 ? !tramos[i].texto[p - 1].isSpace() : p == 0)
                        return true;
            return false;
        };
        for (qsizetype i = 0; i < tramos.size(); ++i) {
            const Tramo &t = tramos[i];
            const auto poner = [&](const QString &s, const QString &destino = {}) {
                if (s.isEmpty())
                    return;
                Tramo x = t;
                x.texto = s;
                x.texto.replace(QLatin1Char(Mete), QLatin1Char('!'));
                x.marcado = marcado;
                if (!destino.isEmpty())
                    x.destino = destino;
                r += x;
            };
            if (t.clase != Tramo::Normal) {
                r += t;
                r.last().marcado = marcado;
                continue;
            }
            const auto conEtiquetas = [&](const QString &s) {
                if (!t.destino.isEmpty()) {
                    poner(s);
                    return;
                }
                qsizetype p = 0;
                for (auto m = reEtiqueta().globalMatch(s); m.hasNext();) {
                    const auto e = m.next();
                    poner(s.mid(p, e.capturedStart() - p));
                    poner(e.captured(), QStringLiteral("etiqueta:") + e.captured());
                    p = e.capturedEnd();
                }
                poner(s.mid(p));
            };
            qsizetype p = 0;
            const QString &s = t.texto;
            while (p < s.size()) {
                const auto m = br.match(s, p);
                const auto a = m.hasMatch() ? m.capturedStart() : -1;
                const auto b = s.indexOf(QLatin1String("=="), p);
                if (a < 0 && b < 0)
                    break;
                if (a >= 0 && (b < 0 || a < b)) {
                    conEtiquetas(s.mid(p, a - p));
                    Tramo x;
                    x.clase = Tramo::Salto;
                    x.linea = t.linea;
                    r += x;
                    p = m.capturedEnd();
                    continue;
                }
                conEtiquetas(s.mid(p, b - p));
                const bool abre = !marcado && (b + 2 >= s.size() ? i + 1 < tramos.size() : !s[b + 2].isSpace() && s[b + 2] != QLatin1Char('=')) && cierra(i, b + 3);
                if (marcado || abre)
                    marcado = !marcado;
                else
                    poner(QStringLiteral("=="));
                p = b + 2;
            }
            conEtiquetas(s.mid(p));
        }
        tramos = r;
    }

    QString html(const Tramos &tramos) const
    {
        const Colores &c = m_l.colores;
        QString h;
        for (const Tramo &t : tramos) {
            if (t.clase == Tramo::Salto) {
                h += QStringLiteral("<br/>");
                continue;
            }
            if (t.clase == Tramo::Imagen || t.clase == Tramo::Incrustada) { // dentro de una tabla: solo el enlace
                h += QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none\">%3</a>").arg((QStringLiteral("nota:") + t.destino).toHtmlEscaped(), color(c.enlace), t.destino.toHtmlEscaped());
                continue;
            }
            QString s = t.texto.toHtmlEscaped();
            QString estilo;
            if (t.clase == Tramo::Codigo)
                estilo += QStringLiteral("font-family:'DejaVu Sans Mono';font-size:14px;background-color:%1;").arg(color(c.codigo));
            if (t.marcado)
                estilo += QStringLiteral("background-color:%1;").arg(color(c.resaltado));
            if (!estilo.isEmpty())
                s = QStringLiteral("<span style=\"") + estilo + QStringLiteral("\">") + s + QStringLiteral("</span>");
            if (t.negrita)
                s = QStringLiteral("<b>") + s + QStringLiteral("</b>");
            if (t.cursiva)
                s = QStringLiteral("<i>") + s + QStringLiteral("</i>");
            if (t.tachado)
                s = QStringLiteral("<s>") + s + QStringLiteral("</s>");
            if (!t.destino.isEmpty())
                s = QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none\">%3</a>")
                        .arg(t.destino.toHtmlEscaped(), color(t.roto ? c.tenue : t.destino.startsWith(QLatin1String("etiqueta:")) ? c.positivo : c.enlace), s);
            h += s;
        }
        return h;
    }

    // Un párrafo o un título. Las imágenes y las notas incrustadas van aparte.
    void parrafo(Bloque base, int arriba)
    {
        Tramos tramos = std::exchange(m_tramos, {});
        if (std::exchange(m_citaNueva, false) && base.tipo == Bloque::Texto)
            llamada(tramos, arriba);
        arreglar(tramos);
        base.linea = m_desde >= 0 ? m_desde : m_linea;
        base.fin = m_linea;
        m_desde = -1;
        Tramos texto;
        const bool conDibujos = std::any_of(tramos.cbegin(), tramos.cend(), [](const Tramo &t) { return t.clase == Tramo::Imagen || t.clase == Tramo::Incrustada; });
        const auto suelta = [&] {
            while (!texto.isEmpty() && texto.first().clase == Tramo::Salto)
                texto.removeFirst();
            while (!texto.isEmpty() && (texto.last().clase == Tramo::Salto || texto.last().texto.trimmed().isEmpty()))
                texto.removeLast();
            if (texto.isEmpty())
                return;
            const auto borde = [](QString &t, bool final) {
                qsizetype a = 0, b = t.size();
                while (!final && a < b && t[a] == QLatin1Char(' '))
                    ++a;
                while (final && b > a && t[b - 1] == QLatin1Char(' '))
                    --b;
                t = t.mid(a, b - a);
            };
            borde(texto.first().texto, false);
            borde(texto.last().texto, true);
            Bloque b = base;
            if (conDibujos) { // cada trozo, con sus líneas
                b.linea = texto.first().linea;
                b.fin = texto.last().linea;
            }
            b.html = html(texto);
            for (const Tramo &t : std::as_const(texto))
                b.plano += t.clase == Tramo::Salto ? QStringLiteral(" ") : t.texto;
            soltar(b, arriba);
            texto.clear();
        };
        for (const Tramo &t : std::as_const(tramos)) {
            if (t.clase != Tramo::Imagen && t.clase != Tramo::Incrustada) {
                texto += t;
                continue;
            }
            suelta();
            adjunto(t);
        }
        suelta();
    }

    // «> [!tipo]± Título»: la cita pasa a ser una llamada.
    void llamada(Tramos &tramos, int arriba)
    {
        static const RE re(QStringLiteral("^\\[!([^\\]\\s]+)\\]([+-]?)[ \\t]*"));
        if (tramos.isEmpty() || tramos.first().clase != Tramo::Normal || capas.isEmpty())
            return;
        const auto m = re.match(tramos.first().texto);
        if (!m.hasMatch())
            return;
        unsigned rgb = 0x448AFF;
        listas::abreLlamada(QStringLiteral("> [!%1]").arg(m.captured(1)), &rgb);
        Capa &c = capas.last();
        c.ancho = 18;
        c.color = QColor::fromRgb(rgb);
        c.fondo = true;
        Tramos titulo;
        while (!tramos.isEmpty() && tramos.first().clase != Tramo::Salto)
            titulo += tramos.takeFirst();
        if (!tramos.isEmpty())
            tramos.removeFirst();
        titulo.first().texto.remove(0, m.capturedLength());
        arreglar(titulo);
        Bloque b;
        b.tipo = Bloque::Llamada;
        b.linea = b.fin = m_desde >= 0 ? m_desde : m_linea;
        b.html = html(titulo);
        if (b.html.trimmed().isEmpty())
            b.html = nombreDeLlamada(m.captured(1)).toHtmlEscaped();
        b.plano = c.color.name();
        if (!m.captured(2).isEmpty()) {
            b.pliegue = c.id;
            b.cerrada = m.captured(2) == QLatin1String("-");
        }
        soltar(b, arriba);
        if (!tramos.isEmpty())
            m_desde = tramos.first().linea;
    }

    static QString nombreDeLlamada(const QString &tipo)
    {
        static const QHash<QString, QString> n{{QStringLiteral("note"), QStringLiteral("Nota")}, {QStringLiteral("abstract"), QStringLiteral("Resumen")}, {QStringLiteral("info"), QStringLiteral("Información")},
            {QStringLiteral("todo"), QStringLiteral("Por hacer")}, {QStringLiteral("tip"), QStringLiteral("Consejo")}, {QStringLiteral("success"), QStringLiteral("Éxito")}, {QStringLiteral("question"), QStringLiteral("Pregunta")},
            {QStringLiteral("warning"), QStringLiteral("Aviso")}, {QStringLiteral("failure"), QStringLiteral("Fallo")}, {QStringLiteral("danger"), QStringLiteral("Peligro")}, {QStringLiteral("bug"), QStringLiteral("Error de programa")},
            {QStringLiteral("example"), QStringLiteral("Ejemplo")}, {QStringLiteral("quote"), QStringLiteral("Cita")}};
        const QString v = n.value(tipo.toLower());
        return v.isEmpty() ? tipo.left(1).toUpper() + tipo.mid(1) : v;
    }

    void adjunto(const Tramo &t)
    {
        Bloque b;
        b.linea = b.fin = t.linea;
        QString destino = t.destino;
        if (t.clase == Tramo::Imagen) {
            if (destino.startsWith(QLatin1String("http"), Qt::CaseInsensitive)) {
                // No se baja nada de internet sin pedirlo.
                b.html = QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none\">%3</a>").arg(destino.toHtmlEscaped(), color(m_l.colores.enlace), QStringLiteral("Imagen de internet: ") + (t.texto.isEmpty() ? destino : t.texto).toHtmlEscaped());
                soltar(b, hueco());
                return;
            }
            destino = QUrl::fromPercentEncoding(destino.toUtf8());
        }
        const auto falta = [&](const QString &que) {
            b.tipo = Bloque::Falta;
            b.html = que.arg(destino.toHtmlEscaped());
            soltar(b, hueco());
        };
        const QString tipo = tipoDeAdjunto(sinPagina(destino));
        if (t.clase == Tramo::Imagen || !tipo.isEmpty()) {
            const QString archivo = m_l.adjunto(destino, m_ruta);
            if (archivo.isEmpty()) {
                falta(QStringLiteral("No se encuentra «%1»"));
            } else if (tipo == QLatin1String("imagen")) {
                b.tipo = Bloque::Imagen;
                b.html = archivo;
                b.plano = t.texto;
                b.nivel = anchoPedido(t.texto);
                soltar(b, hueco());
            } else {
                b.html = QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:none\">%3</a>").arg((QStringLiteral("nota:") + destino).toHtmlEscaped(), color(m_l.colores.enlace), archivo.section(QLatin1Char('/'), -1).toHtmlEscaped());
                soltar(b, hueco());
            }
            return;
        }
        Leyente::Destino d = m_l.nota(destino, m_ruta);
        if (!d.existe) {
            falta(QStringLiteral("No se encuentra la nota «%1»"));
            return;
        }
        const QString clave = d.ruta + QLatin1Char('#') + d.encabezado;
        const Capa caja{16, m_l.colores.acento, false, nuevoId()};
        capas += caja;
        b.tipo = Bloque::Nota;
        b.plano = QStringLiteral("nota:") + destino;
        b.html = nombreDeNota(d.ruta).toHtmlEscaped() + (d.encabezado.isEmpty() ? QString() : QStringLiteral(" › ") + d.encabezado.toHtmlEscaped());
        soltar(b, hueco());
        if (m_hondo < 3 && !abiertas.contains(clave) && (d.ruta != m_ruta || !d.encabezado.isEmpty())) {
            QString texto = m_l.texto(d.ruta);
            if (!d.encabezado.isEmpty())
                texto = seccion(texto, d.encabezado);
            const auto antes = m_salida.size();
            Partidor p(m_l, d.ruta, m_salida, m_hondo + 1, m_ids);
            p.capas = capas;
            p.lineaFija = lineaFija >= 0 ? lineaFija : t.linea;
            p.abiertas = abiertas + QSet<QString>{clave};
            p.partir(texto);
            if (m_salida.size() == antes)
                m_salida.last().html += QStringLiteral(" <i>(vacía)</i>");
        }
        capas.removeLast();
    }

    static QString seccion(const QString &texto, const QString &encabezado)
    {
        const QStringList l = texto.split(QLatin1Char('\n'));
        const QString clave = claveDeEncabezado(encabezado);
        bool codigo = false;
        int desde = -1, nivel = 0;
        for (int i = 0; i < l.size(); ++i) {
            codigo ^= listas::esValla(l[i]);
            const int n = codigo ? 0 : listas::nivelTitulo(l[i]);
            if (!n)
                continue;
            if (desde >= 0 && n <= nivel)
                return l.mid(desde, i - desde).join(QLatin1Char('\n'));
            if (desde < 0 && claveDeEncabezado(l[i].mid(n)) == clave) {
                desde = i;
                nivel = n;
            }
        }
        return desde < 0 ? QString() : l.mid(desde).join(QLatin1Char('\n'));
    }

    const Leyente &m_l;
    QString m_ruta;
    QList<Bloque> &m_salida;
    int m_hondo;
    int *m_ids;

    QByteArray m_datos;
    QList<qsizetype> m_saltos;
    int m_primera = 0, m_linea = 0, m_desde = -1, m_suelo = 0, m_tope = 0;
    mutable int m_raya = -1;
    QList<Nivel> m_listas;
    Tramos m_tramos;
    QString m_marca;
    int m_casilla = -1, m_lineaCasilla = 0;
    bool m_citaNueva = false;
    int m_nivel = 0, m_negrita = 0, m_cursiva = 0, m_tachado = 0;
    bool m_codigoEnLinea = false, m_enCodigo = false, m_valla = false, m_enImagen = false, m_incrustando = false, m_roto = false;
    QString m_destino, m_alias, m_imagen, m_opciones, m_codigo, m_lenguaje;
    int m_maximo = -1;
    std::shared_ptr<Tabla> m_tabla;
    QStringList m_celdas, m_planas;
};

} // namespace

bool Bloque::igual(const Bloque &o) const
{
    return tipo == o.tipo && html == o.html && plano == o.plano && nivel == o.nivel && arriba == o.arriba && marca == o.marca && casilla == o.casilla && deOtra == o.deOtra && pliegue == o.pliegue
        && cerrada == o.cerrada && celdas == o.celdas && capas.size() == o.capas.size()
        && std::equal(capas.begin(), capas.end(), o.capas.begin(), [](const Capa &a, const Capa &b) { return a.ancho == b.ancho && a.color == b.color && a.fondo == b.fondo; });
}

QList<Bloque> partirEnBloques(const QString &texto, const QString &ruta, const Leyente &l)
{
    QList<Bloque> r;
    int ids = 0;
    Partidor p(l, ruta, r, 0, &ids);
    p.partir(texto);
    return r;
}

void repartir(Tabla &t, double ancho)
{
    constexpr double Aire = 21; // los márgenes de la celda y la raya
    const auto n = t.justos.size();
    double total = 0;
    t.anchos.clear();
    for (double j : std::as_const(t.justos)) {
        t.anchos += j + Aire;
        total += j + Aire;
    }
    if (total <= ancho || !n)
        return;
    // Se estrechan las más anchas, sin partir palabras. Si aun así no cabe, se desplaza de lado.
    double bajo = 0, alto = ancho;
    const auto suma = [&](double tope) {
        double s = 0;
        for (int i = 0; i < n; ++i)
            s += qMin(t.justos[i], qMax(tope, t.minimos[i])) + Aire;
        return s;
    };
    for (int k = 0; k < 30; ++k) {
        const double medio = (bajo + alto) / 2;
        (suma(medio) > ancho ? alto : bajo) = medio;
    }
    if (suma(bajo) > ancho)
        bajo = 180; // no hay manera: columnas cómodas y a desplazar
    for (int i = 0; i < n; ++i)
        t.anchos[i] = qMin(t.justos[i], qMax(bajo, t.minimos[i])) + Aire;
}

QString colorear(const QString &codigo, const QString &lenguaje, const Colores &c)
{
    // Sencillo y para casi todos: comentarios, textos, números y palabras del lenguaje.
    static const QHash<QString, QString> almohadilla{{QStringLiteral("py"), {}}, {QStringLiteral("python"), {}}, {QStringLiteral("sh"), {}}, {QStringLiteral("bash"), {}}, {QStringLiteral("yaml"), {}}, {QStringLiteral("yml"), {}},
                                                     {QStringLiteral("toml"), {}}, {QStringLiteral("ruby"), {}}, {QStringLiteral("r"), {}}, {QStringLiteral("cmake"), {}}, {QStringLiteral("ini"), {}}};
    static const QSet<QString> claves = [] {
        const QStringList l = QStringLiteral("and as assert async await auto bool break case catch char class const constexpr continue def default del delete do double elif else end enum esac except export extends extern false False "
                                              "fi final finally float fn for foreach from func function global goto if impl implements import in include inline int interface is lambda let local long loop match mod module mut namespace new nil None nonlocal not "
                                              "null nullptr of operator or override package pass private protected pub public raise ref return self short signed sizeof static string struct super switch template then this throw trait true True try type typedef "
                                              "typename typeof undefined union unsigned use using var virtual void volatile where while with yield select from insert update delete into values join on group by order limit create table").split(QLatin1Char(' '));
        return QSet<QString>(l.begin(), l.end());
    }();
    const QString l = lenguaje.toLower();
    const bool nada = l.isEmpty() || l == QLatin1String("text") || l == QLatin1String("txt") || l == QLatin1String("md") || l == QLatin1String("markdown");
    QString r;
    const auto poner = [&](const QString &s, const QColor &q) {
        const QString e = s.toHtmlEscaped();
        r += q.isValid() ? QStringLiteral("<span style=\"color:") + q.name() + QStringLiteral("\">") + e + QStringLiteral("</span>") : e;
    };
    if (nada) {
        poner(codigo, {});
        return r;
    }
    const bool conAlmohadilla = almohadilla.contains(l), marcas = l == QLatin1String("html") || l == QLatin1String("xml") || l == QLatin1String("svg"), sql = l == QLatin1String("sql");
    const auto n = codigo.size();
    for (qsizetype i = 0; i < n;) {
        const QChar x = codigo[i];
        const auto sigue = [&](const char *s) { return QStringView(codigo).mid(i).startsWith(QLatin1String(s)); };
        qsizetype j = i;
        if ((conAlmohadilla && x == QLatin1Char('#')) || (!conAlmohadilla && !marcas && sigue("//")) || (sql && sigue("--"))) {
            j = codigo.indexOf(QLatin1Char('\n'), i);
            j = j < 0 ? n : j;
            poner(codigo.mid(i, j - i), c.tenue);
        } else if (sigue("/*") || sigue("<!--")) {
            const QLatin1String fin(x == QLatin1Char('/') ? "*/" : "-->");
            j = codigo.indexOf(fin, i + 2);
            j = j < 0 ? n : j + fin.size();
            poner(codigo.mid(i, j - i), c.tenue);
        } else if (x == QLatin1Char('"') || x == QLatin1Char('\'') || x == QLatin1Char('`')) {
            for (j = i + 1; j < n && codigo[j] != x && codigo[j] != QLatin1Char('\n'); ++j)
                if (codigo[j] == QLatin1Char('\\'))
                    ++j;
            j = qMin(n, j + 1);
            poner(codigo.mid(i, j - i), c.positivo);
        } else if (marcas && x == QLatin1Char('<')) {
            for (j = i + 1; j < n && (codigo[j].isLetterOrNumber() || codigo[j] == QLatin1Char('/') || codigo[j] == QLatin1Char('-') || codigo[j] == QLatin1Char('!')); ++j) { }
            poner(codigo.mid(i, j - i), c.acento);
        } else if (x.isDigit()) {
            while (j < n && (codigo[j].isLetterOrNumber() || codigo[j] == QLatin1Char('.')))
                ++j;
            poner(codigo.mid(i, j - i), c.neutro);
        } else if (x.isLetter() || x == QLatin1Char('_')) {
            while (j < n && (codigo[j].isLetterOrNumber() || codigo[j] == QLatin1Char('_')))
                ++j;
            const QString p = codigo.mid(i, j - i);
            poner(p, !marcas && (claves.contains(p) || (sql && claves.contains(p.toLower()))) ? c.acento : QColor());
        } else {
            while (j < n && !codigo[j].isLetterOrNumber() && !QStringLiteral("_#/<\"'`-").contains(codigo[j]))
                ++j;
            j = qMax(j, i + 1);
            poner(codigo.mid(i, j - i), {});
        }
        i = j;
    }
    return r;
}
