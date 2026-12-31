#include "mazo.h"

#include <QDateTime>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace mazo {

using RE = QRegularExpression;

QString nombreDe(Columna c)
{
    static const QStringList n{QStringLiteral("Pregunta"), QStringLiteral("Opciones (una por línea)"), QStringLiteral("Respuesta correcta"), QStringLiteral("Explicación"), QStringLiteral("Pista"), QStringLiteral("Puntos clave"), QStringLiteral("También válidas (separadas por ;)"), QStringLiteral("Tipo")};
    return n.value(c);
}

int Mazo::de(const QString &clave) const
{
    for (int i = 0; i < cartas.size(); ++i)
        if (cartas[i].clave == clave)
            return i;
    return -1;
}

// ---------- CSV ----------

static QChar separador(const QString &texto)
{
    const QString linea = texto.section(QLatin1Char('\n'), 0, 0);
    QChar mejor = u',';
    int n = -1;
    for (const QChar s : {u',', u';', u'\t'}) {
        int c = 0;
        bool dentro = false;
        for (const QChar ch : linea) {
            if (ch == u'"')
                dentro = !dentro;
            else if (ch == s && !dentro)
                ++c;
        }
        if (c > n) {
            n = c;
            mejor = s;
        }
    }
    return mejor;
}

static QList<Renglon> partir(const QString &t, int desde, QChar sep)
{
    QList<Renglon> r;
    Renglon f;
    Campo c;
    f.a = c.a = desde;
    bool dentro = false;
    const auto campo = [&](int i) { c.b = i; f.campos += c; c = {}; c.a = i + 1; };
    const auto fila = [&](int i) {
        campo(i);
        f.b = i;
        if (std::any_of(f.campos.cbegin(), f.campos.cend(), [](const Campo &x) { return !x.valor.trimmed().isEmpty(); }))
            r += f;
        f = {};
        f.a = i + 1;
    };
    for (int i = desde; i < t.size(); ++i) {
        const QChar x = t[i];
        if (dentro) {
            if (x != u'"')
                c.valor += x;
            else if (i + 1 < t.size() && t[i + 1] == u'"')
                c.valor += t[i++];
            else
                dentro = false;
        } else if (x == u'"' && c.valor.isEmpty()) {
            dentro = true;
        } else if (x == sep) {
            campo(i);
        } else if (x == u'\n') {
            fila(i);
        } else {
            c.valor += x;
        }
    }
    if (f.a < t.size())
        fila(int(t.size()));
    return r;
}

static QString escrito(const QString &v, QChar sep)
{
    const bool comillas = v.contains(u'"') || v.contains(u'\n') || v.contains(sep) || (!v.isEmpty() && (v.front().isSpace() || v.back().isSpace()));
    return comillas ? u'"' + QString(v).replace(QLatin1Char('"'), QLatin1String("\"\"")) + u'"' : v;
}

// ---------- Lo de Anki ----------

