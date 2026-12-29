#include "ordenes.h"

#include <QDate>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace ordenes {

namespace {

using RE = QRegularExpression;
constexpr auto U = RE::UseUnicodePropertiesOption;
const QChar Salto = QLatin1Char('\n');

bool vacia(const QString &l) { return QStringView(l).trimmed().isEmpty(); }

QString sinFinal(QString l)
{
    while (!l.isEmpty() && l.back().isSpace())
        l.chop(1);
    return l;
}

struct Bloque {
    bool vacio;
    QStringList lineas;
};

// Trozos de líneas no vacías separados por líneas vacías.
QList<Bloque> bloques(const QString &texto)
{
    QList<Bloque> r;
    for (const QString &l : texto.split(Salto)) {
        const bool v = vacia(l);
        if (!r.isEmpty() && r.last().vacio == v)
            r.last().lineas += l;
        else
            r.append({v, {l}});
    }
    return r;
}

// La marca de lista, tarea o cita del principio.
qsizetype marca(const QString &l)
{
    static const RE re(QStringLiteral(R"(^\s*(?:>\s*)*(?:[-*+]\s+(?:\[[ xX]\]\s+)?|[0-9]+[.)]\s+)?)"), U);
    return re.match(l).capturedLength();
}

int fechaDe(const QString &linea, int anio) // AAAAMMDD, o 0
{
    static const RE iso(QStringLiteral("^([0-9]{4})-([0-9]{1,2})-([0-9]{1,2})(?![0-9])")), corta(QStringLiteral("^([0-9]{1,2})[/.-]([0-9]{1,2})(?:[/.-]([0-9]{4}|[0-9]{2}))?(?![0-9/])"));
    const QString resto = linea.mid(marca(linea));
    int a = 0, m = 0, d = 0;
    if (const auto x = iso.match(resto); x.hasMatch()) {
        a = x.captured(1).toInt();
        m = x.captured(2).toInt();
        d = x.captured(3).toInt();
    } else if (const auto y = corta.match(resto); y.hasMatch()) {
        d = y.captured(1).toInt();
        m = y.captured(2).toInt();
        a = y.captured(3).isEmpty() ? anio : y.captured(3).toInt();
        if (a < 100)
            a += 2000;
    }
    return m >= 1 && m <= 12 && d >= 1 && d <= 31 ? a * 10000 + m * 100 + d : 0;
}

int sangria(const QString &l)
{
    int n = 0;
    for (const QChar c : l) {
        if (!c.isSpace())
            break;
        n += c == QLatin1Char('\t') ? 4 : 1;
    }
    return n;
}

// Lo que pesa cada carácter al ordenar: espacios, signos, cifras y letras.
int peso(QChar c)
{
    static const QString signos = QStringLiteral("_-–—,;:!¡?¿.…·'‘’\"“”«»()[]{}§¶@*/\\&#%`´^¨°©®+±÷×<=>|¬~¤¢$£¥€");
    if (c.isSpace())
        return 0;
    if (const auto i = signos.indexOf(c); i >= 0)
        return 1 + int(i);
    if (c.isDigit())
        return 1000;
    if (!c.isLetter())
        return 900;
    return c == QChar(0xF1) ? 2000 + 2 * 'n' + 1 : 2000 + 2 * c.unicode();
}

QString clave(const QString &s)
{
    QString r;
    r.reserve(s.size());
    for (const QChar c : s.normalized(QString::NormalizationForm_C).toLower()) {
        if (c == QChar(0xF1)) {
            r += c;
            continue;
        }
        const bool ligadura = c.unicode() >= 0xFB00 && c.unicode() <= 0xFB06;
        for (const QChar d : ligadura ? QString(c).normalized(QString::NormalizationForm_KD) : c.decompositionTag() == QChar::Canonical ? QString(c).normalized(QString::NormalizationForm_D) : QString(c))
            if (d.category() != QChar::Mark_NonSpacing && d != QChar(0xAD))
                r += d;
    }
    return r;
}

} // namespace

