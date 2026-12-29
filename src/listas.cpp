#include "listas.h"
#include "texto.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace listas {

namespace {

bool blanco(QChar c) { return c == QLatin1Char(' ') || c == QLatin1Char('\t'); }
bool vacia(const QString &s) { return s.trimmed().isEmpty(); }

int saltarBlancos(const QString &s, int i)
{
    while (i < s.size() && blanco(s[i]))
        ++i;
    return i;
}

} // namespace

int columnaInicial(const QString &linea)
{
    int n = 0;
    for (const QChar c : linea) {
        if (c == QLatin1Char(' '))
            ++n;
        else if (c == QLatin1Char('\t'))
            n += 4 - n % 4;
        else
            break;
    }
    return n;
}

Marca marca(const QString &s)
{
    Marca m;
    const int ini = saltarBlancos(s, 0);
    int i = ini;
    if (i >= s.size())
        return m;
    if (s[i] == QLatin1Char('-') || s[i] == QLatin1Char('*') || s[i] == QLatin1Char('+')) {
        ++i;
    } else {
        while (i < s.size() && i - ini < 9 && s[i] >= QLatin1Char('0') && s[i] <= QLatin1Char('9'))
            ++i;
        if (i == ini || i >= s.size() || (s[i] != QLatin1Char('.') && s[i] != QLatin1Char(')')))
            return m;
        m.numero = s.mid(ini, i - ini).toInt();
        ++i;
    }
    int fin = saltarBlancos(s, i);
    if (fin == i) {
        m.numero = -1;
        return m;
    }
    m.sangria = ini;
    m.columna = columnaInicial(s);
    m.vineta = s.mid(ini, i - ini);
    m.hueco = s.mid(i, fin - i);
    if (fin + 3 < s.size() && s[fin] == QLatin1Char('[') && s[fin + 2] == QLatin1Char(']') && QStringLiteral(" xX").contains(s[fin + 1]) && blanco(s[fin + 3])) {
        m.tarea = true;
        fin = saltarBlancos(s, fin + 3);
    }
    m.total = fin;
    return m;
}

int nivelTitulo(const QString &s)
{
    int n = 0;
    while (n < s.size() && s[n] == QLatin1Char('#'))
        ++n;
    return n >= 1 && n <= 6 && n < s.size() && s[n].isSpace() && !s.mid(n).trimmed().isEmpty() ? n : 0;
}

bool esValla(const QString &s)
{
    const int i = saltarBlancos(s, 0);
    return QStringView(s).mid(i).startsWith(u"```") || QStringView(s).mid(i).startsWith(u"~~~");
}

QString colgante(const QString &s)
{
    const Marca m = marca(s);
    if (m.vale())
        return s.left(m.total);
    return vacia(s) ? QString() : s.left(saltarBlancos(s, 0));
}

Tramo zona(const Leer &linea, int cuantas, int n)
{
    const auto dentro = [](const QString &t) { return marca(t).vale() || (!vacia(t) && columnaInicial(t) > 0); };
    if (n < 0 || n >= cuantas)
        return {};
    if (const QString t = linea(n); vacia(t) || !dentro(t) || esValla(t))
        return {};
    const auto llegar = [&](int paso) {
        int ultima = n;
        for (int i = n + paso; i >= 0 && i < cuantas; i += paso) {
            const QString t = linea(i);
            if (vacia(t))
                continue;
            if (esValla(t) || !dentro(t))
                break;
            ultima = i;
        }
        return ultima;
    };
    Tramo z{llegar(-1), llegar(1)};
    while (z.primera <= z.ultima && !marca(linea(z.primera)).vale())
        ++z.primera; // texto sangrado suelto
    return z.primera <= z.ultima ? z : Tramo{};
}