static QString sinHtml(const QString &h)
{
    static const RE salto(QStringLiteral("<br\\s*/?>"), RE::CaseInsensitiveOption), cierre(QStringLiteral("</(p|div|li|h[1-6]|tr)>"), RE::CaseInsensitiveOption), marca(QStringLiteral("<[^>]+>")), ent(QStringLiteral("&(?:#(\\d+)|#x([0-9a-f]+)|([a-z]+));"), RE::CaseInsensitiveOption), blancos(QStringLiteral("[ \\t]+\\n")), muchos(QStringLiteral("\\n{3,}"));
    static const QHash<QString, QString> nombres{{QStringLiteral("amp"), QStringLiteral("&")}, {QStringLiteral("lt"), QStringLiteral("<")}, {QStringLiteral("gt"), QStringLiteral(">")}, {QStringLiteral("quot"), QStringLiteral("\"")}, {QStringLiteral("apos"), QStringLiteral("'")}, {QStringLiteral("nbsp"), QStringLiteral(" ")}};
    QString s = QString(h).replace(salto, QStringLiteral("\n")).replace(cierre, QStringLiteral("\n")).remove(marca), r;
    qsizetype p = 0;
    for (auto it = ent.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        r += QStringView(s).mid(p, m.capturedStart() - p);
        p = m.capturedEnd();
        const uint n = m.capturedLength(1) ? m.captured(1).toUInt() : m.captured(2).toUInt(nullptr, 16);
        if (m.capturedLength(3))
            r += nombres.value(m.captured(3).toLower(), m.captured());
        else if (n > 0 && n <= 0x10FFFF)
            r += QString::fromUcs4(reinterpret_cast<const char32_t *>(&n), 1);
    }
    r += QStringView(s).mid(p);
    return r.replace(blancos, QStringLiteral("\n")).replace(muchos, QStringLiteral("\n\n")).trimmed();
}
static QString conHtml(const QString &t) { return QString(t).replace(QLatin1Char('&'), QLatin1String("&amp;")).replace(QLatin1Char('<'), QLatin1String("&lt;")).replace(QLatin1Char('>'), QLatin1String("&gt;")).replace(QLatin1Char('\n'), QLatin1String("<br>")); }

static const RE &prefijo()
{
    static const RE r(QStringLiteral("^\\s*(?:(\\d{1,2})([.)])|([a-hA-H])([.)])|([-*•]))\\s+"));
    return r;
}
static QStringList opcionesDe(const QString &t)
{
    QStringList r;
    for (const QString &l : t.split(QLatin1Char('\n')))
        if (const QString o = QString(l).remove(prefijo()).trimmed(); !o.isEmpty())
            r += o;
    return r;
}
// Con las mismas marcas que llevaban: «1.», «a)», «-» o ninguna.
static QString unir(const QStringList &l, const QString &modelo)
{
    const auto m = prefijo().match(modelo.section(QLatin1Char('\n'), 0, 0));
    QStringList r;
    for (int i = 0; i < l.size(); ++i) {
        if (modelo.trimmed().isEmpty() || m.capturedLength(1))
            r += QString::number(i + 1) + (m.capturedLength(2) ? m.captured(2) : QStringLiteral(".")) + u' ' + l[i];
        else if (m.capturedLength(3))
            r += QChar((m.captured(3)[0].isUpper() ? 'A' : 'a') + i) + m.captured(4) + u' ' + l[i];
        else
            r += (m.capturedLength(5) ? m.captured(5) + u' ' : QString()) + l[i];
    }
    return r.join(QLatin1Char('\n'));
}

