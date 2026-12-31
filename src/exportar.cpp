#include "exportar_html.h"
#include "boveda.h"
#include "texto.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeDatabase>
#include <QPainter>
#include <QSvgRenderer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QThread>

#include <algorithm>
#include <cctype>
#include <cstring>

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

QString ancla(const QString &titulo)
{
    return claveDeEncabezado(titulo).simplified().replace(QLatin1Char(' '), QLatin1Char('-'));
}

// Los caracteres que una dirección no puede llevar tal cual. Word, si los ve, da el archivo por dañado.
static QString direccion(const QString &html)
{
    QString a = html, r;
    a.replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&lt;"), QLatin1String("<")).replace(QLatin1String("&gt;"), QLatin1String(">")).replace(QLatin1String("&amp;"), QLatin1String("&"));
    const auto hexa = [&](qsizetype i) { return i < a.size() && a[i].unicode() < 128 && std::isxdigit(a[i].unicode()); };
    for (qsizetype i = 0; i < a.size(); ++i) {
        const ushort c = a[i].unicode();
        if (c <= 0x20 || c == 0x7F || (c < 128 && std::strchr("\"<>\\^`{|}[]", c)) || (c == '%' && !(hexa(i + 1) && hexa(i + 2))) || (c == '#' && a.indexOf(QLatin1Char('#')) < i))
            r += QStringLiteral("%%1").arg(c, 2, 16, QLatin1Char('0')).toUpper();
        else
            r += a[i];
    }
    return r.toHtmlEscaped();
}

QString sinPropios(const QString &html, const Lleva &lleva)
{
    static const RE re(QStringLiteral("<a href=\"([^\"]*)\"([^>]*)>(.*?)</a>"), RE::DotMatchesEverythingOption);
    static const RE malo(QStringLiteral("^\\s*(?:nota|etiqueta|archivo|javascript|vbscript|data):"), RE::CaseInsensitiveOption);
    QString r;
    qsizetype p = 0;
    for (auto it = re.globalMatch(html); it.hasNext();) {
        const auto m = it.next();
        r += QStringView(html).mid(p, m.capturedStart() - p);
        p = m.capturedEnd();
        QString a = m.captured(1);
        if (!malo.match(a).hasMatch()) {
            r += QStringLiteral("<a href=\"") + direccion(a) + QStringLiteral("\"") + m.captured(2) + QLatin1Char('>') + m.captured(3) + QStringLiteral("</a>");
            continue;
        }
        a = lleva && a.startsWith(QLatin1String("nota:")) ? lleva(a.mid(5).replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&lt;"), QLatin1String("<")).replace(QLatin1String("&gt;"), QLatin1String(">")).replace(QLatin1String("&amp;"), QLatin1String("&"))) : QString();
        r += a.isEmpty() ? QStringLiteral("<span") + m.captured(2) + QLatin1Char('>') + m.captured(3) + QStringLiteral("</span>")
                         : QStringLiteral("<a href=\"") + a.toHtmlEscaped() + QStringLiteral("\"") + m.captured(2) + QLatin1Char('>') + m.captured(3) + QStringLiteral("</a>");
    }
    r += QStringView(html).mid(p);
    return r;
}
QString sinPropios(const QString &html, bool anclas)
{
    if (!anclas)
        return sinPropios(html, Lleva());
    return sinPropios(html, Lleva([](const QString &d) { return d.startsWith(QLatin1Char('#')) ? QLatin1Char('#') + ancla(d.section(QLatin1Char('#'), -1)) : QString(); }));
}

// ---------- Imágenes ----------

static bool esSvg(const QString &archivo) { return archivo.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive); }

QSizeF medidaDe(const QString &archivo)
{
    if (esSvg(archivo)) {
        QSvgRenderer r(archivo);
        return r.isValid() ? QSizeF(r.defaultSize()) : QSizeF();
    }
    QImageReader r(archivo);
    r.setAutoTransform(true);
    QSizeF s = r.size();
    if (r.transformation() & QImageIOHandler::TransformationRotate90)
        s.transpose();
    return s;
}

