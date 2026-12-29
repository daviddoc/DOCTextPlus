#include "colores.h"
#include "tema.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextDocument>

using RE = QRegularExpression;

ColoresDeCodigo *ColoresDeCodigo::para(const QString &nombre, QTextDocument *documento)
{
    static const QHash<QString, Clase> clases{
        {QStringLiteral("csv"), Csv}, {QStringLiteral("tsv"), Csv}, {QStringLiteral("html"), Marcas}, {QStringLiteral("htm"), Marcas}, {QStringLiteral("xml"), Marcas}, {QStringLiteral("svg"), Marcas},
        {QStringLiteral("css"), Css}, {QStringLiteral("json"), Json}, {QStringLiteral("jsonc"), Json}, {QStringLiteral("json5"), Json}, {QStringLiteral("yaml"), Yaml}, {QStringLiteral("yml"), Yaml},
        {QStringLiteral("toml"), Ini}, {QStringLiteral("ini"), Ini}, {QStringLiteral("cfg"), Ini}, {QStringLiteral("conf"), Ini}, {QStringLiteral("py"), Python},
        {QStringLiteral("js"), Codigo}, {QStringLiteral("mjs"), Codigo}, {QStringLiteral("cjs"), Codigo}, {QStringLiteral("ts"), Codigo}, {QStringLiteral("sh"), Guion}, {QStringLiteral("ps1"), Guion}, {QStringLiteral("sql"), Sql}};
    const auto it = clases.constFind(nombre.mid(nombre.lastIndexOf(QLatin1Char('.')) + 1).toLower());
    return it == clases.cend() ? nullptr : new ColoresDeCodigo(*it, documento);
}

ColoresDeCodigo::ColoresDeCodigo(Clase clase, QTextDocument *documento)
    : QSyntaxHighlighter(documento)
    , m_clase(clase)
{
    ponerColores();
    connect(Tema::actual(), &Tema::cambio, this, [this] {
        ponerColores();
        rehighlight();
    });
}

void ColoresDeCodigo::ponerColores()
{
    const Tema *t = Tema::actual();
    const bool claro = t->claro();
    m_tenue.setForeground(t->tenue());
    m_clave.setForeground(t->acento());
    m_texto.setForeground(t->positivo());
    m_numero.setForeground(t->neutro());
    m_nombre.setForeground(t->enlace());
    m_etiqueta.setForeground(t->acento());
    m_etiqueta.setFontWeight(QFont::Bold);
    const char *oscuros[] = {"#7ab8ff", "#ffb07a", "#7fd992", "#d9a0ee", "#ff9db4", "#6fd3df"}, *claros[] = {"#1f62b8", "#b34708", "#1f7a33", "#7f2c95", "#a81f50", "#0a6b79"};
    for (int i = 0; i < 6; ++i) {
        m_columnas[i].setForeground(QColor(QLatin1String(claro ? claros[i] : oscuros[i])));
        m_titulos[i] = m_columnas[i];
        m_titulos[i].setFontWeight(QFont::Bold);
    }
}

QChar ColoresDeCodigo::separador(const QString &linea)
{
    int n[3] = {0, 0, 0};
    const QChar cual[3] = {QLatin1Char(','), QLatin1Char(';'), QLatin1Char('\t')};
    bool comillas = false;
    for (const QChar c : linea) {
        if (c == QLatin1Char('"'))
            comillas = !comillas;
        for (int i = 0; i < 3 && !comillas; ++i)
            n[i] += c == cual[i];
    }
    int mejor = 0;
    for (int i = 1; i < 3; ++i)
        if (n[i] > n[mejor])
            mejor = i;
    return cual[mejor];
}

void ColoresDeCodigo::highlightBlock(const QString &texto)
{
    setCurrentBlockState(Normal);
    if (texto.size() > 20000)
        return; // una línea así (un JSON entero en una) tarda demasiado
    switch (m_clase) {
    case Csv: csv(texto); break;
    case Marcas: marcas(texto); break;
    case Yaml: yaml(texto); break;
    default: codigo(texto);
    }
}

