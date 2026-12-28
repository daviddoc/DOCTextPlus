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