QByteArray prepararFoto(const QString &archivo, double px, bool conSvg, QString *extension)
{
    const auto entera = [&]() -> QByteArray {
        QFile f(archivo);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const bool svg = esSvg(archivo);
    if (svg && conSvg) {
        *extension = QStringLiteral("svg");
        return entera();
    }
    const QSizeF s = medidaDe(archivo);
    if (s.isEmpty())
        return {};
    QImageReader lee(archivo);
    lee.setAutoTransform(true);
    QString ext = svg ? QString() : QString::fromLatin1(lee.format()).toLower();
    if (ext == QLatin1String("jpeg"))
        ext = QStringLiteral("jpg");
    if (ext == QLatin1String("gif") || ((ext == QLatin1String("jpg") || ext == QLatin1String("png")) && s.width() <= px * 1.5 && lee.transformation() == QImageIOHandler::TransformationNone)) {
        *extension = ext;
        return entera();
    }
    QImage i;
    if (svg) {
        i = QImage(QSizeF(px, px * s.height() / s.width()).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        i.fill(Qt::transparent);
        QSvgRenderer r(archivo);
        QPainter q(&i);
        r.render(&q);
    } else {
        if (s.width() > px * 1.2)
            lee.setScaledSize((QSizeF(lee.size()) * (px / s.width())).toSize().expandedTo({1, 1}));
        i = lee.read();
    }
    const bool jpg = ext == QLatin1String("jpg");
    *extension = jpg ? ext : QStringLiteral("png");
    QByteArray d;
    QBuffer b(&d);
    b.open(QIODevice::WriteOnly);
    return !i.isNull() && i.save(&b, jpg ? "JPG" : "PNG", jpg ? 90 : -1) ? d : QByteArray();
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
.llamada { margin: 1em 0; padding: .1em 1em .3em; border-left: 4px solid #1d78b5; border-radius: 0 6px 6px 0; } .llamada > .titulo { font-weight: bold; }
.tabla { overflow-x: auto; margin: 1em 0; } table { border-collapse: collapse; font-size: .94em; } th, td { border: 1px solid #c8ccd0; padding: .35em .6em; text-align: left; vertical-align: top; } th { background: #f1f3f5; } tr:nth-child(even) td { background: #f8f9fa; }
.falta { color: #6a737d; font-style: italic; } .cuenta { float: right; font-size: .8em; color: #6a737d; }
@media print { body { margin: 0; max-width: none; } pre, img, tr, .llamada { break-inside: avoid; } h1, h2, h3 { break-after: avoid; } .tabla { overflow: visible; } }
@page { margin: 18mm; })";

} // namespace

// Una página suelta, con todo dentro.
static void pagina(QIODevice &s, const QList<Bloque> &b, const Opciones &o)
{
    const auto poner = [&](const QString &x) { s.write(x.toUtf8()); };
    poner(QStringLiteral("<!DOCTYPE html>\n<html lang=\"es\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>") + o.titulo.toHtmlEscaped() + QStringLiteral("</title>\n"));
    if (!o.autor.isEmpty())
        poner(QStringLiteral("<meta name=\"author\" content=\"") + o.autor.toHtmlEscaped() + QStringLiteral("\">\n"));
    poner(QStringLiteral("<style>\n") + QLatin1String(Estilo) + QStringLiteral("\n</style>\n</head>\n<body>\n"));
    if (Html::ponerTitulo(b, o))
        poner(QStringLiteral("<h1>") + o.titulo.toHtmlEscaped() + QStringLiteral("</h1>\n"));
    Html(s, o).cuerpo(b, 0, b.size());
    poner(QStringLiteral("</body>\n</html>\n"));
}

QString aHtml(const QList<Bloque> &b, const Opciones &o, const QString &archivo)
{
    QSaveFile f(archivo);
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly))
        return f.errorString();
    pagina(f, b, o);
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
    o.idioma = d.value(QStringLiteral("idioma")).toString().trimmed();
    static const QRegularExpression idioma(QStringLiteral("^[A-Za-z]{2,3}(-[A-Za-z0-9]{2,8})*$"));
    if (!idioma.match(o.idioma).hasMatch())
        o.idioma = QStringLiteral("es");
    const QString formato = d.value(QStringLiteral("formato")).toString(), ruta = d.value(QStringLiteral("ruta")).toString(), texto = d.value(QStringLiteral("texto")).toString();
    const auto error = std::make_shared<QString>();
    if (formato == QLatin1String("epub")) {
        QList<exportar::Capitulo> notas;
        const bool carpeta = d.value(QStringLiteral("carpeta")).toBool();
        if (carpeta)
            for (const QString &r : m_boveda->notasDentro(ruta)) {
                QStringList donde = (ruta.isEmpty() ? r : r.mid(ruta.size() + 1)).split(QLatin1Char('/'));
                const QString nombre = donde.takeLast();
                notas += exportar::Capitulo{r, nombre.left(nombre.lastIndexOf(QLatin1Char('.'))), donde, {}, false, m_boveda->esEjemplo() ? QString() : m_boveda->ruta() + QLatin1Char('/') + r};
            }
        else
            notas += exportar::Capitulo{ruta, o.titulo, {}, texto, true, {}};
        if (notas.isEmpty()) {
            emit hecho(destino, tr("Esa carpeta no tiene notas."));
            return;
        }
        o.clave = m_boveda->ruta() + QLatin1Char('|') + ruta;
        m_hilo = QThread::create([notas, l = m_boveda->leyenteAparte(), o, destino, error] { *error = exportar::aEpub(notas, l, o, destino); });
    } else {
        const auto sacar = formato == QLatin1String("html") ? &exportar::aHtml : formato == QLatin1String("docx") ? &exportar::aWord : &exportar::aPdf;
        const QList<Bloque> b = exportar::trozos(texto, ruta, m_boveda->leyente(), o);
        m_hilo = QThread::create([b, o, destino, sacar, error] { *error = sacar(b, o, destino); });
    }
    connect(m_hilo, &QThread::finished, this, [this, destino, error] {
        m_hilo->deleteLater();
        m_hilo = nullptr;
        emit cambio();
        emit hecho(destino, *error);
    });
    m_hilo->start(QThread::LowPriority);
    emit cambio();
}
