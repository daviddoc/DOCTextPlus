#include "procesos.h"

#include <QCollator>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

// Los cambios de estructura de las tablas de procesos: columnas, filas y separaciones. Como en DOCText, la tabla
// queda alineada, y con una fila rota no se toca nada.
namespace procesos {

using RE = QRegularExpression;
static const QChar Raya(0x2500), Guion(u'-'), Punto(0xB7);
static int largo(const QString &s) { return int(s.toUcs4().size()); }
static QString unir(const Renglon &r, const QStringList &celdas) { return r.antes + u'|' + celdas.join(u'|') + u'|' + r.despues; }
struct Celdas { // cada una, con su ancho; se acuerda de si algo no cabía
    QString malo;
    QString operator()(const QString &texto, int ancho)
    {
        if (largo(texto) > ancho && malo.isEmpty())
            malo = QStringLiteral("«%1» no cabe: la celda mide %2 caracteres").arg(texto).arg(ancho);
        const QString resto(qMax(0, ancho - largo(texto)), u' ');
        return u' ' + (!texto.isEmpty() && texto[0] >= u'0' && texto[0] <= u'9' ? resto + texto : texto + resto) + u' ';
    }
};
static Resultado mal(const QString &que) { return {{}, que}; }
static QString rota(const Documento &d, int tabla)
{
    return tabla < 0 || tabla >= d.tablas.size() ? QStringLiteral("No encuentro la tabla") : d.tablas[tabla].errores.isEmpty() ? QString() : QStringLiteral("La tabla tiene errores; arréglala antes de cambiar la estructura");
}
static int tablaDe(const Documento &d, bool actividades)
{
    for (int i = 0; i < d.tablas.size(); ++i)
        if (d.tablas[i].actividades == actividades)
            return i;
    return -1;
}
static const Entidad *entidadEn(const Tabla &t, int col)
{
    for (const Entidad &e : t.entidades)
        if (e.col == col)
            return &e;
    return nullptr;
}
static int primerHueco(const Tabla &t)
{
    for (int j = 0; j < t.cols.size(); ++j)
        if (t.cols[j].clase == Hueco)
            return j;
    return t.leyenda;
}
static int ultimoHueco(const Tabla &t)
{
    for (int j = t.leyenda - 1; j >= 0; --j)
        if (t.cols[j].clase == Hueco)
            return j;
    return -1;
}
static int ultimaCol(const Entidad &e) { return e.extras.isEmpty() ? e.col : qMax(e.col, *std::max_element(e.extras.cbegin(), e.extras.cend())); }
// El error de un nombre, o vacío. Lo deja sin espacios alrededor.
static QString revisar(QString &s, int ancho, const QString &que)
{
    s = s.normalized(QString::NormalizationForm_C).trimmed();
    if (s.isEmpty())
        return QStringLiteral("Falta ") + que;
    if (s.contains(u'|') || s.contains(u'\n'))
        return QStringLiteral("«|» no vale en ") + que;
    return largo(s) > ancho ? QStringLiteral("«%1» no cabe: %2 caracteres como mucho").arg(s).arg(ancho) : QString();
}
template<typename F> static Resultado cadaFila(const Documento &d, const Tabla &t, F hacer) // hacer(renglón, número, sus celdas)
{
    QStringList L = d.lineas;
    for (int i = 0; i < t.filas.size(); ++i) {
        QStringList c = t.filas[i].celdas;
        hacer(t.filas[i], i, c);
        L[t.filas[i].linea] = unir(t.filas[i], c);
    }
    return {L.join(u'\n'), {}};
}

// ---------- Columnas ----------

static Resultado meterColumna(const Documento &d, const Tabla &t, int en, bool extra, const QString &cabecera, const QStringList &valores)
{
    Celdas celda;
    for (const QString &v : valores)
        if (v.contains(u'|') || v.contains(u'\n'))
            return mal(QStringLiteral("«|» no vale en una celda"));
    const int desde = t.bloquePonentes(), W = t.ancho;
    int v = 0;
    const Resultado r = cadaFila(d, t, [&](const Renglon &r, int i, QStringList &c) {
        const bool dentro = !extra || (desde >= 0 && i >= desde);
        QString x;
        switch (r.clase) {
        case Cabecera: x = celda(cabecera, W); break;
        case Guiones: x = u' ' + QString(W, Guion) + u' '; break;
        case Dato: x = celda(extra ? QString() : valores.value(v), W); ++v; break;
        case Proceso: x = dentro ? u' ' + QString(W, Raya) + u' ' : celda({}, W); break;
        case Sub: x = dentro ? u' ' + QString(W, Guion) + u' ' : celda({}, W); break;
        default: x = celda(dentro ? r.codigo : QString(), W); break;
        }
        c.insert(en, x);
    });
    return celda.malo.isEmpty() ? r : mal(celda.malo);
}
static bool valeSitio(const Tabla &t, int en) { return en >= 0 && en < t.cols.size() && (t.cols[en].clase == Hueco || entidadEn(t, en)); }

Resultado nuevoCentro(const Documento &d, const QString &etiqueta, const QStringList &valores, int en)
{
    const int k = tablaDe(d, false);
    if (const QString e = rota(d, k); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[k];
    Etiqueta e;
    if (!leerEtiqueta(etiqueta, &e) || !e.tipo.isEmpty())
        return mal(QStringLiteral("Esa etiqueta no es de un centro"));
    if (const QString m = revisar(e.centro, t.ancho, QStringLiteral("el nombre del centro")); !m.isEmpty())
        return mal(m);
    for (const Entidad &x : t.entidades)
        if (norma(x.nombre) == norma(e.centro))
            return mal(QStringLiteral("El centro %1 ya está").arg(e.centro));
    if (en >= 0 && !valeSitio(t, en))
        return mal(QStringLiteral("Ese sitio no vale"));
    return meterColumna(d, t, en >= 0 ? en : primerHueco(t), false, e.centro, valores);
}
Resultado nuevaActividad(const Documento &d, const QString &etiqueta, const QStringList &otros, int en)
{
    const int k = tablaDe(d, true);
    if (const QString e = rota(d, k); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[k];
    Etiqueta e;
    if (!leerEtiqueta(etiqueta, &e) || e.tipo.isEmpty())
        return mal(QStringLiteral("Esa etiqueta no es de una actividad: #-CENTRO·tipo·TÍTULO"));
    for (const auto &[s, que] : {std::pair<QString *, QString>{&e.centro, QStringLiteral("el centro")}, {&e.tipo, QStringLiteral("el tipo")}, {&e.titulo, QStringLiteral("el título")}})
        if (const QString m = revisar(*s, t.ancho, que); !m.isEmpty())
            return mal(m);
    const Entidad *ultima = nullptr, *siguiente = nullptr;
    const int hueco = primerHueco(t);
    QCollator orden{QLocale(QLocale::Spanish)};
    for (const Entidad &x : t.entidades) {
        if (norma(x.nombre) == norma(e.centro)) {
            if (norma(x.datos.value(0).texto) == norma(e.tipo) && norma(x.datos.value(1).texto) == norma(e.titulo))
                return mal(QStringLiteral("Esa actividad ya está"));
            ultima = &x;
        }
        if (!siguiente && x.col < hueco && orden.compare(x.nombre, e.centro) > 0)
            siguiente = &x;
    }
    if (en >= 0 && !valeSitio(t, en))
        return mal(QStringLiteral("Ese sitio no vale"));
    const int suyo = ultima ? ultimaCol(*ultima) + 1 : siguiente ? siguiente->col : hueco; // junto a las de su centro
    return meterColumna(d, t, en >= 0 ? en : suyo, false, e.centro, QStringList{e.tipo, e.titulo + QString(qMax(0, t.ancho - largo(e.titulo)), Punto)} + otros);
}
Resultado nuevoPonente(const Documento &d, int tabla, int col, int *donde)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    const Entidad *e = entidadEn(t, col);
    if (!t.actividades || !e)
        return mal(QStringLiteral("No encuentro esa actividad"));
    if (donde)
        *donde = ultimaCol(*e) + 1;
    return meterColumna(d, t, ultimaCol(*e) + 1, true, {}, {});
}
static Resultado sinColumnas(const Documento &d, const Tabla &t, const QList<int> &cuales)
{
    return cadaFila(d, t, [&](const Renglon &, int, QStringList &c) {
        for (qsizetype j = c.size() - 1; j >= 0; --j)
            if (cuales.contains(int(j)))
                c.removeAt(j);
    });
}
Resultado quitarColumna(const Documento &d, int tabla, int col)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    if (const Entidad *e = entidadEn(t, col))
        return sinColumnas(d, t, e->columnas());
    if (t.de(col))
        return sinColumnas(d, t, {col}); // otro ponente
    return mal(QStringLiteral("Esa columna no se puede quitar"));
}
Resultado moverEntidad(const Documento &d, int tabla, int col, int en)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    const Entidad *e = entidadEn(t, col);
    if (!e)
        return mal(QStringLiteral("No encuentro esa columna"));
    if (!valeSitio(t, en))
        return mal(QStringLiteral("Ese sitio no vale"));
    const int n = 1 + int(e->extras.size());
    if (en >= col && en <= col + n)
        return {d.lineas.join(u'\n'), {}};
    return cadaFila(d, t, [&](const Renglon &, int, QStringList &c) {
        const QStringList suyas = c.mid(col, n);
        c.remove(col, n);
        for (int i = 0; i < n; ++i)
            c.insert((en > col ? en - n : en) + i, suyas[i]);
    });
}
Resultado renombrarEntidad(const Documento &d, int tabla, int col, const QString &nombre)
{
    Celdas celda;
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    const Entidad *e = entidadEn(t, col);
    if (!e)
        return mal(QStringLiteral("No encuentro esa columna"));
    QString s = nombre;
    if (const QString m = revisar(s, t.cols[col].ancho, t.actividades ? QStringLiteral("el centro") : QStringLiteral("el nombre del centro")); !m.isEmpty())
        return mal(m);
    for (const Entidad &x : t.entidades)
        if (x.col != col && norma(x.nombre) == norma(s) && (!t.actividades || (norma(x.datos.value(0).texto) == norma(e->datos.value(0).texto) && norma(x.datos.value(1).texto) == norma(e->datos.value(1).texto))))
            return mal(t.actividades ? QStringLiteral("Esa actividad ya está") : QStringLiteral("El centro %1 ya está").arg(s));
    QStringList c = t.filas[0].celdas, L = d.lineas;
    c[col] = celda(s, t.cols[col].ancho);
    L[t.filas[0].linea] = unir(t.filas[0], c);
    return celda.malo.isEmpty() ? Resultado{L.join(u'\n'), {}} : mal(celda.malo);
}
Resultado ponerHueco(const Documento &d, int tabla, int en)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    if (en < 0 || en > t.leyenda)
        return mal(QStringLiteral("Ese sitio no vale"));
    if ((en > 0 && t.cols[en - 1].clase == Hueco) || t.cols[en].clase == Hueco)
        return mal(QStringLiteral("Ahí ya hay una separación"));
    for (const Entidad &e : t.entidades)
        if (e.extras.contains(en))
            return mal(QStringLiteral("No se puede separar una actividad de sus ponentes"));
    const int g = primerHueco(t); // cada fila copia lo que tiene en la primera
    return cadaFila(d, t, [&](const Renglon &, int, QStringList &c) { c.insert(en, QString(c[g])); });
}
Resultado quitarHueco(const Documento &d, int tabla, int en)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    if (en < 0 || en >= t.cols.size() || t.cols[en].clase != Hueco)
        return mal(QStringLiteral("Esa columna no es una separación"));
    if (en == ultimoHueco(t))
        return mal(QStringLiteral("Esa separación marca el final de la tabla: no se quita"));
    return sinColumnas(d, t, {en});
}

