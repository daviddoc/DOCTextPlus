#include "texto.h"
#include "red.h"

#include <QHash>
#include <QRegularExpression>
#include <QUrl>
#include <QFile>

#include <array>

#include <memory>

namespace {

bool esDiacritico(QChar c)
{
    switch (c.unicode()) {
    case 0x5e: case 0x60: case 0xa8: case 0xaf: case 0xb4: case 0xb7: case 0xb8:
        return true;
    default:
        return c.category() == QChar::Mark_NonSpacing || (c.unicode() >= 0x2b0 && c.unicode() <= 0x2ff);
    }
}

QString reducir(QChar c)
{
    QString salida;
    const QString partes = QString(c).normalized(QString::NormalizationForm_D);
    for (QChar p : partes)
        if (!esDiacritico(p))
            salida += p;
    return salida.toLower();
}

// Las letras latinas (casi todo el texto) van por tabla. 0: se quita.
constexpr int Tope = 0x250;
const std::array<char16_t, Tope> &tabla()
{
    static const std::array<char16_t, Tope> t = [] {
        std::array<char16_t, Tope> r{};
        for (int i = 0; i < Tope; ++i) {
            const QString s = reducir(QChar(char16_t(i)));
            r[size_t(i)] = s.isEmpty() ? u'\0' : s.at(0).unicode();
        }
        return r;
    }();
    return t;
}

int palabra(QStringView q, const QString &t)
{
    int mejor = -1;
    for (qsizetype i = t.indexOf(q[0]); i >= 0; i = t.indexOf(q[0], i + 1)) {
        int puntos = 100 + int(10 - qMin<qsizetype>(10, i / 2));
        qsizetype anterior = -1, pos = i;
        bool entera = true;
        for (qsizetype k = 0; k < q.size(); ++k) {
            if (k > 0) {
                pos = t.indexOf(q[k], anterior + 1);
                if (pos < 0) {
                    entera = false;
                    break;
                }
                puntos += pos == anterior + 1 ? 12 : -int(qMin<qsizetype>(6, pos - anterior - 1));
            }
            if (pos == 0 || !t[pos - 1].isLetterOrNumber())
                puntos += 9;
            anterior = pos;
        }
        if (!entera)
            break; // desde más adelante tampoco cabe
        if (anterior - i == q.size() - 1)
            puntos += 25;
        mejor = qMax(mejor, qMax(0, puntos));
    }
    return mejor;
}

} // namespace

QString sinTildes(const QString &texto)
{
    const auto &t = tabla();
    QString salida;
    salida.reserve(texto.size());
    for (qsizetype i = 0; i < texto.size(); ++i) {
        const QChar c = texto[i];
        if (c.unicode() < Tope) {
            if (c.unicode() == 0)
                salida += c;
            else if (const char16_t r = t[c.unicode()])
                salida += QChar(r);
        } else if (c.isHighSurrogate() && i + 1 < texto.size()) {
            salida += texto.mid(i, 2).toLower();
            ++i;
        } else if (!esDiacritico(c)) {
            if (c.decompositionTag() == QChar::Canonical)
                salida += reducir(c);
            else
                salida += c.toLower();
        }
    }
    return salida;
}

QString nombreDeNota(const QString &ruta)
{
    QString n = ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1);
    if (n.endsWith(QLatin1String(".markdown"), Qt::CaseInsensitive))
        n.chop(9);
    else if (n.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        n.chop(3);
    return n;
}

QString carpetaDe(const QString &ruta)
{
    const auto i = ruta.lastIndexOf(QLatin1Char('/'));
    return i < 0 ? QString() : ruta.left(i);
}

bool esMarkdown(const QString &ruta)
{
    return ruta.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)
        || ruta.endsWith(QLatin1String(".markdown"), Qt::CaseInsensitive);
}

QString leerTexto(const QString &archivo, bool *bien)
{
    if (red::lejos(archivo)) {
        const auto r = std::make_shared<std::pair<QString, bool>>();
        const bool si = red::hacer(archivo, [r, archivo](const std::atomic_bool &) { r->first = leerTexto(archivo, &r->second); });
        if (bien)
            *bien = si && r->second;
        return si ? r->first : QString();
    }
    QFile f(archivo);
    const bool abierto = f.open(QIODevice::ReadOnly);
    if (bien)
        *bien = abierto;
    if (!abierto)
        return {};
    QString s = QString::fromUtf8(f.readAll());
    if (s.startsWith(QChar(0xfeff)))
        s.remove(0, 1);
    if (s.contains(QLatin1Char('\r'))) {
        s.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    }
    return s;
}

int parecido(const QString &consulta, const QString &texto)
{
    int total = 0;
    const auto palabras = QStringView(consulta).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (QStringView p : palabras) {
        const int n = palabra(p, texto);
        if (n < 0)
            return -1;
        total += n;
    }
    return total;
}