int comparar(const QString &una, const QString &otra)
{
    const QString a = clave(una), b = clave(otra);
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            const auto numero = [](const QString &s, qsizetype &p) {
                while (p < s.size() && s[p].digitValue() == 0)
                    ++p;
                const qsizetype desde = p;
                while (p < s.size() && s[p].isDigit())
                    ++p;
                return QStringView(s).mid(desde, p - desde);
            };
            const QStringView x = numero(a, i), y = numero(b, j);
            if (x.size() != y.size())
                return x.size() < y.size() ? -1 : 1;
            if (const int n = x.compare(y))
                return n;
            continue;
        }
        if (const int n = peso(a[i]) - peso(b[j]))
            return n;
        ++i;
        ++j;
    }
    return int((a.size() - i > 0) - (b.size() - j > 0));
}

QString unirLineas(const QString &texto)
{
    const QStringList ls = texto.split(Salto);
    QString r = sinFinal(ls.first());
    for (qsizetype i = 1; i < ls.size(); ++i)
        if (const QString t = ls[i].trimmed(); !t.isEmpty())
            r += QLatin1Char(' ') + t;
    return r;
}

QString unirParrafos(const QString &texto)
{
    QStringList r;
    for (const Bloque &b : bloques(texto))
        r += b.vacio ? b.lineas.join(Salto) : unirLineas(b.lineas.join(Salto));
    return r.join(Salto);
}

QString quitarVacias(const QString &texto)
{
    QStringList l = texto.split(Salto);
    l.removeIf([](const QString &x) { return vacia(x); });
    return l.join(Salto);
}

QString ordenar(const QString &texto, const QString &modo, int anio)
{
    struct Elemento {
        QStringList lineas;
        QString clave;
        int fecha;
    };
    const bool porFecha = modo.startsWith(QLatin1String("fecha")), alReves = modo == QLatin1String("za") || modo == QLatin1String("fecha-desc");
    if (!anio)
        anio = QDate::currentDate().year();
    QStringList r;
    for (const Bloque &b : bloques(texto)) {
        if (b.vacio) {
            r += b.lineas;
            continue;
        }
        int base = sangria(b.lineas.first());
        for (const QString &l : b.lineas)
            base = qMin(base, sangria(l));
        QList<Elemento> els;
        for (const QString &l : b.lineas) {
            if (!els.isEmpty() && sangria(l) > base)
                els.last().lineas += l;
            else
                els.append({{l}, l.mid(marca(l)).trimmed(), porFecha ? fechaDe(l, anio) : 0});
        }
        std::stable_sort(els.begin(), els.end(), [&](const Elemento &x, const Elemento &y) {
            if (!porFecha)
                return alReves ? comparar(x.clave, y.clave) > 0 : comparar(x.clave, y.clave) < 0;
            if (!x.fecha || !y.fecha)
                return x.fecha && !y.fecha; // sin fecha, al final
            return alReves ? x.fecha > y.fecha : x.fecha < y.fecha;
        });
        for (const Elemento &e : std::as_const(els))
            r += e.lineas;
    }
    return r.join(Salto);
}