QList<Cambio> renumerar(const Leer &linea, Tramo z, const std::function<bool(int)> &mandaElPrimero)
{
    struct Serie {
        int columna;
        QChar punto; // nulo: viñetas, que solo ocupan el nivel
        QList<int> lineas;
    };
    QList<Serie> series;
    QList<int> pila; // las abiertas, de menos a más sangría
    for (int i = z.primera; i <= z.ultima; ++i) {
        const QString t = linea(i);
        if (vacia(t))
            continue;
        const Marca m = marca(t);
        const int w = columnaInicial(t);
        while (!pila.isEmpty() && (m.vale() ? series[pila.last()].columna > w : series[pila.last()].columna >= w))
            pila.removeLast();
        if (!m.vale())
            continue;
        const QChar punto = m.numero >= 0 ? m.vineta.back() : QChar();
        if (!pila.isEmpty() && series[pila.last()].columna == w) {
            if (m.numero >= 0 && series[pila.last()].punto == punto) {
                series[pila.last()].lineas += i;
                continue;
            }
            pila.removeLast();
        }
        series.append({w, punto, m.numero >= 0 ? QList<int>{i} : QList<int>{}});
        pila += int(series.size()) - 1;
    }
    QList<Cambio> cambios;
    for (const Serie &s : std::as_const(series)) {
        if (s.lineas.isEmpty())
            continue;
        int n = marca(linea(s.lineas[0])).numero;
        if (!mandaElPrimero || !mandaElPrimero(s.lineas[0]))
            for (int i : s.lineas)
                n = qMin(n, marca(linea(i)).numero);
        for (int i : s.lineas) {
            const Marca m = marca(linea(i));
            if (m.numero != n)
                cambios.append({i, m.sangria, m.sangria + int(m.vineta.size()) - 1, QString::number(n)});
            ++n;
        }
    }
    return cambios;
}

Tramo elemento(const Leer &linea, int cuantas, int n)
{
    if (n < 0 || n >= cuantas)
        return {};
    const Marca m = marca(linea(n));
    if (!m.vale())
        return {};
    Tramo e{n, n};
    for (int i = n + 1; i < cuantas; ++i) {
        const QString t = linea(i);
        if (vacia(t) || columnaInicial(t) <= m.columna)
            break;
        e.ultima = i;
    }
    return e;
}

Tramo hermano(const Leer &linea, int cuantas, Tramo e, int sentido)
{
    const int w = columnaInicial(linea(e.primera));
    if (sentido > 0) {
        const int i = e.ultima + 1;
        return i < cuantas && columnaInicial(linea(i)) == w ? elemento(linea, cuantas, i) : Tramo{};
    }
    for (int i = e.primera - 1; i >= 0; --i) {
        const QString t = linea(i);
        const int a = columnaInicial(t);
        const bool es = marca(t).vale();
        if (vacia(t) || a < w || (!es && a == 0))
            return {};
        if (a == w && es)
            return elemento(linea, cuantas, i);
    }
    return {};
}

bool sangrar(const Leer &linea, int cuantas, int desde, int hasta, bool dentro, int paso, bool tabulador, QList<Cambio> *cambios)
{
    QSet<int> hechas;
    for (int n = desde; n <= hasta; ++n) {
        if (hechas.contains(n))
            continue;
        const Tramo e = elemento(linea, cuantas, n);
        if (!e.vale())
            return false;
        const int w = columnaInicial(linea(n));
        int mover = paso;
        if (dentro) {
            // Como poco, hasta donde empieza el texto del de arriba: si no, en Markdown no sería su hijo.
            if (const Tramo h = hermano(linea, cuantas, e, -1); h.vale()) {
                const Marca m = marca(linea(h.primera));
                mover = qMax(paso, m.columna + int(m.vineta.size() + m.hueco.size()) - w);
            }
        } else { // hasta donde esté su padre
            int donde = qMax(0, w - paso);
            for (int i = e.primera - 1; i >= 0; --i) {
                const QString t = linea(i);
                if (vacia(t))
                    continue;
                const int a = columnaInicial(t);
                if (a < w && marca(t).vale())
                    donde = a;
                if (a < w || a == 0)
                    break;
            }
            mover = donde - w;
        }
        for (int i = e.primera; i <= e.ultima; ++i) {
            if (hechas.contains(i))
                continue;
            hechas += i;
            if (!mover)
                continue;
            const QString t = linea(i);
            const int ini = saltarBlancos(t, 0), nuevo = qMax(0, columnaInicial(t) + mover);
            const QString blancos = tabulador ? QString(nuevo / 4, QLatin1Char('\t')) + QString(nuevo % 4, QLatin1Char(' ')) : QString(nuevo, QLatin1Char(' '));
            int fin = ini;
            QString texto = blancos;
            // Al entrar en otra lista toma el número que le toca allí.
            if (const Marca m = marca(t); dentro && i == e.primera && m.numero >= 0) {
                int siguiente = 1;
                for (int k = i - 1; k >= 0; --k) {
                    const QString u = linea(k);
                    if (vacia(u))
                        continue;
                    const int a = columnaInicial(u);
                    if (a < nuevo)
                        break;
                    if (const Marca v = marca(u); a == nuevo && v.numero >= 0) {
                        siguiente = v.numero + 1;
                        break;
                    }
                }
                fin = ini + int(m.vineta.size()) - 1;
                texto += QString::number(siguiente);
            }
            if (t.left(fin) != texto)
                cambios->append({i, 0, fin, texto});
        }
    }
    return true;
}