// ---------- Filas ----------

// La descripción nueva puede ser más larga que su columna: se ensancha en toda la tabla.
static int ensanchar(const Tabla &t, QStringList &L, int hace)
{
    const int hay = t.cols[t.desc].ancho, mas = hace - hay;
    if (mas <= 0)
        return hay;
    for (const Renglon &r : t.filas) {
        QStringList c = r.celdas;
        if (r.clase == Guiones) {
            static const RE final(QStringLiteral("-(\\s*)$"));
            c[t.desc].replace(final, u'-' + QString(mas, Guion) + QStringLiteral("\\1"));
        } else {
            c[t.desc] += QString(mas, u' ');
        }
        L[r.linea] = unir(r, c);
    }
    return hace;
}
static QString celdaDesc(const QString &s, int ancho) { return u' ' + s + QString(qMax(0, ancho - largo(s)), u' ') + u' '; }
static bool esMovible(const Tabla &t, int fila) { return fila >= 0 && fila < t.filas.size() && (t.filas[fila].clase == Paso || t.filas[fila].clase == Sub || t.filas[fila].clase == Proceso); }
static QString nombreDeRaya(const QString &s) { return s.isEmpty() ? QString() : QStringLiteral("==") + s.toUpper() + QStringLiteral("=="); }

Resultado nuevoPaso(const Documento &d, int tabla, int tras, const QString &codigo, const QString &desc)
{
    Celdas celda;
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    QString cod = codigo;
    const QString s = desc.normalized(QString::NormalizationForm_C).trimmed();
    if (const QString m = revisar(cod, t.ancho, QStringLiteral("el código")); !m.isEmpty())
        return mal(m);
    if (s.contains(u'|') || s.contains(u'\n'))
        return mal(QStringLiteral("La descripción no puede llevar «|»"));
    for (const Renglon &r : t.filas)
        if (r.clase == Paso && r.codigo == cod)
            return mal(QStringLiteral("Ya hay un paso con el código %1").arg(cod));
    if (tras < 1 || tras >= t.filas.size())
        return mal(QStringLiteral("Ese sitio no vale"));
    // Las columnas vacías del paso vecino siguen vacías en el nuevo.
    int ref = tras;
    if (t.filas[ref].clase != Paso) {
        for (ref = tras + 1; ref < t.filas.size() && t.filas[ref].clase != Paso; ++ref) { }
        if (ref >= t.filas.size())
            for (ref = int(t.filas.size()) - 1; ref >= 0 && t.filas[ref].clase != Paso; --ref) { }
    }
    if (ref < 0)
        return mal(QStringLiteral("La tabla no tiene ningún paso que tomar de modelo"));
    QStringList L = d.lineas, c = t.filas[ref].celdas;
    const int w = ensanchar(t, L, largo(s));
    for (int j = 0; j < t.cols.size(); ++j)
        if (t.cols[j].clase == Leyenda || t.cols[j].clase == Suya)
            c[j] = celda(t.cols[j].clase == Leyenda || !c[j].trimmed().isEmpty() ? cod : QString(), t.cols[j].ancho);
    c[t.desc] = celdaDesc(s, w);
    L.insert(t.filas[tras].linea + 1, unir(t.filas[ref], c));
    return celda.malo.isEmpty() ? Resultado{L.join(u'\n'), {}} : mal(celda.malo);
}
Resultado nuevaRaya(const Documento &d, int tabla, int tras, bool proceso, const QString &nombre)
{
    Celdas celda;
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    const QString s = nombre.normalized(QString::NormalizationForm_C).trimmed();
    if (s.contains(u'|') || s.contains(u'\n') || s.contains(u'='))
        return mal(QStringLiteral("El nombre no puede llevar «|» ni «=»"));
    if (tras < 1 || tras >= t.filas.size())
        return mal(QStringLiteral("Ese sitio no vale"));
    const QString desc = nombreDeRaya(s);
    QStringList L = d.lineas, c = t.filas[0].celdas;
    const int w = ensanchar(t, L, largo(desc));
    for (int j = 0; j < t.cols.size(); ++j) {
        const Columna &x = t.cols[j];
        if (x.clase == Descripcion)
            c[j] = celdaDesc(desc, w);
        else if (x.clase == Suya && x.nombre.isEmpty())
            c[j] = celda({}, x.ancho);
        else if (x.clase != Hueco)
            c[j] = u' ' + QString(x.ancho, proceso ? Raya : Guion) + u' ';
    }
    L.insert(t.filas[tras].linea + 1, unir(t.filas[0], c));
    return celda.malo.isEmpty() ? Resultado{L.join(u'\n'), {}} : mal(celda.malo);
}
Resultado quitarFila(const Documento &d, int tabla, int fila)
{
    if (tabla < 0 || tabla >= d.tablas.size() || !esMovible(d.tablas[tabla], fila))
        return mal(QStringLiteral("Esa fila no se puede quitar"));
    QStringList L = d.lineas;
    L.removeAt(d.tablas[tabla].filas[fila].linea);
    return {L.join(u'\n'), {}};
}
int finDeBloque(const Tabla &t, int fila)
{
    const ClaseFila k = t.filas[fila].clase;
    int e = fila + 1;
    if (k != Paso)
        while (e < t.filas.size() && t.filas[e].clase != Proceso && !(k == Sub && t.filas[e].clase == Sub))
            ++e;
    return e;
}
int dondeCae(const Tabla &t, int fila, int antes)
{
    if (!esMovible(t, fila))
        return -1;
    int primero = 0;
    const int n = int(t.filas.size());
    while (primero < n && t.filas[primero].clase != Proceso)
        ++primero;
    if (primero >= n)
        return -1;
    const ClaseFila k = t.filas[fila].clase;
    if (k == Paso)
        return antes > primero ? qMin(antes, n) : -1;
    int b = qBound(primero, antes, n);
    if (k == Sub && b <= primero)
        return -1;
    while (b < n && t.filas[b].clase != Proceso && !(k == Sub && t.filas[b].clase == Sub))
        ++b;
    return b;
}
Resultado moverFila(const Documento &d, int tabla, int fila, int antes)
{
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    if (!esMovible(t, fila))
        return mal(QStringLiteral("Esa fila no se puede mover"));
    const int b = dondeCae(t, fila, antes);
    if (b < 0)
        return mal(QStringLiteral("Ahí no puede ir: un paso no puede quedar antes del primer proceso"));
    const int fin = finDeBloque(t, fila);
    QStringList L = d.lineas;
    if (b >= fila && b <= fin)
        return {L.join(u'\n'), {}};
    const int desde = t.filas[fila].linea, n = fin - fila;
    const QStringList suyas = L.mid(desde, n);
    int a = b < t.filas.size() ? t.filas[b].linea : t.fin;
    L.remove(desde, n);
    if (a > desde)
        a -= n;
    for (int i = 0; i < n; ++i)
        L.insert(a + i, suyas[i]);
    return {L.join(u'\n'), {}};
}
Resultado editarFila(const Documento &d, int tabla, int fila, const QString &codigo, const QString &desc)
{
    Celdas celda;
    if (const QString e = rota(d, tabla); !e.isEmpty())
        return mal(e);
    const Tabla &t = d.tablas[tabla];
    if (!esMovible(t, fila))
        return mal(QStringLiteral("Esa fila no se puede editar"));
    const Renglon &r = t.filas[fila];
    QString s = desc.normalized(QString::NormalizationForm_C).trimmed();
    QStringList L = d.lineas, c = r.celdas;
    if (r.clase == Paso) {
        QString cod = codigo;
        if (const QString m = revisar(cod, t.ancho, QStringLiteral("el código")); !m.isEmpty())
            return mal(m);
        if (s.contains(u'|') || s.contains(u'\n'))
            return mal(QStringLiteral("La descripción no puede llevar «|»"));
        if (cod != r.codigo) {
            for (const Renglon &x : t.filas)
                if (x.clase == Paso && x.codigo == cod)
                    return mal(QStringLiteral("Ya hay un paso con el código %1").arg(cod));
            for (int j = 0; j < t.cols.size(); ++j)
                if (t.cols[j].clase == Leyenda || (t.cols[j].clase == Suya && t.estado(fila, j) == Pendiente))
                    c[j] = celda(cod, t.cols[j].ancho);
        }
    } else {
        if (s.contains(u'|') || s.contains(u'\n') || s.contains(u'='))
            return mal(QStringLiteral("El nombre no puede llevar «|» ni «=»"));
        s = nombreDeRaya(s);
    }
    c[t.desc] = celdaDesc(s, ensanchar(t, L, largo(s)));
    L[r.linea] = unir(r, c);
    return celda.malo.isEmpty() ? Resultado{L.join(u'\n'), {}} : mal(celda.malo);
}
Resultado vaciar(const Documento &d, int tabla, const QList<int> &filas)
{
    Celdas celda;
    if (tabla < 0 || tabla >= d.tablas.size())
        return mal(QStringLiteral("No encuentro la tabla"));
    const Tabla &t = d.tablas[tabla];
    QStringList L = d.lineas;
    for (const int i : filas) {
        if (i < 0 || i >= t.filas.size() || t.filas[i].clase != Paso)
            continue;
        QStringList c = t.filas[i].celdas;
        for (int j = 0; j < t.cols.size(); ++j)
            if (t.cols[j].clase == Suya && t.estado(i, j) == Hecho)
                c[j] = celda(t.filas[i].codigo, t.cols[j].ancho);
        L[t.filas[i].linea] = unir(t.filas[i], c);
    }
    return celda.malo.isEmpty() ? Resultado{L.join(u'\n'), {}} : mal(celda.malo);
}

} // namespace procesos