QString comillas(const QString &texto, bool espanolas)
{
    static const RE yaml(QStringLiteral("\\A---\\n[\\s\\S]*?\\n---(?=\\n|\\z)"), U),
        aparte(QStringLiteral(R"(^(`{3,}|~{3,})[^\n]*\n[\s\S]*?(?:\n\1[^\n]*|\z)|`[^`\n]+`|\[\[[^\]\n]*\]\]|\]\([^)\n]*\)|<[^>\n]+>|https?://\S+)"), RE::MultilineOption),
        inglesas(QStringLiteral("“([^”\\n]*)”")), latinas(QStringLiteral("«([^»\\n]*)»")),
        rectas(QStringLiteral("(^|[\\s(\\[¿¡—–-])\"([^\"\\n]+?)\"(?=$|[\\s.,;:!?)\\]…—–-])"), RE::MultilineOption | U);
    const QString a = espanolas ? QStringLiteral("«") : QStringLiteral("\""), c = espanolas ? QStringLiteral("»") : QStringLiteral("\"");
    const auto cambiar = [&](QString t) {
        return t.replace(inglesas, a + QStringLiteral("\\1") + c).replace(latinas, a + QStringLiteral("\\1") + c).replace(rectas, QStringLiteral("\\1") + a + QStringLiteral("\\2") + c);
    };
    qsizetype pos = yaml.match(texto).capturedLength();
    QString r = texto.left(pos);
    const QString cuerpo = texto.mid(pos);
    pos = 0;
    for (auto it = aparte.globalMatch(cuerpo); it.hasNext();) {
        const auto m = it.next();
        r += cambiar(cuerpo.mid(pos, m.capturedStart() - pos)) + m.captured();
        pos = m.capturedEnd();
    }
    return r + cambiar(cuerpo.mid(pos));
}

QString anadido(const QString &texto, const QString &bloque, bool alFinal)
{
    static const RE bordes(QStringLiteral("\\A\\n+|\\n+\\z")), yaml(QStringLiteral("\\A---[ \\t]*\\n[\\s\\S]*?\\n---[ \\t]*(?:\\n|\\z)"));
    QString b = bloque;
    b.remove(bordes);
    if (vacia(texto))
        return b + Salto;
    if (alFinal)
        return sinFinal(texto) + QStringLiteral("\n\n") + b + Salto;
    const qsizetype en = yaml.match(texto).capturedLength();
    qsizetype sigue = en;
    while (sigue < texto.size() && texto[sigue].isSpace())
        ++sigue;
    return texto.left(en) + (en > 0 && texto[en - 1] != Salto ? QStringLiteral("\n") : QString()) + b + QStringLiteral("\n\n") + texto.mid(sigue);
}

bool pareceDePdf(const QString &texto)
{
    static const RE partida(QStringLiteral("\\p{Ll}{2,}-\\n\\s*\\p{Ll}"), U), md(QStringLiteral("^\\s*(?:[-*+]\\s|[0-9]+[.)]\\s|#|\\||>|```)"), U), md2(QStringLiteral("^\\s*(?:[-*+]\\s|[0-9]+[.)]\\s|#|\\|)"), U),
        acaba(QStringLiteral("[.?!:;…»\")\\]]$")), sigue(QStringLiteral("^\\s*\\p{Ll}"), U);
    QStringList ls = texto.split(Salto);
    if (ls.size() < 3)
        return false;
    for (QString &l : ls)
        l = sinFinal(l);
    if (partida.match(texto).hasMatch())
        return true;
    const auto cuantas = [&](const RE &re) { return std::count_if(ls.cbegin(), ls.cend(), [&](const QString &l) { return re.match(l).hasMatch(); }); };
    if (cuantas(md) && cuantas(md2) * 3 > ls.size())
        return false; // Markdown de verdad
    int cortadas = 0, llenas = 0;
    for (qsizetype i = 0; i + 1 < ls.size(); ++i) {
        if (vacia(ls[i]) || vacia(ls[i + 1]))
            continue;
        ++llenas;
        cortadas += !acaba.match(ls[i]).hasMatch() && sigue.match(ls[i + 1]).hasMatch();
    }
    return llenas >= 2 && cortadas * 2 >= llenas;
}

