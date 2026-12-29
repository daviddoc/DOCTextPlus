#include "tablas.h"
#include "texto.h"

#include <QRegularExpression>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <optional>

namespace tablas {

namespace {

const QChar BARRA = QLatin1Char('|');

int ancho(const QString &s) // en letras, no en unidades de UTF-16
{
    int n = 0;
    for (const QChar c : s)
        n += !c.isLowSurrogate();
    return n;
}

bool esSeparador(const QStringList &celdas)
{
    static const QRegularExpression re(QStringLiteral("^:?-+:?$"));
    return !celdas.isEmpty() && std::all_of(celdas.begin(), celdas.end(), [](const QString &c) { return re.match(c).hasMatch(); });
}

QStringList vacia(int n) { return QStringList(n, QString()); }

QString relleno(const QString &s, int total, const QString &lado)
{
    const int falta = total - ancho(s);
    const auto huecos = [](int n) { return QString(n, QLatin1Char(' ')); };
    if (lado == QLatin1String("r"))
        return huecos(falta) + s;
    if (lado == QLatin1String("c"))
        return huecos(falta / 2) + s + huecos(falta - falta / 2);
    return s + huecos(falta);
}

struct Hecha {
    QString texto;
    QList<QList<std::pair<int, int>>> celdas; // dónde empieza y cuánto mide lo escrito en cada una
    int guiones = 0;                          // dónde empieza su fila
};

Hecha escribir(const QList<QStringList> &filas, const QStringList &lados)
{
    Hecha h;
    const int n = int(lados.size());
    QList<int> anchos(n, 3);
    for (const QStringList &f : filas)
        for (int i = 0; i < n; ++i)
            anchos[i] = qMax(anchos[i], ancho(f.value(i)));
    const auto fila = [&](const QStringList &f) {
        QList<std::pair<int, int>> sitios;
        h.texto += BARRA;
        for (int i = 0; i < n; ++i) {
            const QString s = f.value(i), r = relleno(s, anchos[i], lados[i]);
            sitios.append({int(h.texto.size()) + 1 + (s.isEmpty() ? 0 : int(r.indexOf(s))), int(s.size())});
            h.texto += QLatin1Char(' ') + r + QStringLiteral(" |");
        }
        h.celdas.append(sitios);
    };
    fila(filas[0]);
    h.texto += QLatin1Char('\n');
    h.guiones = int(h.texto.size());
    h.texto += BARRA;
    for (int i = 0; i < n; ++i) {
        const bool c = lados[i] == QLatin1String("c"), l = lados[i] == QLatin1String("l"), r = lados[i] == QLatin1String("r");
        h.texto += QLatin1Char(' ') + QLatin1String(c || l ? ":" : "") + QString(anchos[i] - (c ? 2 : l || r ? 1 : 0), QLatin1Char('-'))
            + QLatin1String(c || r ? ": |" : " |");
    }
    for (int k = 1; k < filas.size(); ++k) {
        h.texto += QLatin1Char('\n');
        fila(filas[k]);
    }
    return h;
}

Escrita dejar(const Tabla &t, int fila, int columna, bool elegir = false)
{
    const Hecha h = escribir(t.filas, t.lados);
    const auto [donde, largo] = h.celdas[qBound(0, fila, int(t.filas.size()) - 1)][qBound(0, columna, t.columnas() - 1)];
    return {h.texto, elegir ? donde : donde + largo, donde + largo, true};
}

std::optional<double> numero(const QString &s)
{
    static const QRegularExpression simbolos(QStringLiteral("[€$%\\s]")), miles(QStringLiteral("\\.(?=\\d{3}(\\D|$))")), re(QStringLiteral("^-?\\d+(\\.\\d+)?$"));
    QString t = s;
    t.remove(simbolos).remove(miles);
    if (const auto coma = t.indexOf(QLatin1Char(',')); coma >= 0)
        t[coma] = QLatin1Char('.');
    return re.match(t).hasMatch() ? std::optional(t.toDouble()) : std::nullopt;
}

// 15/11/2026, 15-11-26 o 2026-11-15, también con la hora detrás.
std::optional<int> fecha(const QString &s)
{
    static const QRegularExpression iso(QStringLiteral(R"(^(\d{4})-(\d{1,2})-(\d{1,2})(?:[ T]\d{1,2}:\d{2}.*)?$)")),
        normal(QStringLiteral(R"(^(\d{1,2})[/.-](\d{1,2})[/.-](\d{4}|\d{2})(?:\s+\d{1,2}:\d{2}.*)?$)"));
    const QString t = s.trimmed();
    if (const auto m = iso.match(t); m.hasMatch())
        return m.captured(1).toInt() * 10000 + m.captured(2).toInt() * 100 + m.captured(3).toInt();
    if (const auto m = normal.match(t); m.hasMatch())
        return (m.capturedLength(3) == 2 ? 2000 : 0) * 10000 + m.captured(3).toInt() * 10000 + m.captured(2).toInt() * 100 + m.captured(1).toInt();
    return {};
}

// Orden alfabético español sin mirar tildes ni mayúsculas, con las cifras por su valor («Tema 2» antes que «Tema 10»).
int alfabeto(const QString &a, const QString &b)
{
    const auto clave = [](const QString &s) {
        QString r;
        for (const QChar c : s.normalized(QString::NormalizationForm_C)) {
            if (c.toLower() == QChar(0xF1))
                r += QStringLiteral("n\uFFFF");
            else
                r += c.isLetter() ? sinTildes(c) : QString(c);
        }
        return r;
    };
    const QString x = clave(a), y = clave(b);
    const auto rango = [](QChar c) { return c.isLetter() || c == QChar(0xFFFF) ? 2 : c.isDigit() ? 1 : 0; };
    qsizetype i = 0, j = 0;
    while (i < x.size() && j < y.size()) {
        if (x[i].isDigit() && y[j].isDigit()) {
            const auto cifras = [](const QString &s, qsizetype &k) {
                while (k < s.size() - 1 && s[k] == QLatin1Char('0') && s[k + 1].isDigit())
                    ++k;
                const qsizetype ini = k;
                while (k < s.size() && s[k].isDigit())
                    ++k;
                return s.mid(ini, k - ini);
            };
            const QString n = cifras(x, i), m = cifras(y, j);
            if (n.size() != m.size())
                return n.size() < m.size() ? -1 : 1;
            if (n != m)
                return n < m ? -1 : 1;
            continue;
        }
        if (x[i] != y[j])
            return rango(x[i]) != rango(y[j]) ? (rango(x[i]) < rango(y[j]) ? -1 : 1) : (x[i] < y[j] ? -1 : 1);
        ++i;
        ++j;
    }
    return x.size() - i == y.size() - j ? 0 : x.size() - i < y.size() - j ? -1 : 1;
}

int comparar(const QString &a, const QString &b)
{
    if (const auto x = fecha(a), y = fecha(b); x && y)
        return *x < *y ? -1 : *x > *y;
    if (const auto x = numero(a), y = numero(b); x && y)
        return *x < *y ? -1 : *x > *y;
    if (a.isEmpty() != b.isEmpty())
        return a.isEmpty() ? 1 : -1; // vacías al final
    return alfabeto(a, b);
}

Escrita ordenar(Tabla t, int sentido)
{
    if (t.filas.size() < 3)
        return {};
    QList<int> orden;
    for (int i = 1; i < t.filas.size(); ++i)
        orden += i;
    std::stable_sort(orden.begin(), orden.end(), [&](int i, int j) {
        const QString &a = t.filas[i][t.columna], &b = t.filas[j][t.columna];
        if (a.isEmpty() != b.isEmpty())
            return b.isEmpty(); // las vacías, al final en los dos sentidos
        return comparar(a, b) * sentido < 0;
    });
    const QList<QStringList> antes = t.filas;
    for (int i = 0; i < orden.size(); ++i)
        t.filas[i + 1] = antes[orden[i]];
    return dejar(t, t.fila == 0 ? 0 : int(orden.indexOf(t.fila)) + 1, t.columna);
}

QString limpiar(const QString &s)
{
    static const QRegularExpression salto(QStringLiteral("\\r?\\n")), barra(QStringLiteral("(?<!\\\\)\\|"));
    QString t = s.trimmed();
    t.replace(QChar(0xA0), QLatin1Char(' '));
    return t.replace(salto, QStringLiteral("<br>")).replace(barra, QStringLiteral("\\|"));
}

// Para leer HTML pegado sin ir a buscar sus imágenes.
class SinImagenes : public QTextDocument
{
protected:
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

QTextTable *primeraTabla(QTextFrame *marco)
{
    for (QTextFrame *f : marco->childFrames()) {
        if (auto *t = qobject_cast<QTextTable *>(f))
            return t;
        if (auto *t = primeraTabla(f))
            return t;
    }
    return nullptr;
}

} // namespace

bool esFila(const QString &linea)
{
    for (const QChar c : linea)
        if (!c.isSpace())
            return c == BARRA;
    return false;
}

QStringList partir(const QString &linea)
{
    QString t = linea.trimmed();
    if (t.startsWith(BARRA))
        t.remove(0, 1);
    QStringList celdas;
    QString esta;
    bool codigo = false;
    for (qsizetype i = 0; i < t.size(); ++i) {
        const QChar c = t[i];
        if (c == QLatin1Char('\\') && i + 1 < t.size() && t[i + 1] == BARRA) {
            esta += QStringLiteral("\\|");
            ++i;
            continue;
        }
        if (c == QLatin1Char('`'))
            codigo = !codigo;
        if (c == BARRA && !codigo) {
            celdas += esta.trimmed();
            esta.clear();
            continue;
        }
        esta += c;
    }
    if (!esta.trimmed().isEmpty() || !t.endsWith(BARRA))
        celdas += esta.trimmed();
    return celdas;
}

int columnaEn(const QString &linea, int caracter)
{
    int columna = -1;
    bool codigo = false;
    for (qsizetype i = qMax<qsizetype>(0, linea.indexOf(BARRA)); i < caracter && i < linea.size(); ++i) {
        const QChar c = linea[i];
        if (c == QLatin1Char('\\') && i + 1 < linea.size() && linea[i + 1] == BARRA) {
            ++i;
            continue;
        }
        if (c == QLatin1Char('`'))
            codigo = !codigo;
        if (c == BARRA && !codigo)
            ++columna;
    }
    return qMax(0, columna);
}

Tabla leer(const Leer &linea, int cuantas, int n, int caracter)
{
    if (n < 0 || n >= cuantas || !esFila(linea(n)))
        return {};
    Tabla t;
    int a = n, b = n;
    while (a > 0 && esFila(linea(a - 1)))
        --a;
    while (b < cuantas - 1 && esFila(linea(b + 1)))
        ++b;
    if (b == a)
        return {};
    const QStringList guiones = partir(linea(a + 1));
    if (!esSeparador(guiones))
        return {};
    qsizetype columnas = guiones.size();
    for (int i = a; i <= b; ++i) {
        if (i == a + 1)
            continue;
        t.filas += partir(linea(i));
        columnas = qMax(columnas, t.filas.last().size());
    }
    if (esSeparador(t.filas[0]))
        return {}; // guiones en la primera línea: no es una tabla
    for (QStringList &f : t.filas)
        while (f.size() < columnas)
            f += QString();
    for (int i = 0; i < columnas; ++i) {
        const QString g = guiones.value(i);
        const bool izq = g.startsWith(QLatin1Char(':')), der = g.endsWith(QLatin1Char(':'));
        t.lados += QLatin1String(izq && der ? "c" : der ? "r" : izq ? "l" : "");
    }
    t.primera = a;
    t.ultima = b;
    t.fila = n - a <= 1 ? 0 : n - a - 1;
    t.columna = qMin(int(columnas) - 1, columnaEn(linea(n), caracter));
    return t;
}

Escrita alinear(const Leer &linea, const Tabla &t, int n, int caracter)
{
    const Hecha h = escribir(t.filas, t.lados);
    Escrita e{h.texto, 0, 0, true};
    if (n == t.primera + 1) { // en la fila de guiones
        const qsizetype fin = h.texto.indexOf(QLatin1Char('\n'), h.guiones);
        e.cursor = qMin(h.guiones + caracter, int(fin < 0 ? h.texto.size() : fin));
    } else if (n >= t.primera && n <= t.ultima) {
        // En qué letra de su celda está.
        const QString l = linea(n);
        const int fila = n == t.primera ? 0 : n - t.primera - 1, columna = qMin(t.columnas() - 1, columnaEn(l, caracter));
        int i = int(l.indexOf(BARRA)) + 1;
        while (i < l.size() && columnaEn(l, i) < columna)
            ++i;
        while (i < l.size() && l[i].isSpace())
            ++i;
        const auto [donde, largo] = h.celdas[fila][columna];
        e.cursor = donde + qBound(0, caracter - i, largo);
        if (caracter >= l.size() && l.trimmed().endsWith(BARRA)) { // detrás de la última barra
            const qsizetype fin = h.texto.indexOf(QLatin1Char('\n'), donde);
            e.cursor = int(fin < 0 ? h.texto.size() : fin);
        }
    }
    e.ancla = e.cursor;
    return e;
}

Escrita operar(const QString &orden, Tabla t, QList<int> elegidas, bool filtrada)
{
    if (!t.vale())
        return {};
    const int f = t.fila, c = t.columna, n = t.columnas();
    const auto es = [&](const char *s) { return orden == QLatin1String(s); };
    const auto columnaNueva = [&](int en) {
        for (QStringList &x : t.filas)
            x.insert(en, QString());
        t.lados.insert(en, QString());
        return dejar(t, f, en);
    };
    const auto alLado = [&](const char *lado) {
        t.lados[c] = QLatin1String(lado);
        return dejar(t, f, c);
    };
    elegidas.removeAll(0); // el encabezado, no
    if (elegidas.isEmpty() && f > 0)
        elegidas = {f};
    std::sort(elegidas.begin(), elegidas.end());

    if (es("align"))
        return dejar(t, f, c);
    if (es("rowBelow") || es("rowAbove")) {
        // Con un filtro puesto, al final: en medio no se sabría dónde queda.
        const int en = filtrada ? int(t.filas.size()) : es("rowBelow") ? f + 1 : qMax(1, f);
        t.filas.insert(en, vacia(n));
        return dejar(t, en, c);
    }
    if (es("colLeft"))
        return columnaNueva(c);
    if (es("colRight"))
        return columnaNueva(c + 1);
    if (es("duplicateRow")) {
        if (elegidas.isEmpty())
            return {};
        QList<QStringList> copia;
        for (int i : std::as_const(elegidas))
            copia += t.filas[i];
        for (int i = 0; i < copia.size(); ++i)
            t.filas.insert(elegidas.last() + 1 + i, copia[i]);
        return dejar(t, elegidas.last() + int(copia.size()), c);
    }
    if (es("deleteRow")) {
        if (elegidas.isEmpty()) { // en el encabezado: la primera fila pasa a serlo
            if (t.filas.size() < 2)
                return {};
            elegidas = {0};
        }
        for (int i = int(elegidas.size()) - 1; i >= 0; --i)
            t.filas.removeAt(elegidas[i]);
        if (t.filas.isEmpty())
            return {};
        if (t.filas.size() == 1 && elegidas[0] != 0)
            t.filas += vacia(n); // que quede al menos una
        return dejar(t, qMin(elegidas[0], int(t.filas.size()) - 1), c);
    }
    if (es("deleteCol")) {
        if (n < 2)
            return {};
        for (QStringList &x : t.filas)
            x.removeAt(c);
        t.lados.removeAt(c);
        return dejar(t, f, qMin(c, n - 2));
    }
    if (es("moveRowUp") || es("moveRowDown")) {
        const int a = es("moveRowUp") ? f - 1 : f + 1;
        if (f < 1 || a < 1 || a >= t.filas.size())
            return {};
        t.filas.swapItemsAt(f, a);
        return dejar(t, a, c);
    }
    if (es("moveColLeft") || es("moveColRight")) {
        const int a = es("moveColLeft") ? c - 1 : c + 1;
        if (a < 0 || a >= n)
            return {};
        for (QStringList &x : t.filas)
            x.swapItemsAt(c, a);
        t.lados.swapItemsAt(c, a);
        return dejar(t, f, a);
    }
    if (es("sortAsc"))
        return ordenar(t, 1);
    if (es("sortDesc"))
        return ordenar(t, -1);
    if (es("sortToggle")) { // de la A a la Z; si ya lo está, al revés
        bool ya = t.filas.size() > 2;
        for (int i = 2; i < t.filas.size() && ya; ++i)
            ya = comparar(t.filas[i - 1][c], t.filas[i][c]) <= 0;
        return ordenar(t, ya ? -1 : 1);
    }
    if (es("transpose")) {
        // La primera columna pasa a ser el encabezado; las que quedan con solo números van a la derecha.
        QList<QStringList> filas;
        for (int j = 0; j < n; ++j) {
            QStringList x;
            for (const QStringList &y : std::as_const(t.filas))
                x += y[j];
            filas += x;
        }
        QStringList lados{t.lados[0]};
        for (int i = 1; i < filas[0].size(); ++i) {
            bool todos = true, alguno = false;
            for (int k = 1; k < filas.size(); ++k) {
                alguno |= !filas[k][i].isEmpty();
                todos &= filas[k][i].isEmpty() || numero(filas[k][i]);
            }
            lados += QLatin1String(todos && alguno ? "r" : "");
        }
        t.filas = filas;
        t.lados = lados;
        return dejar(t, c, f);
    }
    if (es("alignLeft"))
        return alLado("l");
    if (es("alignCenter"))
        return alLado("c");
    if (es("alignRight"))
        return alLado("r");
    if (es("alignNone"))
        return alLado("");
    return {};
}

Escrita celdaSiguiente(Tabla t, int paso, const QSet<int> &ocultas)
{
    int f = t.fila, c = t.columna + paso;
    if (c >= t.columnas() || c < 0) {
        c = paso > 0 ? 0 : t.columnas() - 1;
        do
            f += paso;
        while (ocultas.contains(f));
    }
    if (f < 0)
        return dejar(t, 0, 0, true);
    if (f >= t.filas.size())
        t.filas += vacia(t.columnas()); // en la última celda: fila nueva
    return dejar(t, f, c, true);
}

Escrita filaSiguiente(Tabla t, const QSet<int> &ocultas)
{
    const int f = t.fila;
    int a = f + 1;
    while (ocultas.contains(a))
        ++a;
    const bool ultima = a >= t.filas.size();
    if (ultima && f > 0 && f == t.filas.size() - 1 && std::all_of(t.filas[f].cbegin(), t.filas[f].cend(), [](const QString &s) { return s.isEmpty(); })) {
        // En una última fila vacía: se quita y se sale de la tabla.
        t.filas.removeLast();
        Escrita e{escribir(t.filas, t.lados).texto + QLatin1Char('\n'), 0, 0, true};
        e.ancla = e.cursor = int(e.texto.size());
        return e;
    }
    if (ultima)
        t.filas += vacia(t.columnas());
    return dejar(t, a, t.columna);
}

Escrita rellenar(Tabla t, const QList<QStringList> &filas)
{
    qsizetype n = 0;
    for (const QStringList &f : filas)
        n = qMax(n, f.size());
    const auto columnas = qMax<qsizetype>(t.columnas(), t.columna + n);
    while (t.filas.size() < t.fila + filas.size())
        t.filas += QStringList();
    for (QStringList &f : t.filas)
        while (f.size() < columnas)
            f += QString();
    while (t.lados.size() < columnas)
        t.lados += QString();
    for (int i = 0; i < filas.size(); ++i)
        for (int j = 0; j < filas[i].size(); ++j)
            t.filas[t.fila + i][t.columna + j] = filas[i][j];
    return dejar(t, t.fila + int(filas.size()) - 1, t.columna + int(n) - 1);
}

QString nueva(QList<QStringList> filas)
{
    qsizetype n = 0;
    for (const QStringList &f : std::as_const(filas))
        n = qMax(n, f.size());
    if (filas.size() == 1)
        filas += vacia(int(n));
    return escribir(filas, vacia(int(n))).texto;
}

Tabla parte(const Tabla &t, int fila0, int fila1, int col0, int col1)
{
    Tabla r = t;
    r.filas = t.filas.mid(fila0, fila1 - fila0 + 1);
    for (QStringList &f : r.filas)
        f = f.mid(col0, col1 - col0 + 1);
    r.lados = t.lados.mid(col0, col1 - col0 + 1);
    return r;
}

namespace {

struct Letra { // un trozo de celda con el mismo formato
    QString texto;
    bool negrita = false, cursiva = false, tachado = false, marcado = false;
};

QList<Letra> letras(const QString &celda)
{
    using RE = QRegularExpression;
    static const RE codigo(QStringLiteral("(`+)(.+?)\\1")), wiki(QStringLiteral("!?\\[\\[([^\\]\\n]+?)\\]\\]")), enlace(QStringLiteral("!?\\[([^\\]\\n]*)\\]\\([^)\\n]*\\)")),
        marca(QStringLiteral("(\\*\\*|__|==|~~)(?=\\S)(.+?)(?<=\\S)\\1(?!\\*)|(?<![*\\w])\\*(?![*\\s])([^*]+)(?<!\\s)\\*(?!\\*)|(?<![_\\w])_(?![_\\s])([^_]+)(?<!\\s)_(?![_\\w])"));
    static const RE br(QStringLiteral("<br\\s*/?>"), RE::CaseInsensitiveOption);
    QString s = celda.trimmed();
    s.replace(QStringLiteral("\\|"), QStringLiteral("|")).replace(br, QStringLiteral("\n"));
    // El código, apartado: dentro no hay formato.
    QStringList guardado;
    for (auto m = codigo.match(s); m.hasMatch(); m = codigo.match(s)) {
        guardado += m.captured(2).trimmed();
        s.replace(m.capturedStart(), m.capturedLength(), QChar(0xE000) + QString(QChar(0xE100 + int(guardado.size()) - 1)));
        if (guardado.size() > 2000)
            break;
    }
    for (auto m = wiki.match(s); m.hasMatch(); m = wiki.match(s)) {
        const QString d = m.captured(1);
        s.replace(m.capturedStart(), m.capturedLength(), d.contains(BARRA) ? d.section(BARRA, 1) : d);
    }
    s.replace(enlace, QStringLiteral("\\1"));
    const auto suelto = [&](QString t) {
        for (int i = 0; i < guardado.size(); ++i)
            t.replace(QChar(0xE000) + QString(QChar(0xE100 + i)), guardado[i]);
        return t;
    };
    std::function<QList<Letra>(const QString &, Letra)> partir = [&](const QString &t, Letra como) {
        QList<Letra> r;
        qsizetype p = 0;
        const auto poner = [&](const QString &x) {
            if (!x.isEmpty()) {
                Letra l = como;
                l.texto = suelto(x);
                r += l;
            }
        };
        for (auto it = marca.globalMatch(t); it.hasNext();) {
            const auto m = it.next();
            poner(t.mid(p, m.capturedStart() - p));
            Letra l = como;
            const QString q = m.captured(1);
            (q == QLatin1String("==") ? l.marcado : q == QLatin1String("~~") ? l.tachado : q.isEmpty() ? l.cursiva : l.negrita) = true;
            r += partir(!q.isEmpty() ? m.captured(2) : m.captured(3).isEmpty() ? m.captured(4) : m.captured(3), l);
            p = m.capturedEnd();
        }
        poner(t.mid(p));
        return r;
    };
    return partir(s, {});
}

} // namespace

QString sinFormato(const QString &celda)
{
    QString r;
    for (const Letra &l : letras(celda))
        r += l.texto;
    return r.trimmed();
}

QString paraExcel(const Tabla &t)
{
    static const QRegularExpression raro(QStringLiteral("[\\t\\n\"]"));
    QStringList lineas;
    for (const QStringList &f : t.filas) {
        QStringList celdas;
        for (const QString &x : f) {
            QString c = sinFormato(x);
            celdas += c.contains(raro) ? QLatin1Char('"') + c.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"') : c;
        }
        lineas += celdas.join(QLatin1Char('\t'));
    }
    return lineas.join(QLatin1Char('\n'));
}

QString paraExcelHtml(const Tabla &t)
{
    QString h = QStringLiteral("<html><head><meta charset=\"utf-8\"></head><body><table>");
    for (const QStringList &f : t.filas) {
        h += QStringLiteral("<tr>");
        for (const QString &x : f) {
            const QString plano = sinFormato(x);
            // Lo que empieza como una fórmula sin serlo va como texto.
            static const QString formulas = QStringLiteral("=+-@");
            const bool texto = !plano.isEmpty() && formulas.contains(plano[0]) && !numero(plano);
            h += texto ? QStringLiteral("<td style=\"mso-number-format:'\\@'\">") : QStringLiteral("<td>");
            for (const Letra &l : letras(x)) {
                QString s = l.texto.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br style=\"mso-data-placement:same-cell\">"));
                if (l.negrita)
                    s = QStringLiteral("<b>") + s + QStringLiteral("</b>");
                if (l.cursiva)
                    s = QStringLiteral("<i>") + s + QStringLiteral("</i>");
                if (l.tachado)
                    s = QStringLiteral("<s>") + s + QStringLiteral("</s>");
                if (l.marcado)
                    s = QStringLiteral("<span style=\"background:#ffff00\">") + s + QStringLiteral("</span>");
                h += s;
            }
            h += QStringLiteral("</td>");
        }
        h += QStringLiteral("</tr>");
    }
    return h + QStringLiteral("</table></body></html>");
}