// El estado de cada línea: si acaba dentro de unas comillas, y en qué columna.
void ColoresDeCodigo::csv(const QString &t)
{
    const QChar sep = separador(document()->firstBlock().text());
    const bool titulos = currentBlock().blockNumber() == 0;
    const int antes = previousBlockState();
    bool dentro = antes >= 100;
    int col = dentro ? antes - 100 : 0;
    qsizetype a = 0;
    const auto cerrar = [&](qsizetype b) { pintar(a, b, titulos ? m_titulos[col % 6] : m_columnas[col % 6]); };
    for (qsizetype i = 0; i < t.size(); ++i) {
        if (t[i] == QLatin1Char('"')) {
            dentro = !dentro; // dos seguidas dentro de un campo: sale y vuelve a entrar
        } else if (!dentro && t[i] == sep) {
            cerrar(i);
            pintar(i, i + 1, m_tenue);
            a = i + 1;
            ++col;
        }
    }
    cerrar(t.size());
    if (dentro)
        setCurrentBlockState(100 + qMin(col, 5000));
}

void ColoresDeCodigo::marcas(const QString &t)
{
    int estado = qMax(0, previousBlockState());
    qsizetype i = 0;
    const auto n = t.size();
    while (i < n) {
        qsizetype j = i;
        if (estado == Comentario) {
            j = t.indexOf(QLatin1String("-->"), i);
            pintar(i, j < 0 ? n : j + 3, m_tenue);
            estado = j < 0 ? Comentario : Normal;
            i = j < 0 ? n : j + 3;
        } else if (estado == EnComillas || estado == EnComillasSimples) { // el valor de un atributo
            j = t.indexOf(QLatin1Char(estado == EnComillas ? '"' : '\''), i);
            pintar(i, j < 0 ? n : j + 1, m_texto);
            estado = j < 0 ? estado : int(Etiqueta);
            i = j < 0 ? n : j + 1;
        } else if (estado == Etiqueta) {
            const QChar x = t[i];
            if (x == QLatin1Char('>')) {
                pintar(i, i + 1, m_tenue);
                estado = Normal;
                ++i;
            } else if (x == QLatin1Char('"') || x == QLatin1Char('\'')) {
                j = t.indexOf(x, i + 1);
                pintar(i, j < 0 ? n : j + 1, m_texto);
                estado = j >= 0 ? int(Etiqueta) : x == QLatin1Char('"') ? int(EnComillas) : int(EnComillasSimples);
                i = j < 0 ? n : j + 1;
            } else if (x.isLetter() || x == QLatin1Char('_')) {
                while (j < n && (t[j].isLetterOrNumber() || QStringLiteral("_-:.@").contains(t[j])))
                    ++j;
                pintar(i, j, m_nombre);
                i = j;
            } else {
                if (!x.isSpace())
                    pintar(i, i + 1, m_tenue);
                ++i;
            }
        } else if (QStringView(t).mid(i).startsWith(QLatin1String("<!--"))) {
            estado = Comentario;
        } else if (t[i] == QLatin1Char('<') && i + 1 < n && (t[i + 1].isLetter() || QStringLiteral("/!?").contains(t[i + 1]))) {
            for (j = i + 1; j < n && (t[j].isLetterOrNumber() || QStringLiteral("/!?-:_").contains(t[j])); ++j) { }
            pintar(i, i + 1, m_tenue);
            pintar(i + 1, j, m_etiqueta);
            estado = Etiqueta;
            i = j;
        } else if (t[i] == QLatin1Char('&') && (j = t.indexOf(QLatin1Char(';'), i)) > 0 && j - i < 12) {
            pintar(i, j + 1, m_numero);
            i = j + 1;
        } else {
            ++i;
        }
    }
    setCurrentBlockState(estado);
}

