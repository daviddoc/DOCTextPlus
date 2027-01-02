#include "notasdoc.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>

#include <algorithm>

namespace notasdoc {
namespace {

using RE = QRegularExpression;

const QStringList &simbolos()
{
    static const QStringList s{QStringLiteral("⚪"), QStringLiteral("🟡"), QStringLiteral("🟢"), QStringLiteral("🔴"), QStringLiteral("🔵"), QStringLiteral("🟠"), QStringLiteral("🟣"), QStringLiteral("⑦"), QStringLiteral("⑧")};
    return s;
}
const QMap<QString, QString> &nombres()
{
    static const QMap<QString, QString> n{{QStringLiteral("1"), QStringLiteral("Idea clave")}, {QStringLiteral("2"), QStringLiteral("Definición")}, {QStringLiteral("3"), QStringLiteral("Duda")},
                                          {QStringLiteral("4"), QStringLiteral("Ejemplo")}, {QStringLiteral("5"), QStringLiteral("Acción")}, {QStringLiteral("6"), QStringLiteral("Cita")}};
    return n;
}

// Los espacios, como los entiende JavaScript.
const QString ESP = QStringLiteral("[\\t\\n\\x0B\\f\\r \\x{00A0}\\x{1680}\\x{2000}-\\x{200A}\\x{2028}\\x{2029}\\x{202F}\\x{205F}\\x{3000}\\x{FEFF}]");

QString recortar(const QString &s)
{
    static const RE re(QStringLiteral("\\A%1+|%1+\\z").arg(ESP));
    QString r = s;
    return r.remove(re);
}
QString plano(const QString &s)
{
    static const RE re(ESP + QLatin1Char('+'));
    QString r = s;
    return recortar(r.replace(re, QStringLiteral(" ")));
}
QString escapar(const QString &s)
{
    static const RE re(QStringLiteral(R"(([\\*_\[\]<>`]))"));
    QString r = plano(s);
    return r.replace(re, QStringLiteral("\\\\1"));
}
QString desescapar(const QString &s)
{
    static const RE re(QStringLiteral(R"(\\([\\*_\[\]<>`]))"));
    QString r = s;
    return r.replace(re, QStringLiteral("\\1"));
}
QString nombreUrl(const QString &s)
{
    QString r;
    for (const QChar c : s) {
        if (c == u'%') r += QLatin1String("%25");
        else if (c == u'#') r += QLatin1String("%23");
        else if (c == u'<') r += QLatin1String("%3C");
        else if (c == u'>') r += QLatin1String("%3E");
        else r += c;
    }
    return r;
}
QDateTime ahoraDe(const QDateTime &d) { return (d.isValid() ? d : QDateTime::currentDateTime()).toUTC(); }
QString ymd(const QDateTime &d) { return d.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss'Z'")); }
QString sello(const QDateTime &d) { return d.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")); }
QDateTime fecha(const QString &m)
{
    QDateTime d = QDateTime::fromString(m, QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    d.setTimeZone(QTimeZone::utc());
    return d;
}
QString sinCortes(const QString &t)
{
    static const RE re(QStringLiteral("%1|[\\-\\x{00AD}\\x{2010}-\\x{2015}]").arg(ESP));
    QString r = t.normalized(QString::NormalizationForm_C);
    return r.remove(re);
}
QString anclaPrincipal(const QString &a)
{
    if (a.contains(QLatin1String("rect=")))
        return a;
    if (a.startsWith(QLatin1String("xp=")))
        return a.section(u',', 0, 0);
    static const RE t(QStringLiteral("\\A(t=[0-9]+),.*\\z")), l(QStringLiteral("\\A(L[0-9]+)-L[0-9]+\\z"));
    QString r = a;
    return r.replace(t, QStringLiteral("\\1")).replace(l, QStringLiteral("\\1"));
}
QString claseDe(const Nota &n)
{
    return n.h ? QStringLiteral("h") : !n.cita.isEmpty() ? QStringLiteral("cita") : n.ancla.contains(QLatin1String("rect=")) ? QStringLiteral("region") : QStringLiteral("nota");
}
const QString &o_(const QString &a, const QString &b) { return a.isEmpty() ? b : a; }

// ---------------------------------------------------------------- leer

// Un valor entre comillas, como en JSON.
QString comillas(const QString &v)
{
    const QString s = recortar(v);
    if (s.size() < 2 || !s.startsWith(u'"') || !s.endsWith(u'"'))
        return s;
    const QJsonDocument d = QJsonDocument::fromJson('[' + s.toUtf8() + ']');
    return d.array().size() == 1 && d.array()[0].isString() ? d.array()[0].toString() : s.mid(1, s.size() - 2);
}
struct Meta {
    QString id, h, repaso, o, m;
    QStringList extra;
};
Meta meta(const QString &s)
{
    static const RE corte(ESP + QLatin1Char('+'));
    Meta x;
    for (const QString &p : s.split(corte, Qt::SkipEmptyParts)) {
        const auto i = p.indexOf(u':');
        const QString k = i > 0 ? p.left(i) : QString(), v = p.mid(i + 1);
        if (k == QLatin1String("id")) x.id = v;
        else if (k == QLatin1String("h")) x.h = v;
        else if (k == QLatin1String("repaso")) x.repaso = v;
        else if (k == QLatin1String("o")) x.o = v;
        else if (k == QLatin1String("m")) x.m = v;
        else x.extra += p;
    }
    return x;
}
const QString DESTINO = QStringLiteral(R"(\[((?:\\.|[^\]\\])*)\]\(<([^<>#]*)#((?:page=|t=|xp=|L[0-9])[^<>]*)>\))");
QString comentarioLeido() { return QStringLiteral("(?:%1*<!--%1*(.*?)%1*-->)?%1*\\z").arg(ESP); }

QString recortaLibre(const QStringList &l)
{
    static const RE re(QStringLiteral("\\A\\n+|%1+\\z").arg(ESP));
    QString r = l.join(u'\n');
    return r.remove(re);
}

// ---------------------------------------------------------------- escribir

QString sangra(const QString &t, int n)
{
    QStringList r;
    for (const QString &l : t.split(u'\n'))
        r += recortar(l).isEmpty() ? QString() : QString(n, u' ') + l;
    return r.join(u'\n');
}
QString comentario(const QString &id, int h, const QString &repaso, const QString &o, const QString &m, const QStringList &extra)
{
    QStringList p;
    if (!id.isEmpty()) p += QLatin1String("id:") + id;
    if (h) p += QLatin1String("h:") + QString::number(h);
    if (!repaso.isEmpty()) p += QLatin1String("repaso:") + repaso;
    if (!o.isEmpty()) p += QLatin1String("o:") + o;
    if (!m.isEmpty()) p += QLatin1String("m:") + m;
    p += extra;
    return p.isEmpty() ? QString() : QLatin1String(" <!-- ") + p.join(u' ') + QLatin1String(" -->");
}
QString enlace(const QString &etiqueta, const QString &fuente, const QString &ancla)
{
    return QLatin1Char('[') + escapar(etiqueta) + QLatin1String("](<") + nombreUrl(fuente) + u'#' + ancla + QLatin1String(">)");
}
QString simbolo(int cat) { return cat >= 0 && cat < simbolos().size() ? simbolos()[cat] : simbolos()[0]; }
QString linea(const Nota &n, const QString &f)
{
    QString r = QLatin1String("- ") + enlace(n.etiqueta, f, n.ancla) + u' ' + simbolo(n.cat);
    if (!n.titulo.isEmpty()) r += QLatin1String(" **") + escapar(n.titulo) + QLatin1String("**");
    if (!n.cita.isEmpty()) r += QStringLiteral(" “") + escapar(n.cita) + QStringLiteral("”");
    return r + comentario(n.id, 0, n.repaso, n.o, n.m, n.extra);
}
QString entreComillas(const QString &v) // como JSON.stringify
{
    const QByteArray j = QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(j.mid(1, j.size() - 2));
}
QString cabecera(const Cabecera &c, const QStringList &extra)
{
    QStringList out{QStringLiteral("---"), QStringLiteral("docnotas: 1"), QLatin1String("tipo: ") + c.tipo};
    if (!c.titulo.isEmpty()) out += QLatin1String("titulo: ") + entreComillas(c.titulo);
    if (!c.subtitulo.isEmpty()) out += QLatin1String("subtitulo: ") + entreComillas(c.subtitulo);
    if (!c.fuente.isEmpty()) out += QLatin1String("fuente: ") + entreComillas(c.fuente);
    if (!c.duracion.isEmpty()) out += QLatin1String("duracion: ") + c.duracion;
    if (!c.estructura.isEmpty()) out += QLatin1String("estructura: ") + c.estructura;
    QStringList cats;
    for (auto it = c.categorias.cbegin(); it != c.categorias.cend(); ++it)
        if (!it.value().isEmpty())
            cats += it.key() + QLatin1String(": ") + entreComillas(it.value());
    out += QLatin1String("categorias: {") + cats.join(QLatin1String(", ")) + u'}';
    QStringList bor;
    for (auto it = c.borradas.cbegin(); it != c.borradas.cend(); ++it)
        bor += it.key() + QLatin1String(": ") + it.value();
    if (!bor.isEmpty())
        out += QLatin1String("borradas: {") + bor.join(QLatin1String(", ")) + u'}';
    out += QLatin1String("app: ") + entreComillas(c.app);
    out += QLatin1String("actualizado: ") + c.actualizado;
    out += extra;
    out += QStringLiteral("---");
    return out.join(u'\n');
}

// ---------------------------------------------------------------- orden

QList<double> numeros(const QString &a)
{
    static const RE pt(QStringLiteral("\\A(?:page|t)=([0-9]+)")), l(QStringLiteral("\\AL([0-9]+)")), n(QStringLiteral("[0-9]+"));
    if (const auto m = pt.match(a); m.hasMatch())
        return {m.captured(1).toDouble()};
    if (const auto m = l.match(a); m.hasMatch())
        return {m.captured(1).toDouble()};
    QList<double> r;
    for (auto it = n.globalMatch(a.section(u',', 0, 0)); it.hasNext();)
        r += it.next().captured(0).toDouble();
    return r;
}
int comparar(const QString &a, const QString &b)
{
    const QList<double> x = numeros(a), y = numeros(b);
    for (int i = 0; i < qMax(x.size(), y.size()); ++i) {
        const double d = (i < x.size() ? x[i] : -1) - (i < y.size() ? y[i] : -1);
        if (d != 0)
            return d < 0 ? -1 : 1;
    }
    return 0;
}
double altura(const Nota &n)
{
    if (n.y)
        return *n.y;
    static const RE re(QStringLiteral("rect=[0-9.\\-]+,([0-9.\\-]+)"));
    const auto m = re.match(n.ancla);
    return m.hasMatch() ? m.captured(1).toDouble() : 1e9;
}

// ---------------------------------------------------------------- combinar (apartados 11 y 12)

struct Decidido {
    int h = 0, cat = 0;
    QString titulo, nota, repaso, padre, cita, m;
    bool vieja = false;
};

// Decide una anotación que está en los dos sitios. a: la de la aplicación; p: la del archivo.
Decidido decidir(const Nota &a, const Nota &p)
{
    const Recuerdo r = a.rec.value_or(Recuerdo());
    const bool vieja = !p.m.isEmpty() && !r.m.isEmpty() && p.m < r.m, gana = !a.m.isEmpty() && !p.m.isEmpty() && a.m > p.m;
    const bool encabezado = p.h != 0; // no lleva categoría, nota ni repaso en el archivo
    Decidido out;
    const auto igualA = [](const auto &x, const auto &y) { return x == y; };
    const auto campo = [&](const auto &A, const auto &P, const auto &rec, const auto &igual) {
        if (vieja) {
            if (!igual(A, P))
                out.vieja = true;
            return A;
        }
        if (igual(A, P) || igual(A, rec))
            return P;
        if (igual(P, rec))
            return A;
        return gana ? A : P;
    };
    out.h = campo(a.h, p.h, r.h, igualA);
    out.cat = encabezado ? a.cat : campo(a.cat, p.cat, r.cat, igualA);
    out.titulo = encabezado ? a.titulo : campo(a.titulo, p.titulo, r.titulo, igualA);
    out.repaso = encabezado ? a.repaso : campo(a.repaso, p.repaso, r.repaso, igualA);
    out.padre = encabezado ? a.padre : campo(a.padre, p.padre, r.padre, igualA);
    const QString &A = a.nota, &P = p.nota;
    if (encabezado || vieja || A == P || A == r.nota || P == r.nota)
        out.nota = encabezado ? A : campo(A, P, r.nota, igualA);
    else if (recortar(A).isEmpty() || P.contains(recortar(A))) // dos notas distintas nunca se pisan
        out.nota = P;
    else if (recortar(P).isEmpty() || A.contains(recortar(P)))
        out.nota = A;
    else {
        static const RE cola(ESP + QLatin1String("+\\z"));
        out.nota = QString(P).remove(cola) + QLatin1String("\n\n") + A;
    }
    const QString recCita = r.cita ? *r.cita : a.cita;
    out.cita = campo(a.cita, p.cita, recCita, [](const QString &x, const QString &y) { return sinCortes(x) == sinCortes(y); });
    out.m = !a.m.isEmpty() && !p.m.isEmpty() ? qMax(a.m, p.m) : o_(a.m, p.m);
    return out;
}

// Anotaciones por id, en el orden en que entraron.
struct Bolsa {
    QStringList orden;
    QHash<QString, Nota> de;
    bool tiene(const QString &id) const { return de.contains(id); }
    void pon(const Nota &n)
    {
        if (!de.contains(n.id))
            orden += n.id;
        de.insert(n.id, n);
    }
    void quita(const QString &id)
    {
        de.remove(id);
        orden.removeOne(id);
    }
};

struct Sec {
    Seccion s;
    int k = 0; // para distinguirlas y desempatar
};

Sec deNota(const Nota &n)
{
    Sec x;
    x.s = {n.h, true, n.cita, n.ancla, n.id, n.o, n.m, n.libre, n.extra, n.y};
    return x;
}

QStringList cadena(const Bolsa &N, const QString &id, bool *ciclo = nullptr)
{
    QStringList c;
    QSet<QString> v{id};
    for (QString x = N.de[id].padre; !x.isEmpty(); x = N.de[x].padre) {
        if (v.contains(x)) {
            if (ciclo)
                *ciclo = true;
            break;
        }
        v += x;
        c += x;
    }
    return c;
}

// Textos sueltos: no se pierde ninguno.
QString unir(const QString &a, const QString &b)
{
    const QString x = recortar(b);
    if (x.isEmpty() || a.contains(x))
        return a;
    if (recortar(a).isEmpty() || x.contains(recortar(a)))
        return x;
    static const RE cola(ESP + QLatin1String("+\\z"));
    return QString(a).remove(cola) + QLatin1String("\n\n") + x;
}

// Claves desconocidas: se suman las que aquí no estén.
QStringList sumar(QStringList a, const QStringList &b)
{
    const auto clave = [](const QString &x) { return x.section(u':', 0, 0).trimmed(); };
    const QStringList propias = a;
    for (const QString &x : b)
        if (std::none_of(propias.cbegin(), propias.cend(), [&](const QString &y) { return clave(y) == clave(x); }))
            a += x;
    return a;
}

} // namespace

QString idDe(const Nota &n, const QSet<QString> *usados)
{
    const QString texto = claseDe(n) + u'|' + anclaPrincipal(n.ancla) + u'|' + plano(o_(n.cita, n.titulo));
    const QString base = QString::fromLatin1(QCryptographicHash::hash(texto.normalized(QString::NormalizationForm_C).toUtf8(), QCryptographicHash::Sha256).toHex().left(8));
    QString id = base;
    for (int k = 2; usados && usados->contains(id); ++k)
        id = base + u'-' + QString::number(k);
    return id;
}

QString despues(const QDateTime &ahora, const QStringList &ms)
{
    QDateTime d = ahoraDe(ahora);
    for (const QString &m : ms)
        if (const QDateTime f = fecha(m); f.isValid())
            d = qMax(d, f.addSecs(1));
    return sello(d);
}

Error leer(const QString &texto, Documento &doc)
{
    doc = Documento();
    QString s = texto;
    if (s.startsWith(QChar(0xFEFF)))
        s.remove(0, 1);
    s.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(u'\r', u'\n');
    static const RE reFm(QStringLiteral("\\A---\\n(.*?)\\n---(?:\\n|\\z)"), RE::DotMatchesEverythingOption);
    const auto fm = reFm.match(s);
    if (!fm.hasMatch())
        return Formato;
    static const RE reClave(QStringLiteral("\\A([A-Za-z0-9_-]+):%1*(.*)\\z").arg(ESP)),
        reCat(QStringLiteral("([0-8])%1*:%1*(\"(?:\\\\.|[^\"\\\\])*\"|[^,}]+)").arg(ESP)),
        reBor(QStringLiteral("([A-Za-z0-9_-]+)%1*:%1*([0-9]{8}T[0-9]{6}Z)").arg(ESP));
    Cabecera &c = doc.cab;
    const QHash<QString, QString *> claves{{QStringLiteral("docnotas"), &c.docnotas}, {QStringLiteral("tipo"), &c.tipo}, {QStringLiteral("titulo"), &c.titulo}, {QStringLiteral("subtitulo"), &c.subtitulo}, {QStringLiteral("fuente"), &c.fuente},
                                           {QStringLiteral("duracion"), &c.duracion}, {QStringLiteral("estructura"), &c.estructura}, {QStringLiteral("app"), &c.app}, {QStringLiteral("actualizado"), &c.actualizado}};
    for (const QString &l : fm.captured(1).split(u'\n')) {
        const auto m = reClave.match(l);
        const QString k = m.captured(1), v = m.captured(2);
        if (m.hasMatch() && k == QLatin1String("categorias")) {
            for (auto it = reCat.globalMatch(v); it.hasNext();) {
                const auto x = it.next();
                c.categorias.insert(x.captured(1), comillas(x.captured(2)));
            }
        } else if (m.hasMatch() && k == QLatin1String("borradas")) {
            for (auto it = reBor.globalMatch(v); it.hasNext();) {
                const auto x = it.next();
                c.borradas.insert(x.captured(1), x.captured(2));
            }
        } else if (m.hasMatch() && claves.contains(k)) {
            *claves[k] = comillas(v);
        } else if (!recortar(l).isEmpty()) {
            doc.cabExtra += l;
        }
    }
    if (c.docnotas.isEmpty())
        return Formato;
    bool numero = false;
    if (const double v = c.docnotas.toDouble(&numero); !numero || v > 1)
        return Version;

    static const RE reLinea(QStringLiteral("\\A( *)- ") + DESTINO + QStringLiteral("(?: (") + simbolos().join(u'|') + QStringLiteral("))?(?: \\*\\*((?:\\\\.|[^*\\\\])+)\\*\\*)?(?: “(.*)”)?") + comentarioLeido()),
        reCabeza(QStringLiteral("\\A(#{2,4}) ") + DESTINO + comentarioLeido());

    QSet<QString> usados;
    struct Pendiente { bool seccion; int i; };
    QList<Pendiente> pend;
    QList<int> pila, padres;                 // índices de notas
    QStringList libreDoc;
    QList<QStringList> libreSec, libreNota, cuerpo;
    enum { Arriba, EnSeccion, EnNota } ult = Arriba;
    int iUlt = 0, sec = -1;
    bool hayTitulo = false;
    const auto suelta = [&](const QString &l) {
        (ult == Arriba ? libreDoc : ult == EnSeccion ? libreSec[iUlt] : libreNota[iUlt]) += l;
    };
    int numero_ = int(fm.captured(0).count(u'\n')) - 1;
    for (const QString &l : s.mid(fm.capturedEnd()).split(u'\n')) {
        ++numero_;
        if (!hayTitulo && l.startsWith(QLatin1String("# "))) {
            doc.titulo = desescapar(recortar(l.mid(2)));
            hayTitulo = true;
            continue;
        }
        if (const auto h = reCabeza.match(l); h.hasMatch()) {
            const Meta m = meta(h.captured(5));
            Seccion x;
            x.nivel = m.h.isEmpty() ? int(h.captured(1).size()) - 1 : m.h.toInt();
            x.titulo = desescapar(h.captured(2));
            x.ancla = h.captured(4);
            x.manual = !m.h.isEmpty();
            x.id = m.id;
            x.o = m.o;
            x.m = m.m;
            x.extra = m.extra;
            x.linea = numero_;
            if (x.manual) {
                if (!x.id.isEmpty())
                    usados += x.id;
                else
                    pend += {true, int(doc.secciones.size())};
            }
            doc.secciones += x;
            libreSec += QStringList();
            sec = int(doc.secciones.size()) - 1;
            pila.clear();
            ult = EnSeccion;
            iUlt = sec;
            continue;
        }
        const auto a = reLinea.match(l);
        const int sangrado = a.hasMatch() ? int(a.captured(1).size()) : -1;
        if (a.hasMatch() && sangrado % 4 == 0 && sangrado / 4 <= pila.size() && (sangrado == 0 || a.capturedStart(5) >= 0)) {
            const int nivel = sangrado / 4;
            const Meta m = meta(a.captured(8));
            Nota n;
            n.ancla = a.captured(4);
            n.etiqueta = desescapar(a.captured(2));
            n.cat = a.capturedStart(5) >= 0 ? int(simbolos().indexOf(a.captured(5))) : 0;
            n.titulo = desescapar(a.captured(6));
            n.cita = desescapar(a.captured(7));
            n.repaso = m.repaso;
            n.o = m.o;
            n.m = m.m;
            n.extra = m.extra;
            n.sec = sec;
            n.linea = numero_;
            if (!m.id.isEmpty() && !usados.contains(m.id)) {
                n.id = m.id;
                usados += m.id;
            } else {
                pend += {false, int(doc.notas.size())};
            }
            padres += nivel ? pila[nivel - 1] : -1;
            pila.resize(nivel);
            pila += int(doc.notas.size());
            doc.notas += n;
            libreNota += QStringList();
            cuerpo += QStringList();
            if (!nivel) {
                ult = EnNota;
                iUlt = int(doc.notas.size()) - 1;
            }
            continue;
        }
        if (recortar(l).isEmpty()) {
            if (!pila.isEmpty())
                cuerpo[pila.last()] += QString();
            else
                suelta(QString());
            continue;
        }
        int ind = 0;
        while (ind < l.size() && l[ind] == u' ')
            ++ind;
        const int d = qMin(int(pila.size()), ind / 4);
        if (d > 0) {
            const int n = pila[d - 1], t = pila.last();
            if (t != n && !cuerpo[t].isEmpty() && cuerpo[t].last().isEmpty() && !cuerpo[n].isEmpty())
                cuerpo[n] += QString();
            cuerpo[n] += l.mid(4 * d);
            pila.resize(d);
        } else {
            pila.clear();
            suelta(l);
        }
    }
    doc.libre = recortaLibre(libreDoc);
    for (int i = 0; i < doc.secciones.size(); ++i)
        doc.secciones[i].libre = recortaLibre(libreSec[i]);
    for (int i = 0; i < doc.notas.size(); ++i) {
        doc.notas[i].nota = recortaLibre(cuerpo[i]);
        doc.notas[i].libre = recortaLibre(libreNota[i]);
    }
    for (const Pendiente &p : pend) {
        if (p.seccion) {
            Seccion &x = doc.secciones[p.i];
            Nota n;
            n.h = 1;
            n.ancla = x.ancla;
            n.titulo = x.titulo;
            x.id = idDe(n, &usados);
            usados += x.id;
        } else {
            doc.notas[p.i].id = idDe(doc.notas[p.i], &usados);
            usados += doc.notas[p.i].id;
        }
    }
    for (int i = 0; i < doc.notas.size(); ++i)
        if (padres[i] >= 0)
            doc.notas[i].padre = doc.notas[padres[i]].id;
    return Bien;
}

QString escribir(const Documento &doc)
{
    const QString f = doc.cab.fuente;
    QStringList B{cabecera(doc.cab, doc.cabExtra), QLatin1String("# ") + escapar(o_(doc.titulo, doc.cab.titulo))};
    if (!doc.libre.isEmpty())
        B += doc.libre;
    QHash<QString, QList<int>> hijos;
    for (int i = 0; i < doc.notas.size(); ++i)
        if (!doc.notas[i].padre.isEmpty())
            hijos[doc.notas[i].padre] += i;
    QStringList L;
    const auto arbol = [&](const auto &yo, const Nota &n, int d) -> void {
        L += QString(4 * d, u' ') + linea(n, f);
        if (!n.nota.isEmpty())
            L += sangra(n.nota, 4 * d + 4);
        if (d < 8) // por si el archivo se hubiera hecho a mano con un ciclo
            for (int i : hijos.value(n.id))
                yo(yo, doc.notas[i], d + 1);
    };
    const auto soltar = [&] {
        if (!L.isEmpty())
            B += L.join(u'\n');
        L.clear();
    };
    const auto lista = [&](int k) {
        for (const Nota &n : doc.notas)
            if (n.padre.isEmpty() && (k < 0 ? n.sec < 0 : n.sec == k)) {
                arbol(arbol, n, 0);
                if (!n.libre.isEmpty()) {
                    soltar();
                    B += n.libre;
                }
            }
        soltar();
    };
    lista(-1);
    for (int k = 0; k < doc.secciones.size(); ++k) {
        const Seccion &x = doc.secciones[k];
        B += QString(x.nivel + 1, u'#') + u' ' + enlace(x.titulo, f, x.ancla) + (x.manual ? comentario(x.id, x.nivel, {}, x.o, x.m, x.extra) : QString());
        if (!x.libre.isEmpty())
            B += x.libre;
        lista(k);
    }
    return B.join(QLatin1String("\n\n")) + u'\n';
}

bool iguales(const QString &a, const QString &b)
{
    const auto q = [](QString s) {
        static const RE re(QStringLiteral("^(?:actualizado|app): .*\\n"), RE::MultilineOption);
        return s.replace(QLatin1String("\r\n"), QLatin1String("\n")).remove(re);
    };
    return q(a) == q(b);
}

Resultado combinar(const Documento *previo, const Datos &datos)
{
    const Documento vacio;
    const Documento &pre = previo ? *previo : vacio;
    const Cabecera &c0 = pre.cab;
    const QList<Seccion> &PS = pre.secciones;
    const QDateTime ahora = ahoraDe(datos.ahora);

    // Del archivo: notas y encabezados manuales, con los mismos campos.
    Bolsa P;
    QHash<QString, int> kP;
    for (int k = 0; k < pre.notas.size(); ++k) {
        P.pon(pre.notas[k]);
        kP.insert(pre.notas[k].id, k);
    }
    for (int k = 0; k < PS.size(); ++k) {
        const Seccion &x = PS[k];
        if (!x.manual)
            continue;
        Nota n;
        n.id = x.id;
        n.h = x.nivel;
        n.cita = x.titulo;
        n.ancla = x.ancla;
        n.o = x.o;
        n.m = x.m;
        n.extra = x.extra;
        n.libre = x.libre;
        n.sec = k;
        n.y = x.y;
        P.pon(n);
        kP.insert(x.id, k);
    }
    QList<Nota> apps = datos.notas;
    for (Nota &a : apps)
        a.h = 0;
    if (datos.secciones)
        for (const Seccion &x : *datos.secciones) {
            if (!x.manual)
                continue;
            Nota n;
            n.id = x.id;
            n.h = x.nivel;
            n.cita = x.titulo;
            n.ancla = x.ancla;
            n.o = x.o;
            n.m = x.m;
            n.extra = x.extra;
            n.libre = x.libre;
            n.y = x.y;
            apps += n;
        }
    QStringList antes;
    for (const Nota &a : apps)
        antes += a.id;

    // Borradas: primero se quitan las antiguas.
    QMap<QString, QString> bor = c0.borradas;
    QHash<QString, QString> caidas; // id → su padre
    const QMap<QString, QString> &quit = datos.quitadas;
    for (const auto *otras : {&quit, &datos.borradas})
        for (auto it = otras->cbegin(); it != otras->cend(); ++it)
            if (!bor.contains(it.key()) || it.value() > bor[it.key()])
                bor[it.key()] = it.value();
    for (const QString &id : bor.keys()) {
        if (!P.tiene(id))
            continue;
        const Nota p = P.de[id];
        if (!quit.contains(id) && !p.m.isEmpty() && p.m > bor[id]) {
            bor.remove(id);
        } else {
            caidas.insert(id, p.padre);
            P.quita(id);
        }
    }

    // La misma cita cortada de otra forma: se adopta el identificador del archivo si no hay duda.
    QSet<QString> suyos(antes.begin(), antes.end());
    QStringList orden;
    QHash<QString, QList<int>> pide;
    for (int i = 0; i < apps.size(); ++i) {
        const Nota &a = apps[i];
        if (P.tiene(a.id) || bor.contains(a.id) || a.cita.isEmpty())
            continue;
        QStringList C;
        for (const QString &id : P.orden) {
            const Nota &p = P.de[id];
            if (!suyos.contains(id) && claseDe(p) == claseDe(a) && anclaPrincipal(p.ancla) == anclaPrincipal(a.ancla) && sinCortes(p.cita) == sinCortes(a.cita))
                C += id;
        }
        if (C.size() == 1) {
            if (!pide.contains(C[0]))
                orden += C[0];
            pide[C[0]] += i;
        }
    }
    QHash<QString, QString> nuevoId;
    for (const QString &id : orden)
        if (pide[id].size() == 1) {
            Nota &a = apps[pide[id][0]];
            nuevoId.insert(a.id, id);
            a.id = id;
        }
    for (Nota &a : apps)
        if (nuevoId.contains(a.padre))
            a.padre = nuevoId.value(a.padre);

    Bolsa N;
    QHash<QString, int> k;
    QHash<QString, Nota> mias;
    QHash<QString, Recuerdo> enArchivo;
    QHash<QString, QString> idAntes;
    Resultado R;
    for (int i = 0; i < apps.size(); ++i) {
        Nota a = apps[i];
        if (bor.contains(a.id)) {
            if (!a.m.isEmpty() && a.m > bor[a.id]) {
                bor.remove(a.id);
            } else {
                R.cambios.quitar += antes[i];
                if (caidas.value(a.id).isEmpty())
                    caidas.insert(a.id, a.padre);
                continue;
            }
        }
        Nota n = a;
        int ki = 1000000 + i;
        if (P.tiene(a.id)) {
            const Nota p = P.de[a.id];
            const Decidido d = decidir(a, p);
            const bool suya = sinCortes(d.cita) == sinCortes(a.cita); // ¿la cita elegida es la que tiene la aplicación?
            if (d.vieja)
                ++R.cambios.antiguas;
            if (!p.m.isEmpty() && a.rec && !a.rec->m.isEmpty() && p.m < a.rec->m) {
                enArchivo.insert(a.id, *a.rec);
            } else {
                const Nota &de = p.h ? a : p;
                enArchivo.insert(a.id, Recuerdo{p.h, de.cat, de.titulo, de.nota, de.repaso, de.padre, p.m, std::nullopt});
            }
            n.h = d.h;
            n.cat = d.cat;
            n.titulo = d.titulo;
            n.nota = d.nota;
            n.repaso = d.repaso;
            n.padre = d.padre;
            n.cita = d.cita;
            n.m = d.m;
            n.extra = sumar(p.extra, a.extra);
            n.libre = unir(p.libre, a.libre);
            n.o = o_(p.o, a.o);
            n.sec = p.sec;
            ki = kP.value(a.id);
            if (!(suya && datos.abierto)) {
                n.ancla = suya || sinCortes(d.cita) == sinCortes(p.cita) ? p.ancla : a.ancla;
                n.etiqueta = p.etiqueta;
                if (n.ancla != a.ancla)
                    n.y.reset();
            } else if (datos.tipo == QLatin1String("epub") && !p.etiqueta.isEmpty()) {
                n.etiqueta = p.etiqueta;
            }
            if (n.h && !a.h)
                n.etiqueta = a.etiqueta;
        }
        n.rec.reset();
        N.pon(n);
        k.insert(n.id, ki);
        mias.insert(n.id, a);
        idAntes.insert(n.id, antes[i]);
    }
    for (const QString &id : P.orden)
        if (!N.tiene(id)) {
            N.pon(P.de[id]);
            k.insert(id, kP.value(id));
        }
    // Los borrados ceden sus hijas al de arriba; sin ciclos; tres niveles como mucho.
    for (const QString &id : N.orden) {
        Nota &n = N.de[id];
        for (int g = 0; !n.padre.isEmpty() && caidas.contains(n.padre) && !N.tiene(n.padre) && g < 9; ++g)
            n.padre = caidas.value(n.padre);
        if (n.padre.isEmpty() || !N.tiene(n.padre) || n.padre == n.id || n.h || N.de.value(n.padre).h)
            n.padre.clear();
    }
    for (const QString &id : N.orden) {
        bool ciclo = false;
        cadena(N, id, &ciclo);
        if (ciclo)
            N.de[id].padre.clear();
    }
    QStringList porHondura = N.orden;
    QHash<QString, int> hondura;
    for (const QString &id : N.orden)
        hondura.insert(id, int(cadena(N, id).size()));
    std::stable_sort(porHondura.begin(), porHondura.end(), [&](const QString &a, const QString &b) { return hondura[a] < hondura[b]; });
    for (const QString &id : porHondura) {
        const QStringList c = cadena(N, id);
        if (c.size() > 2)
            N.de[id].padre = c[c.size() - 2];
    }

    // Secciones: las manuales mandan; las del archivo que la aplicación no conoce se conservan si son manuales o tienen texto tuyo.
    const bool suelto = !datos.abierto, epub = datos.tipo == QLatin1String("epub"); // sin el documento a la vista valen el orden y las secciones del archivo
    QList<Sec> secs;
    int serie = 0;
    const auto meter = [&](Sec x) {
        x.k = serie++;
        secs += x;
    };
    for (const Seccion &x : datos.secciones && !suelto ? *datos.secciones : PS)
        if (!x.manual)
            meter({x, 0});
    for (const QString &id : N.orden)
        if (N.de[id].h)
            meter(deNota(N.de[id]));
    if (!suelto) {
        for (const Seccion &p : PS) {
            if (p.manual)
                continue;
            int a = -1;
            for (int i = 0; i < secs.size() && a < 0; ++i) {
                const Seccion &x = secs[i].s;
                if (x.manual || plano(x.titulo) != plano(p.titulo))
                    continue;
                if (x.ancla == p.ancla || std::count_if(secs.cbegin(), secs.cend(), [&](const Sec &z) { return z.s.titulo == x.titulo; }) == 1)
                    a = i;
            }
            if (a >= 0) {
                if (secs[a].s.libre.isEmpty())
                    secs[a].s.libre = p.libre;
            } else if (!p.libre.isEmpty() && datos.secciones) {
                meter({p, 0});
            }
        }
        QList<Seccion> manuales;
        for (const Sec &x : secs)
            if (x.s.manual)
                manuales += x.s;
        const auto T = [](const QString &t) { return plano(t).toLower(); };
        secs.removeIf([&](const Sec &x) {
            return !x.s.manual && std::any_of(manuales.cbegin(), manuales.cend(), [&](const Seccion &m) {
                       return !comparar(m.ancla, x.s.ancla) && (T(m.titulo).contains(T(x.s.titulo)) || T(x.s.titulo).contains(T(m.titulo)));
                   });
        });
        for (int i = 0; i < secs.size(); ++i) {
            secs[i].s.nivel = qBound(1, secs[i].s.nivel, 3);
            secs[i].k = i;
        }
    }

    QList<Nota> ord;
    const auto nuevo = [&](const QString &id) { return nuevoId.value(id, id); };
    const auto cuenta = [&](const QString &id) { return N.tiene(id) && !N.de[id].h; };
    // Las secciones se mueven al meter otras: se recuerdan por su número de serie (-1: ninguna).
    const auto posicion = [&](int serial) {
        for (int i = 0; i < secs.size(); ++i)
            if (secs[i].k == serial)
                return i;
        return -1;
    };
    if (suelto) {
        const QList<Seccion> MS = datos.secciones.value_or(QList<Seccion>());
        const auto esta = [&](const Seccion &x) {
            for (const Sec &z : std::as_const(secs))
                if (x.manual ? z.s.manual && z.s.id == x.id
                             : !z.s.manual && plano(z.s.titulo) == plano(x.titulo) && z.s.nivel == x.nivel && (epub || z.s.ancla == x.ancla))
                    return z.k;
            return -1;
        };
        secs.clear();
        serie = 0;
        for (const Seccion &x : PS) {
            if (!x.manual)
                meter({x, 0});
            else if (N.tiene(x.id) && N.de[x.id].h)
                meter(deNota(N.de[x.id]));
        }
        // La sección del otro archivo, puesta en su sitio si aquí no estaba; antes, las que la contienen.
        const auto asegura = [&](const auto &yo, int i, int tras) -> int {
            const Seccion &x = MS[i];
            if (const int z = esta(x); z >= 0) {
                if (!x.manual) {
                    Sec &q = secs[posicion(z)];
                    q.s.libre = unir(q.s.libre, x.libre);
                }
                return z;
            }
            if (x.manual && !(N.tiene(x.id) && N.de[x.id].h))
                return -1;
            int madre = -1;
            for (int j = i - 1; j >= 0; --j)
                if (MS[j].nivel < x.nivel) {
                    madre = yo(yo, j, tras);
                    break;
                }
            const Sec z = x.manual ? deNota(N.de[x.id]) : Sec{x, 0};
            int en = epub ? (tras >= 0 ? posicion(tras) + 1 : 0)
                          : int(std::count_if(secs.cbegin(), secs.cend(), [&](const Sec &q) { return comparar(q.s.ancla, z.s.ancla) <= 0; }));
            if (madre >= 0)
                en = qMax(en, posicion(madre) + 1);
            const int serial = serie++;
            secs.insert(en, Sec{z.s, serial});
            return serial;
        };
        QStringList L;
        QHash<QString, int> de;
        for (const Nota &n : pre.notas) {
            if (cuenta(n.id))
                L += n.id;
            if (!N.tiene(n.id))
                continue;
            int sk = -1;
            if (n.sec >= 0 && n.sec < PS.size()) {
                const Seccion &p = PS[n.sec];
                for (const Sec &z : std::as_const(secs))
                    if (p.manual ? z.s.id == p.id : !z.s.manual && z.s.ancla == p.ancla && z.s.titulo == p.titulo && z.s.nivel == p.nivel) {
                        sk = z.k;
                        break;
                    }
            }
            de.insert(n.id, sk);
        }
        QString ant; // la que precede en su propio archivo
        for (const Nota &a : datos.notas) {
            const QString id = nuevo(a.id);
            if (!cuenta(id))
                continue;
            const Nota n = N.de[id];
            const bool dicha = a.sec >= 0 && a.sec < MS.size();
            if (L.contains(id)) {
                if (dicha)
                    asegura(asegura, a.sec, de.value(id, -1));
                ant = id;
                continue;
            }
            const QString sale = !a.tras.isEmpty() && L.contains(a.tras) ? a.tras : !n.padre.isEmpty() && L.contains(n.padre) ? n.padre : QString();
            const QString previa = !ant.isEmpty() && L.contains(ant) ? ant : QString();
            int en = !sale.isEmpty() ? int(L.indexOf(sale))
                : !previa.isEmpty() && (epub || !comparar(N.de[previa].ancla, n.ancla)) ? int(L.indexOf(previa)) : -1;
            if (en < 0 && !epub)
                for (int i = 0; i < L.size(); ++i)
                    if (comparar(N.de[L[i]].ancla, n.ancla) <= 0)
                        en = i;
            L.insert(en + 1, id);
            const QString vecina = !sale.isEmpty() ? sale : !previa.isEmpty() ? previa : epub || en < 0 ? QString() : L[en];
            const int sv = vecina.isEmpty() ? -1 : de.value(vecina, -1);
            int sk = dicha ? asegura(asegura, a.sec, sv) : -1;
            if (sk < 0)
                sk = a.sec == -1 && !MS.isEmpty() ? -1 : sv;
            de.insert(id, sk);
            ant = id;
        }
        for (int i = 0; i < MS.size(); ++i)
            if (MS[i].manual || !MS[i].libre.isEmpty())
                asegura(asegura, i, i ? esta(MS[i - 1]) : -1);
        for (const QString &id : std::as_const(L))
            ord += N.de[id];
        for (Nota &n : ord)
            n.sec = n.padre.isEmpty() && de.value(n.id, -1) >= 0 ? posicion(de.value(n.id)) : -1;
    } else if (epub) {
        // Orden de lectura: el de quien tiene el libro; lo demás, detrás de lo que lo precede en el archivo.
        const QList<Seccion> DS = datos.secciones.value_or(QList<Seccion>());
        QStringList L, suyo;
        for (const Nota &n : datos.notas)
            if (cuenta(nuevo(n.id)))
                L += nuevo(n.id);
        for (const Nota &n : pre.notas)
            if (cuenta(n.id))
                suyo += n.id;
        for (int i = 0; i < suyo.size(); ++i) {
            const QString &id = suyo[i];
            if (L.contains(id))
                continue;
            const QString de = N.de[id].padre;
            const int en = !de.isEmpty() && L.contains(de) ? int(L.indexOf(de)) : i ? int(L.indexOf(suyo[i - 1])) : -1;
            L.insert(en + 1, id);
        }
        for (const QString &id : std::as_const(L))
            ord += N.de[id];
        QHash<QString, int> suyas, propias;
        for (const Nota &n : pre.notas)
            suyas.insert(n.id, n.sec);
        for (const Nota &n : datos.notas)
            propias.insert(nuevo(n.id), n.sec);
        const auto donde = [&](const Seccion &x) {
            for (const Sec &z : std::as_const(secs))
                if (x.manual ? z.s.id == x.id : !z.s.manual && plano(z.s.titulo) == plano(x.titulo) && z.s.nivel == x.nivel)
                    return z.k;
            return -1;
        };
        int ult = -1;
        QHash<QString, int> de;
        for (const Nota &n : std::as_const(ord)) {
            const bool propia = propias.contains(n.id);
            const QList<Seccion> &lista = propia ? DS : PS;
            const int i = propia ? propias.value(n.id) : suyas.value(n.id, -1);
            const Seccion *x = i >= 0 && i < lista.size() ? &lista[i] : nullptr;
            int sk = x ? donde(*x) : -1;
            if (sk < 0 && x && !propia) {
                sk = serie++;
                secs.insert(ult >= 0 ? posicion(ult) + 1 : 0, Sec{*x, sk});
            }
            if (sk < 0 && !x && !propia)
                sk = ult;
            de.insert(n.id, sk);
            if (n.padre.isEmpty())
                ult = sk;
        }
        for (Nota &n : ord)
            n.sec = n.padre.isEmpty() && de.value(n.id, -1) >= 0 ? posicion(de.value(n.id)) : -1;
    } else {
        const auto ySec = [](const Seccion &x) { return x.y.value_or(-1); };
        std::stable_sort(secs.begin(), secs.end(), [&](const Sec &a, const Sec &b) {
            if (const int c = comparar(a.s.ancla, b.s.ancla))
                return c < 0;
            if (ySec(a.s) != ySec(b.s))
                return ySec(a.s) < ySec(b.s);
            return a.k < b.k;
        });
        for (const QString &id : N.orden)
            if (!N.de[id].h)
                ord += N.de[id];
        std::stable_sort(ord.begin(), ord.end(), [&](const Nota &a, const Nota &b) {
            if (const int c = comparar(a.ancla, b.ancla))
                return c < 0;
            if (altura(a) != altura(b))
                return altura(a) < altura(b);
            return k.value(a.id) < k.value(b.id);
        });
        for (Nota &n : ord) {
            n.sec = -1;
            if (n.padre.isEmpty())
                for (int i = 0; i < secs.size(); ++i) {
                    const int c = comparar(secs[i].s.ancla, n.ancla);
                    if (c < 0 || (c == 0 && ySec(secs[i].s) - altura(n) <= 0))
                        n.sec = i;
                }
        }
    }
    // Solo las secciones con notas, las que las contienen, las manuales y las que tienen texto.
    QSet<int> ver;
    for (int i = 0; i < secs.size(); ++i) {
        const Seccion &x = secs[i].s;
        if (!(x.manual || !x.libre.isEmpty() || std::any_of(ord.cbegin(), ord.cend(), [i](const Nota &n) { return n.sec == i; })))
            continue;
        ver += i;
        for (int j = i - 1, l = x.nivel; j >= 0 && l > 1; --j)
            if (secs[j].s.nivel < l) {
                ver += j;
                l = secs[j].s.nivel;
            }
    }
    QHash<int, int> idx;
    Documento &doc = R.doc;
    for (int i = 0; i < secs.size(); ++i)
        if (ver.contains(i)) {
            idx.insert(i, int(doc.secciones.size()));
            doc.secciones += secs[i].s;
        }
    for (Nota &n : ord)
        n.sec = idx.value(n.sec, -1);

    const QString limite = sello(ahora.addDays(-366));
    for (const QString &id : bor.keys())
        if (bor[id] < limite)
            bor.remove(id);

    for (const QString &id : N.orden) {
        const Nota &n = N.de[id];
        if (!mias.contains(id)) {
            R.cambios.nuevas += n;
            continue;
        }
        const Nota &b = mias[id];
        Cambiada x;
        x.nota = n;
        if (n.h) { // un encabezado no lleva esto en el archivo: se queda en la aplicación
            x.nota.cat = b.cat;
            x.nota.titulo = b.titulo;
            x.nota.nota = b.nota;
            x.nota.repaso = b.repaso;
        }
        x.antes = idAntes.value(id);
        if (enArchivo.contains(b.id))
            x.arch = enArchivo.value(b.id);
        x.rec = {x.nota.h, x.nota.cat, x.nota.titulo, x.nota.nota, x.nota.repaso, x.nota.padre, x.nota.m, b.cita};
        R.cambios.notas += x;
    }

    Cabecera &c = doc.cab;
    c = c0;
    c.docnotas = QStringLiteral("1");
    c.tipo = datos.tipo;
    c.titulo = o_(c0.titulo, datos.titulo);
    c.subtitulo = o_(c0.subtitulo, datos.subtitulo);
    c.fuente = datos.fuente;
    c.duracion = o_(c0.duracion, datos.duracion);
    c.estructura = datos.secciones && !suelto ? datos.estructura : o_(c0.estructura, datos.estructura);
    // Nombres de categoría: mandan los puestos aquí; los de otro archivo solo cubren lo que aquí no tiene nombre propio.
    const auto propios = [](const QMap<QString, QString> &m) {
        QMap<QString, QString> r;
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            if (!it.value().isEmpty() && it.value() != nombres().value(it.key()))
                r.insert(it.key(), it.value());
        return r;
    };
    c.categorias = nombres();
    c.categorias.insert(propios(datos.nombres));
    c.categorias.insert(propios(c0.categorias));
    c.categorias.insert(datos.categorias);
    c.borradas = bor;
    c.app = datos.app;
    c.actualizado = ymd(ahora);
    doc.cabExtra = sumar(pre.cabExtra, datos.cabExtra);
    doc.titulo = o_(pre.titulo, datos.titulo);
    doc.libre = unir(pre.libre, datos.libre);
    doc.notas = ord;
    return R;
}

// ---------------------------------------------------------------- juntar dos archivos (apartado 12.7)

namespace {

// Los trozos de texto suelto de un archivo, con el sitio al que pertenecen.
struct Suelto {
    QString texto, nota, titulo; // de qué anotación o sección es
};
QList<Suelto> sueltos(const Documento &d)
{
    QList<Suelto> r;
    if (!d.libre.isEmpty())
        r += {d.libre, {}, {}};
    for (const Seccion &x : d.secciones)
        if (!x.libre.isEmpty())
            r += {x.libre, x.manual ? x.id : QString(), x.titulo};
    for (const Nota &n : d.notas)
        if (!n.libre.isEmpty())
            r += {n.libre, n.id, {}};
    return r;
}
// ¿Se va a ver al escribir el archivo? El de una anotación derivada no se escribe.
bool contiene(const Documento &d, const QString &texto)
{
    const auto lo = [&](const auto &x) { return x.libre.contains(texto); };
    return d.libre.contains(texto) || std::any_of(d.secciones.cbegin(), d.secciones.cend(), lo)
        || std::any_of(d.notas.cbegin(), d.notas.cend(), [&](const Nota &n) { return n.padre.isEmpty() && n.libre.contains(texto); });
}

// La referencia pierde el texto que sigue a una anotación que desaparece o pasa a derivada (apartado 12.8): aquí se recoge.
void recoger(Documento &doc, const QList<Suelto> &todos)
{
    for (const Suelto &s : todos) {
        if (contiene(doc, s.texto))
            continue;
        QString id = s.nota;
        for (int g = 0; g < 3; ++g)
            for (const Nota &n : std::as_const(doc.notas))
                if (n.id == id && !n.padre.isEmpty())
                    id = n.padre;
        QString *sitio = &doc.libre;
        for (Nota &n : doc.notas)
            if (!id.isEmpty() && n.id == id && n.padre.isEmpty())
                sitio = &n.libre;
        for (Seccion &x : doc.secciones)
            if (id.isEmpty() ? !s.titulo.isEmpty() && plano(x.titulo) == plano(s.titulo) : x.manual && x.id == id)
                sitio = &x.libre;
        *sitio = unir(*sitio, s.texto);
    }
}

} // namespace

Datos comoDatos(const Documento &doc, const QString &app)
{
    const Cabecera &c = doc.cab;
    Datos d;
    d.tipo = c.tipo;
    d.titulo = c.titulo;
    d.subtitulo = c.subtitulo;
    d.duracion = c.duracion;
    d.fuente = c.fuente;
    d.estructura = c.estructura;
    d.app = app;
    d.abierto = false;
    d.secciones = doc.secciones;
    d.notas = doc.notas;
    d.borradas = c.borradas;
    d.nombres = c.categorias;
    d.libre = doc.libre;
    d.cabExtra = doc.cabExtra;
    return d;
}

Resultado importar(const Documento *previo, const Documento &otro, const QString &app, const QDateTime &ahora)
{
    Resultado R;
    if (!previo) { // no hay nada que combinar: tal cual
        R.doc = otro;
        R.doc.cab.app = app;
        R.doc.cab.actualizado = ymd(ahoraDe(ahora));
        R.cambios.nuevas = otro.notas;
        return R;
    }
    Datos d = comoDatos(otro, app);
    d.ahora = ahora;
    // Los enlaces siguen apuntando al documento de aquí, aunque el otro archivo lo llame de otra forma.
    d.tipo = previo->cab.tipo;
    d.fuente = previo->cab.fuente;
    R = combinar(previo, d);
    recoger(R.doc, sueltos(*previo) + sueltos(otro));
    return R;
}

Datos deDocListen(const QString &texto, const QString &audio)
{
    QString s = texto;
    if (s.startsWith(QChar(0xFEFF)))
        s.remove(0, 1);
    const QStringList L = s.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(u'\r', u'\n').split(u'\n');
    // «04:12», «1:02:03» o «00:04:12.000»
    const auto segundos = [](const QString &t) {
        static const RE corte(QStringLiteral("[:.]"));
        QStringList p = t.split(corte);
        if (t.contains(u'.'))
            p.removeLast();
        qint64 a = 0;
        for (const QString &x : std::as_const(p))
            a = a * 60 + x.toLongLong();
        return a;
    };
    struct Marca {
        qint64 t = 0;
        QString titulo;
        QStringList L;
    };
    QList<Marca> N;
    Datos d;
    d.tipo = QStringLiteral("audio");
    d.fuente = audio;
    static const RE reNota(QStringLiteral("\\ANOTE (.+)\\z")), reTiempo(QStringLiteral("\\A([0-9:.]+) --> ")), reVoz(QStringLiteral("\\A<v Nota>(?:\\[NOTA\\] ?)?(.*)\\z")),
        reEstudio(QStringLiteral("\\ADOCListen Study Transcript — ")), reDato(QStringLiteral("\\A- \\*\\*(.+?):\\*\\* (.*)\\z")), reMarca(QStringLiteral("\\A- \\*\\*\\[([0-9:]+)\\]\\*\\* \\*\\*(.*)\\*\\*\\z"));
    if (!L.isEmpty() && L.first().startsWith(QLatin1String("WEBVTT"))) {
        qint64 t = 0;
        bool hay = false, dentro = false; // hay un tramo; es una nota mía
        for (const QString &l : L) {
            if (const auto m = reNota.match(l); m.hasMatch()) {
                const QString x = recortar(m.captured(1).remove(reEstudio));
                if (d.titulo.isEmpty())
                    d.titulo = x;
                else if (d.subtitulo.isEmpty())
                    d.subtitulo = x;
            } else if (const auto m2 = reTiempo.match(l); m2.hasMatch()) {
                t = segundos(m2.captured(1));
                hay = true;
                dentro = false;
            } else if (recortar(l).isEmpty()) {
                hay = dentro = false;
            } else if (dentro) {
                N.last().L += l;
            } else if (hay) { // las demás voces son la transcripción: no se importan
                if (const auto v = reVoz.match(l); v.hasMatch()) {
                    N += {t, recortar(v.captured(1)), {}};
                    dentro = true;
                }
            }
        }
    } else {
        bool estudio = false, dentro = false;
        for (const QString &l : L) {
            if (l.startsWith(QLatin1String("# ")) && d.titulo.isEmpty()) {
                d.titulo = recortar(l.mid(2));
                continue;
            }
            if (l.startsWith(QLatin1String("## "))) {
                estudio = l.startsWith(QLatin1String("## Notas de estudio"));
                dentro = false;
                continue;
            }
            if (!estudio) {
                if (const auto m = reDato.match(l); m.hasMatch()) {
                    const QString clave = m.captured(1), v = recortar(m.captured(2));
                    if (clave == QStringLiteral("Programa / Capítulo"))
                        d.subtitulo = v;
                    if (clave == QStringLiteral("Duración") && segundos(v))
                        d.duracion = QString::number(segundos(v));
                    if (clave == QLatin1String("Archivo de audio") && d.fuente.isEmpty()) {
                        static const RE acento(QStringLiteral("\\A`|`\\z"));
                        d.fuente = QString(v).remove(acento);
                    }
                    continue;
                }
            } else if (const auto m = reMarca.match(l); m.hasMatch()) {
                N += {segundos(m.captured(1)), recortar(m.captured(2)), {}};
                dentro = true;
                continue;
            }
            if (dentro) {
                static const RE margen(QStringLiteral("\\A {1,2}"));
                N.last().L += QString(l).remove(margen);
            }
        }
    }
    QSet<QString> usados;
    for (const Marca &x : std::as_const(N)) {
        Nota n;
        n.ancla = QLatin1String("t=") + QString::number(x.t);
        const auto z = [](qint64 v) { return QString::number(v).rightJustified(2, u'0'); };
        n.etiqueta = (x.t >= 3600 ? QString::number(x.t / 3600) + u':' : QString()) + z((x.t / 60) % 60) + u':' + z(x.t % 60);
        n.titulo = plano(x.titulo);
        n.nota = recortar(x.L.join(u'\n'));
        n.o = QStringLiteral("doclisten");
        n.id = idDe(n, &usados);
        usados += n.id;
        d.notas += n;
    }
    return d;
}

// ---------------------------------------------------------------- vista por categoría (no se vuelve a importar)

QString soloCabecera(const Documento &doc) { return cabecera(doc.cab, doc.cabExtra); }

QString retocar(const QString &linea, const QString &id, int cat, const QString &repaso, const QString &m)
{
    static const RE reCom(QStringLiteral("%1*<!--%1*(.*?)%1*-->%1*\\z").arg(ESP));
    const auto c = reCom.match(linea);
    Meta x = c.hasMatch() ? meta(c.captured(1)) : Meta();
    QString s = c.hasMatch() ? linea.left(c.capturedStart(0)) : linea;
    static const RE reEnlace(QStringLiteral(R"x(\A( *- \[(?:\\.|[^\]\\])*\]\(<[^<>]*>\))(?: (?:)x") + simbolos().join(u'|') + QStringLiteral("))?"));
    if (const auto e = reEnlace.match(s); e.hasMatch())
        s = e.captured(1) + u' ' + simbolo(cat) + s.mid(e.capturedEnd());
    return s + comentario(id, x.h.toInt(), repaso, x.o, m, x.extra);
}

QString retitular(const QString &linea, const QString &titulo)
{
    static const RE re(QStringLiteral(R"x(\A( *- \[(?:\\.|[^\]\\])*\]\(<[^<>]*>\)(?: (?:)x") + simbolos().join(u'|') + QStringLiteral(R"x())?)(?: \*\*(?:\\.|[^*\\])+\*\*)?)x"));
    const auto e = re.match(linea);
    if (!e.hasMatch())
        return linea;
    const QString t = escapar(titulo);
    return e.captured(1) + (t.isEmpty() ? QString() : QLatin1String(" **") + t + QLatin1String("**")) + linea.mid(e.capturedEnd());
}

QString porCategoria(const Documento &doc)
{
    const QString f = doc.cab.fuente;
    QHash<QString, const Nota *> N;
    for (const Nota &n : doc.notas)
        N.insert(n.id, &n);
    QStringList out{QLatin1String("# ") + escapar(o_(doc.titulo, doc.cab.titulo)), QStringLiteral("*Vista por categoría de %1.notas.md. Los cambios hechos aquí no se importan.*").arg(escapar(f))};
    for (const int c : {1, 2, 3, 4, 5, 6, 7, 8, 0}) {
        QStringList L;
        int cuantas = 0;
        for (const Nota &n : doc.notas) {
            if (n.cat != c)
                continue;
            ++cuantas;
            const Nota *raiz = &n;
            for (int g = 0; !raiz->padre.isEmpty() && N.contains(raiz->padre) && g < 9; ++g)
                raiz = N.value(raiz->padre);
            QString l = QLatin1String("- ") + enlace(n.etiqueta, f, n.ancla);
            if (!n.titulo.isEmpty()) l += QLatin1String(" **") + escapar(n.titulo) + QLatin1String("**");
            if (!n.cita.isEmpty()) l += QStringLiteral(" “") + escapar(n.cita) + QStringLiteral("”");
            if (raiz->sec >= 0 && raiz->sec < doc.secciones.size())
                l += QStringLiteral(" · ") + escapar(doc.secciones[raiz->sec].titulo);
            L += l;
            if (!n.nota.isEmpty())
                L += sangra(n.nota, 4);
            if (const Nota *p = n.padre.isEmpty() ? nullptr : N.value(n.padre)) {
                const QString t = plano(o_(p->cita, o_(p->titulo, p->nota.section(u'\n', 0, 0))));
                static const RE cola(ESP + QLatin1String("+\\z"));
                const QString corto = t.size() > 60 ? t.left(59).remove(cola) + QStringLiteral("…") : t;
                L += QStringLiteral("    - ↳ de: «%1»").arg(escapar(o_(corto, p->etiqueta)));
            }
        }
        if (!cuantas)
            continue;
        const QString clave = QString::number(c), nombre = doc.cab.categorias.value(clave);
        out += QLatin1String("## ") + simbolo(c) + u' ' + escapar(!nombre.isEmpty() ? nombre : c ? QStringLiteral("Categoría %1").arg(c) : QStringLiteral("Sin categoría")) + QLatin1String(" (") + QString::number(cuantas) + u')';
        out += L.join(u'\n');
    }
    return out.join(QLatin1String("\n\n")) + u'\n';
}

} // namespace notasdoc
