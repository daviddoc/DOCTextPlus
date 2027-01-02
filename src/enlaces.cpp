#include "enlaces.h"
#include "indice.h"
#include "texto.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace {

QString sinExt(const QString &ruta)
{
    return ruta.left(ruta.lastIndexOf(QLatin1Char('/')) + 1) + nombreDeNota(ruta);
}

QString unir(const QString &carpeta, const QString &ruta)
{
    return QDir::cleanPath(carpeta.isEmpty() ? ruta : carpeta + QLatin1Char('/') + ruta);
}

// («A/B», «A/C/x.md») → «../C/x.md»
QString relativa(const QString &carpeta, const QString &hasta)
{
    const QStringList a = carpeta.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const QStringList b = hasta.split(QLatin1Char('/'));
    qsizetype i = 0;
    while (i < a.size() && i < b.size() - 1 && a[i] == b[i])
        ++i;
    QStringList r;
    for (qsizetype k = i; k < a.size(); ++k)
        r += QStringLiteral("..");
    return (r + b.mid(i)).join(QLatin1Char('/'));
}

QString paraMd(QString ruta)
{
    return ruta.replace(QLatin1Char('%'), QLatin1String("%25")).replace(QLatin1Char('#'), QLatin1String("%23")).replace(QLatin1Char(' '), QLatin1String("%20"));
}

} // namespace

Mudanza::Mudanza(const QStringList &rutas, const QString &desde, const QString &hasta, const QString &raizBoveda)
    : antes(rutas)
    , nombresAntes(rutas)
    , raiz(raizBoveda)
{
    if (!rutas.contains(desde)) {
        carpetaAntes = desde;
        carpetaDespues = hasta;
    }
    for (const QString &r : rutas)
        despues += r == desde ? hasta : nueva(r);
    nombresDespues = Nombres(despues);
}

Mudanza Mudanza::deArchivo(const QStringList &rutas, const QString &desde, const QString &hasta, const QString &raizBoveda, bool porNombre, bool nombreLibre)
{
    Mudanza m(rutas, QString(), QString(), raizBoveda);
    m.archivoAntes = desde;
    m.archivoDespues = hasta;
    m.porNombre = porNombre;
    m.nombreLibre = nombreLibre;
    return m;
}

bool Mudanza::esElArchivo(const QString &destino, const QString &carpeta) const
{
    if (archivoAntes.isEmpty())
        return false;
    // En el mismo orden en que se busca: junto a la nota, desde la raíz y, si no, por el nombre.
    for (const QString &r : {unir(carpeta, destino), destino}) {
        if (r == archivoAntes)
            return true;
        if (r != archivoDespues && QFileInfo(raiz + QLatin1Char('/') + r).isFile())
            return false; // es otro
    }
    const auto ultimo = [](const QString &r) { return sinTildes(r.mid(r.lastIndexOf(QLatin1Char('/')) + 1)); };
    return porNombre && ultimo(destino) == ultimo(archivoAntes);
}

QString Mudanza::nueva(const QString &ruta) const
{
    if (!archivoAntes.isEmpty() && ruta == archivoAntes)
        return archivoDespues;
    return !carpetaAntes.isEmpty() && ruta.startsWith(carpetaAntes + QLatin1Char('/')) ? carpetaDespues + ruta.mid(carpetaAntes.size()) : ruta;
}

bool Mudanza::existe(const QString &ruta) const
{
    return !ruta.isEmpty() && !ruta.startsWith(QLatin1String(".."))
        && (QFileInfo(raiz + QLatin1Char('/') + ruta).isFile() || QFileInfo(raiz + QLatin1Char('/') + nueva(ruta)).isFile());
}

