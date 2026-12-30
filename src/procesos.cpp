#include "procesos.h"


#include <QMap>
#include <QRegularExpression>
#include <algorithm>

using RE = QRegularExpression;

namespace procesos {

static const QChar Lleno(0x2588), NoVa(0x2592), Aire(0x2591), Raya(0x2500), Guion(u'-'), Punto(0xB7);
static constexpr int LargoEtiqueta = 21; // «#-ROBLE·sem·ESCUELA··»

static int largo(const QString &s) { return int(s.toUcs4().size()); }
static bool todo(const QString &s, QChar c)
{
    return !s.isEmpty() && std::all_of(s.cbegin(), s.cend(), [c](QChar x) { return x == c; });
}
QString norma(const QString &s)
{
    static const RE fuera(QStringLiteral("[\\x{0300}-\\x{036f}·\\s]"));
    return s.normalized(QString::NormalizationForm_D).remove(fuera).toUpper();
}
static QString sin(const QString &s) { return s.normalized(QString::NormalizationForm_C); }

// ---------- Leer ----------

static QString unir(const Renglon &r, const QStringList &celdas) { return r.antes + u'|' + celdas.join(u'|') + u'|' + r.despues; }

static QString etiquetaDe(bool actividades, const Entidad &e)
{
    if (!actividades)
        return QStringLiteral("#-") + e.nombre + QString(qMax(LargoEtiqueta - 2 - largo(e.nombre), 0), Guion);
    const QString tipo = e.datos.value(0).texto, titulo = e.datos.value(1).texto;
    return QStringLiteral("#-") + e.nombre + Punto + tipo + Punto + titulo + QString(qMax(8 - largo(titulo), 0), Punto);
}

static bool leerTabla(const QStringList &lineas, int a, int b, Tabla &t)
{
    if (b - a < 3)
        return false;
    for (int i = a; i < b; ++i) {
        QStringList p = lineas[i].split(u'|');
        Renglon r;
        r.linea = i;
        r.antes = p.first();
        r.despues = p.last();
        r.celdas = p.mid(1, p.size() - 2);
        t.filas += r;
    }
    const qsizetype n = t.filas[0].celdas.size();
    if (n < 4)
        return false;
    static const RE guiones(QStringLiteral("^:?-+:?$"));
    for (const QString &c : std::as_const(t.filas[1].celdas))
        if (!guiones.match(c.trimmed()).hasMatch())
            return false;
    if (std::none_of(t.filas[0].celdas.cbegin(), t.filas[0].celdas.cend(), [](const QString &c) { return todo(c.trimmed(), Aire); }))
        return false;
    for (int i = a - 1; i >= 0; --i) {
        const QString s = lineas[i].trimmed();
        if (s.isEmpty())
            continue;
        if (s.startsWith(u'#')) {
            static const RE adorno(QStringLiteral("[#▒]"));
            t.titulo = QString(s).remove(adorno).trimmed();
        }
        break;
    }
    t.inicio = a;
    t.fin = b;
    t.leyenda = int(n - 2);
    t.desc = int(n - 1);
    for (int j = 0; j < n; ++j) {
        const QString &c = t.filas[0].celdas[j];
        t.cols += Columna{j == t.desc ? Descripcion : j == t.leyenda ? Leyenda : todo(c.trimmed(), Aire) ? Hueco : Suya, c.trimmed(), qMax(largo(c) - 2, 1)};
    }
    bool enPasos = false;
    for (int k = 0; k < t.filas.size(); ++k) {
        Renglon &r = t.filas[k];
        if (r.celdas.size() != n) {
            t.errores.append({r.linea, QStringLiteral("La fila tiene %1 celdas y la cabecera %2").arg(r.celdas.size()).arg(n)});
            r.clase = Rota;
            continue;
        }
        r.codigo = r.celdas[t.leyenda].trimmed();
        r.desc = r.celdas[t.desc].trimmed();
        if (k < 2) {
            r.clase = k ? Guiones : Cabecera;
        } else if (todo(r.codigo, Raya)) {
            r.clase = Proceso;
            enPasos = true;
        } else {
            r.clase = todo(r.codigo, Guion) ? Sub : enPasos ? Paso : Dato;
        }
        if (r.clase == Proceso || r.clase == Sub) {
            static const RE marcas(QStringLiteral("^=+|=+$"));
            r.nombre = QString(r.desc).remove(marcas).trimmed();
        }
        r.dep = r.clase == Paso && r.codigo.startsWith(u'\'');
    }
    t.actividades = t.titulo.contains(QStringLiteral("ACTIV"), Qt::CaseInsensitive);
    QMap<int, int> anchos;
    for (const Columna &c : std::as_const(t.cols))
        if (c.clase == Suya)
            ++anchos[c.ancho];
    int mas = 0;
    for (auto it = anchos.cbegin(); it != anchos.cend(); ++it)
        if (it.value() > mas) {
            mas = it.value();
            t.ancho = it.key();
        }
    int ultima = -1;
    for (int j = 0; j < t.cols.size(); ++j) {
        const Columna &c = t.cols[j];
        if (c.clase == Hueco)
            ultima = -1;
        if (c.clase != Suya)
            continue;
        if (!c.nombre.isEmpty()) {
            Entidad e;
            e.col = j;
            e.nombre = c.nombre;
            for (const Renglon &r : std::as_const(t.filas))
                if (r.clase == Dato)
                    e.datos += Dato2{r.codigo, r.celdas[j].trimmed()};
            e.etiqueta = etiquetaDe(t.actividades, e);
            t.entidades += e;
            ultima = int(t.entidades.size() - 1);
        } else if (ultima >= 0) {
            t.entidades[ultima].extras += j;
        }
    }
    return true;
}

Documento leer(const QString &texto)
{
    Documento d;
    d.lineas = texto.split(u'\n');
    const auto deTabla = [&](int i) {
        for (const QChar c : d.lineas[i])
            if (!c.isSpace())
                return c == u'|';
        return false;
    };
    for (int i = 0; i < d.lineas.size();) {
        if (!deTabla(i)) {
            ++i;
            continue;
        }
        int j = i;
        while (j < d.lineas.size() && deTabla(j))
            ++j;
        Tabla t;
        if (leerTabla(d.lineas, i, j, t))
            d.tablas += t;
        i = j;
    }
    return d;
}

bool esProcesos(const QString &texto)
{
    if (!texto.contains(QStringLiteral("░░")) || !texto.contains(QStringLiteral("| ──")))
        return false;
    return !leer(texto).tablas.isEmpty();
}

// ---------- Mirar ----------

Estado Tabla::estado(int fila, int col) const
{
    const Renglon &r = filas[fila];
    if (col < 0 || col >= r.celdas.size())
        return Nada;
    const QString s = r.celdas[col].trimmed();
    return s.isEmpty() ? Nada : todo(s, Lleno) ? Hecho : todo(s, NoVa) ? NoAplica : r.clase == Dato ? ConValor : s == r.codigo ? Pendiente : ConValor;
}

static const RE &horas()
{
    static const RE re(QStringLiteral("^(\\d+(?:[.,]\\d+)?)\\s*h?\\s+(\\d+)\\s*€$"));
    return re;
}
bool leerHoras(const QString &texto, Horas *h)
{
    const auto m = horas().match(texto.trimmed());
    if (m.hasMatch() && h)
        *h = {m.captured(1).replace(u',', u'.').toDouble(), m.captured(2).toInt()};
    return m.hasMatch();
}
QString importeDe(const Horas &h) { return QString::number(h.horas * h.tarifa, 'f', 2).replace(u'.', u','); }
QString escribirHoras(const Horas &h, int ancho)
{
    const QString n = QString::number(h.horas).replace(u'.', u','), con = n + QStringLiteral("h %1€").arg(h.tarifa);
    return largo(con) <= ancho ? con : n + QStringLiteral(" %1€").arg(h.tarifa);
}

Tipo Tabla::tipo(int fila) const
{
    const Renglon &r = filas[fila];
    if (r.clase != Paso)
        return Texto;
    if (leerHoras(r.codigo, nullptr))
        return Ensenanza;
    if (r.codigo.startsWith(QLatin1String("DESP")))
        return Desplazamiento;
    if (r.codigo.startsWith(u'€'))
        return Importe;
    if (r.codigo.startsWith(u'=')) // así se marcan las que llevan un texto, aunque aún estén vacías
        return Texto;
    for (int j = 0; j < cols.size(); ++j)
        if (cols[j].clase == Suya && estado(fila, j) == ConValor)
            return Texto;
    return Casilla;
}
bool Tabla::cerrada(int fila, int col) const
{
    const Estado s = estado(fila, col); // unas horas previstas aún piden su importe
    return s == Hecho || (s == ConValor && !(leerHoras(filas[fila].codigo, nullptr) && leerHoras(filas[fila].celdas[col], nullptr)));
}
QList<Bloque> Tabla::bloques() const
{
    QList<Bloque> r;
    for (int i = 0; i < filas.size(); ++i) {
        const ClaseFila c = filas[i].clase;
        if (c == Proceso)
            r += Bloque{i, filas[i].nombre, {}};
        else if (c == Sub || c == Paso) {
            if (r.isEmpty())
                r += Bloque{};
            r.last().filas += i;
        }
    }
    return r;
}
int Tabla::bloquePonentes() const
{
    if (!actividades)
        return -1;
    int con = -1, ultimo = -1;
    for (int i = 0; i < filas.size(); ++i)
        if (filas[i].clase == Proceso) {
            ultimo = i;
            if (filas[i].nombre.contains(QLatin1String("PONENTE"), Qt::CaseInsensitive))
                con = i;
        }
    return con >= 0 ? con : ultimo;
}
QString Tabla::nombre(const Entidad &e) const
{
    if (!actividades)
        return e.nombre;
    static const RE final(QStringLiteral("·+$"));
    return e.nombre + Punto + e.datos.value(0).texto + Punto + QString(e.datos.value(1).texto).remove(final);
}
QString Tabla::ponente(int col) const
{
    const int b = bloquePonentes();
    QStringList r;
    for (int i = b + 1, n = 0; b >= 0 && i < filas.size() && filas[i].clase != Proceso && n < 2; ++i)
        if (filas[i].clase == Paso) {
            ++n;
            if (estado(i, col) == ConValor)
                r += filas[i].celdas[col].trimmed();
        }
    return r.join(u' ');
}
const Entidad *Tabla::de(int col) const
{
    for (const Entidad &e : entidades)
        if (e.col == col || e.extras.contains(col))
            return &e;
    return nullptr;
}

QList<std::pair<int, QString>> avisos(const Documento &d)
{
    QList<std::pair<int, QString>> r;
    for (const Tabla &t : d.tablas) {
        r += t.errores;
        for (const Renglon &f : t.filas)
            for (int j = 0; f.clase != Rota && j < f.celdas.size(); ++j) {
                const QString &c = f.celdas[j];
                if (t.cols[j].clase == Descripcion || t.cols[j].clase == Hueco)
                    continue;
                if (largo(c) != t.cols[j].ancho + 2 || (!c.trimmed().isEmpty() && (c.front() != u' ' || c.back() != u' ')))
                    r.append({f.linea, QStringLiteral("Celda descuadrada: «%1»").arg(c.trimmed())});
            }
    }
    return r;
}

// ---------- Cambiar ----------

static bool encajar(const QString &texto, int ancho, QString *celda)
{
    const int n = largo(texto);
    if (n > ancho)
        return false;
    const QString resto(ancho - n, u' ');
    *celda = u' ' + (!texto.isEmpty() && texto[0] >= u'0' && texto[0] <= u'9' ? resto + texto : texto + resto) + u' ';
    return true;
}
static QString deEstado(const Renglon &r, int ancho, Estado a) { return a == Hecho ? QString(ancho, Lleno) : a == NoAplica ? QString(ancho, NoVa) : r.codigo; }

Resultado marcar(const Documento &d, int tabla, const QList<Cambio> &cuales)
{
    const Tabla &t = d.tablas[tabla];
    QStringList L = d.lineas;
    QMap<int, QStringList> tocadas;
    for (const Cambio &c : cuales) {
        if (c.fila < 0 || c.fila >= t.filas.size() || c.col < 0 || c.col >= t.cols.size())
            continue;
        const Renglon &r = t.filas[c.fila];
        const Estado e = t.estado(c.fila, c.col);
        if (r.clase != Paso || t.cols[c.col].clase != Suya || e == Nada || e == ConValor)
            continue;
        QString celda;
        if (!encajar(deEstado(r, t.cols[c.col].ancho, c.a), t.cols[c.col].ancho, &celda))
            return {{}, QStringLiteral("«%1» no cabe: la celda mide %2 caracteres").arg(r.codigo).arg(t.cols[c.col].ancho)};
        if (!tocadas.contains(c.fila))
            tocadas.insert(c.fila, r.celdas);
        tocadas[c.fila][c.col] = celda;
    }
    for (auto it = tocadas.cbegin(); it != tocadas.cend(); ++it)
        L[t.filas[it.key()].linea] = unir(t.filas[it.key()], it.value());
    return {L.join(u'\n'), {}};
}

static Resultado poner(const Documento &d, int tabla, int fila, int col, const QString &texto)
{
    const Tabla &t = d.tablas[tabla];
    if (fila < 0 || fila >= t.filas.size() || col < 0 || col >= t.cols.size() || t.cols[col].clase != Suya)
        return {{}, QStringLiteral("Esa celda no se puede cambiar")};
    const Renglon &r = t.filas[fila];
    if (r.clase != Paso && r.clase != Dato)
        return {{}, QStringLiteral("Esa fila no tiene casillas")};
    if (texto.contains(u'|') || texto.contains(u'\n'))
        return {{}, QStringLiteral("No puede llevar «|»")};
    QStringList c = r.celdas;
    if (!encajar(texto, t.cols[col].ancho, &c[col]))
        return {{}, QStringLiteral("«%1» no cabe: la celda mide %2 caracteres").arg(texto).arg(t.cols[col].ancho)};
    QStringList L = d.lineas;
    L[r.linea] = unir(r, c);
    return {L.join(u'\n'), {}};
}
Resultado ponerTexto(const Documento &d, int tabla, int fila, int col, const QString &texto) { return poner(d, tabla, fila, col, sin(texto).trimmed()); }
Resultado ponerEstado(const Documento &d, int tabla, int fila, int col, Estado a)
{
    const Tabla &t = d.tablas[tabla];
    if (fila < 0 || fila >= t.filas.size() || t.filas[fila].clase != Paso || col < 0 || col >= t.cols.size())
        return {{}, QStringLiteral("Esa fila es de valores, no de casillas")};
    return poner(d, tabla, fila, col, deEstado(t.filas[fila], t.cols[col].ancho, a));
}

// ---------- Gastos ----------

static int filaDeTipo(const Tabla &t, Tipo cual)
{
    for (int i = 0; i < t.filas.size(); ++i)
        if (t.filas[i].clase == Paso && t.tipo(i) == cual)
            return i;
    return -1;
}
int filaDeGastos(const Tabla &t)
{
    if (!t.actividades || filaDeTipo(t, Ensenanza) < 0 || filaDeTipo(t, Desplazamiento) < 0)
        return -1;
    for (int i = 0; i < t.filas.size(); ++i)
        if (t.filas[i].clase == Paso && t.filas[i].codigo.startsWith(QStringLiteral("€_REFO"), Qt::CaseInsensitive))
            return i;
    return -1;
}
static bool euros(const QString &celda, double *n)
{
    bool ok = false;
    *n = QString(celda).remove(u'€').trimmed().replace(u',', u'.').toDouble(&ok);
    return ok;
}
QString sumaDeGastos(const Tabla &t, int col)
{
    double suma = 0;
    int nada = 0;
    for (const Tipo cual : {Ensenanza, Desplazamiento}) {
        const int f = filaDeTipo(t, cual);
        const Estado e = f < 0 ? Nada : t.estado(f, col);
        double n = 0;
        if (e == NoAplica)
            ++nada;
        else if (e != ConValor || !euros(t.filas[f].celdas[col], &n))
            return {};
        suma += n;
    }
    return nada == 2 ? QStringLiteral("no") : QString::number(suma, 'f', 2).replace(u'.', u',');
}
Resultado conGastos(const Documento &antes, int tabla, const Resultado &r, QString *aviso)
{
    if (!r.error.isEmpty())
        return r;
    const Tabla &a = antes.tablas[tabla];
    const int f = filaDeGastos(a);
    if (f < 0)
        return r;
    Documento d = leer(r.texto);
    if (d.tablas.size() <= tabla || d.tablas[tabla].filas.size() != a.filas.size() || d.tablas[tabla].cols.size() != a.cols.size())
        return r;
    Resultado hecho = r;
    for (int col = 0; col < a.leyenda; ++col) {
        const Tabla &t = d.tablas[tabla];
        if (a.cols[col].clase != Suya || col >= a.filas[f].celdas.size() || a.filas[f].celdas[col] != t.filas[f].celdas.value(col))
            continue; // los gastos los acaba de cambiar la persona
        const QString era = sumaDeGastos(a, col), es = sumaDeGastos(t, col);
        if (era == es)
            continue;
        const Estado e = a.estado(f, col);
        double habia = 0, sumaba = 0;
        const bool sola = e == Pendiente || (e == NoAplica && era == QLatin1String("no"))
            || (e == ConValor && euros(a.filas[f].celdas[col], &habia) && euros(era, &sumaba) && qAbs(habia - sumaba) < 0.005);
        if (!sola) {
            if (aviso && e == ConValor && !es.isEmpty() && es != QLatin1String("no"))
                *aviso = QStringLiteral("Los gastos están puestos a mano (%1): no los cambio. La suma son %2.").arg(a.filas[f].celdas[col].trimmed(), es);
            continue;
        }
        const Resultado x = es.isEmpty() || es == QLatin1String("no") ? ponerEstado(d, tabla, f, col, es.isEmpty() ? Pendiente : NoAplica) : ponerTexto(d, tabla, f, col, es);
        if (!x.error.isEmpty())
            continue; // no cabe: lo dirá al ponerlo a mano
        hecho = x;
        d = leer(x.texto);
    }
    return hecho;
}

// ---------- Etiquetas ----------

bool leerEtiqueta(const QString &s, Etiqueta *e)
{
    static const RE principio(QStringLiteral("^#-?")), puntos(QStringLiteral("·+$")), rayas(QStringLiteral("-+$"));
    QString t = s.trimmed().remove(principio);
    if (t.contains(Punto)) {
        const QStringList p = t.split(Punto);
        *e = {p[0], p.value(1), p.mid(2).join(Punto).remove(puntos)};
        return !e->centro.isEmpty() && !e->tipo.isEmpty() && !e->titulo.isEmpty();
    }
    *e = {t.remove(rayas), {}, {}};
    return !e->centro.isEmpty();
}
bool hallarEtiqueta(const Documento &d, const QString &etiqueta, int *tabla, int *col)
{
    Etiqueta e;
    if (!leerEtiqueta(etiqueta, &e))
        return false;
    for (int i = 0; i < d.tablas.size(); ++i) {
        const Tabla &t = d.tablas[i];
        if (t.actividades == e.tipo.isEmpty())
            continue;
        for (const Entidad &x : t.entidades)
            if (norma(x.nombre) == norma(e.centro) && (e.tipo.isEmpty() || (norma(x.datos.value(0).texto) == norma(e.tipo) && norma(x.datos.value(1).texto) == norma(e.titulo)))) {
                *tabla = i;
                *col = x.col;
                return true;
            }
    }
    return false;
}

} // namespace procesos