void ColoresDeCodigo::yaml(const QString &t)
{
    static const RE clave(QStringLiteral("^(\\s*(?:- +)*)((?:\"[^\"]*\"|'[^']*'|[^\\s#\"'\\-][^:#]*|-[^\\s:#][^:#]*))(:)(?=\\s|$)")), guion(QStringLiteral("^\\s*(- +|-$)+")),
        numero(QStringLiteral("^\\s*(-?\\d[\\d.,:eE_-]*|true|false|yes|no|null|~)\\s*(#.*)?$"), RE::CaseInsensitiveOption);
    if (t.startsWith(QLatin1String("---")) || t.startsWith(QLatin1String("..."))) {
        pintar(0, t.size(), m_tenue);
        return;
    }
    // Un comentario: «#» al principio o tras un espacio, fuera de comillas.
    qsizetype fin = t.size();
    QChar comillas;
    for (qsizetype i = 0; i < t.size(); ++i) {
        if (!comillas.isNull()) {
            if (t[i] == comillas)
                comillas = QChar();
        } else if ((t[i] == QLatin1Char('"') || t[i] == QLatin1Char('\'')) && (i == 0 || !t[i - 1].isLetterOrNumber())) {
            comillas = t[i];
        } else if (t[i] == QLatin1Char('#') && (i == 0 || t[i - 1].isSpace())) {
            fin = i;
            break;
        }
    }
    qsizetype desde = 0;
    if (const auto m = guion.match(t); m.hasMatch()) {
        pintar(0, m.capturedEnd(), m_tenue);
        desde = m.capturedEnd();
    }
    if (const auto m = clave.match(t); m.hasMatch() && m.capturedEnd(3) <= fin) {
        pintar(m.capturedStart(2), m.capturedEnd(2), m_clave);
        pintar(m.capturedStart(3), m.capturedEnd(3), m_tenue);
        desde = m.capturedEnd(3);
    }
    const QString valor = t.mid(desde, fin - desde);
    if (numero.match(valor).hasMatch())
        pintar(desde, fin, m_numero);
    else if (const QString v = valor.trimmed(); v.startsWith(QLatin1Char('"')) || v.startsWith(QLatin1Char('\'')))
        pintar(desde, fin, m_texto);
    pintar(fin, t.size(), m_tenue);
}

