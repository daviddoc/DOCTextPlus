#include "hallar.h"
#include "indice.h"
#include "tablas.h"

#include <algorithm>

using RE = QRegularExpression;

QRegularExpression expresionDe(const Busca &b, QString *error)
{
    if (error)
        error->clear();
    const RE nada(QStringLiteral("("));
    if (b.texto.isEmpty())
        return nada;
    QString s = b.regex ? b.texto : RE::escape(b.texto);
    if (b.palabra)
        s = QStringLiteral("(?<![\\p{L}\\p{N}_])(?:%1)(?![\\p{L}\\p{N}_])").arg(s);
    RE::PatternOptions o = RE::MultilineOption | RE::UseUnicodePropertiesOption;
    if (!b.caso)
        o |= RE::CaseInsensitiveOption;
    const RE re(s, o);
    if (!re.isValid() && error)
        *error = re.errorString();
    return re;
}

namespace {

// $1…$99, $&, $<nombre>, $$, \n, \t y dos barras.
QString expandir(const QString &pone, const QRegularExpressionMatch &m)
{
    static const RE clave(QStringLiteral(R"(\\([nt\\])|\$(\$|&|\d{1,2}|<[^>]+>))"));
    QString r;
    qsizetype pos = 0;
    for (auto it = clave.globalMatch(pone); it.hasNext();) {
        const auto c = it.next();
        r += QStringView(pone).mid(pos, c.capturedStart() - pos);
        pos = c.capturedEnd();
        const QString barra = c.captured(1), d = c.captured(2);
        if (!barra.isEmpty())
            r += barra == QLatin1String("n") ? QLatin1Char('\n') : barra == QLatin1String("t") ? QLatin1Char('\t') : QLatin1Char('\\');
        else if (d == QLatin1String("$"))
            r += d;
        else if (d == QLatin1String("&"))
            r += m.captured();
        else if (d.startsWith(QLatin1Char('<')))
            r += m.captured(d.mid(1, d.size() - 2));
        else
            r += m.captured(d.toInt());
    }
    return r.append(QStringView(pone).mid(pos));
}

} // namespace

QList<Cambio> hallar(const QString &texto, const QRegularExpression &re, const Busca &b, int tope)
{
    QList<Cambio> r;
    if (!re.isValid())
        return r;
    for (auto it = re.globalMatch(texto); it.hasNext() && r.size() < tope;) {
        const auto m = it.next();
        if (m.capturedLength() || b.regex)
            r.append({m.capturedStart(), m.capturedEnd(), b.regex ? expandir(b.pone, m) : b.pone});
    }
    return r;
}

QString reemplazar(const QString &texto, const QList<Cambio> &cambios)
{
    if (cambios.isEmpty())
        return texto;
    QString r;
    r.reserve(texto.size() + 64);
    qsizetype pos = 0;
    bool lineas = false; // si cambia cuántas líneas hay
    for (const Cambio &c : cambios) {
        r += QStringView(texto).mid(pos, c.desde - pos);
        r += c.nuevo;
        pos = c.hasta;
        lineas = lineas || c.nuevo.contains(QLatin1Char('\n')) || QStringView(texto).mid(c.desde, c.hasta - c.desde).contains(QLatin1Char('\n'));
    }
    r += QStringView(texto).mid(pos);
    if (lineas || !texto.contains(QLatin1Char('|')))
        return r;

    const QStringList antes = texto.split(QLatin1Char('\n'));
    QStringList ahora = r.split(QLatin1Char('\n'));
    const auto leerAntes = [&](int n) { return antes.value(n); };
    const auto leerAhora = [&](int n) { return ahora.value(n); };
    int linea = 0, hecha = -1;
    qsizetype inicio = 0;
    bool toca = false;
    for (const Cambio &c : cambios) {
        while (inicio + antes[linea].size() < c.desde)
            inicio += antes[linea++].size() + 1;
        if (linea <= hecha || !tablas::esFila(antes[linea]))
            continue;
        const tablas::Tabla t = tablas::leer(leerAntes, int(antes.size()), linea, 0);
        if (!t.vale())
            continue;
        hecha = t.ultima;
        if (tablas::alinear(leerAntes, t, t.primera, 0).texto != antes.mid(t.primera, t.ultima - t.primera + 1).join(QLatin1Char('\n')))
            continue; // no estaba alineada
        const tablas::Tabla u = tablas::leer(leerAhora, int(ahora.size()), t.primera, 0);
        if (u.primera != t.primera || u.ultima != t.ultima)
            continue;
        const QStringList nuevas = tablas::alinear(leerAhora, u, u.primera, 0).texto.split(QLatin1Char('\n'));
        for (int i = 0; i < nuevas.size() && nuevas.size() == u.ultima - u.primera + 1; ++i)
            ahora[u.primera + i] = nuevas[i];
        toca = true;
    }
    return toca ? ahora.join(QLatin1Char('\n')) : r;
}

QString etiquetaLimpia(const QString &escrita)
{
    static const RE vale(QStringLiteral(R"(\A[^\s\x{2000}-\x{206F}\x{2E00}-\x{2E7F}'!"#$%&()*+,.:;<=>?@^`{|}~\[\]\\]+\z)"), RE::UseUnicodePropertiesOption),
        barras(QStringLiteral("/{2,}")), bordes(QStringLiteral("^/|/$"));
    QString t = escrita.trimmed();
    if (t.startsWith(QLatin1Char('#')))
        t.remove(0, 1);
    t.replace(barras, QStringLiteral("/"));
    t.remove(bordes);
    const bool cifras = std::all_of(t.cbegin(), t.cend(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); });
    return !cifras && vale.match(t).hasMatch() ? t : QString();
}

bool esDeEtiqueta(const QString &una, const QString &madre)
{
    const QString a = una.toLower(), b = madre.toLower();
    return a == b || a.startsWith(b + QLatin1Char('/'));
}

QList<Cambio> cambiosDeEtiqueta(const QString &texto, const QString &vieja, const QString &nueva)
{
    QList<Cambio> r;
    for (const EtiquetaEscrita &e : etiquetasDe(texto))
        if (esDeEtiqueta(e.texto, vieja))
            if (const QString n = nueva + e.texto.mid(vieja.size()); n != e.texto)
                r.append({e.desde, e.desde + e.texto.size(), n});
    std::sort(r.begin(), r.end(), [](const Cambio &a, const Cambio &b) { return a.desde < b.desde; });
    return r;
}