// [Pregunta, Opciones, Respuesta correcta, Explicación, Pista], en el orden de sus columnas
static QStringList deAnki(const Renglon &f)
{
    static const RE lista(QStringLiteral("<ol[^>]*>(.*?)</ol>"), RE::CaseInsensitiveOption | RE::DotMatchesEverythingOption), punto(QStringLiteral("<li[^>]*>(.*?)</li>"), RE::CaseInsensitiveOption | RE::DotMatchesEverythingOption),
        detalle(QStringLiteral("<details[^>]*>\\s*<summary[^>]*>.*?</summary>(.*?)</details>"), RE::CaseInsensitiveOption | RE::DotMatchesEverythingOption), negrita(QStringLiteral("<b>(.*?)</b>"), RE::CaseInsensitiveOption | RE::DotMatchesEverythingOption),
        letra(QStringLiteral("^[A-H][.)]\\s+"));
    QString q = f.campos.value(0).valor;
    const QString a = f.campos.value(1).valor;
    QStringList ops;
    QString pista, correcta, explica;
    if (const auto m = lista.match(q); m.hasMatch()) {
        for (auto it = punto.globalMatch(m.captured(1)); it.hasNext();)
            ops += sinHtml(it.next().captured(1));
        q.remove(m.capturedStart(), m.capturedLength());
    }
    if (const auto m = detalle.match(q); m.hasMatch()) {
        pista = sinHtml(m.captured(1));
        q.remove(m.capturedStart(), m.capturedLength());
    }
    if (const auto m = negrita.match(a); m.hasMatch()) {
        correcta = sinHtml(m.captured(1)).remove(letra);
        explica = sinHtml(a.mid(m.capturedEnd()));
    } else {
        correcta = sinHtml(a);
    }
    return {sinHtml(q), unir(ops, {}), correcta, explica, pista};
}
static QString ankiPregunta(const QStringList &v)
{
    QString r = conHtml(v[0]);
    if (const QStringList l = opcionesDe(v[1]); !l.isEmpty()) {
        r += QStringLiteral("<br><ol type=\"A\" style=\"display:inline-block;text-align:left\">");
        for (const QString &o : l)
            r += QStringLiteral("<li>") + conHtml(o) + QStringLiteral("</li>");
        r += QStringLiteral("</ol>");
    }
    return v[4].isEmpty() ? r : r + QStringLiteral("<br><details><summary>Hint</summary>") + conHtml(v[4]) + QStringLiteral("</details>");
}
static QString ankiRespuesta(const QStringList &v)
{
    const QStringList l = opcionesDe(v[1]);
    QString r = conHtml(v[2]);
    if (!l.isEmpty()) {
        QString letra;
        for (int i = 0; i < l.size() && letra.isEmpty(); ++i)
            if (normal(l[i]) == normal(v[2]))
                letra = QChar('A' + i) + QStringLiteral(". ");
        r = QStringLiteral("<b>") + letra + r + QStringLiteral("</b>");
    }
    return v[3].isEmpty() ? r : r + QStringLiteral("<br><br>") + conHtml(v[3]);
}

// ---------- El mazo ----------

QString normal(const QString &s)
{
    static const RE tildes(QStringLiteral("[\\x{0300}-\\x{036f}]")), signos(QStringLiteral("[«»\"“”'’.,;:¡!¿?()]"));
    return s.normalized(QString::NormalizationForm_D).remove(tildes).toLower().remove(signos).simplified();
}
QString idDe(const QString &pregunta)
{
    quint32 h = 2166136261u;
    for (const uint c : normal(pregunta).toUcs4()) {
        h ^= c;
        h *= 16777619u;
    }
    return QString::number(h, 36);
}

static int columnaDe(const QString &c)
{
    static const QList<RE> l = [] {
        QList<RE> r;
        for (const char *x : {"question|pregunta|front|anverso|frente|term|t[eé]rmino|concepto", "options|opciones|choices|alternativas",
                              "correct answer|correct|respuesta correcta|answer|respuesta|back|reverso|definition|definici[oó]n|soluci[oó]n", "rationale|explanation|explicaci[oó]n|justificaci[oó]n|comentario",
                              "hint|pista|ayuda", "key points|puntos clave|ideas clave|claves", "also accepted|tambi[eé]n v[aá]lid[ao]s?|otras respuestas|alternativas v[aá]lidas", "type|tipo"})
            r += RE(QStringLiteral("^(?:") + QString::fromUtf8(x) + QStringLiteral(")$"), RE::CaseInsensitiveOption | RE::UseUnicodePropertiesOption);
        return r;
    }();
    for (int i = 0; i < l.size(); ++i)
        if (l[i].match(c.trimmed()).hasMatch())
            return i;
    return -1;
}

// Las líneas «#…» de delante; dónde acaban, o 0.
static int cabeceraAnki(const QString &t, QStringList *lineas)
{
    int i = 0;
    while (i < t.size() && t[i] == u'#') {
        const auto z = t.indexOf(QLatin1Char('\n'), i);
        lineas->append(t.mid(i, z < 0 ? -1 : z - i));
        i = z < 0 ? int(t.size()) : int(z + 1);
    }
    static const RE propia(QStringLiteral("^#(separator|html|notetype|deck|tags|columns)\\b"), RE::CaseInsensitiveOption);
    return std::any_of(lineas->cbegin(), lineas->cend(), [](const QString &l) { return propia.match(l).hasMatch(); }) ? i : 0;
}