static QList<QStringList> crudo(const QString &texto, QChar separador)
{
    QList<QStringList> filas;
    QStringList fila;
    QString celda;
    bool comillas = false;
    const QChar com = QLatin1Char('"');
    for (qsizetype i = 0; i < texto.size(); ++i) {
        const QChar c = texto[i];
        if (comillas) {
            if (c == com && i + 1 < texto.size() && texto[i + 1] == com) {
                celda += com;
                ++i;
            } else if (c == com) {
                comillas = false;
            } else {
                celda += c;
            }
        } else if (c == com && celda.isEmpty()) {
            comillas = true;
        } else if (c == separador) {
            fila += celda;
            celda.clear();
        } else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
            if (c == QLatin1Char('\r') && i + 1 < texto.size() && texto[i + 1] == QLatin1Char('\n'))
                ++i;
            fila += celda;
            filas += fila;
            fila.clear();
            celda.clear();
        } else {
            celda += c;
        }
    }
    if (!celda.isEmpty() || !fila.isEmpty()) {
        fila += celda;
        filas += fila;
    }
    return filas;
}

static QList<QStringList> limpias(QList<QStringList> filas)
{
    for (QStringList &f : filas)
        for (QString &c : f)
            c = limpiar(c);
    return filas;
}

QList<QStringList> deTabulado(const QString &texto, QChar separador)
{
    return limpias(crudo(texto, separador));
}