void ColoresDeCodigo::codigo(const QString &t)
{
    static const auto lista = [](const char *s) {
        const QStringList l = QString::fromLatin1(s).split(QLatin1Char(' '));
        return QSet<QString>(l.cbegin(), l.cend());
    };
    static const QSet<QString> js = lista("async await break case catch class const continue debugger default delete do else enum export extends finally for from function get if implements import in instanceof interface let new of private protected public return set static super switch this throw try type typeof var void while with yield"),
        py = lista("and as assert async await break class continue def del elif else except finally for from global if import in is lambda match nonlocal not or pass raise return self try while with yield case"),
        guion = lista("if then else elif fi for foreach in do done while until case esac function return local export readonly declare set unset exit break continue echo param begin process end switch try catch finally throw"),
        sql = lista("select from where insert into values update set delete create table view index drop alter add join left right inner outer full on group by order having limit offset union all distinct as and or not null is in like between exists case when then else end primary key foreign references default unique begin commit rollback"),
        valores = lista("true false null none undefined nan infinity");
    const QSet<QString> nada;
    const QSet<QString> &claves = m_clase == Codigo ? js : m_clase == Python ? py : m_clase == Guion ? guion : m_clase == Sql ? sql : nada;
    const bool almohadilla = m_clase == Python || m_clase == Guion || m_clase == Ini, barras = m_clase == Codigo || m_clase == Json || m_clase == Css || m_clase == Sql;

    int estado = qMax(0, previousBlockState());
    bool llaves = estado == Dentro; // en CSS, dentro de { }
    if (llaves)
        estado = Normal;
    const auto n = t.size();
    qsizetype i = 0;
    if (m_clase == Ini)
        if (const QString s = t.trimmed(); s.startsWith(QLatin1Char(';')) || (s.startsWith(QLatin1Char('[')) && s.contains(QLatin1Char(']')))) {
            pintar(0, n, s.startsWith(QLatin1Char(';')) ? m_tenue : m_etiqueta);
            return;
        }
    while (i < n) {
        const QChar x = t[i];
        qsizetype j = i;
        const auto sigue = [&](const char *s) { return QStringView(t).mid(i).startsWith(QLatin1String(s)); };
        if (estado != Normal) { // sigue algo de la línea de antes
            const QLatin1String cierre(estado == Comentario ? "*/" : estado == TextoDoble ? "\"\"\"" : m_clase == Python ? "'''" : "`");
            j = t.indexOf(cierre, i);
            const auto fin = j < 0 ? n : j + cierre.size();
            pintar(i, fin, estado == Comentario ? m_tenue : m_texto);
            if (j >= 0)
                estado = Normal;
            i = fin;
        } else if ((almohadilla && x == QLatin1Char('#')) || (m_clase == Codigo && sigue("//")) || (m_clase == Json && sigue("//")) || (m_clase == Sql && sigue("--"))) {
            pintar(i, n, m_tenue);
            i = n;
        } else if (barras && sigue("/*")) {
            j = t.indexOf(QLatin1String("*/"), i + 2);
            pintar(i, j < 0 ? n : j + 2, m_tenue);
            estado = j < 0 ? Comentario : Normal;
            i = j < 0 ? n : j + 2;
        } else if (m_clase == Python && (sigue("\"\"\"") || sigue("'''"))) {
            j = t.indexOf(QString(3, x), i + 3);
            pintar(i, j < 0 ? n : j + 3, m_texto);
            estado = j >= 0 ? Normal : x == QLatin1Char('"') ? TextoDoble : Texto;
            i = j < 0 ? n : j + 3;
        } else if (x == QLatin1Char('"') || x == QLatin1Char('\'') || (x == QLatin1Char('`') && (m_clase == Codigo || m_clase == Sql))) {
            bool cerrado = false;
            for (j = i + 1; j < n; ++j) {
                if (t[j] == QLatin1Char('\\') && m_clase != Sql && m_clase != Ini) {
                    ++j;
                } else if (t[j] == x) {
                    cerrado = true;
                    break;
                }
            }
            j = qMin(n, j + 1);
            qsizetype k = j;
            while (k < n && t[k].isSpace())
                ++k;
            pintar(i, j, m_clase == Json && k < n && t[k] == QLatin1Char(':') ? m_clave : m_texto); // en JSON, los nombres van aparte
            if (!cerrado && x == QLatin1Char('`') && m_clase == Codigo)
                estado = Texto;
            i = j;
        } else if (m_clase == Css && (x == QLatin1Char('{') || x == QLatin1Char('}'))) {
            llaves = x == QLatin1Char('{');
            pintar(i, i + 1, m_tenue);
            ++i;
        } else if (m_clase == Css && !llaves && !x.isSpace()) { // el selector
            while (j < n && !QStringLiteral("{,}\"'").contains(t[j]) && !QStringView(t).mid(j).startsWith(QLatin1String("/*")))
                ++j;
            j = qMax(j, i + 1);
            pintar(i, j, x == QLatin1Char('@') ? m_numero : m_etiqueta);
            i = j;
        } else if (x.isDigit() || (m_clase == Css && x == QLatin1Char('#'))) {
            for (++j; j < n && (t[j].isLetterOrNumber() || t[j] == QLatin1Char('.') || t[j] == QLatin1Char('_') || t[j] == QLatin1Char('%')); ++j) { }
            pintar(i, j, m_numero);
            i = j;
        } else if (x.isLetter() || QStringLiteral("_$@-").contains(x)) {
            for (++j; j < n && (t[j].isLetterOrNumber() || t[j] == QLatin1Char('_') || (t[j] == QLatin1Char('-') && (m_clase == Css || m_clase == Ini))); ++j) { }
            const QString p = t.mid(i, j - i);
            qsizetype k = j;
            while (k < n && t[k].isSpace())
                ++k;
            const QChar tras = k < n ? t[k] : QChar();
            if (valores.contains(p.toLower()))
                pintar(i, j, m_numero);
            else if (claves.contains(m_clase == Sql || m_clase == Guion ? p.toLower() : p))
                pintar(i, j, m_clave);
            else if ((m_clase == Css && tras == QLatin1Char(':')) || (m_clase == Ini && (tras == QLatin1Char('=') || tras == QLatin1Char(':'))) || (m_clase == Json && tras == QLatin1Char(':')))
                pintar(i, j, m_clave);
            else if ((tras == QLatin1Char('(') && m_clase != Ini) || x == QLatin1Char('$') || x == QLatin1Char('@'))
                pintar(i, j, m_nombre);
            i = j;
        } else {
            ++i;
        }
    }
    setCurrentBlockState(estado == Normal && llaves ? int(Dentro) : estado);
}
