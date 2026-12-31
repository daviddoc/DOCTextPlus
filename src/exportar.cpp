#include "exportar.h"
#include "boveda.h"
#include "texto.h"

#include <QDir>
#include <QFile>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QThread>

#include <algorithm>

namespace exportar {

using RE = QRegularExpression;

Colores enClaro()
{
    return {QColor(0x23, 0x26, 0x29), QColor(0x6a, 0x73, 0x7d), QColor(0x1d, 0x78, 0xb5), QColor(0x1a, 0x66, 0xa8), QColor(0x1b, 0x7a, 0x48),
            QColor(0xa8, 0x5a, 0x00), QColor(0xc6, 0x2f, 0x3b), QColor(0xf1, 0xf3, 0xf5), QColor(0xff, 0xec, 0x8c)};
}

QList<Bloque> trozos(const QString &texto, const QString &ruta, Leyente l, const Opciones &o)
{
    l.colores = enClaro();
    QFont f(o.familia.isEmpty() ? QGuiApplication::font().family() : o.familia);
    f.setPixelSize(15);
    f.setHintingPreference(QFont::PreferNoHinting);
    const QFontMetricsF medida(f);
    l.medir = [&](const QString &s) { return medida.horizontalAdvance(s); };
    QList<Bloque> r = partirEnBloques(texto, ruta, l);
    if (!o.propiedades)
        r.removeIf([](const Bloque &b) { return b.tipo == Bloque::Propiedad; });
    return r;
}

// ---------- HTML ----------

namespace {

const char Estilo[] = R"(body { font: 16px/1.6 system-ui, 'Segoe UI', 'Noto Sans', Roboto, sans-serif; color: #232629; background: #fff; max-width: 48rem; margin: 2.5rem auto; padding: 0 1.2rem; overflow-wrap: break-word; }
h1, h2, h3, h4, h5, h6 { line-height: 1.25; margin: 1.5em 0 .5em; } h1 { font-size: 1.8em; } h2 { font-size: 1.45em; } h3 { font-size: 1.2em; } h4, h5, h6 { font-size: 1.05em; }
a { color: #1a66a8; } img { max-width: 100%; height: auto; } hr { border: 0; border-top: 1px solid #ccc; margin: 1.5em 0; }
p { margin: .7em 0; } ul, ol { margin: .7em 0; padding-left: 1.7em; } li > p { margin: .25em 0; } li > ul, li > ol { margin: .2em 0; }
li.tarea { list-style: none; } li.tarea > input { float: left; margin: .35em 0 0 -1.4em; } li.hecha > p { color: #6a737d; }
code, pre { font-family: 'DejaVu Sans Mono', Consolas, monospace; } pre { background: #f1f3f5; border-radius: 6px; padding: .8em 1em; white-space: pre-wrap; font-size: .87em; }
blockquote, .incrustada, .propiedades { margin: 1em 0; padding: .05em 1em; border-left: 3px solid #b8bec4; } .incrustada { border-color: #1d78b5; } .cabecera { font-size: .87em; font-weight: bold; color: #6a737d; }
.llamada { margin: 1em 0; padding: .1em 1em .3em; border-left: 4px solid var(--c); background: color-mix(in srgb, var(--c) 10%, #fff); border-radius: 0 6px 6px 0; } .llamada > .titulo { font-weight: bold; color: var(--c); }
.tabla { overflow-x: auto; margin: 1em 0; } table { border-collapse: collapse; font-size: .94em; } th, td { border: 1px solid #c8ccd0; padding: .35em .6em; text-align: left; vertical-align: top; } th { background: #f1f3f5; } tr:nth-child(even) td { background: #f8f9fa; }
.falta { color: #6a737d; font-style: italic; } .cuenta { float: right; font-size: .8em; color: #6a737d; }
@media print { body { margin: 0; max-width: none; } pre, img, tr, .llamada { break-inside: avoid; } h1, h2, h3 { break-after: avoid; } .tabla { overflow: visible; } }
@page { margin: 18mm; })";

QString ancla(const QString &titulo)
{
    return claveDeEncabezado(titulo).simplified().replace(QLatin1Char(' '), QLatin1Char('-'));
}

// Fuera del programa, los enlaces a otras notas y las etiquetas no llevan a ninguna parte: se queda el texto.
QString sinPropios(const QString &html, bool anclas)
{
    static const RE re(QStringLiteral("<a href=\"([^\"]*)\"([^>]*)>(.*?)</a>"), RE::DotMatchesEverythingOption);
    static const RE malo(QStringLiteral("^\\s*(?:nota|etiqueta|archivo|javascript|vbscript|data):"), RE::CaseInsensitiveOption);
    QString r;
    qsizetype p = 0;
    for (auto it = re.globalMatch(html); it.hasNext();) {
        const auto m = it.next();
        r += QStringView(html).mid(p, m.capturedStart() - p);
        p = m.capturedEnd();
        const QString a = m.captured(1);
        if (!malo.match(a).hasMatch())
            r += m.captured();
        else if (anclas && a.startsWith(QLatin1String("nota:#")))
            r += QStringLiteral("<a href=\"#") + ancla(a.section(QLatin1Char('#'), -1).replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&amp;"), QLatin1String("&"))).toHtmlEscaped() + QStringLiteral("\"") + m.captured(2) + QLatin1Char('>') + m.captured(3) + QStringLiteral("</a>");
        else
            r += QStringLiteral("<span") + m.captured(2) + QLatin1Char('>') + m.captured(3) + QStringLiteral("</span>");
    }
    r += QStringView(html).mid(p);
    return r;
}

bool cancelado(const Opciones &o) { return o.cancelar && *o.cancelar; }

// De los trozos, cada uno con lo que lleva alrededor, a listas y citas unas dentro de otras.
class Html
{
public:
    Html(QIODevice &s, const Opciones &o) : m_s(s), m_o(o) {}

    void entero(const QList<Bloque> &b)
    {
        poner(QStringLiteral("<!DOCTYPE html>\n<html lang=\"es\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>") + m_o.titulo.toHtmlEscaped() + QStringLiteral("</title>\n"));
        if (!m_o.autor.isEmpty())
            poner(QStringLiteral("<meta name=\"author\" content=\"") + m_o.autor.toHtmlEscaped() + QStringLiteral("\">\n"));
        poner(QStringLiteral("<style>\n") + QLatin1String(Estilo) + QStringLiteral("\n</style>\n</head>\n<body>\n"));
        if (m_o.conTitulo && (b.isEmpty() || b.first().tipo != Bloque::Titulo || b.first().nivel != 1))
            poner(QStringLiteral("<h1>") + m_o.titulo.toHtmlEscaped() + QStringLiteral("</h1>\n"));
        for (const Bloque &x : b) {
            if (cancelado(m_o))
                return;
            capas(x);
            trozo(x);
        }
        cerrarHasta(0);
        poner(QStringLiteral("</body>\n</html>\n"));
    }

private:
    struct Abierta {
        bool lista, numerada;
        int id;
        int numero;
        bool cita;
    };
    void poner(const QString &s) { m_s.write(s.toUtf8()); }
    void cerrarHasta(qsizetype n)
    {
        while (m_abiertas.size() > n) {
            const Abierta a = m_abiertas.takeLast();
            poner(a.cita ? QStringLiteral("</blockquote>\n") : !a.lista ? QStringLiteral("</div>\n") : a.numerada ? QStringLiteral("</li>\n</ol>\n") : QStringLiteral("</li>\n</ul>\n"));
        }
    }
    void capas(const Bloque &b)
    {
        const bool punto = !b.marca.isEmpty() || b.casilla >= 0;
        qsizetype suyo = -1; // la lista de la que es el punto
        for (qsizetype i = b.capas.size() - 1; punto && suyo < 0 && i >= 0; --i)
            if (!b.capas[i].id)
                suyo = i;
        qsizetype n = 0;
        while (n < m_abiertas.size() && n < b.capas.size() && n != suyo && m_abiertas[n].id == b.capas[n].id && (b.capas[n].id || m_abiertas[n].numerada == (b.capas[n].ancho == 30)))
            ++n;
        const int numero = b.marca.isEmpty() ? 0 : b.marca.left(b.marca.size() - 1).toInt();
        const QString li = b.casilla < 0 ? QStringLiteral("<li>") : QStringLiteral("<li class=\"tarea%1\"><input type=\"checkbox\" disabled%2>").arg(b.casilla ? QStringLiteral(" hecha") : QString(), b.casilla ? QStringLiteral(" checked") : QString());
        if (n == suyo && n < m_abiertas.size() && m_abiertas[n].lista && m_abiertas[n].numerada == (b.capas[n].ancho == 30) && (!m_abiertas[n].numerada || numero == m_abiertas[n].numero + 1)) {
            cerrarHasta(n + 1);
            poner(QStringLiteral("</li>\n") + li);
            m_abiertas[n].numero = numero;
            ++n;
        } else {
            cerrarHasta(n);
        }
        for (; n < b.capas.size(); ++n) {
            const Capa &c = b.capas[n];
            const bool numerada = !c.id && c.ancho == 30;
            if (c.id)
                poner(c.fondo ? QStringLiteral("<div class=\"llamada\" style=\"--c:%1\">\n").arg(c.color.name())
                              : b.tipo == Bloque::Nota ? QStringLiteral("<div class=\"incrustada\">\n") : b.tipo == Bloque::Propiedad ? QStringLiteral("<div class=\"propiedades\">\n") : QStringLiteral("<blockquote>\n"));
            else
                poner((numerada ? numero > 1 && n == suyo ? QStringLiteral("<ol start=\"%1\">\n").arg(numero) : QStringLiteral("<ol>\n") : QStringLiteral("<ul>\n")) + (n == suyo ? li : QStringLiteral("<li>")));
            m_abiertas += Abierta{!c.id, numerada, c.id, n == suyo ? numero : 0, c.id && !c.fondo && b.tipo != Bloque::Nota && b.tipo != Bloque::Propiedad};
        }
    }
    void trozo(const Bloque &b)
    {
        const QString h = sinPropios(b.html, true);
        switch (b.tipo) {
        case Bloque::Texto:
        case Bloque::Propiedad:
            poner(QStringLiteral("<p>") + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Titulo: {
            QString id = ancla(b.plano);
            if (const int n = m_ids[id]++; n > 0)
                id += QStringLiteral("-%1").arg(n + 1);
            poner(QStringLiteral("<h%1 id=\"%2\">%3</h%1>\n").arg(QString::number(b.nivel), id.toHtmlEscaped(), h));
            break;
        }
        case Bloque::Codigo:
            if (b.nivel & 1)
                poner((b.cuenta.isEmpty() ? QString() : QStringLiteral("<div class=\"cuenta\">%1</div>").arg(b.cuenta)) + QStringLiteral("<pre><code>"));
            poner(h + (b.nivel & 2 ? QStringLiteral("</code></pre>\n") : QStringLiteral("\n")));
            break;
        case Bloque::Fila: {
            if (b.nivel == 0)
                poner(QStringLiteral("<div class=\"tabla\"><table>\n<thead>\n"));
            QString f = QStringLiteral("<tr>");
            const QString t = b.nivel ? QStringLiteral("td") : QStringLiteral("th");
            for (int i = 0; i < b.tabla->lados.size(); ++i) {
                const QString &l = b.tabla->lados[i];
                f += QLatin1Char('<') + t + (l == QLatin1String("left") ? QString() : QStringLiteral(" style=\"text-align:%1\"").arg(l)) + QLatin1Char('>') + sinPropios(b.celdas.value(i), true) + QStringLiteral("</") + t + QLatin1Char('>');
            }
            poner(f + QStringLiteral("</tr>\n") + (b.nivel ? QString() : QStringLiteral("</thead>\n<tbody>\n")));
            if (b.nivel == b.tabla->filas - 1)
                poner(QStringLiteral("</tbody>\n</table></div>\n"));
            break;
        }
        case Bloque::Raya:
            poner(QStringLiteral("<hr>\n"));
            break;
        case Bloque::Imagen: {
            QFile f(b.html);
            const QString nombre = b.html.section(QLatin1Char('/'), -1);
            if (!f.open(QIODevice::ReadOnly)) {
                poner(QStringLiteral("<p class=\"falta\">No se puede leer «%1»</p>\n").arg(nombre.toHtmlEscaped()));
                break;
            }
            poner(QStringLiteral("<p><img alt=\"%1\"%2 src=\"data:%3;base64,").arg(nombre.toHtmlEscaped(), b.nivel > 0 ? QStringLiteral(" width=\"%1\"").arg(b.nivel) : QString(), QMimeDatabase().mimeTypeForFile(b.html, QMimeDatabase::MatchExtension).name()));
            while (!f.atEnd()) // de tres en tres: así los trozos encajan
                m_s.write(f.read(3 * 64 * 1024).toBase64());
            poner(QStringLiteral("\"></p>\n"));
            break;
        }
        case Bloque::Falta:
            poner(QStringLiteral("<p class=\"falta\">") + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Llamada:
            poner(QStringLiteral("<p class=\"titulo\">") + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Nota:
            poner(QStringLiteral("<p class=\"cabecera\">") + h + QStringLiteral("</p>\n"));
            break;
        }
    }

    QIODevice &m_s;
    const Opciones &m_o;
    QList<Abierta> m_abiertas;
    QHash<QString, int> m_ids;
};

} // namespace

QString sinEnlacesPropios(const QString &html) { return sinPropios(html, false); } // para el PDF

QString aHtml(const QList<Bloque> &b, const Opciones &o, const QString &archivo)
{
    QSaveFile f(archivo);
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly))
        return f.errorString();
    Html(f, o).entero(b);
    if (cancelado(o)) {
        f.cancelWriting();
        return QStringLiteral("Cancelado.");
    }
    return f.commit() ? QString() : f.errorString();
}

} // namespace exportar

// ---------- Para la interfaz ----------

Exportador::Exportador(Boveda *boveda, QObject *padre) : QObject(padre), m_boveda(boveda) {}

Exportador::~Exportador()
{
    if (m_hilo) {
        *m_cancelar = true;
        m_hilo->wait();
        delete m_hilo;
    }
}

QString Exportador::nombre(const QString &titulo, const QString &formato) const
{
    static const QRegularExpression malos(QStringLiteral("[\\x00-\\x1f/\\\\:*?\"<>|]+"));
    QString n = titulo;
    n = n.replace(malos, QStringLiteral(" ")).simplified().left(120).trimmed();
    while (n.endsWith(QLatin1Char('.')))
        n.chop(1);
    return (n.isEmpty() ? QStringLiteral("Nota") : n) + QLatin1Char('.') + formato;
}

QString Exportador::provisional(const QString &nombre) const
{
    QDir d(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/compartir"));
    d.removeRecursively(); // lo de otras veces
    d.mkpath(QStringLiteral("."));
    return d.filePath(nombre);
}

void Exportador::exportar(const QVariantMap &d, const QString &destino)
{
    if (m_hilo || !m_boveda)
        return;
    exportar::Opciones o;
    o.titulo = d.value(QStringLiteral("titulo")).toString();
    o.autor = d.value(QStringLiteral("autor")).toString().trimmed();
    o.conTitulo = d.value(QStringLiteral("conTitulo"), true).toBool();
    o.propiedades = d.value(QStringLiteral("propiedades")).toBool();
    o.numeros = d.value(QStringLiteral("numeros"), true).toBool();
    o.tumbada = d.value(QStringLiteral("tumbada")).toBool();
    o.margen = qBound(5.0, d.value(QStringLiteral("margen"), 18).toDouble(), 40.0);
    o.letra = qBound(7.0, d.value(QStringLiteral("letra"), 11).toDouble(), 20.0);
    o.familia = QGuiApplication::font().family();
    o.cancelar = m_cancelar = std::make_shared<std::atomic_bool>(false);
    const bool html = d.value(QStringLiteral("formato")).toString() == QLatin1String("html");
    const QList<Bloque> b = exportar::trozos(d.value(QStringLiteral("texto")).toString(), d.value(QStringLiteral("ruta")).toString(), m_boveda->leyente(), o);
    const auto error = std::make_shared<QString>();
    m_hilo = QThread::create([b, o, destino, html, error] { *error = html ? exportar::aHtml(b, o, destino) : exportar::aPdf(b, o, destino); });
    connect(m_hilo, &QThread::finished, this, [this, destino, error] {
        m_hilo->deleteLater();
        m_hilo = nullptr;
        emit cambio();
        emit hecho(destino, *error);
    });
    m_hilo->start(QThread::LowPriority);
    emit cambio();
}