QString subir(const Leer &linea, int n)
{
    const QString t = linea(n);
    const Marca m = marca(t);
    if (m.columna == 0)
        return {};
    for (int i = n - 1; i >= 0; --i) {
        const QString u = linea(i);
        if (vacia(u))
            continue;
        const Marca p = marca(u);
        const int a = columnaInicial(u);
        if (p.vale() && a < m.columna)
            return u.left(p.sangria) + (p.numero >= 0 ? QString::number(p.numero + 1) + p.vineta.back() : p.vineta) + p.hueco + QLatin1String(m.tarea ? "[ ] " : "");
        if (a == 0)
            break;
    }
    // Sin padre: un nivel menos.
    int quitar = t[0] == QLatin1Char('\t') ? 1 : 0;
    while (t[0] == QLatin1Char(' ') && quitar < 4 && quitar < m.sangria && t[quitar] == QLatin1Char(' '))
        ++quitar;
    return t.mid(quitar, m.sangria - quitar);
}

int finPlegable(const Leer &linea, int cuantas, int n, const std::function<int(int)> &titulo)
{
    int fin = -1;
    if (const int nivel = titulo(n)) {
        for (int i = n + 1; i < cuantas; ++i) {
            if (const int otro = titulo(i); otro && otro <= nivel)
                break;
            if (!vacia(linea(i)))
                fin = i;
        }
        return fin;
    }
    const Tramo e = elemento(linea, cuantas, n);
    return e.vale() && e.ultima > n ? e.ultima : -1;
}

bool esCita(const QString &s)
{
    const int i = saltarBlancos(s, 0);
    return i < s.size() && s[i] == QLatin1Char('>');
}

bool abreLlamada(const QString &s, unsigned *color)
{
    if (!esCita(s))
        return false;
    static const QRegularExpression re(QStringLiteral(R"(^[ \t]*(?:>[ \t]*)+\[!([^\]\s]+)\])"));
    const auto m = re.match(s);
    if (!m.hasMatch())
        return false;
    if (color) {
        static const QHash<QString, unsigned> colores = [] {
            // Los tipos de Obsidian, con sus otros nombres y los de aquí.
            const std::pair<unsigned, const char *> tipos[] = {
                {0x448AFF, "note nota todo pendiente tarea"}, {0x00B0FF, "abstract summary tldr resumen"}, {0x00B8D4, "info informacion"},
                {0x00BFA5, "tip hint important consejo importante"}, {0x00C853, "success check done exito hecho"},
                {0xFF9100, "question help faq pregunta ayuda warning caution attention aviso cuidado"}, {0xFF5252, "failure fail missing fallo"},
                {0xFF1744, "danger error peligro"}, {0xF50057, "bug"}, {0x7C4DFF, "example ejemplo"}, {0x9E9E9E, "quote cite cita"}};
            QHash<QString, unsigned> h;
            for (const auto &[c, nombres] : tipos)
                for (const QString &n : QString::fromLatin1(nombres).split(QLatin1Char(' ')))
                    h.insert(n, c);
            return h;
        }();
        *color = colores.value(sinTildes(m.captured(1)), 0x448AFF); // si no se conoce, como una nota
    }
    return true;
}

} // namespace listas
