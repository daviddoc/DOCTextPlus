#include "diferencias.h"

#include <QStringList>

#include <vector>

QList<Fila> diferencias(const QString &mia, const QString &disco)
{
    const QStringList a = mia.split(QLatin1Char('\n')), b = disco.split(QLatin1Char('\n'));
    qsizetype ini = 0, fin = 0;
    while (ini < a.size() && ini < b.size() && a[ini] == b[ini])
        ++ini;
    while (fin < a.size() - ini && fin < b.size() - ini && a[a.size() - 1 - fin] == b[b.size() - 1 - fin])
        ++fin;
    const qsizetype n = a.size() - ini - fin, m = b.size() - ini - fin;

    QList<Fila> todas;
    const auto poner = [&](const QString &tipo, const QString &l) { todas.append({l, {}, tipo}); };
    for (qsizetype i = 0; i < ini; ++i)
        poner(QStringLiteral("igual"), a[i]);
    qsizetype i = 0, j = 0;
    if (n * m <= 4000000) {
        // La subsecuencia común más larga, de atrás adelante.
        const size_t ancho = size_t(m) + 1;
        std::vector<int> t((size_t(n) + 1) * ancho, 0);
        for (qsizetype x = n - 1; x >= 0; --x)
            for (qsizetype y = m - 1; y >= 0; --y)
                t[size_t(x) * ancho + size_t(y)] = a[ini + x] == b[ini + y]
                    ? t[size_t(x + 1) * ancho + size_t(y + 1)] + 1
                    : qMax(t[size_t(x + 1) * ancho + size_t(y)], t[size_t(x) * ancho + size_t(y + 1)]);
        while (i < n && j < m) {
            if (a[ini + i] == b[ini + j]) {
                poner(QStringLiteral("igual"), a[ini + i]);
                ++i;
                ++j;
            } else if (t[size_t(i + 1) * ancho + size_t(j)] >= t[size_t(i) * ancho + size_t(j + 1)]) {
                poner(QStringLiteral("mia"), a[ini + i++]);
            } else {
                poner(QStringLiteral("disco"), b[ini + j++]);
            }
        }
    }
    while (i < n)
        poner(QStringLiteral("mia"), a[ini + i++]);
    while (j < m)
        poner(QStringLiteral("disco"), b[ini + j++]);
    for (qsizetype k = a.size() - fin; k < a.size(); ++k)
        poner(QStringLiteral("igual"), a[k]);

    // Solo lo distinto, con dos líneas alrededor.
    std::vector<bool> cerca(size_t(todas.size()), false);
    for (qsizetype k = 0; k < todas.size(); ++k)
        if (todas[k].tipo != QLatin1String("igual"))
            for (qsizetype c = qMax<qsizetype>(0, k - 2); c <= qMin(todas.size() - 1, k + 2); ++c)
                cerca[size_t(c)] = true;
    QList<Fila> salida;
    int iguales = 0;
    const auto cerrar = [&] {
        if (iguales)
            salida.append({iguales == 1 ? QStringLiteral("1 línea igual") : QStringLiteral("%1 líneas iguales").arg(iguales), {}, QStringLiteral("salto")});
        iguales = 0;
    };
    for (qsizetype k = 0; k < todas.size(); ++k) {
        if (!cerca[size_t(k)]) {
            ++iguales;
            continue;
        }
        cerrar();
        salida.append(todas[k]);
    }
    cerrar();
    return salida;
}

namespace {

QStringList trozos(const QString &s) // palabras, huecos y signos
{
    QStringList r;
    for (const QChar c : s) {
        const auto clase = [](QChar x) { return x.isLetterOrNumber() ? 1 : x.isSpace() ? 2 : x.isSurrogate() ? 3 : 0; };
        if (!r.isEmpty() && clase(c) && clase(c) == clase(r.last().back()))
            r.last() += c;
        else
            r += QString(c);
    }
    return r;
}

QString html(const QString &s)
{
    return s.toHtmlEscaped().replace(QLatin1String("  "), QStringLiteral(" \u00A0"));
}

void comparar(Fila &mia, Fila &otra)
{
    const QStringList a = trozos(mia.titulo), b = trozos(otra.titulo);
    if (a.size() * b.size() > 250000)
        return;
    const qsizetype n = a.size(), m = b.size();
    std::vector<int> t(size_t((n + 1) * (m + 1)), 0);
    const auto en = [&](qsizetype i, qsizetype j) -> int & { return t[size_t(i * (m + 1) + j)]; };
    for (qsizetype i = n - 1; i >= 0; --i)
        for (qsizetype j = m - 1; j >= 0; --j)
            en(i, j) = a[i] == b[j] ? en(i + 1, j + 1) + 1 : qMax(en(i + 1, j), en(i, j + 1));
    if (en(0, 0) == 0)
        return; // no se parecen en nada: se ve la línea entera
    struct Salida {
        QChar color;
        QString hecho, junto;
        bool marcado = false;
        void poner(const QString &s, bool si)
        {
            if (si != marcado)
                cerrar();
            marcado = si;
            junto += s;
        }
        QString cerrar()
        {
            if (!junto.isEmpty())
                hecho += marcado ? QStringLiteral("<font color=\"%1\"><b>%2</b></font>").arg(QString(color), html(junto)) : html(junto);
            junto.clear();
            return hecho;
        }
    } x{QChar(0xE001), {}, {}}, y{QChar(0xE002), {}, {}};
    qsizetype i = 0, j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[i] == b[j]) {
            x.poner(a[i++], false);
            y.poner(b[j++], false);
        } else if (j >= m || (i < n && en(i + 1, j) >= en(i, j + 1))) {
            x.poner(a[i++], true);
        } else {
            y.poner(b[j++], true);
        }
    }
    mia.detalle = x.cerrar();
    otra.detalle = y.cerrar();
}

} // namespace

void marcarPalabras(QList<Fila> &filas)
{
    const auto es = [&](qsizetype i, const char *t) { return i < filas.size() && filas[i].tipo == QLatin1String(t); };
    for (qsizetype i = 0; i < filas.size();) {
        if (!es(i, "mia")) {
            ++i;
            continue;
        }
        qsizetype j = i;
        while (es(j, "mia"))
            ++j;
        qsizetype k = j;
        while (es(k, "disco"))
            ++k;
        for (qsizetype x = 0; x < qMin(j - i, k - j); ++x)
            comparar(filas[i + x], filas[j + x]);
        i = k;
    }
}