bool puedeSerlo(const QString &archivo, const QString &principio)
{
    const QString e = archivo.section(QLatin1Char('.'), -1).toLower();
    return e == QLatin1String("csv") || e == QLatin1String("tsv") || (e == QLatin1String("txt") && principio.startsWith(QLatin1String("#separator:")));
}

QString Mazo::valor(int fila, int columna) const
{
    if (fila < 0 || fila >= filas.size() || columna < 0)
        return {};
    return anki ? deAnki(filas[fila]).value(columna) : filas[fila].campos.value(columna).valor;
}

Mazo leer(const QString &t)
{
    Mazo m;
    QStringList lineas;
    if (const int i = cabeceraAnki(t, &lineas); i > 0) {
        static const QHash<QString, QChar> nombres{{QStringLiteral("comma"), u','}, {QStringLiteral("semicolon"), u';'}, {QStringLiteral("tab"), u'\t'}, {QStringLiteral("pipe"), u'|'}, {QStringLiteral("space"), u' '}, {QStringLiteral("colon"), u':'}};
        m.sep = separador(t.mid(i));
        for (const QString &l : lineas)
            if (l.startsWith(QLatin1String("#separator:"), Qt::CaseInsensitive)) {
                const QString s = l.mid(11).trimmed();
                m.sep = nombres.value(s.toLower(), s.size() == 1 ? s[0] : m.sep);
            }
        m.filas = partir(t, i, m.sep);
        if (std::none_of(m.filas.cbegin(), m.filas.cend(), [](const Renglon &f) { return f.campos.size() >= 2; }))
            return {};
        m.anki = true;
        m.cabecera = {nombreDe(Pregunta), nombreDe(Opciones), nombreDe(Correcta), nombreDe(Explicacion), nombreDe(Pista)};
        for (int c = 0; c < 5; ++c)
            m.col[c] = c;
    } else {
        m.sep = separador(t);
        m.filas = partir(t, 0, m.sep);
        if (m.filas.isEmpty())
            return {};
        const Renglon cab = m.filas.takeFirst();
        for (const Campo &c : cab.campos) {
            const int k = columnaDe(c.valor);
            if (k >= 0 && m.col[k] < 0)
                m.col[k] = int(m.cabecera.size());
            m.cabecera += c.valor;
        }
        if (m.col[Pregunta] < 0 || m.col[Correcta] < 0)
            return {};
    }
    m.es = true;
    QHash<QString, int> veces;
    static const RE corte(QStringLiteral("\\s*[;|\\n]\\s*")), numero(QStringLiteral("^\\d{1,2}$")), letra(QStringLiteral("^[a-hA-H]$"));
    for (int f = 0; f < m.filas.size(); ++f) {
        const QStringList a = m.anki ? deAnki(m.filas[f]) : QStringList();
        const auto v = [&](Columna c) { return m.col[c] < 0 ? QString() : (m.anki ? a.value(m.col[c]) : m.filas[f].campos.value(m.col[c]).valor).trimmed(); };
        Carta c;
        c.fila = f;
        c.pregunta = v(Pregunta);
        c.opciones = opcionesDe(v(Opciones));
        c.correcta = v(Correcta);
        c.explicacion = v(Explicacion);
        c.pista = v(Pista);
        c.claves = v(Claves);
        c.tambien = v(Tambien).split(corte, Qt::SkipEmptyParts);
        for (int i = 0; i < c.opciones.size() && c.indice < 0; ++i)
            if (normal(c.opciones[i]) == normal(c.correcta))
                c.indice = i;
        if (c.indice < 0 && numero.match(c.correcta).hasMatch())
            c.indice = c.correcta.toInt() - 1;
        if (c.indice < 0 && letra.match(c.correcta).hasMatch())
            c.indice = c.correcta[0].toLower().unicode() - 'a';
        if (c.indice >= c.opciones.size())
            c.indice = -1;
        c.id = idDe(c.pregunta);
        const int n = ++veces[c.id];
        c.clave = n > 1 ? c.id + u'.' + QString::number(n) : c.id;
        m.cartas += c; // también las que aún no tienen pregunta: se están escribiendo
    }
    return m;
}