Limpio limpiarPdf(const QString &original, bool quitarPaginas, const QHash<int, bool> &decisiones)
{
    static const RE pagina(QStringLiteral("^\\s*(?:[-–—]\\s*)?[0-9]{1,4}(?:\\s*[-–—])?\\s*$"), U), compuesta(QStringLiteral("\\p{L}+-\\p{L}+"), U),
        bloque(QStringLiteral("^\\s*(?:[-*+•▪◦]\\s|[0-9]+[.)]\\s|[a-z][.)]\\s|#{1,6}\\s|>|\\||```)"), U), guion(QStringLiteral("(\\p{L}+)-$"), U), letras(QStringLiteral("^\\p{L}+"), U),
        finFrase(QStringLiteral("[.?!:…»\")]$")), empieza(QStringLiteral("^[\\p{Lu}¿¡«\"“(0-9]"), U), huecos(QStringLiteral("([^\\s]) {2,}"), U), antes(QStringLiteral(" +([,.;:!?)\\]»…])")),
        despues(QStringLiteral("([(¿¡«\\[]) +")), saltos(QStringLiteral("\\n{3,}"));
    QString t = original;
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), Salto);
    for (const ushort c : {0x00A0, 0x2007, 0x202F})
        t.replace(QChar(c), QLatin1Char(' '));
    const std::pair<ushort, const char *> ligaduras[] = {{0xFB00, "ff"}, {0xFB01, "fi"}, {0xFB02, "fl"}, {0xFB03, "ffi"}, {0xFB04, "ffl"}, {0xFB05, "st"}, {0xFB06, "st"}};
    for (const auto &[c, s] : ligaduras)
        t.replace(QChar(c), QLatin1String(s));
    t.remove(QChar(0x00AD));
    QStringList ls = t.split(Salto);
    for (QString &l : ls)
        while (l.endsWith(QLatin1Char(' ')) || l.endsWith(QLatin1Char('\t')))
            l.chop(1);
    if (quitarPaginas)
        ls.removeIf([](const QString &l) { return pagina.match(l).hasMatch(); });
    QList<qsizetype> largos;
    for (const QString &l : std::as_const(ls))
        if (!vacia(l))
            largos += l.size();
    std::sort(largos.begin(), largos.end());
    const double tipico = largos.isEmpty() ? 80 : double(largos[largos.size() * 3 / 4]);
    QSet<QString> compuestas;
    for (auto it = compuesta.globalMatch(t); it.hasNext();)
        compuestas += it.next().captured().toLower();

    Limpio r;
    QString &s = r.texto;
    s = ls.value(0);
    for (qsizetype i = 1; i < ls.size(); ++i) {
        const QString &a = ls[i - 1], &b = ls[i];
        if (vacia(a) || vacia(b) || bloque.match(b).hasMatch()) {
            s += Salto + b;
            continue;
        }
        const QString bt = b.trimmed();
        if (const auto g = guion.match(a), l = letras.match(bt); g.hasMatch() && l.hasMatch()) {
            const QString con = g.captured(1) + QLatin1Char('-') + l.captured();
            const bool mayuscula = bt.front().category() == QChar::Letter_Uppercase;
            bool unir = !mayuscula; // con mayúscula detrás, lo normal es que el guion sea de verdad
            if (mayuscula || compuestas.contains(con.toLower())) {
                unir = decisiones.value(int(r.dudas.size()), unir);
                r.dudas.append({con, g.captured(1) + l.captured(), unir});
            }
            if (unir)
                s.chop(1);
            s += bt;
            continue;
        }
        // Fin de párrafo: acaba la frase, es bastante más corta que las demás y la siguiente empieza una.
        if (finFrase.match(a).hasMatch() && double(a.size()) < tipico * 0.8 && empieza.match(bt).hasMatch()) {
            s += QStringLiteral("\n\n") + b;
            continue;
        }
        s += QLatin1Char(' ') + bt;
    }
    s.replace(huecos, QStringLiteral("\\1 ")).replace(antes, QStringLiteral("\\1")).replace(despues, QStringLiteral("\\1")).replace(saltos, QStringLiteral("\n\n"));
    return r;
}

} // namespace ordenes