QString cambiarLetras(const QString &texto, const QString &como)
{
    if (como == QLatin1String("mayusculas"))
        return texto.toUpper();
    QString r = texto.toLower();
    if (como == QLatin1String("oracion")) {
        bool toca = true; // la primera letra de cada frase
        QChar punto;
        for (QChar &c : r) {
            if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?')) {
                punto = c;
            } else if (c.isSpace()) {
                toca |= !punto.isNull() || c == QLatin1Char('\n');
                punto = {};
            } else {
                punto = {};
                if (toca && c.isLetter()) {
                    c = c.toUpper();
                    toca = false;
                } else if (toca && c != QChar(0xBF) && c != QChar(0xA1)) {
                    toca = false;
                }
            }
        }
    } else if (como == QLatin1String("camel")) {
        QString s;
        bool nueva = false;
        for (const QChar c : std::as_const(r)) {
            if (!c.isLetterOrNumber()) {
                nueva = !s.isEmpty();
                continue;
            }
            s += nueva ? c.toUpper() : c;
            nueva = false;
        }
        return s;
    }
    return r;
}

QString claveDeEncabezado(const QString &texto)
{
    static const QRegularExpression raros(QStringLiteral("[#|^:%\\[\\]]"));
    return sinTildes(texto).replace(raros, QStringLiteral(" ")).simplified();
}

QString tipoDeAdjunto(const QString &nombre)
{
    static const QHash<QString, QString> tipos = [] {
        QHash<QString, QString> h;
        const std::pair<const char *, const char *> t[] = {{"imagen", "png jpg jpeg gif svg webp bmp avif ico"}, {"audio", "mp3 wav m4a ogg oga flac aac opus"}, {"video", "mp4 webm ogv mov mkv m4v"}, {"pdf", "pdf"}};
        for (const auto &[tipo, exts] : t)
            for (const QString &e : QString::fromLatin1(exts).split(QLatin1Char(' ')))
                h.insert(e, QString::fromLatin1(tipo));
        return h;
    }();
    const auto p = nombre.lastIndexOf(QLatin1Char('.'));
    return p < 0 ? QString() : tipos.value(nombre.mid(p + 1).toLower());
}

bool esTextoPlano(const QString &nombre)
{
    static const QStringList l = QStringLiteral("txt text csv tsv json jsonc json5 xml yaml yml toml ini cfg conf log html htm css js mjs cjs ts py sh bat cmd ps1 sql tex bib srt vtt").split(QLatin1Char(' '));
    const auto p = nombre.lastIndexOf(QLatin1Char('.'));
    return p >= 0 && l.contains(nombre.mid(p + 1), Qt::CaseInsensitive);
}