bool acierta(const Carta &c, const QString &escrita)
{
    const QString r = normal(escrita);
    if (r.isEmpty())
        return false;
    QStringList l = c.tambien;
    l += c.correcta;
    l += c.opciones.value(c.indice);
    return std::any_of(l.cbegin(), l.cend(), [&](const QString &x) { return normal(x) == r; });
}

// ---------- Cambiar ----------

static QString ponerCampo(QString t, const Mazo &m, int fila, int campo, const QString &valor)
{
    const Renglon &f = m.filas[fila];
    if (campo < f.campos.size())
        return t.replace(f.campos[campo].a, f.campos[campo].b - f.campos[campo].a, escrito(valor, m.sep));
    return t.insert(f.b, QString(campo - f.campos.size() + 1, m.sep) + escrito(valor, m.sep));
}

QString cambiar(const QString &texto, const Mazo &m, int fila, int columna, const QString &valor)
{
    if (fila < 0 || fila >= m.filas.size() || columna < 0 || columna >= m.cabecera.size() || m.valor(fila, columna) == valor)
        return texto;
    if (!m.anki)
        return ponerCampo(texto, m, fila, columna, valor);
    QStringList v = deAnki(m.filas[fila]);
    v[columna] = valor;
    QString t = texto; // primero la respuesta, que va detrás: así no se mueve la pregunta
    if (columna == Correcta || columna == Explicacion || columna == Opciones)
        t = ponerCampo(t, m, fila, 1, ankiRespuesta(v));
    return columna == Correcta || columna == Explicacion ? t : ponerCampo(t, m, fila, 0, ankiPregunta(v));
}

QString cambiarOpciones(const QString &texto, const Mazo &m, int fila, const QStringList &opciones)
{
    const Carta *c = nullptr;
    for (const Carta &x : m.cartas)
        if (x.fila == fila)
            c = &x;
    if (!c || m.col[Opciones] < 0 || c->opciones == opciones)
        return texto;
    QString modelo = m.valor(fila, m.col[Opciones]);
    for (int i = 0; modelo.trimmed().isEmpty() && i < m.filas.size(); ++i) // una nueva, como las demás
        modelo = m.valor(i, m.col[Opciones]);
    QString t = cambiar(texto, m, fila, m.col[Opciones], opciones.isEmpty() ? QString() : unir(opciones, modelo));
    if (c->indice >= 0 && opciones.size() == c->opciones.size() && normal(c->opciones[c->indice]) == normal(c->correcta) && !opciones[c->indice].isEmpty() && opciones[c->indice] != c->opciones[c->indice]) {
        const Mazo n = leer(t);
        t = cambiar(t, n, fila, n.col[Correcta], opciones[c->indice]);
    }
    return t;
}

