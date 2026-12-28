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
    return ruta.replace(QLatin1Char(' '), QLatin1String("%20"));
}

} // namespace

Mudanza::Mudanza(const QStringList &rutas, int nota, const QString &rutaNueva, const QString &raizBoveda)
    : antes(rutas)
    , despues(rutas)
    , movida(nota)
    , nombresAntes(rutas)
    , raiz(raizBoveda)
{
    despues[nota] = rutaNueva;
    nombresDespues = Nombres(despues);
}

QList<Cambio> cambiosDeEnlaces(const QString &texto, int nota, const Mudanza &m)
{
    static const QRegularExpression wiki(QStringLiteral(R"(!?\[\[([^\]\n]+?)\]\])"));
    static const QRegularExpression md(QStringLiteral(R"(!?\[[^\]\n]*\]\(([^)\s#]+)(?:#[^)]*)?\))"));
    static const QRegularExpression esquema(QStringLiteral(R"(\A([a-z][a-z0-9+.-]*:|/|#))"), QRegularExpression::CaseInsensitiveOption);

    const QString limpio = sinCodigo(texto);
    const QString carpetaAntes = carpetaDe(m.antes[nota]);
    const QString carpetaDespues = carpetaDe(m.despues[nota]);
    QList<Cambio> cambios;

    for (auto it = wiki.globalMatch(limpio); it.hasNext();) {
        const auto c = it.next();
        const QString dentro = c.captured(1);
        const QString destino = dentro.section(QLatin1Char('|'), 0, 0);
        const auto viejo = m.nombresAntes.buscar(destino, carpetaAntes);
        if (viejo.nota < 0)
            continue;
        const auto nuevo = m.nombresDespues.buscar(destino, carpetaDespues);
        const bool porRuta = destino.contains(QLatin1Char('/'));
        // Si la nota no se mueve y el enlace sigue llevando a ella, no se toca.
        if (viejo.nota != m.movida && nuevo.nota == viejo.nota)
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
        const QString previo = c.captured(1);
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
            if (viejo != m.movida && nota != m.movida
                && m.nombresDespues.buscar(limpioDestino, carpetaDespues).nota == viejo)
                continue;
            if (QUrl::fromPercentEncoding(despues.toUtf8()) == limpioDestino)
                continue;
            escrito = paraMd(despues);
        } else if (nota == m.movida && carpetaAntes != carpetaDespues) {
            // Un adjunto con ruta relativa: si estaba ahí, se corrige el camino desde la carpeta nueva.
            const QString real = unir(carpetaAntes, destino);
            if (real.startsWith(QLatin1String("..")) || !QFileInfo::exists(m.raiz + QLatin1Char('/') + real))
                continue;
            escrito = paraMd(relativa(carpetaDespues, real));
        } else {
            continue;
        }
        if (escrito != previo)
            cambios.append({c.capturedStart(1), c.capturedEnd(1), escrito});
    }
    std::sort(cambios.begin(), cambios.end(), [](const Cambio &a, const Cambio &b) { return a.desde < b.desde; });
    return cambios;
}

QString aplicar(const QString &texto, const QList<Cambio> &cambios)
{
    QString s = texto;
    for (auto it = cambios.crbegin(); it != cambios.crend(); ++it)
        s.replace(it->desde, it->hasta - it->desde, it->nuevo);
    return s;
}