Destino partirAncla(const QString &destino)
{
    static const QRegularExpression re(QStringLiteral("#(page=\\d+(?:&[^#]*)?|t=\\d+(?:,\\d+)?|xp=[^#]*|L\\d+(?:-L?\\d+)?)\\z"), QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(destino);
    return m.hasMatch() ? Destino{destino.left(m.capturedStart()), m.captured(1)} : Destino{destino, {}};
}

QString citaDeEnlace(const QString &texto, const QString &destino, int linea)
{
    static const QRegularExpression cita(QStringLiteral("“(.*)”")), barra(QStringLiteral("\\\\([\\\\`*_\\[\\]<>])"));
    const QStringList lineas = texto.split(u'\n');
    int mejor = -1;
    for (int i = 0; i < lineas.size(); ++i)
        if ((mejor < 0 || qAbs(i - linea) < qAbs(mejor - linea)) && lineas[i].contains(u'#') && QUrl::fromPercentEncoding(lineas[i].toUtf8()).contains(destino))
            mejor = i;
    return mejor < 0 ? QString() : cita.match(lineas[mejor]).captured(1).replace(barra, QStringLiteral("\\1"));
}

Localizador::Llano Localizador::llano(const QString &t, bool sinMarcas)
{
    Llano r;
    const auto poner = [&](QChar c, int i) {
        if (c.isSpace()) {
            if (sinMarcas || r.texto.isEmpty() || r.texto.endsWith(u' '))
                return;
            c = u' ';
        }
        r.texto += c;
        r.donde += i;
    };
    static const QRegularExpression principio(QStringLiteral("\\G[ \\t]*(?:>[ \\t]*)*(?:#{1,6}[ \\t]+|(?:[-*+]|\\d+[.)])[ \\t]+(?:\\[.\\][ \\t]+)?)?"));
    bool nueva = true;
    for (int i = 0; i < t.size(); ++i) {
        if (sinMarcas) {
            if (nueva) {
                nueva = false;
                if (const auto m = principio.match(t, i); m.hasMatch() && m.capturedLength() > 0) {
                    i += int(m.capturedLength());
                    if (i >= t.size())
                        break;
                }
            }
            const QChar c = t[i];
            if (c == u'\n') {
                nueva = true;
                continue;
            }
            if (QStringView(u"*_`~=\\|").contains(c))
                continue;
            if (c == u'[') { // de un enlace, lo que se lee
                if (i + 1 < t.size() && t[i + 1] == u'[') {
                    const auto fin = t.indexOf(QLatin1String("]]"), i), barra = t.indexOf(u'|', i);
                    if (fin > 0 && barra > 0 && barra < fin)
                        i = int(barra);
                }
                continue;
            }
            if (c == u']') {
                if (i + 1 < t.size() && t[i + 1] == u'(') {
                    const auto fin = t.indexOf(u')', i);
                    if (fin > 0 && fin - i < 2000 && !QStringView(t).mid(i, fin - i).contains(u'\n'))
                        i = int(fin);
                }
                continue;
            }
        }
        poner(t[i], i);
    }
    return r;
}

Localizador::Localizador(const QString &texto) : m_suave(llano(texto, false)), m_fuerte(llano(texto, true)), m_lineas{0}
{
    for (int i = 0; i < texto.size(); ++i)
        if (texto[i] == u'\n')
            m_lineas += i + 1;
}

int Localizador::lineaDe(int p) const { return int(std::upper_bound(m_lineas.cbegin(), m_lineas.cend(), p) - m_lineas.cbegin()) - 1; }

std::pair<int, int> Localizador::tramo(const QString &ancla, const QString &cita) const
{
    static const QRegularExpression re(QStringLiteral("\\AL(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    const int pedida = qMax(0, re.match(ancla).captured(1).toInt() - 1);
    for (const bool fuerte : {false, true}) {
        const Llano &l = fuerte ? m_fuerte : m_suave;
        const QString busca = fuerte ? llano(cita, true).texto : cita.simplified();
        if (busca.isEmpty())
            continue;
        std::pair<int, int> mejor{-1, -1};
        int lejos = 0;
        for (auto i = l.texto.indexOf(busca, 0, Qt::CaseInsensitive); i >= 0; i = l.texto.indexOf(busca, i + 1, Qt::CaseInsensitive)) {
            const int d = qAbs(lineaDe(l.donde[i]) - pedida);
            if (mejor.first < 0 || d < lejos) {
                mejor = {l.donde[i], l.donde[i + busca.size() - 1] + 1};
                lejos = d;
            }
        }
        if (mejor.first >= 0)
            return mejor;
    }
    return {-1, -1};
}

QString citaDeMarkdown(const QString &markdown)
{
    static const QRegularExpression principio(QStringLiteral("^[ \\t]*(?:>[ \\t]*)*(?:#{1,6}[ \\t]+|(?:[-*+]|\\d+[.)])[ \\t]+(?:\\[.\\][ \\t]+)?)?"), QRegularExpression::MultilineOption),
        alias(QStringLiteral("!?\\[\\[(?:[^\\]|\\n]*\\|)?([^\\]\\n]*)\\]\\]")), enlace(QStringLiteral("!?\\[([^\\]\\n]*)\\]\\([^)\\n]*\\)")),
        cortado(QStringLiteral("!?\\[+(?=[^\\]]*\\z)|\\](?:\\([^)\\n]*\\)?)?\\z")), // un enlace a medio seleccionar
        marcas(QStringLiteral("\\*\\*|~~|==|`|(?<![\\p{L}\\p{N}])_+(?=\\S)|(?<=\\S)_+(?![\\p{L}\\p{N}])|(?<!\\s)\\*|\\*(?!\\s)"));
    QString r = markdown;
    return r.remove(principio).replace(alias, QStringLiteral("\\1")).replace(enlace, QStringLiteral("\\1")).remove(marcas).remove(cortado).simplified();
}

std::pair<int, int> Localizador::parte(const QString &cita) const
{
    const auto t = tramo({}, cita);
    if (t.first >= 0 || m_fuerte.texto.isEmpty())
        return t;
    // La cita pasa de este trozo: está entero en ella, o es su principio o su final.
    const QString c = llano(cita, true).texto.toLower(), b = m_fuerte.texto.toLower();
    if (c.contains(b))
        return {m_fuerte.donde.first(), m_fuerte.donde.last() + 1};
    const int n = int(qMin(c.size(), b.size()));
    for (int k = n; k > 2; --k) {
        if (QStringView(b).right(k) == QStringView(c).left(k))
            return {m_fuerte.donde[b.size() - k], m_fuerte.donde.last() + 1};
        if (QStringView(b).left(k) == QStringView(c).right(k))
            return {m_fuerte.donde.first(), m_fuerte.donde[k - 1] + 1};
    }
    return {-1, -1};
}

int lineaDeAncla(const QString &texto, const QString &ancla, const QString &cita, bool *hallada)
{
    static const QRegularExpression re(QStringLiteral("\\AL(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    const Localizador l(texto);
    const auto t = cita.simplified().isEmpty() ? std::pair<int, int>{-1, -1} : l.tramo(ancla, cita);
    if (hallada)
        *hallada = cita.simplified().isEmpty() || t.first >= 0;
    return t.first >= 0 ? l.lineaDe(t.first) : qMin(qMax(0, re.match(ancla).captured(1).toInt() - 1), int(texto.count(u'\n')));
}