QList<QStringList> deCsv(const QString &texto)
{
    static const QRegularExpression fin(QStringLiteral("\\n+$")),
        otro(QStringLiteral(R"(^\s*(?:```|~~~|#|[-*+]\s|>))"), QRegularExpression::MultilineOption);
    QString plano = texto;
    plano.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n')).remove(fin);
    if (!plano.contains(QLatin1Char('\n')) || esFila(plano) || plano.contains(otro))
        return {};
    for (const char s : {';', '\t', ','}) {
        const QList<QStringList> filas = crudo(plano, QLatin1Char(s));
        if (filas.size() < 2 || filas[0].size() < 2 || !std::all_of(filas.begin(), filas.end(), [&](const QStringList &f) { return f.size() == filas[0].size(); }))
            continue;
        // Una frase con comas no es CSV: allí casi todas llevan un espacio detrás.
        if (s == ',' && plano.count(QStringLiteral(", ")) > plano.count(QLatin1Char(',')) * 0.3)
            continue;
        return limpias(filas);
    }
    return {};
}

QList<QStringList> deHtml(const QString &html)
{
    if (!html.contains(QLatin1String("<table"), Qt::CaseInsensitive))
        return {};
    SinImagenes d;
    d.setUndoRedoEnabled(false);
    d.setHtml(html);
    const QTextTable *t = primeraTabla(d.rootFrame());
    if (!t)
        return {};
    QList<QStringList> filas;
    for (int i = 0; i < t->rows(); ++i) {
        QStringList f;
        for (int j = 0; j < t->columns(); ++j) {
            const QTextTableCell c = t->cellAt(i, j);
            QString s;
            if (c.row() == i && c.column() == j) { // las combinadas, solo en su primer hueco
                QTextCursor q = c.firstCursorPosition();
                q.setPosition(c.lastCursorPosition().position(), QTextCursor::KeepAnchor);
                s = q.selectedText();
                s.replace(QChar::ParagraphSeparator, QLatin1Char('\n')).replace(QChar::LineSeparator, QLatin1Char('\n')).remove(QChar::ObjectReplacementCharacter);
            }
            f += limpiar(s);
        }
        filas += f;
    }
    // Excel pone a veces filas y columnas vacías al final.
    const auto hueca = [](const QStringList &f) { return std::all_of(f.begin(), f.end(), [](const QString &s) { return s.isEmpty(); }); };
    while (filas.size() > 1 && hueca(filas.last()))
        filas.removeLast();
    while (filas[0].size() > 1 && std::all_of(filas.cbegin(), filas.cend(), [](const QStringList &f) { return f.last().isEmpty(); }))
        for (QStringList &f : filas)
            f.removeLast();
    return filas;
}

bool cuadra(const QString &linea, const QString &filtro)
{
    const QStringList celdas = partir(linea);
    return std::all_of(celdas.begin(), celdas.end(), [](const QString &c) { return c.isEmpty(); })
        || sinTildes(celdas.join(QLatin1Char(' '))).contains(sinTildes(filtro));
}

} // namespace tablas