QList<Cambio> cambiosDeEnlaces(const QString &texto, int nota, const Mudanza &m)
{
    static const QRegularExpression wiki(QStringLiteral(R"(!?\[\[([^\]\n]+?)\]\])"));
    static const QRegularExpression md(QStringLiteral(R"(!?\[(?:\\.|[^\]\\\n])*\]\((?:<([^<>#\n]+)(?:#[^<>\n]*)?>|([^)\s#<]+)(?:#[^)\s]*)?)(?:\s+"[^"\n]*")?\))"));
    static const QRegularExpression esquema(QStringLiteral(R"(\A([a-z][a-z0-9+.-]*:|/|#))"), QRegularExpression::CaseInsensitiveOption);

    const QString limpio = sinCodigo(texto);
    const QString carpetaAntes = carpetaDe(m.antes[nota]);
    const QString carpetaDespues = carpetaDe(m.despues[nota]);
    QList<Cambio> cambios;

    for (auto it = wiki.globalMatch(limpio); it.hasNext();) {
        const auto c = it.next();
        const QString dentro = c.captured(1);
        const QString destino = sinBarra(dentro.section(QLatin1Char('|'), 0, 0));
        const auto viejo = m.nombresAntes.buscar(destino, carpetaAntes);
        if (viejo.nota < 0) {
            // Un adjunto escrito con su ruta: ![[Carpeta/foto.png]]
            const QString archivo = destino.section(QLatin1Char('#'), 0, 0).trimmed();
            if (!m.archivoAntes.isEmpty()) { // ha cambiado un adjunto
                if (!m.esElArchivo(archivo, carpetaAntes))
                    continue;
                const QString nombre = m.archivoDespues.mid(m.archivoDespues.lastIndexOf(QLatin1Char('/')) + 1);
                const bool corto = !archivo.contains(QLatin1Char('/')) && m.nombreLibre && !tipoDeAdjunto(nombre).isEmpty();
                const QString escrito = corto ? nombre : m.archivoDespues;
                if (escrito != archivo) {
                    const qsizetype en = c.capturedStart(1) + dentro.indexOf(archivo);
                    cambios.append({en, en + archivo.size(), escrito});
                }
                continue;
            }
            if (archivo.contains(QLatin1Char('/')) && m.nueva(archivo) != archivo && m.existe(archivo)) {
                const qsizetype en = c.capturedStart(1) + dentro.indexOf(archivo);
                cambios.append({en, en + archivo.size(), m.nueva(archivo)});
            }
            continue;
        }
        const auto nuevo = m.nombresDespues.buscar(destino, carpetaDespues);
        const bool porRuta = destino.contains(QLatin1Char('/'));
        // Si la nota no se mueve y el enlace sigue llevando a ella, no se toca.
        if (!m.seMuda(viejo.nota) && nuevo.nota == viejo.nota)
            continue;
        const QString &ruta = m.despues[viejo.nota];
        QString escrito = porRuta || !m.nombresDespues.unico(nombreDeNota(ruta)) ? sinExt(ruta) : nombreDeNota(ruta);
        const qsizetype margen = std::find_if(destino.cbegin(), destino.cend(), [](QChar x) { return !x.isSpace(); }) - destino.cbegin();
        const qsizetype desde = c.capturedStart(1) + margen;
        const QString previo = texto.mid(desde, viejo.largo);
        if (esMarkdown(previo))
            escrito += ruta.mid(sinExt(ruta).size());
        if (escrito != previo)
            cambios.append({desde, desde + viejo.largo, escrito});
    }

    for (auto it = md.globalMatch(limpio); it.hasNext();) {
        const auto c = it.next();
        const int grupo = c.capturedStart(1) >= 0 ? 1 : 2; // el 1: entre «<» y «>»
        const QString previo = c.captured(grupo);
        const auto paraEscribir = [grupo](QString r) { // entre «<» y «>» los espacios se quedan
            if (grupo == 2)
                return paraMd(r);
            return r.replace(QLatin1Char('%'), QLatin1String("%25")).replace(QLatin1Char('#'), QLatin1String("%23")).replace(QLatin1Char('<'), QLatin1String("%3C")).replace(QLatin1Char('>'), QLatin1String("%3E"));
        };
        if (esquema.match(previo).hasMatch())
            continue;
        const QString destino = QUrl::fromPercentEncoding(previo.toUtf8());
        QString escrito;
        if (esMarkdown(destino)) {
            QString limpioDestino = destino.startsWith(QLatin1String("./")) ? destino.mid(2) : destino;
            const int viejo = m.nombresAntes.buscar(unir(carpetaAntes, limpioDestino), {}).nota >= 0
                    && m.antes.contains(unir(carpetaAntes, limpioDestino))
                ? int(m.antes.indexOf(unir(carpetaAntes, limpioDestino)))
                : m.nombresAntes.buscar(limpioDestino, carpetaAntes).nota;
            if (viejo < 0)
                continue;
            const bool eraRelativa = !carpetaAntes.isEmpty()
                && sinTildes(sinExt(unir(carpetaAntes, limpioDestino))) == sinTildes(sinExt(m.antes[viejo]));
            const QString despues = eraRelativa || carpetaAntes.isEmpty() ? relativa(carpetaDespues, m.despues[viejo]) : m.despues[viejo];
            if (!m.seMuda(viejo) && !m.seMuda(nota)
                && m.nombresDespues.buscar(limpioDestino, carpetaDespues).nota == viejo)
                continue;
            if (QUrl::fromPercentEncoding(despues.toUtf8()) == limpioDestino)
                continue;
            escrito = paraEscribir(despues);
        } else {
            // Un adjunto: con ruta desde la nota o, si no, desde la bóveda.
            const QString relativo = unir(carpetaAntes, destino);
            if (m.existe(relativo)) {
                if (m.nueva(relativo) == relativo && carpetaAntes == carpetaDespues)
                    continue;
                escrito = paraEscribir(relativa(carpetaDespues, m.nueva(relativo)));
            } else if (m.nueva(destino) != destino && m.existe(destino)) {
                escrito = paraEscribir(m.nueva(destino));
            } else {
                continue;
            }
        }
        if (escrito != previo && QUrl::fromPercentEncoding(escrito.toUtf8()) != QDir::cleanPath(destino))
            cambios.append({c.capturedStart(grupo), c.capturedEnd(grupo), escrito});
    }
    if (nota == m.anotaciones) { // «fuente» dice de qué documento son
        static const QRegularExpression fuente(QStringLiteral(R"x(\A---\n(?:(?!---\n)[^\n]*\n)*?fuente: "?([^\n"]*)"?\n)x"));
        if (const auto f = fuente.match(texto); f.hasMatch() && f.captured(1) == m.fuenteAntes)
            cambios.append({f.capturedStart(1), f.capturedEnd(1), m.fuenteDespues});
    }
    std::sort(cambios.begin(), cambios.end(), [](const Cambio &a, const Cambio &b) { return a.desde < b.desde; });
    return cambios;
}

QString aplicar(const QString &texto, const QList<Cambio> &cambios)
{
    QString s;
    s.reserve(texto.size() + 64);
    qsizetype pos = 0;
    for (const Cambio &c : cambios) {
        s += QStringView(texto).mid(pos, c.desde - pos);
        s += c.nuevo;
        pos = c.hasta;
    }
    return s.append(QStringView(texto).mid(pos));
}
