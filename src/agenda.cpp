#include "agenda.h"

#include <QRegularExpression>

#include <algorithm>

namespace agenda {

using RE = QRegularExpression;
#define ER(nombre, ...) static const RE nombre(__VA_ARGS__)

static const char *const DiasSemana[] = {"lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo"};
static const char *const Meses[] = {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre"};

static QString mayuscula(QString s)
{
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}
static QDate fecha(const QString &s) { return QDate::fromString(s, Qt::ISODate); }
static QString iso(const QDate &d) { return d.toString(Qt::ISODate); }
static QString iso(int a, int m, int d) { return iso(QDate(a, m, d)); }
static bool valida(int a, int m, int d) { return a > 1900 && a < 3000 && QDate::isValid(a, m, d); }

QString mas(const QString &dia, int dias) { return iso(fecha(dia).addDays(dias)); }
int entre(const QString &a, const QString &b) { return int(fecha(a).daysTo(fecha(b))); }
int semanaDe(const QString &dia) { return fecha(dia).dayOfWeek() - 1; }
QString lunes(const QString &dia) { return mas(dia, -semanaDe(dia)); }

QString fold(const QString &s)
{
    static const QString con = QStringLiteral("áàäâéèëêíìïîóòöôúùüûñç"), sin = QStringLiteral("aaaaeeeeiiiioooouuuunc");
    QString r = s;
    for (QChar &c : r) {
        c = c.toLower();
        if (c.unicode() > 127)
            if (const qsizetype i = con.indexOf(c); i >= 0)
                c = sin[i];
    }
    return r;
}
static QString clave(const QString &s)
{
    ER(fuera, QStringLiteral("[#@\\-━·_.\\s/]+"));
    return fold(s).remove(fuera);
}

static QString normDia(const QString &s)
{
    ER(re, QStringLiteral("^(\\d{4})[-/](\\d{1,2})[-/](\\d{1,2})$"));
    const auto m = re.match(s);
    if (!m.hasMatch())
        return {};
    const int a = m.captured(1).toInt(), me = m.captured(2).toInt(), d = m.captured(3).toInt();
    return valida(a, me, d) ? iso(a, me, d) : QString();
}
struct Dias {
    QString dia, fin;
    explicit operator bool() const { return !dia.isEmpty(); }
};
static Dias campoDia(const QString &t)
{
    if (const qsizetype i = t.indexOf(QLatin1String("--")); i > 0) {
        const QString a = normDia(t.left(i)), b = normDia(t.mid(i + 2));
        return a.isEmpty() || b.isEmpty() ? Dias() : Dias{a, b};
    }
    return {normDia(t), {}};
}
static QString normHora(const QString &s)
{
    ER(re, QStringLiteral("^(\\d{1,2})[:.](\\d{2})$"));
    const auto m = re.match(s);
    if (!m.hasMatch() || m.captured(1).toInt() > 23 || m.captured(2).toInt() > 59)
        return {};
    return m.captured(1).rightJustified(2, u'0') + u':' + m.captured(2);
}
struct Horas {
    bool vale = false;
    QString hora, fin;
    bool incierta = false;
};
// 14:00-16:00 · 16:30------ · ----------- · ?????-????? · 10:00-?????
static Horas campoHora(const QString &t)
{
    ER(todo, QStringLiteral("^[\\d:?_-]+$"));
    ER(una, QStringLiteral("\\d{1,2}:\\d{2}"));
    ER(sobra, QStringLiteral("[\\d:]"));
    if (!todo.match(t).hasMatch())
        return {};
    QStringList h;
    qsizetype primera = -1;
    for (auto it = una.globalMatch(t); it.hasNext();) {
        const auto m = it.next();
        if (h.isEmpty())
            primera = m.capturedStart();
        h += m.captured();
    }
    const QString resto = QString(t).remove(una);
    if (sobra.match(resto).hasMatch() || h.size() > 2 || (h.isEmpty() && resto.size() < 3))
        return {};
    Horas r;
    r.hora = h.isEmpty() ? QString() : normHora(h[0]);
    r.fin = h.size() > 1 ? normHora(h[1]) : QString();
    if ((!h.isEmpty() && r.hora.isEmpty()) || (h.size() > 1 && r.fin.isEmpty()))
        return {};
    if (h.size() == 1 && primera > 0)
        std::swap(r.hora, r.fin);
    r.incierta = t.contains(u'?');
    r.vale = true;
    return r;
}

// ---------- Líneas ----------

static bool esProyecto(const QString &t)
{
    return t.size() > 2 && t[0] == u'#' && (t[1] == u'-' || t[1] == u'━') && !t[2].isSpace();
}
struct Metas {
    Elemento e;
    bool algo = false, todo = false;
    qsizetype resto = 0;
    bool conDia = false, conHora = false;
};
// Los datos del principio. «suelta»: sin «|», una persona es una sola palabra.
static Metas metas(const QString &s, bool suelta)
{
    ER(palabra, QStringLiteral("\\S+"));
    struct Trozo { QString t; qsizetype i; };
    QList<Trozo> ts;
    for (auto it = palabra.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        ts.append({m.captured(), m.capturedStart()});
    }
    const auto empieza = [](const QString &t) { return t[0] == u'@' || esProyecto(t) || campoDia(t) || campoHora(t).vale; };
    Metas r;
    qsizetype k = 0;
    while (k < ts.size()) {
        const QString &t = ts[k].t;
        if (!r.conDia) {
            if (const Dias d = campoDia(t)) {
                r.e.dia = d.dia;
                r.e.fin = d.fin;
                r.conDia = r.algo = true;
                ++k;
                continue;
            }
        }
        if (r.e.hora.isEmpty() && r.e.horaFin.isEmpty() && !r.e.incierta) {
            if (const Horas h = campoHora(t); h.vale) {
                r.e.hora = h.hora;
                r.e.horaFin = h.fin;
                r.e.incierta = h.incierta;
                r.conHora = r.algo = true;
                ++k;
                continue;
            }
        }
        if (esProyecto(t)) {
            r.e.proyectos += t;
            r.algo = true;
            ++k;
            continue;
        }
        if (t[0] == u'@' && t.size() > 1) {
            r.algo = true;
            if (suelta) {
                ER(cola, QStringLiteral("[.,;:]+$"));
                r.e.personas += t.mid(1).remove(cola);
                ++k;
                continue;
            }
            QStringList nombre{t.mid(1)};
            for (++k; k < ts.size() && !empieza(ts[k].t); ++k)
                nombre += ts[k].t;
            r.e.personas += nombre.join(u' ');
            continue;
        }
        break;
    }
    r.todo = k >= ts.size();
    r.resto = k < ts.size() ? ts[k].i : s.size();
    return r;
}

struct Linea {
    Elemento e;
    int marca = -1; // -1 sin casilla, 0 vacía, 1 marcada
};
static Linea leerLinea(const QString &cuerpo)
{
    ER(casilla, QStringLiteral("^\\[([ xX/>-])\\]\\s?"));
    ER(hecha, QStringLiteral("\\s*✅\\s*(\\d{4}-\\d{2}-\\d{2})\\s*$"));
    ER(redes, QStringLiteral("\\s*📣([^|]*)$"));
    QString s = cuerpo;
    Linea r;
    if (const auto m = casilla.match(s); m.hasMatch()) {
        r.marca = m.captured(1).toLower() == QLatin1String("x");
        s = s.mid(m.capturedLength());
    }
    QString el;
    if (const auto m = hecha.match(s); m.hasMatch()) {
        el = m.captured(1);
        s.truncate(m.capturedStart());
    }
    bool conRedes = false;
    QStringList lasRedes;
    if (const auto m = redes.match(s); m.hasMatch()) {
        conRedes = true;
        for (const QString &x : m.captured(1).split(u','))
            if (!x.trimmed().isEmpty())
                lasRedes += x.trimmed();
        s.truncate(m.capturedStart());
    }
    bool puesto = false;
    if (const qsizetype barra = s.indexOf(u'|'); barra >= 0) {
        const Metas m = metas(s.left(barra), false);
        if (m.algo && m.todo) {
            r.e = m.e;
            r.e.texto = s.mid(barra + 1).trimmed();
            puesto = true;
        }
    }
    if (!puesto) {
        const Metas m = metas(s, true);
        r.e = m.e;
        r.e.texto = s.mid(m.resto).trimmed();
    }
    r.e.hechaEl = el;
    r.e.conRedes = conRedes;
    r.e.redes = lasRedes;
    return r;
}

static QString horaDeEvento(const Elemento &e)
{
    if (!e.hora.isEmpty())
        return e.hora + (!e.horaFin.isEmpty() ? u'-' + e.horaFin : e.incierta ? QStringLiteral("-\?\?\?\?\?") : QStringLiteral("------"));
    if (!e.horaFin.isEmpty())
        return QStringLiteral("\?\?\?\?\?-") + e.horaFin;
    return e.incierta ? QStringLiteral("\?\?\?\?\?-\?\?\?\?\?") : QStringLiteral("-----------");
}
static QString sinCola(QString s)
{
    while (!s.isEmpty() && s.back().isSpace())
        s.chop(1);
    return s;
}
QString formatear(const Elemento &e)
{
    QStringList m;
    if (!e.dia.isEmpty())
        m += e.fin.isEmpty() ? e.dia : e.dia + QLatin1String("--") + e.fin;
    if (e.clase == Evento)
        m += horaDeEvento(e);
    else if (!e.hora.isEmpty() || !e.horaFin.isEmpty())
        m += e.hora.isEmpty() ? QStringLiteral("\?\?\?\?\?-") + e.horaFin : e.horaFin.isEmpty() ? e.hora : e.hora + u'-' + e.horaFin;
    m += e.proyectos;
    for (const QString &p : e.personas)
        m += u'@' + p;
    ER(saltos, QStringLiteral("\\s*\\n\\s*"));
    const QString texto = QString(e.texto).replace(saltos, QStringLiteral(" "));
    QString s = QStringLiteral("- ") + (e.clase == Evento ? QString() : e.hecha ? QStringLiteral("[x] ") : QStringLiteral("[ ] "));
    s += m.isEmpty() ? texto : m.join(u' ') + QLatin1String(" | ") + texto;
    if (e.conRedes)
        s += QStringLiteral(" 📣") + (e.redes.isEmpty() ? QString() : u' ' + e.redes.join(QLatin1String(", ")));
    if (e.hecha && !e.hechaEl.isEmpty())
        s += QStringLiteral(" ✅ ") + e.hechaEl;
    return sinCola(s);
}

// ---------- Documento ----------

static QString escalar(QString v)
{
    v = v.trimmed();
    if (v.size() > 1 && ((v.startsWith(u'"') && v.endsWith(u'"')) || (v.startsWith(u'\'') && v.endsWith(u'\''))))
        return v.mid(1, v.size() - 2).replace(QLatin1String("\\\""), QLatin1String("\"")).replace(QLatin1String("''"), QLatin1String("'"));
    if (!v.startsWith(u'#')) {
        ER(nota, QStringLiteral("\\s+#.*$"));
        v.remove(nota);
    }
    return v;
}
static QStringList enLinea(const QString &v) // [a, b]
{
    QStringList r;
    for (const QString &x : v.mid(1, v.size() - 2).split(u','))
        if (!x.trimmed().isEmpty())
            r += escalar(x);
    return r;
}

QString claseDeSeccion(const QString &titulo)
{
    ER(raro, QStringLiteral("[^a-z ]"));
    static const QHash<QString, QString> nombres{
        {QStringLiteral("tareas"), QStringLiteral("tareas")}, {QStringLiteral("en espera"), QStringLiteral("espera")}, {QStringLiteral("espera"), QStringLiteral("espera")},
        {QStringLiteral("difusion"), QStringLiteral("difusion")}, {QStringLiteral("calendario"), QStringLiteral("calendario")}, {QStringLiteral("calendario pasado"), QStringLiteral("pasado")},
        {QStringLiteral("pasado"), QStringLiteral("pasado")}, {QStringLiteral("hecho"), QStringLiteral("hecho")}, {QStringLiteral("hechas"), QStringLiteral("hecho")}};
    return nombres.value(fold(titulo).remove(raro).trimmed());
}
static bool esSeccion(const QString &l) { return l.size() > 2 && l.startsWith(QLatin1String("##")) && l[2].isSpace(); }
static QString tituloDe(const QString &l)
{
    ER(ini, QStringLiteral("^##\\s+"));
    ER(fin, QStringLiteral("\\s+#+\\s*$"));
    return QString(l).remove(ini).remove(fin);
}
static int etiquetaDeDia(const QString &l) // «Lunes», «Viernes (festivo)», «==Lunes 12==»
{
    ER(re, QStringLiteral("^\\s*=*\\s*([a-záéíóúñ]+)(?:\\s+\\d{1,2})?\\s*(?:\\([^)]*\\))?\\s*=*\\s*$"), RE::CaseInsensitiveOption);
    const auto m = re.match(l);
    if (!m.hasMatch())
        return -1;
    static const QStringList dias{QStringLiteral("lunes"), QStringLiteral("martes"), QStringLiteral("miercoles"), QStringLiteral("jueves"), QStringLiteral("viernes"), QStringLiteral("sabado"), QStringLiteral("domingo")};
    return int(dias.indexOf(fold(m.captured(1))));
}
static QString lunesDeCabecera(const QString &l)
{
    ER(re, QStringLiteral("^#{2,6}\\s+(.+?)\\s*·\\s*semana del\\s+(\\d{1,2})\\b"), RE::CaseInsensitiveOption);
    ER(corte, QStringLiteral("[\\s-]"));
    ER(cifras, QStringLiteral("(\\d{4})"));
    const auto m = re.match(l);
    if (!m.hasMatch())
        return {};
    const QString mes = fold(m.captured(1).section(corte, 0, 0)).replace(QLatin1String("setiembre"), QLatin1String("septiembre"));
    const auto a = cifras.match(m.captured(1));
    int n = 0;
    while (n < 12 && mes != QLatin1String(Meses[n]))
        ++n;
    const int ano = a.captured(1).toInt(), d = m.captured(2).toInt();
    if (n == 12 || !a.hasMatch() || !valida(ano, n + 1, d))
        return {};
    const QString s = iso(ano, n + 1, d);
    return semanaDe(s) == 0 ? s : QString();
}
QString cabeceraSemana(const QString &lun)
{
    const QDate a = fecha(lun), b = a.addDays(4);
    const QString ma = mayuscula(QString::fromUtf8(Meses[a.month() - 1])), mb = mayuscula(QString::fromUtf8(Meses[b.month() - 1]));
    const QString que = a.year() != b.year() ? QStringLiteral("%1 %2-%3 %4").arg(ma).arg(a.year()).arg(mb).arg(b.year())
        : a.month() != b.month() ? QStringLiteral("%1-%2 %3").arg(ma, mb).arg(a.year()) : QStringLiteral("%1 %2").arg(ma).arg(a.year());
    return QStringLiteral("### %1 · semana del %2 - %3").arg(que).arg(a.day(), 2, 10, QLatin1Char('0')).arg(b.day(), 2, 10, QLatin1Char('0'));
}

bool esAgenda(const QString &t)
{
    int p = 0;
    if (t.startsWith(QLatin1String("---"))) {
        const qsizetype fin = t.indexOf(QLatin1String("\n---"), 3), k = t.indexOf(QLatin1String("\nproyectos:"));
        if (fin > 0 && k >= 0 && k < fin)
            p += 2;
    }
    ER(cal, QStringLiteral("^## Calendario[ \\t\\r]*$"), RE::MultilineOption);
    ER(tar, QStringLiteral("^## (?:Tareas|En espera|Difusión)[ \\t\\r]*$"), RE::MultilineOption);
    if (t.contains(QLatin1String("\n## Calendario")) && cal.match(t).hasMatch())
        p += 2;
    if (p >= 2 && tar.match(t).hasMatch())
        ++p;
    return p >= 3;
}

static void leerCabecera(const QString &yaml, Documento &d, const QString &hoy)
{
    ER(arriba, QStringLiteral("^([^\\s#-][^:]*):(?:\\s+(.*))?$"));
    ER(item, QStringLiteral("^\\s*-\\s?(.*)$"));
    ER(par, QStringLiteral("^\\s+([^:]+?):\\s*(.*)$"));
    QString k, curso;
    QStringList festivos, cats;
    const auto lista = [&](const QString &v) {
        if (k == QLatin1String("festivos"))
            festivos += v;
        else if (k == QLatin1String("categorias"))
            cats += v;
    };
    for (const QString &l : yaml.split(u'\n')) {
        if (const auto m = arriba.match(l); m.hasMatch()) {
            k = m.captured(1).trimmed();
            const QString v = m.captured(2).trimmed();
            if (v.startsWith(u'[') && v.endsWith(u']')) {
                for (const QString &x : enLinea(v))
                    lista(x);
            } else if (k == QLatin1String("curso")) {
                curso = escalar(v);
            } else if (k == QLatin1String("espera_aviso_dias") && escalar(v).toInt() > 0) {
                d.avisoEspera = escalar(v).toInt();
            }
            continue;
        }
        if (l.trimmed().isEmpty() || l.trimmed().startsWith(u'#'))
            continue;
        if (const auto m = item.match(l); m.hasMatch()) {
            lista(escalar(m.captured(1)));
        } else if (const auto m2 = par.match(l); m2.hasMatch() && k == QLatin1String("tipos")) {
            d.tipos.append({escalar(m2.captured(1)), escalar(m2.captured(2))});
        }
    }
    for (const QString &c : std::as_const(cats)) {
        const QString n = c.trimmed();
        if (!n.isEmpty())
            d.categoriasEscritas += n;
        if (!n.isEmpty() && claseDeSeccion(n).isEmpty() && std::none_of(d.categorias.cbegin(), d.categorias.cend(), [&](const QString &x) { return fold(x) == fold(n); }))
            d.categorias += n;
    }
    for (const QString &f : std::as_const(festivos)) {
        const Dias x = campoDia(f.trimmed());
        if (!x)
            continue;
        QString y = x.dia;
        d.festivos += y;
        for (int n = 1; !x.fin.isEmpty() && y < x.fin && n < 400; ++n)
            d.festivos += y = mas(y, 1);
    }
    const Dias c = campoDia(curso.trimmed());
    if (c && !c.fin.isEmpty() && c.fin >= c.dia) {
        d.cursoDesde = c.dia;
        d.cursoHasta = c.fin;
    } else {
        const QDate h = fecha(hoy);
        const int a = h.month() >= 9 ? h.year() : h.year() - 1;
        d.cursoDesde = iso(a, 9, 1);
        d.cursoHasta = iso(a + 1, 7, 31);
    }
}

static int sangriaDe(const QString &l)
{
    int n = 0;
    for (const QChar c : l) {
        if (c == u'\t')
            n += 4;
        else if (c == u' ')
            ++n;
        else
            break;
    }
    return n;
}
static QString sinTabs(QString l) { return l.replace(u'\t', QLatin1String("    ")); }
static bool vacia(const QString &l) { return l.trimmed().isEmpty(); }

// El elemento de esa línea. Falso: es un hueco para escribir («- 2026-10-30»).
static bool elementoDe(const QString &cuerpo, const QString &sec, const QString &hoy, const QString &diaDe, Elemento &e)
{
    Linea p = leerLinea(cuerpo);
    const bool cal = sec == QLatin1String("calendario") || sec == QLatin1String("pasado");
    if (cal && p.e.dia.isEmpty())
        p.e.dia = diaDe;
    if (cal && p.marca < 0 && !p.e.dia.isEmpty() && p.e.texto.isEmpty() && p.e.proyectos.isEmpty() && p.e.personas.isEmpty() && p.e.hora.isEmpty() && p.e.horaFin.isEmpty() && !p.e.conRedes)
        return false;
    e = p.e;
    e.clase = sec == QLatin1String("espera") ? Espera : sec == QLatin1String("difusion") ? Difusion
        : cal ? (p.marca < 0 && !e.dia.isEmpty() ? Evento : Tarea) : sec == QLatin1String("hecho") && e.conRedes ? Difusion : Tarea;
    if (e.clase == Evento) {
        e.hechaEl.clear();
    } else {
        e.hecha = sec == QLatin1String("hecho") ? p.marca != 0 : p.marca == 1;
        if (e.hecha && e.hechaEl.isEmpty())
            e.hechaEl = hoy;
        if (!e.hecha)
            e.hechaEl.clear();
    }
    return true;
}

const Elemento *Documento::enLinea(int ln) const
{
    for (const Elemento &e : elementos)
        if (e.ln == ln)
            return &e;
    return nullptr;
}

Documento leer(const QString &texto, const QString &hoy)
{
    Documento d;
    const QStringList L = texto.split(u'\n');
    qsizetype n = 0;
    if (L[0] == QLatin1String("---")) {
        for (qsizetype i = 1; i < L.size(); ++i)
            if (sinCola(L[i]) == QLatin1String("---")) {
                leerCabecera(L.mid(1, i - 1).join(u'\n'), d, hoy);
                n = i + 1;
                break;
            }
    }
    if (d.cursoHasta.isEmpty())
        leerCabecera({}, d, hoy);

    ER(titulo, QStringLiteral("^#{1,6}\\s"));
    ER(punto, QStringLiteral("^(\\s*)[-*+]\\s+(.*)$"));
    QString sec, cat, semana, dia;
    Elemento cur;
    bool hay = false;
    int sangria = 0;
    const auto cerrar = [&] {
        if (!hay)
            return;
        while (!cur.notas.isEmpty() && cur.notas.last().isEmpty())
            cur.notas.removeLast();
        while (!cur.notas.isEmpty() && cur.notas.first().isEmpty())
            cur.notas.removeFirst();
        d.elementos.append(cur);
        hay = false;
    };
    const auto nuevo = [&](const QString &cuerpo, bool cal) {
        cerrar();
        Elemento e;
        if (elementoDe(cuerpo, sec, hoy, cal ? dia : QString(), e)) {
            e.ln = int(n);
            if (!cat.isEmpty() && e.clase == Tarea)
                e.categoria = cat;
            cur = e;
            hay = true;
        }
    };
    for (; n < L.size(); ++n) {
        const QString &l = L[n];
        if (esSeccion(l)) {
            cerrar();
            const QString t = tituloDe(l);
            sec = claseDeSeccion(t);
            cat.clear();
            if (sec.isEmpty())
                for (const QString &c : std::as_const(d.categorias))
                    if (fold(c) == fold(t.trimmed())) {
                        cat = c;
                        sec = QStringLiteral("tareas");
                    }
            semana.clear();
            dia.clear();
            continue;
        }
        if (sec.isEmpty())
            continue;
        if (vacia(l)) {
            if (hay)
                cur.notas += QString();
            continue;
        }
        const bool cal = sec == QLatin1String("calendario") || sec == QLatin1String("pasado");
        if (titulo.match(l).hasMatch()) {
            cerrar();
            if (cal) {
                semana = lunesDeCabecera(l);
                dia.clear();
            }
            continue;
        }
        const auto m = punto.match(l);
        // Un guion al mismo nivel (o casi) que el elemento anterior es otro elemento; más adentro, es una nota.
        if (m.hasMatch() && (!hay || sangriaDe(l) <= sangria + 1)) {
            nuevo(m.captured(2), cal);
            sangria = sangriaDe(l);
            continue;
        }
        if (hay && l[0].isSpace()) {
            if (!cur.notas.isEmpty() && cur.notas.last().isEmpty() && std::all_of(cur.notas.cbegin(), cur.notas.cend(), [](const QString &x) { return x.isEmpty(); }))
                cur.notas.clear();
            const QString x = sinTabs(l);
            cur.notas += x.mid(qMin(sangriaDe(x), sangria + 2));
            continue;
        }
        if (cal) {
            if (const int k = etiquetaDeDia(l); k >= 0) {
                cerrar();
                dia = semana.isEmpty() ? QString() : mas(semana, k);
                continue;
            }
        }
        nuevo(l.trimmed(), cal);
    }
    cerrar();
    return d;
}

// ---------- Cambios ----------

namespace {

struct Taller { // un archivo mientras se cambia
    QStringList L;
    Documento d;
    QString hoy;
};
Taller taller(const QString &texto, const QString &hoy) { return {texto.split(u'\n'), leer(texto, hoy), hoy}; }

struct Pegado { // qué líneas se cambian por cuáles
    qsizetype l0 = 0, l1 = 0;
    QStringList nuevas;
};
void aplicar(QStringList &L, const Pegado &p) { L = L.mid(0, p.l0) + p.nuevas + L.mid(p.l1); }

Pegado sitio(const Taller &t, const QStringList &L, const Elemento &e, const QString &linea)
{
    struct Sec { QString clase, titulo; qsizetype i; };
    QList<Sec> secs;
    for (qsizetype i = 0; i < L.size(); ++i)
        if (esSeccion(L[i])) {
            const QString x = tituloDe(L[i]);
            secs.append({claseDeSeccion(x), fold(x.trimmed()), i});
        }
    const qsizetype finTexto = !L.isEmpty() && L.last().isEmpty() ? L.size() - 1 : L.size();
    const auto finSec = [&](qsizetype i) {
        for (const Sec &s : secs)
            if (s.i > i)
                return s.i;
        return finTexto;
    };
    const auto sinBlancos = [&](qsizetype desde, qsizetype hasta) {
        while (hasta - 1 > desde && vacia(L[hasta - 1]))
            --hasta;
        return hasta;
    };
    const auto primera = [&](const QStringList &clases) {
        for (const Sec &s : secs)
            if (clases.contains(s.clase))
                return s.i;
        return qsizetype(-1);
    };
    const auto hueco = [&](qsizetype en) { return en > 0 && !vacia(L[en - 1]) ? QStringList{QString()} : QStringList(); };

    if (e.clase != Evento) {
        const QString clase = e.clase == Espera ? QStringLiteral("espera") : e.clase == Difusion ? QStringLiteral("difusion") : QStringLiteral("tareas");
        QString cat;
        if (e.clase == Tarea && !e.categoria.isEmpty())
            for (const QString &c : t.d.categorias)
                if (fold(c) == fold(e.categoria))
                    cat = c;
        qsizetype s = -1;
        for (const Sec &x : std::as_const(secs))
            if (s < 0 && (cat.isEmpty() ? x.clase == clase : x.clase.isEmpty() && x.titulo == fold(cat)))
                s = x.i;
        if (s < 0) {
            const qsizetype sig = primera({QStringLiteral("calendario"), QStringLiteral("hecho"), QStringLiteral("pasado")}), en = sig >= 0 ? sig : finTexto;
            const QString nombre = !cat.isEmpty() ? cat : e.clase == Espera ? QStringLiteral("En espera") : e.clase == Difusion ? QStringLiteral("Difusión") : QStringLiteral("Tareas");
            return {en, en, hueco(en) + QStringList{QStringLiteral("## ") + nombre, {}, linea, {}}};
        }
        const qsizetype fin = finSec(s);
        qsizetype ultima = -1;
        for (qsizetype i = s + 1; i < fin; ++i)
            if (!vacia(L[i]))
                ultima = i;
        if (ultima >= 0)
            return {ultima + 1, ultima + 1, {linea}};
        qsizetype l1 = s + 1;
        while (l1 < fin && vacia(L[l1]))
            ++l1;
        return {s + 1, l1, {{}, linea, {}}};
    }

    // Evento: debajo de su día, en su semana del Calendario.
    const QString &D = e.dia, lun = lunes(D), con = QStringLiteral("    ") + linea;
    const int k = semanaDe(D);
    const QString dia = mayuscula(QString::fromUtf8(DiasSemana[k])) + (t.d.festivos.contains(D) ? QStringLiteral(" (festivo)") : QString());
    const qsizetype cal = primera({QStringLiteral("calendario")});
    if (cal < 0) {
        const qsizetype sig = primera({QStringLiteral("hecho"), QStringLiteral("pasado")}), en = sig >= 0 ? sig : finTexto;
        return {en, en, hueco(en) + QStringList{QStringLiteral("## Calendario"), {}, cabeceraSemana(lun), {}, dia, con, {}}};
    }
    ER(cabecera, QStringLiteral("^#{3,6}\\s"));
    const qsizetype fin = finSec(cal);
    struct Sem { qsizetype i; QString lun; };
    QList<Sem> sems;
    for (qsizetype i = cal + 1; i < fin; ++i)
        if (cabecera.match(L[i]).hasMatch())
            sems.append({i, lunesDeCabecera(L[i])});
    qsizetype w = -1, sig = -1;
    for (const Sem &x : std::as_const(sems)) {
        if (w < 0 && x.lun == lun)
            w = x.i;
        if (sig < 0 && !x.lun.isEmpty() && x.lun > lun)
            sig = x.i;
    }
    if (w < 0) {
        const qsizetype en = sig >= 0 ? sig : sinBlancos(cal, fin);
        return {en, en, hueco(en) + QStringList{cabeceraSemana(lun), {}, dia, con} + (sig >= 0 ? QStringList{QString()} : QStringList())};
    }
    qsizetype finW = fin;
    for (const Sem &x : std::as_const(sems))
        if (x.i > w) {
            finW = x.i;
            break;
        }
    struct UnDia { qsizetype i; int k; };
    QList<UnDia> dias;
    for (qsizetype i = w + 1; i < finW; ++i)
        if (!L[i].isEmpty() && !L[i][0].isSpace())
            if (const int kk = etiquetaDeDia(L[i]); kk >= 0)
                dias.append({i, kk});
    qsizetype dl = -1, despues = -1;
    for (const UnDia &x : std::as_const(dias)) {
        if (dl < 0 && x.k == k)
            dl = x.i;
        if (despues < 0 && x.k > k)
            despues = x.i;
    }
    if (dl < 0) {
        const qsizetype en = despues >= 0 ? despues : sinBlancos(w, finW);
        return {en, en, {dia, con}};
    }
    qsizetype finD = finW;
    for (const UnDia &x : std::as_const(dias))
        if (x.i > dl) {
            finD = x.i;
            break;
        }
    finD = sinBlancos(dl, finD);
    ER(item, QStringLiteral("^ {0,5}[-*+]\\s"));
    QList<qsizetype> suyos;
    for (qsizetype i = dl + 1; i < finD; ++i)
        if (item.match(L[i]).hasMatch())
            suyos += i;
    const RE solo(QStringLiteral("^\\s*[-*+]\\s+") + D + QStringLiteral("\\s*$"));
    if (suyos.size() == 1 && solo.match(L[suyos[0]]).hasMatch())
        return {suyos[0], suyos[0] + 1, {con}};
    // Periodos, luego sin hora, luego por hora.
    const auto orden = [](const QString &x) {
        ER(per, QStringLiteral("^\\s*[-*+]\\s+\\d{4}-\\d{2}-\\d{2}--\\d{4}-\\d{2}-\\d{2}"));
        ER(hora, QStringLiteral("^\\s*[-*+]\\s+(?:\\d{4}-\\d{2}-\\d{2}(?:--\\d{4}-\\d{2}-\\d{2})?\\s+)?(\\d{1,2}:\\d{2})"));
        const QString h = hora.match(x).captured(1);
        return (per.match(x).hasMatch() ? QStringLiteral("0") : QStringLiteral("1")) + (h.isEmpty() ? QString() : h.rightJustified(5, u'0'));
    };
    const QString mio = orden(con);
    for (const qsizetype i : std::as_const(suyos))
        if (!solo.match(L[i]).hasMatch() && orden(L[i]) > mio)
            return {i, i, {con}};
    return {finD, finD, {con}};
}

// Pone el elemento (y sus notas) donde le toca. Devuelve su línea.
int colocar(Taller &t, const Elemento &e, const QStringList &notas)
{
    const QString linea = formatear(e);
    Pegado p = sitio(t, t.L, e, linea);
    qsizetype k = 0;
    while (k < p.nuevas.size() && p.nuevas[k].trimmed() != linea.trimmed())
        ++k;
    if (k == p.nuevas.size())
        k = -1;
    if (k >= 0 && !notas.isEmpty()) {
        const QString s(sangriaDe(p.nuevas[k]), u' ');
        for (qsizetype i = 0; i < notas.size(); ++i)
            p.nuevas.insert(k + 1 + i, vacia(notas[i]) ? notas[i] : s + notas[i]);
    }
    aplicar(t.L, p);
    return int(p.l0 + qMax(qsizetype(0), k));
}

// Las líneas del elemento: la suya y las de debajo que estén más adentro.
std::pair<qsizetype, qsizetype> bloque(const QStringList &L, qsizetype ln)
{
    ER(titulo, QStringLiteral("^#{1,6}\\s"));
    const int s = sangriaDe(L[ln]);
    qsizetype ultima = ln;
    for (qsizetype e = ln + 1; e < L.size(); ++e) {
        if (vacia(L[e]))
            continue;
        if (sangriaDe(L[e]) <= s || titulo.match(L[e]).hasMatch())
            break;
        ultima = e;
    }
    return {ln, ultima + 1};
}
QStringList notasDe(const QStringList &L, qsizetype a, qsizetype b)
{
    const int s = sangriaDe(L[a]);
    QStringList r;
    for (qsizetype i = a + 1; i < b; ++i)
        r += vacia(L[i]) ? L[i] : sinTabs(L[i]).mid(qMin(s, sangriaDe(L[i])));
    return r;
}
bool enCalendario(const QStringList &L, qsizetype i)
{
    for (; i >= 0; --i)
        if (esSeccion(L[i])) {
            const QString c = claseDeSeccion(tituloDe(L[i]));
            return c == QLatin1String("calendario") || c == QLatin1String("pasado");
        }
    return false;
}
struct SuDia { qsizetype i = -1; QString dia; bool borrado = false; };
SuDia diaDeLinea(const QStringList &L, qsizetype i)
{
    ER(cabecera, QStringLiteral("^#{3,6}\\s"));
    for (qsizetype j = i; j >= 0; --j) {
        const QString &l = L[j];
        if (l.startsWith(u'#'))
            return {};
        if (vacia(l) || l[0].isSpace())
            continue;
        const int k = etiquetaDeDia(l);
        if (k < 0)
            return {};
        for (qsizetype h = j - 1; h >= 0; --h) {
            if (cabecera.match(L[h]).hasMatch()) {
                const QString lun = lunesDeCabecera(L[h]);
                return lun.isEmpty() ? SuDia() : SuDia{j, mas(lun, k)};
            }
            if (esSeccion(L[h]))
                return {};
        }
        return {};
    }
    return {};
}
// Quita el elemento. Si un día laborable se queda sin eventos, vuelve su línea vacía.
struct Quitado { qsizetype a; QStringList notas; SuDia dia; };
Quitado quitar(Taller &t, const Elemento &e)
{
    const auto [a, b] = bloque(t.L, e.ln);
    Quitado q{a, notasDe(t.L, a, b), {}};
    const bool cal = e.clase == Evento && enCalendario(t.L, a);
    if (cal)
        q.dia = diaDeLinea(t.L, a);
    t.L.remove(a, b - a);
    if (q.dia.i >= 0) {
        const QString sig = t.L.value(q.dia.i + 1);
        if (sig.isEmpty() || !sig[0].isSpace() || vacia(sig)) {
            const QString &D = q.dia.dia;
            if (semanaDe(D) < 5 && !t.d.festivos.contains(D) && D >= lunes(t.hoy) && D <= t.d.cursoHasta) {
                t.L.insert(q.dia.i + 1, QStringLiteral("    - ") + D);
            } else {
                t.L.removeAt(q.dia.i);
                q.dia.borrado = true;
            }
        }
    }
    return q;
}
Resultado hecho(const Taller &t, const QString &antes, qsizetype ln)
{
    const QString nuevo = t.L.join(u'\n');
    return {nuevo != antes, nuevo, int(ln)};
}
Resultado mover(Taller &t, const QString &antes, const Elemento &e, const Elemento &x)
{
    const Quitado q = quitar(t, e);
    const int ln = colocar(t, x, q.notas);
    return hecho(t, antes, ln);
}
Resultado enSuSitio(Taller &t, const QString &antes, const Elemento &x)
{
    const QString &l = t.L[x.ln];
    qsizetype n = 0;
    while (n < l.size() && l[n].isSpace())
        ++n;
    t.L[x.ln] = l.left(n) + formatear(x);
    return hecho(t, antes, x.ln);
}
void llevarA(Elemento &e, const QString &dia)
{
    if (!e.fin.isEmpty())
        e.fin = mas(dia, entre(e.dia, e.fin));
    e.dia = dia;
}
QList<Subtarea> subsDe(const QStringList &L, qsizetype a, qsizetype b)
{
    ER(re, QStringLiteral("^(\\s*)[-*+]\\s+\\[([ xX])\\]\\s?(.*)$"));
    QList<Subtarea> r;
    QList<int> pila;
    for (qsizetype i = a + 1; i < b; ++i) {
        const auto m = re.match(sinTabs(L[i]));
        if (!m.hasMatch())
            continue;
        Subtarea s;
        s.sangria = int(m.capturedLength(1));
        while (!pila.isEmpty() && pila.last() >= s.sangria)
            pila.removeLast();
        pila += s.sangria;
        s.nivel = int(pila.size());
        s.ln = int(i);
        s.hecha = m.captured(2) != QLatin1String(" ");
        s.texto = m.captured(3).trimmed();
        r += s;
    }
    for (qsizetype k = 0; k < r.size(); ++k) {
        qsizetype j = k + 1;
        while (j < r.size() && r[j].sangria > r[k].sangria)
            ++j;
        r[k].fin = r[j - 1].ln + 1;
    }
    return r;
}

} // namespace

QList<Subtarea> subtareas(const QString &texto, const Elemento &e)
{
    const QStringList L = texto.split(u'\n');
    if (e.ln < 0 || e.ln >= L.size())
        return {};
    const auto [a, b] = bloque(L, e.ln);
    return subsDe(L, a, b);
}

void ponerClase(Elemento &e, Clase c, const QString &hoy)
{
    if (c == e.clase)
        return;
    if (c == Evento) {
        if (e.dia.isEmpty())
            e.dia = hoy;
        e.hecha = false;
        e.hechaEl.clear();
    }
    if (e.clase == Evento)
        e.fin.clear();
    if (c == Espera && e.dia.isEmpty())
        e.dia = hoy;
    if (c != Difusion) {
        e.conRedes = false;
        e.redes.clear();
    }
    e.clase = c;
}

Resultado insertar(const QString &texto, const Elemento &e, const QStringList &notas, const QString &hoy)
{
    Taller t = taller(texto, hoy);
    const int ln = colocar(t, e, notas);
    return hecho(t, texto, ln);
}

Resultado cambiar(const QString &texto, const Elemento &antes, const Elemento &ahora, const QString &hoy)
{
    Taller t = taller(texto, hoy);
    if (antes.ln < 0 || antes.ln >= t.L.size())
        return {};
    Elemento x = ahora;
    x.ln = antes.ln;
    const bool quieto = x.clase == antes.clase && x.hecha == antes.hecha && x.categoria == antes.categoria
        && (x.clase != Evento || (x.dia == antes.dia && x.fin == antes.fin && x.hora == antes.hora));
    return quieto ? enSuSitio(t, texto, x) : mover(t, texto, antes, x);
}

Resultado accion(const QString &texto, const Elemento &e, const QString &a, const Valor &v, const QString &hoy)
{
    Taller t = taller(texto, hoy);
    if (e.ln < 0 || e.ln >= t.L.size())
        return {};
    Elemento x = e;
    const auto es = [&](const char *q) { return a == QLatin1String(q); };
    if (es("subt") || es("subdel") || es("subadd") || es("subtxt")) {
        ER(saltos, QStringLiteral("\\s*\\n\\s*"));
        const auto [b0, b1] = bloque(t.L, e.ln);
        const QList<Subtarea> subs = subsDe(t.L, b0, b1);
        const Subtarea *s = nullptr;
        for (const Subtarea &z : subs)
            if (z.ln == v.ln)
                s = &z;
        const QString limpio = QString(v.texto).replace(saltos, QStringLiteral(" ")).trimmed();
        if (es("subadd")) {
            if (limpio.isEmpty() || (v.ln >= 0 && !s))
                return {};
            int sangria = sangriaDe(t.L[b0]) + 4;
            if (s)
                sangria = s->sangria + 4;
            else if (!subs.isEmpty())
                sangria = std::min_element(subs.cbegin(), subs.cend(), [](const Subtarea &p, const Subtarea &q) { return p.sangria < q.sangria; })->sangria;
            const int en = s ? s->fin : subs.isEmpty() ? int(b0) + 1 : subs.last().ln + 1;
            t.L.insert(en, QString(sangria, u' ') + QStringLiteral("- [ ] ") + limpio);
            return hecho(t, texto, en);
        }
        if (!s)
            return {};
        if (es("subdel")) {
            t.L.remove(s->ln, s->fin - s->ln);
            return hecho(t, texto, e.ln);
        }
        ER(re, QStringLiteral("^(\\s*)[-*+]\\s+\\[([ xX])\\]\\s?(.*)$"));
        if (es("subtxt")) {
            if (limpio.isEmpty())
                return {};
            const auto m = re.match(t.L[s->ln]);
            t.L[s->ln] = m.captured(1) + QStringLiteral("- [") + m.captured(2) + QStringLiteral("] ") + limpio;
            return hecho(t, texto, s->ln);
        }
        ER(caja, QStringLiteral("\\[[ xX]\\]"));
        for (const Subtarea &z : subs)
            if (z.ln == s->ln || (!s->hecha && z.ln > s->ln && z.ln < s->fin)) {
                const auto m = caja.match(t.L[z.ln]);
                t.L[z.ln].replace(m.capturedStart(), m.capturedLength(), s->hecha ? QStringLiteral("[ ]") : QStringLiteral("[x]"));
            }
        return hecho(t, texto, s->ln);
    }

    const QString dia = es("hoy") ? hoy : es("manana") ? mas(hoy, 1) : es("lunes") ? mas(lunes(hoy), 7)
        : es("semana") ? mas(!e.dia.isEmpty() && e.dia > hoy ? e.dia : hoy, 7) : es("fecha") ? v.texto : QString();
    if (es("hoy") || es("manana") || es("lunes") || es("semana") || es("fecha")) {
        if (dia.isEmpty())
            return {};
        if (x.clase == Evento) {
            llevarA(x, dia);
        } else {
            if (x.clase == Espera)
                x.clase = Tarea;
            x.dia = dia;
            x.hecha = false;
            x.hechaEl.clear();
        }
    } else if (es("sinfecha")) {
        if (x.clase == Evento)
            return {};
        x.dia.clear();
        x.hora.clear();
        x.horaFin.clear();
        if (x.clase == Espera)
            x.clase = Tarea;
    } else if (es("hora")) {
        x.hora = v.texto;
        x.horaFin = v.texto.isEmpty() ? QString() : v.texto2;
    } else if (es("tipo")) {
        x.categoria.clear();
        if (v.texto.startsWith(QLatin1String("cat:"))) {
            ponerClase(x, Tarea, hoy);
            x.categoria = v.texto.mid(4);
        } else {
            ponerClase(x, v.texto == QLatin1String("evento") ? Evento : v.texto == QLatin1String("espera") ? Espera : v.texto == QLatin1String("difusion") ? Difusion : Tarea, hoy);
        }
    } else if (es("desmarcar")) {
        x.hecha = false;
        x.hechaEl.clear();
    } else if (es("cuenta")) {
        ER(marca, QStringLiteral("(^|\\s)#countdown(?=\\s|$)"), RE::CaseInsensitiveOption);
        ER(blancos, QStringLiteral("\\s{2,}"));
        const QString resto = QString(x.texto).replace(marca, QStringLiteral(" ")).replace(blancos, QStringLiteral(" ")).trimmed();
        x.texto = resto;
        if (!v.texto.isEmpty()) {
            x.dia = v.texto;
            x.fin = v.texto2;
            x.texto = (resto + QStringLiteral(" #countdown")).trimmed();
        }
    } else if (es("hecha")) {
        x.hecha = true;
        x.hechaEl = hoy;
        const Quitado q = quitar(t, e);
        const QString linea = formatear(x);
        QStringList &L = t.L;
        const auto sec = [&](const char *c) {
            for (qsizetype i = 0; i < L.size(); ++i)
                if (esSeccion(L[i]) && claseDeSeccion(tituloDe(L[i])) == QLatin1String(c))
                    return i;
            return qsizetype(-1);
        };
        const qsizetype h = sec("hecho");
        if (h < 0) {
            const qsizetype p = sec("pasado"), en = p >= 0 ? p : L.last().isEmpty() ? L.size() - 1 : L.size();
            const QStringList pre = en > 0 && !vacia(L[en - 1]) ? QStringList{QString()} : QStringList();
            L = L.mid(0, en) + pre + QStringList{QStringLiteral("## Hecho"), {}, linea} + q.notas + QStringList{QString()} + L.mid(en);
            return hecho(t, texto, en + pre.size() + 2);
        }
        qsizetype p = h + 1;
        while (p < L.size() && vacia(L[p]))
            ++p;
        if (p >= L.size() || esSeccion(L[p])) {
            L = L.mid(0, h + 1) + QStringList{{}, linea} + q.notas + QStringList{QString()} + L.mid(p);
            return hecho(t, texto, h + 2);
        }
        L = L.mid(0, p) + QStringList{linea} + q.notas + L.mid(p); // la más reciente, arriba
        return hecho(t, texto, p);
    } else if (es("duplicar")) {
        const auto [d0, d1] = bloque(t.L, e.ln);
        t.L = t.L.mid(0, d1) + t.L.mid(d0, d1 - d0) + t.L.mid(d1);
        return hecho(t, texto, d1);
    } else if (es("duplicaren")) {
        if (v.texto.isEmpty())
            return {};
        const auto [d0, d1] = bloque(t.L, e.ln);
        if (x.clase == Evento)
            llevarA(x, v.texto);
        else
            x.dia = v.texto;
        x.hecha = false;
        x.hechaEl.clear();
        const int ln = colocar(t, x, notasDe(t.L, d0, d1));
        return hecho(t, texto, ln);
    } else if (es("eliminar")) {
        const Quitado q = quitar(t, e);
        if (q.dia.i >= 0)
            return hecho(t, texto, qMin(q.dia.i, t.L.size() - 1));
        return hecho(t, texto, q.a < t.L.size() && !vacia(t.L[q.a]) ? q.a : qMax(qsizetype(0), q.a - 1));
    } else {
        return {};
    }
    if (x.clase == e.clase && x.clase != Evento && x.hecha == e.hecha && x.categoria == e.categoria)
        return enSuSitio(t, texto, x);
    return mover(t, texto, e, x);
}

Resultado enVarias(const QString &texto, const QList<int> &lineas, const QString &que, const Valor &v, const QString &hoy)
{
    // Al mover una, las demás cambian de línea: cada una lleva una señal mientras tanto.
    const QChar senal(0xE0B7);
    QStringList L = texto.split(u'\n');
    const Documento d = leer(texto, hoy);
    QStringList quedan;
    QSet<int> sinTexto;
    for (int n = 0; n < lineas.size(); ++n)
        if (const Elemento *e = d.enLinea(lineas[n])) {
            const QString m = senal + QString::number(n) + senal;
            if (e->texto.isEmpty())
                sinTexto += n;
            L[e->ln] = L[e->ln].trimmed().isEmpty() ? L[e->ln] : L[e->ln] + u' ' + m;
            quedan += m;
        }
    QString t = L.join(u'\n');
    bool algo = false;
    for (const QString &m : std::as_const(quedan)) {
        const Documento x = leer(t, hoy);
        for (const Elemento &e : x.elementos)
            if (e.texto.contains(m)) {
                if (const Resultado r = accion(t, e, que, v, hoy); r.vale) {
                    t = r.texto;
                    algo = true;
                }
                break;
            }
    }
    if (!algo)
        return {};
    for (int n = 0; n < lineas.size(); ++n) {
        const QString m = senal + QString::number(n) + senal;
        if (sinTexto.contains(n))
            t.replace(QRegularExpression(QStringLiteral("(?: \\|)? ") + m), QString());
        t.remove(u' ' + m);
        t.remove(m);
    }
    return {t != texto, t, -1};
}

// ---------- Categorías ----------

QString pegaDeCategoria(const QString &texto, const QString &nombre, const QString &actual, const QString &hoy)
{
    const QString v = nombre.simplified();
    if (v.isEmpty())
        return QStringLiteral("Escribe un nombre.");
    if (v.contains(u'#') || v.contains(u'|'))
        return QStringLiteral("El nombre no puede llevar # ni |.");
    if (!claseDeSeccion(v).isEmpty())
        return QStringLiteral("Ese nombre ya lo usa la agenda.");
    const Documento d = leer(texto, hoy);
    for (const QString &c : d.categorias)
        if (c != actual && fold(c) == fold(v))
            return QStringLiteral("Ya hay una categoría con ese nombre.");
    if (fold(v) != fold(actual))
        for (const QString &l : texto.split(u'\n'))
            if (esSeccion(l) && fold(tituloDe(l)) == fold(v))
                return QStringLiteral("Ya hay un apartado con ese nombre en la nota.");
    return {};
}

Resultado categoria(const QString &texto, const QString &que, const QString &nombre, const QString &nuevo, int paso, const QString &hoy, QString *error)
{
    const Documento d = leer(texto, hoy);
    QStringList lista = d.categoriasEscritas, L = texto.split(u'\n');
    const auto donde = [](const QStringList &l, const QString &n) {
        for (qsizetype i = 0; i < l.size(); ++i)
            if (fold(l[i]) == fold(n))
                return i;
        return qsizetype(-1);
    };
    const auto apartado = [&](const QString &n) {
        for (qsizetype i = 0; i < L.size(); ++i)
            if (esSeccion(L[i]) && claseDeSeccion(tituloDe(L[i])).isEmpty() && fold(tituloDe(L[i])) == fold(n))
                return i;
        return qsizetype(-1);
    };
    if (que == QLatin1String("crear")) {
        lista += nombre;
    } else if (que == QLatin1String("renombrar")) {
        for (QString &x : lista)
            if (fold(x) == fold(nombre))
                x = nuevo;
        if (const qsizetype i = apartado(nombre); i >= 0)
            L[i] = QStringLiteral("## ") + nuevo;
    } else if (que == QLatin1String("borrar")) {
        lista.removeIf([&](const QString &x) { return fold(x) == fold(nombre); });
        if (const qsizetype i = apartado(nombre); i >= 0) {
            qsizetype j = i + 1;
            while (j < L.size() && vacia(L[j]))
                ++j;
            if (j < L.size() && !esSeccion(L[j])) {
                *error = QStringLiteral("Ese apartado tiene líneas en la nota: vacíalo antes de borrarlo.");
                return {};
            }
            L.remove(i, j - i);
        }
    } else {
        const qsizetype i = donde(lista, nombre);
        qsizetype j = i + paso;
        while (j >= 0 && j < lista.size() && !claseDeSeccion(lista[j]).isEmpty()) // las de siempre se saltan
            j += paso;
        if (i < 0 || j < 0 || j >= lista.size()) {
            *error = QStringLiteral("Ya está en el extremo.");
            return {};
        }
        lista.swapItemsAt(i, j);
    }
    ER(comillas, QStringLiteral("^[\\s\\-?#&*!|>'\"%@`\\[{]|[:#]\\s|[:\\s]$|^$"));
    QStringList bloque;
    if (!lista.isEmpty())
        bloque += QStringLiteral("categorias:");
    for (const QString &x : std::as_const(lista))
        bloque += QStringLiteral("  - ") + (comillas.match(x).hasMatch() ? u'"' + QString(x).replace(u'\\', QStringLiteral("\\\\")).replace(u'"', QStringLiteral("\\\"")) + u'"' : x);
    const qsizetype fin = L.value(0) == QLatin1String("---") ? L.indexOf(QStringLiteral("---"), 1) : -1;
    if (fin < 0) {
        if (!bloque.isEmpty())
            L = QStringList{QStringLiteral("---")} + bloque + QStringList{QStringLiteral("---"), {}} + L;
    } else {
        ER(suya, QStringLiteral("^categorias\\s*:"));
        qsizetype k = 1;
        while (k < fin && !suya.match(L[k]).hasMatch())
            ++k;
        qsizetype e = k;
        if (k < fin)
            for (++e; e < fin && !vacia(L[e]) && L[e][0].isSpace(); ++e) { }
        L = L.mid(0, k) + bloque + L.mid(e);
    }
    const QString t = L.join(u'\n');
    return {t != texto, t, -1};
}

// ---------- Escribir deprisa ----------

namespace {

struct Hallada { qsizetype de = -1, a = -1; int rango = 0; QString dia, fin; QStringList dias; };

int mesDe(const QString &s)
{
    static const QHash<QString, int> otros{{QStringLiteral("setiembre"), 9}};
    const int o = otros.value(s);
    if (o)
        return o;
    for (int i = 0; i < 12; ++i)
        if (QString::fromLatin1(Meses[i]).startsWith(s.left(3)))
            return i + 1;
    return 0;
}
// Sin año: la próxima vez que llegue, o este si pasó hace poco.
QString proximo(const QString &hoy, int a, int m, int d)
{
    if (a) {
        if (a < 100)
            a += 2000;
        return valida(a, m, d) ? iso(a, m, d) : QString();
    }
    const int este = fecha(hoy).year();
    for (const int y : {este, este + 1})
        if (valida(y, m, d) && entre(hoy, iso(y, m, d)) >= -60)
            return iso(y, m, d);
    return valida(este + 1, m, d) ? iso(este + 1, m, d) : QString();
}
const QString Mes = QStringLiteral("(ene(?:ro)?|feb(?:rero)?|mar(?:zo)?|abr(?:il)?|may(?:o)?|jun(?:io)?|jul(?:io)?|ago(?:sto)?|sept?(?:iembre)?|setiembre|oct(?:ubre)?|nov(?:iembre)?|dic(?:iembre)?)");
const QString DiaSem = QStringLiteral("(lunes|lun|martes|miercoles|mie|jueves|jue|viernes|vie|sabado|sab|domingo|dom)");

Hallada hallarFecha(const QString &f, const QString &hoy)
{
    const QString B = QStringLiteral("(?<![\\w/])"), E = QStringLiteral("(?![\\w/])");
    QList<Hallada> todas;
    const auto prueba = [&](const RE &re, int rango, auto hacer) {
        for (auto it = re.globalMatch(f); it.hasNext();) {
            const auto m = it.next();
            Hallada h;
            h.rango = rango;
            hacer(m, h);
            if (!h.dia.isEmpty()) {
                h.de = m.capturedStart();
                h.a = m.capturedEnd();
                todas += h;
            }
        }
    };
    using M = QRegularExpressionMatch;
    const auto n = [](const M &m, int i) { return m.captured(i).toInt(); };
    // Varios días: «12, 14 y 21 abr».
    ER(varios, B + QStringLiteral("(\\d{1,2}(?:\\s*,\\s*\\d{1,2})*\\s*(?:,|y)\\s*\\d{1,2})\\s+(?:de\\s+)?") + Mes + E);
    prueba(varios, 4, [&](const M &m, Hallada &h) {
        ER(num, QStringLiteral("\\d+"));
        for (auto it = num.globalMatch(m.captured(1)); it.hasNext();) {
            const QString d = proximo(hoy, 0, mesDe(m.captured(2)), it.next().captured().toInt());
            if (d.isEmpty())
                return;
            h.dias += d;
        }
        h.dia = h.dias.first();
    });
    ER(rango1, B + QStringLiteral("(?:del?\\s+)?(\\d{1,2})\\s*(?:-|al|a)\\s*(\\d{1,2})\\s+(?:de\\s+)?") + Mes + E);
    prueba(rango1, 3, [&](const M &m, Hallada &h) {
        const int mes = mesDe(m.captured(3));
        const QString a = proximo(hoy, 0, mes, n(m, 1)), b = a.isEmpty() ? a : proximo(a, 0, mes, n(m, 2));
        if (!b.isEmpty() && b >= a) {
            h.dia = a;
            h.fin = b;
        }
    });
    ER(rango2, B + QStringLiteral("(?:del?\\s+)?(\\d{1,2})/(\\d{1,2})(?:/(\\d{2,4}))?\\s*(?:-|al|a|hasta)\\s*(\\d{1,2})/(\\d{1,2})(?:/(\\d{2,4}))?") + E);
    prueba(rango2, 3, [&](const M &m, Hallada &h) {
        const QString a = proximo(hoy, n(m, 3), n(m, 2), n(m, 1)), b = a.isEmpty() ? a : proximo(a, n(m, 6), n(m, 5), n(m, 4));
        if (!b.isEmpty() && b >= a) {
            h.dia = a;
            h.fin = b;
        }
    });
    ER(isoRe, B + QStringLiteral("(\\d{4})-(\\d{2})-(\\d{2})") + E);
    prueba(isoRe, 2, [&](const M &m, Hallada &h) { h.dia = normDia(m.captured()); });
    ER(barra, B + QStringLiteral("(\\d{1,2})/(\\d{1,2})(?:/(\\d{2,4}))?") + E);
    prueba(barra, 2, [&](const M &m, Hallada &h) {
        ER(noEs, QStringLiteral("(?:^|[^a-z0-9])(sesion|sesiones|modulo|parte|fase|grupo|nivel|tema|unidad|pagina|pag|ej|ejercicio|curso|n[º°o]?|num)\\.?\\s*$"));
        if (!noEs.match(f.left(m.capturedStart())).hasMatch())
            h.dia = proximo(hoy, n(m, 3), n(m, 2), n(m, 1));
    });
    ER(suelta, B + QStringLiteral("(?:el\\s+)?(\\d{1,2})\\s+(?:de\\s+)?") + Mes + QStringLiteral("(?:\\s+(?:de\\s+)?(\\d{4}))?") + E);
    prueba(suelta, 2, [&](const M &m, Hallada &h) { h.dia = proximo(hoy, n(m, 3), mesDe(m.captured(2)), n(m, 1)); });
    ER(pasado, QStringLiteral("(?<!\\w)pasado\\s+manana(?!\\w)"));
    prueba(pasado, 2, [&](const M &, Hallada &h) { h.dia = mas(hoy, 2); });
    ER(manana, QStringLiteral("(?<!\\w)(?<!la\\s)(?<!esta\\s)(?<!pasado\\s)manana(?!\\w)"));
    prueba(manana, 1, [&](const M &, Hallada &h) { h.dia = mas(hoy, 1); });
    ER(hoyRe, QStringLiteral("(?<!\\w)hoy(?!\\w)"));
    prueba(hoyRe, 1, [&](const M &, Hallada &h) { h.dia = hoy; });
    ER(dentro, QStringLiteral("(?<!\\w)en\\s+(\\d{1,3})\\s+(dias?|semanas?)(?!\\w)"));
    prueba(dentro, 1, [&](const M &m, Hallada &h) { h.dia = mas(hoy, n(m, 1) * (m.captured(2)[0] == u's' ? 7 : 1)); });
    ER(proxSemana, QStringLiteral("(?<!\\w)(?:la\\s+)?(?:proxima\\s+semana|semana\\s+que\\s+viene)(?!\\w)"));
    prueba(proxSemana, 1, [&](const M &, Hallada &h) { h.dia = mas(lunes(hoy), 7); });
    ER(semana, QStringLiteral("(?<!\\w)(?:(?:el|este|esta|proximo|proxima)\\s+)?") + DiaSem + QStringLiteral("(?:\\s+que\\s+viene)?(?!\\w)"));
    prueba(semana, 1, [&](const M &m, Hallada &h) {
        static const QStringList c{QStringLiteral("lun"), QStringLiteral("mar"), QStringLiteral("mie"), QStringLiteral("jue"), QStringLiteral("vie"), QStringLiteral("sab"), QStringLiteral("dom")};
        const int k = (int(c.indexOf(m.captured(1).left(3))) - semanaDe(hoy) + 7) % 7;
        h.dia = mas(hoy, k ? k : 7);
    });
    if (todas.isEmpty())
        return {};
    std::stable_sort(todas.begin(), todas.end(), [](const Hallada &a, const Hallada &b) {
        return a.rango != b.rango ? a.rango > b.rango : a.de != b.de ? a.de < b.de : a.a - a.de > b.a - b.de;
    });
    return todas.first();
}

struct HoraHallada { qsizetype de = -1, a = -1; QString hora, fin; };
HoraHallada hallarHora(const QString &f)
{
    const auto dos = [&](const RE &re, int h1, int m1, int h2, int m2) -> HoraHallada {
        const auto m = re.match(f);
        if (!m.hasMatch())
            return {};
        const auto une = [&](int h, int mi) { return h ? normHora(m.captured(h) + u':' + (mi && !m.captured(mi).isEmpty() ? m.captured(mi) : QStringLiteral("00"))) : QString(); };
        const HoraHallada r{m.capturedStart(), m.capturedEnd(), une(h1, m1), une(h2, m2)};
        return r.hora.isEmpty() || (h2 && r.fin.isEmpty()) ? HoraHallada() : r;
    };
    ER(a, QStringLiteral("(?<![\\w:])(?:de\\s+)?(\\d{1,2}):(\\d{2})\\s*(?:-|a|hasta)\\s*(\\d{1,2})(?::(\\d{2}))?\\s*h?(?![\\w:])"));
    ER(b, QStringLiteral("(?<![\\w:])(\\d{1,2})h\\s*(?:-|a)\\s*(\\d{1,2})h(?!\\w)"));
    ER(c, QStringLiteral("(?<![\\w:])(?:a\\s+las\\s+)?(\\d{1,2}):(\\d{2})(?![\\w:])"));
    ER(d, QStringLiteral("(?<![\\w:])a\\s+las\\s+(\\d{1,2})h(?!\\w)"));
    ER(e, QStringLiteral("(?<!\\w)a\\s+las\\s+(\\d{1,2})(?![\\w:])"));
    HoraHallada r = dos(a, 1, 2, 3, 4);
    if (r.de < 0)
        r = dos(b, 1, 0, 2, 0);
    if (r.de < 0)
        r = dos(c, 1, 2, 0, 0);
    if (r.de < 0)
        r = dos(d, 1, 0, 0, 0);
    if (r.de < 0)
        r = dos(e, 1, 0, 0, 0);
    return r;
}

} // namespace

Rapido leerRapido(const QString &escrito, const QString &hoy, const QStringList &personas, const QStringList &tipos, int clase)
{
    Rapido r;
    QString s;
    // Etiquetas de proyecto escritas enteras y personas con @.
    ER(marcas, QStringLiteral("(^|\\s)(?:(#[-━][^\\s,;]+)|@([^\\s@#,;:]+))"));
    qsizetype p = 0;
    for (auto it = marcas.globalMatch(escrito); it.hasNext();) {
        const auto m = it.next();
        s += escrito.mid(p, m.capturedStart() - p) + m.captured(1);
        p = m.capturedEnd();
        if (!m.captured(2).isEmpty()) {
            r.e.proyectos += m.captured(2);
            continue;
        }
        const QString w = m.captured(3), fw = fold(w), cw = clave(w);
        ER(cortes, QStringLiteral("[\\s·/]+"));
        QStringList son;
        for (const QString &x : personas) {
            const QStringList ps = fold(x).split(cortes);
            if (clave(x).startsWith(cw) || std::any_of(ps.cbegin(), ps.cend(), [&](const QString &y) { return y.startsWith(fw); }))
                son += x;
        }
        r.e.personas += son.size() == 1 ? son.first() : w;
    }
    s += escrito.mid(p);
    ER(importante, QStringLiteral("(^|\\s)!(?=\\s|$)"));
    const bool destacado = s.contains(importante);
    s.replace(importante, QStringLiteral("\\1"));

    QString f = fold(s);
    struct Trozo { qsizetype de, a; };
    QList<Trozo> fuera;
    if (const Hallada h = hallarFecha(f, hoy); h.de >= 0) {
        r.conFecha = true;
        r.e.dia = h.dia;
        r.e.fin = h.fin;
        r.dias = h.dias;
        ER(antes, QStringLiteral("(?:^|\\s)(para\\s+el|para\\s+la|para|antes\\s+del|antes\\s+de|hasta\\s+el|desde\\s+el|el|la|del|de)\\s*$"));
        qsizetype de = h.de;
        if (const auto m = antes.match(f.left(de)); m.hasMatch())
            de = m.capturedStart(1);
        fuera.append({de, h.a});
        f.replace(de, h.a - de, QString(h.a - de, u' '));
    }
    if (const HoraHallada h = hallarHora(f); h.de >= 0) {
        r.conHora = true;
        r.e.hora = h.hora;
        r.e.horaFin = h.fin;
        fuera.append({h.de, h.a});
    }
    std::sort(fuera.begin(), fuera.end(), [](const Trozo &a, const Trozo &b) { return a.de > b.de; });
    for (const Trozo &t : std::as_const(fuera))
        s.replace(t.de, t.a - t.de, QStringLiteral(" "));
    ER(puntos, QStringLiteral("\\s+([,.;:])"));
    s = s.simplified().replace(puntos, QStringLiteral("\\1"));

    // #VISITA, #reunion…: los tipos de la agenda, delante.
    ER(etiqueta, QStringLiteral("(^|\\s)#([^\\s#\\-━][^\\s#]*)"));
    QStringList suyos;
    QString limpio;
    p = 0;
    for (auto it = etiqueta.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        for (const QString &t : tipos)
            if (fold(t) == fold(m.captured(2))) {
                limpio += s.mid(p, m.capturedStart() - p) + m.captured(1);
                p = m.capturedEnd();
                if (!suyos.contains(u'#' + t))
                    suyos += u'#' + t;
                break;
            }
    }
    r.e.texto = (limpio + s.mid(p)).simplified();

    ER(direccion, QStringLiteral("^\\s*https?://"));
    if (clase >= 0)
        r.e.clase = Clase(clase);
    else if (!r.e.fin.isEmpty() || !r.dias.isEmpty() || r.conHora || !suyos.isEmpty())
        r.e.clase = Evento;
    else if (direccion.match(escrito).hasMatch())
        r.e.clase = Difusion;
    if (r.e.dia.isEmpty() && (r.e.clase == Evento || (!r.e.hora.isEmpty() && r.e.clase != Espera)))
        r.e.dia = hoy;
    if (destacado && !r.e.texto.isEmpty() && !(r.e.texto.startsWith(QLatin1String("==")) && r.e.texto.endsWith(QLatin1String("=="))))
        r.e.texto = QStringLiteral("==") + r.e.texto + QStringLiteral("==");
    if (!suyos.isEmpty())
        r.e.texto = (suyos.join(u' ') + u' ' + r.e.texto).trimmed();
    return r;
}

// ---------- Consultas ----------

QString clavePeriodo(const Elemento &e)
{
    ER(cuenta, QStringLiteral("#countdown"), RE::CaseInsensitiveOption);
    return (QStringList{fold(QString(e.texto).remove(QLatin1String("==")).remove(cuenta).simplified()), e.proyectos.join(u' '), e.personas.join(u' '), e.fin}).join(u'|');
}
QString corto(const QString &c)
{
    ER(ini, QStringLiteral("^#[-━]"));
    ER(fin, QStringLiteral("[·\\-━_]+$"));
    const QString r = QString(c).remove(ini).remove(fin);
    return r.isEmpty() ? c : r;
}
static bool contiene(const QString &donde, const QString &q) // «q» seguida, o con las letras en orden dentro de una palabra
{
    if (donde.contains(q))
        return true;
    if (q.size() < 3)
        return false;
    ER(cortes, QStringLiteral("[^a-z0-9]+"));
    for (const QString &p : donde.split(cortes, Qt::SkipEmptyParts)) {
        qsizetype k = 0;
        for (const QChar c : p)
            if (k < q.size() && c == q[k])
                ++k;
        if (k == q.size() && p.size() <= q.size() * 2 + 1 && p[0] == q[0])
            return true;
    }
    return false;
}
bool coincide(const Elemento &e, const QString &consulta)
{
    const QString texto = fold(e.texto + u' ' + e.notas.join(u' ')), proyectos = fold(e.proyectos.join(u' ')), personas = fold(e.personas.join(u' '));
    const QString todo = texto + u' ' + proyectos + u' ' + personas + u' ' + e.dia;
    for (const QString &t : fold(consulta).split(u' ', Qt::SkipEmptyParts)) {
        const bool etiqueta = t[0] == u'#', persona = t[0] == u'@';
        QString q = etiqueta || persona ? t.mid(1) : t;
        if (q.isEmpty())
            continue;
        if (persona)
            q.replace(u'_', u' ');
        const QString donde = etiqueta ? proyectos + u' ' + texto : persona ? personas + u' ' + texto : todo;
        if (!contiene(donde, q) && !(etiqueta && clave(donde).contains(clave(q)) && !clave(q).isEmpty()))
            return false;
    }
    return true;
}
bool conCuenta(const Elemento &e)
{
    ER(re, QStringLiteral("(^|\\s)#countdown(?=\\s|$)"), RE::CaseInsensitiveOption);
    return re.match(e.texto).hasMatch();
}
QString dudosa(const Elemento &e)
{
    if (e.clase != Evento)
        return {};
    if (!e.fin.isEmpty() && e.fin < e.dia)
        return QStringLiteral("El periodo acaba antes de empezar.");
    ER(a, QStringLiteral("^\\d{1,2}[:·h]\\d{2}(\\s|[-–·]|$)"));
    ER(b, QStringLiteral("^\\d{1,2}\\.\\d{2}\\s*[-–]\\s*\\d{1,2}\\.\\d{2}(\\s|$)"));
    if (a.match(e.texto).hasMatch() || b.match(e.texto).hasMatch())
        return QStringLiteral("La hora no se ha entendido: ha quedado en el texto.");
    ER(c, QStringLiteral("^[-–]\\s*\\d{1,2}[:.h]\\d{2}(\\s|$)"));
    if (c.match(e.texto).hasMatch())
        return QStringLiteral("La hora de fin no se ha entendido (¿espacios alrededor del guion?).");
    ER(d, QStringLiteral("^(.*?)\\s\\|(\\s|$)"));
    ER(d1, QStringLiteral("(^|\\s)[#@]\\S"));
    ER(d2, QStringLiteral("^[\\s\\d:.\\-–·h]+$"));
    if (const auto m = d.match(e.texto); m.hasMatch() && (d1.match(m.captured(1)).hasMatch() || d2.match(m.captured(1)).hasMatch()))
        return QStringLiteral("El «|» está fuera de sitio: lo de delante no se ha leído como etiquetas.");
    return {};
}

} // namespace agenda