QString anadir(const QString &texto, const Mazo &m)
{
    QString t = texto;
    if (!t.isEmpty() && !t.endsWith(QLatin1Char('\n')))
        t += u'\n';
    if (m.anki)
        return t + QStringLiteral("Pregunta nueva") + m.sep + u'\n';
    QStringList l;
    for (int i = 0; i < m.cabecera.size(); ++i)
        l += i == m.col[Pregunta] ? QStringLiteral("Pregunta nueva") : i == m.col[Tipo] && m.col[Opciones] >= 0 ? QStringLiteral("Multiple choice") : QString();
    return t + l.join(m.sep) + u'\n';
}
QString duplicar(const QString &texto, const Mazo &m, int fila)
{
    if (fila < 0 || fila >= m.filas.size())
        return texto;
    const Renglon &f = m.filas[fila];
    return QString(texto).insert(f.b, u'\n' + texto.mid(f.a, f.b - f.a));
}
QString borrar(const QString &texto, const Mazo &m, int fila)
{
    if (fila < 0 || fila >= m.filas.size())
        return texto;
    const Renglon &f = m.filas[fila];
    return QString(texto).remove(f.a, f.b - f.a + (f.b < texto.size() ? 1 : 0));
}

// ---------- Repaso ----------

constexpr qint64 Minuto = 60000;
static qint64 dia(qint64 t, int mas = 0) { return QDateTime::fromMSecsSinceEpoch(t).date().addDays(mas).startOfDay().toMSecsSinceEpoch(); }

QJsonObject calificar(const QJsonObject &antes, int nota, qint64 ahora)
{
    double e = antes.value(QLatin1String("e")).toDouble(2.5);
    qint64 i = qint64(antes.value(QLatin1String("i")).toDouble());
    int r = antes.value(QLatin1String("r")).toInt(), l = antes.value(QLatin1String("l")).toInt();
    qint64 d = 0;
    const auto redondo = [](double x) { return qint64(std::floor(x + 0.5)); };
    if (nota <= 1) {
        l += r > 0;
        r = 0;
        i = 0;
        e = qMax(1.3, e - 0.2);
        d = ahora + Minuto;
    } else {
        if (nota == 2) {
            i = r == 0 ? 1 : qMax(i + 1, redondo(i * 1.2));
            e = qMax(1.3, e - 0.15);
        } else if (nota == 3) {
            i = r == 0 ? 1 : r == 1 ? 3 : qMax(i + 1, redondo(i * e));
        } else {
            i = r == 0 ? 4 : qMax(i + 2, redondo(i * e * 1.3));
            e += 0.15;
        }
        i = qMin<qint64>(i, 36500);
        ++r;
        d = dia(ahora, int(i));
    }
    QJsonObject s = antes;
    s.insert(QLatin1String("e"), e);
    s.insert(QLatin1String("i"), i);
    s.insert(QLatin1String("r"), r);
    s.insert(QLatin1String("l"), l);
    s.insert(QLatin1String("d"), d);
    s.insert(QLatin1String("v"), ahora);
    return s;
}

QString intervalo(const QJsonObject &estado, int nota, qint64 ahora)
{
    if (nota <= 1)
        return QStringLiteral("un rato");
    const double n = calificar(estado, nota, ahora).value(QLatin1String("i")).toDouble();
    const auto corto = [](double x, int dec) {
        QString s = QString::number(x, 'f', dec).replace(QLatin1Char('.'), QLatin1Char(','));
        return s.endsWith(QLatin1String(",0")) ? s.chopped(2) : s;
    };
    if (n < 30)
        return n == 1 ? QStringLiteral("1 día") : QStringLiteral("%1 días").arg(n);
    const QString s = n < 365 ? corto(n / 30, n < 60 ? 1 : 0) : corto(n / 365, 1);
    return s + (n < 365 ? (s == QLatin1String("1") ? QStringLiteral(" mes") : QStringLiteral(" meses")) : (s == QLatin1String("1") ? QStringLiteral(" año") : QStringLiteral(" años")));
}

Situacion situacion(const QJsonObject &s, qint64 ahora)
{
    if (s.isEmpty())
        return Nueva;
    if (s.value(QLatin1String("r")).toInt() == 0)
        return Aprendiendo;
    return s.value(QLatin1String("d")).toDouble() < double(dia(ahora, 1)) ? Repasar : Aprendida;
}

} // namespace mazo
