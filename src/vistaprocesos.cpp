#include "vistaprocesos.h"

#include "preferencias.h"
#include "texto.h"
#include "tema.h"

#include <QPainter>
#include <QRegularExpression>
#include <QQuickTextDocument>
#include <QSettings>
#include <QTextBlock>
#include <QTextDocument>

using namespace procesos;

static QString hojaDe(const procesos::Tabla &t) { return t.actividades ? QStringLiteral("act") : QStringLiteral("cen"); }
static QString claveDe(const procesos::Bloque &b) { return b.nombre.isEmpty() ? QStringLiteral("Pasos") : b.nombre; }
static QVariantMap respuesta(bool ok, const QString &mensaje) { return {{QStringLiteral("ok"), ok}, {QStringLiteral("mensaje"), mensaje}}; }
// «CIERRE DE ACTIVIDAD» → «Cierre de actividad»
static QString legible(const QString &s) { return s == s.toUpper() ? s.left(1) + s.mid(1).toLower() : s; }

static const QHash<QString, QString> &nombresDeDatos()
{
    static const QHash<QString, QString> nombres{{QStringLiteral("NUM_PLAN"), QStringLiteral("Plan")}, {QStringLiteral("INIC_FIN"), QStringLiteral("Curso")}, {QStringLiteral("NUM_REFO"), QStringLiteral("REFO")}};
    return nombres;
}

static QChar letra(const procesos::Tabla &t, int fila, int col)
{
    switch (t.estado(fila, col)) {
    case Nada: return u' ';
    case Pendiente: return u'p';
    case Hecho: return u'd';
    case NoAplica: return u'n';
    case ConValor: break;
    }
    return t.filas[fila].clase == Dato ? u't' : t.cerrada(fila, col) ? u'v' : u'h';
}
static QString valorDe(const procesos::Tabla &t, int fila, int col)
{
    return t.estado(fila, col) == ConValor ? t.filas[fila].celdas[col].trimmed() : QString();
}
// Hechas y todas las casillas de un bloque en unas columnas; las que no aplican no cuentan.
struct Cuenta { int hechas = 0, todas = 0; };
static Cuenta contar(const procesos::Tabla &t, const procesos::Bloque &b, const QList<int> &cols)
{
    Cuenta r;
    for (const int i : b.filas)
        for (const int c : cols)
            if (t.filas[i].clase == Paso)
                if (const Estado e = t.estado(i, c); e != Nada && e != NoAplica) {
                    ++r.todas;
                    r.hechas += t.cerrada(i, c);
                }
    return r;
}
static QList<int> suyas(const procesos::Tabla &t)
{
    QList<int> r;
    for (int j = 0; j < t.cols.size(); ++j)
        if (t.cols[j].clase == Suya)
            r += j;
    return r;
}
// Por dónde se va: en la tabla lo último en el tiempo está arriba, así que se busca desde abajo.
static int porDonde(const procesos::Tabla &t, const QList<procesos::Bloque> &bs, const QList<int> &cols)
{
    int pendiente = -1;
    // Los ponentes van aparte: solo cuentan cuando ya no queda otra cosa.
    const int ponentes = t.bloquePonentes();
    QList<int> orden;
    for (int k = int(bs.size()) - 1; k >= 0; --k)
        if (ponentes < 0 || bs[k].fila != ponentes)
            orden += k;
    for (int k = 0; k < bs.size(); ++k)
        if (!orden.contains(k))
            orden += k;
    for (const int k : std::as_const(orden)) {
        const Cuenta c = contar(t, bs[k], cols);
        if (c.hechas > 0 && c.hechas < c.todas)
            return k;
        if (pendiente < 0 && c.hechas < c.todas)
            pendiente = k;
    }
    return pendiente;
}

VistaProcesos::VistaProcesos(QObject *padre) : QAbstractListModel(padre)
{
    m_hoja = Preferencias::ajustes().value(QStringLiteral("procesos/hoja"), m_hoja).toString();
    m_ocultar = Preferencias::ajustes().value(QStringLiteral("procesos/ocultar"), false).toBool();
    m_espera.setSingleShot(true);
    m_espera.setInterval(150);
    connect(&m_espera, &QTimer::timeout, this, &VistaProcesos::mirar);
}

void VistaProcesos::ponerEditor(QObject *e)
{
    if (e == m_editor)
        return;
    if (m_texto)
        m_texto->disconnect(this);
    m_editor = e;
    auto *d = e ? e->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_texto = d ? d->textDocument() : nullptr;
    if (m_texto)
        connect(m_texto, &QTextDocument::contentsChanged, this, [this] {
            m_sucio = true;
            if (!m_es || !m_activa || m_texto->isEmpty())
                QMetaObject::invokeMethod(this, &VistaProcesos::mirar, Qt::QueuedConnection);
            else
                m_espera.start();
        });
    m_sucio = true;
    emit cambioEditor();
    mirar();
}
void VistaProcesos::ponerActiva(bool si)
{
    if (si == m_activa)
        return;
    m_activa = si;
    emit cambioActiva();
    mirar();
}
void VistaProcesos::ponerHoja(const QString &h)
{
    if (h == m_hoja)
        return;
    m_hoja = h;
    Preferencias::ajustes().setValue(QStringLiteral("procesos/hoja"), h);
    ++m_version;
    elegirTabla();
    rehacer();
}
void VistaProcesos::ponerOcultar(bool si)
{
    if (si == m_ocultar)
        return;
    m_ocultar = si;
    Preferencias::ajustes().setValue(QStringLiteral("procesos/ocultar"), si);
    ++m_version;
    rehacer();
}

void VistaProcesos::mirar()
{
    if (!m_sucio)
        return;
    m_espera.stop();
    // La mayoría de las notas se descarta sin leerlas: la cabecera de la tabla está al principio.
    bool puede = false;
    int n = 0;
    for (QTextBlock b = m_texto ? m_texto->firstBlock() : QTextBlock(); b.isValid() && n < 80 && !puede; b = b.next(), ++n)
        puede = b.text().contains(QStringLiteral("░░"));
    const QString t = puede ? texto() : QString();
    const bool es = puede && esProcesos(t);
    if (es != m_es) {
        m_es = es;
        emit cambioEs();
    }
    if (!m_es || !m_activa) {
        if (!m_es) {
            m_sucio = false;
            m_leido.clear();
            m_doc = {};
            m_tabla = -1;
            poner({});
        }
        return;
    }
    m_sucio = false;
    m_leido = t;
    m_doc = leer(t);
    ++m_version;
    elegirTabla();
    rehacer();
}

void VistaProcesos::elegirTabla()
{
    m_tabla = m_doc.tablas.isEmpty() ? -1 : 0;
    for (int i = 0; i < m_doc.tablas.size(); ++i)
        if (hojaDe(m_doc.tablas[i]) == m_hoja) {
            m_tabla = i;
            break;
        }
}

// ---------- Filas ----------

QVariant VistaProcesos::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_filas.size())
        return {};
    const Renglon &f = m_filas[i.row()];
    switch (papel) {
    case Tipo: return f.tipo;
    case FilaT: return f.fila;
    case Nombre: return f.nombre;
    case Codigo: return f.codigo;
    case Dep: return f.dep;
    case Abierto: return f.abierto;
    case Clave: return f.clave;
    case Celdas: return f.celdas;
    case Textos: return f.textos;
    case Falta: return f.falta;
    case ConDatos: return f.conDatos;
    }
    return {};
}
QHash<int, QByteArray> VistaProcesos::roleNames() const
{
    return {{Tipo, "tipo"}, {FilaT, "fila"}, {Nombre, "nombre"}, {Codigo, "codigo"}, {Dep, "dep"}, {Abierto, "abierto"}, {Clave, "clave"}, {Celdas, "celdas"}, {Textos, "textos"}, {Falta, "falta"}, {ConDatos, "conDatos"}};
}
void VistaProcesos::poner(QList<Renglon> nuevas)
{
    qsizetype a = 0, b = 0;
    const qsizetype n = m_filas.size(), m = nuevas.size();
    while (a < n && a < m && m_filas[a] == nuevas[a])
        ++a;
    while (b < n - a && b < m - a && m_filas[n - 1 - b] == nuevas[m - 1 - b])
        ++b;
    const qsizetype quita = n - a - b, pone = m - a - b, comunes = qMin(quita, pone);
    for (qsizetype i = 0; i < comunes; ++i)
        m_filas[a + i] = nuevas[a + i];
    if (comunes)
        emit dataChanged(index(int(a)), index(int(a + comunes - 1)));
    if (quita > comunes) {
        beginRemoveRows({}, int(a + comunes), int(a + quita - 1));
        m_filas.remove(a + comunes, quita - comunes);
        endRemoveRows();
    } else if (pone > comunes) {
        beginInsertRows({}, int(a + comunes), int(a + pone - 1));
        m_filas = m_filas.mid(0, a + comunes) + nuevas.mid(a + comunes, pone - comunes) + m_filas.mid(a + comunes);
        endInsertRows();
    }
}

QSet<QString> VistaProcesos::aMedias(const procesos::Tabla &t, const QList<int> &cols)
{
    QSet<QString> r;
    const QList<procesos::Bloque> bs = t.bloques();
    for (const procesos::Bloque &b : bs)
        if (const Cuenta c = contar(t, b, cols); c.hechas > 0 && c.hechas < c.todas)
            r += claveDe(b);
    if (r.isEmpty())
        if (const int k = porDonde(t, bs, cols); k >= 0)
            r += claveDe(bs[k]);
    return r;
}
QString VistaProcesos::modo(const QString &hoja, const QString &clave) const { return Preferencias::ajustes().value(QStringLiteral("procesos/plegado-") + hoja + u'/' + clave).toString(); }
bool VistaProcesos::abierto(const QString &clave) const
{
    if (const auto it = m_aMano.constFind(m_hoja + clave); it != m_aMano.cend())
        return *it;
    const QString m = modo(m_hoja, clave);
    return m.isEmpty() ? m_solos.contains(clave) : m == QLatin1String("a");
}

void VistaProcesos::rehacer()
{
    const procesos::Tabla *t = tabla();
    if (!t || !m_activa) {
        emit cambio();
        return;
    }
    const QList<int> cols = suyas(*t);
    if (const QString de = hojaDe(*t) + QString::number(t->filas.size()); de != m_solosDe) {
        m_solosDe = de;
        m_solos = aMedias(*t, cols);
    }
    QList<Renglon> r;
    const auto celdas = [&](int i, Renglon &f) {
        for (int j = 0; j < t->leyenda; ++j) {
            const QChar l = t->cols[j].clase == Suya ? letra(*t, i, j) : u' ';
            f.celdas += l;
            f.textos += valorDe(*t, i, j);
            f.falta += l == u'p' || l == u'h';
        }
    };
    // El tipo y el título de una actividad ya están en su cabecera.
    for (int i = 0, n = 0; i < t->filas.size(); ++i)
        if (t->filas[i].clase == Dato && ++n > (t->actividades ? 2 : 0)) {
            Renglon f;
            f.tipo = QStringLiteral("dato");
            f.fila = i;
            f.nombre = f.codigo = t->filas[i].codigo;
            if (!t->filas[i].desc.isEmpty())
                f.nombre = t->filas[i].desc;
            else
                f.nombre = nombresDeDatos().value(f.codigo.toUpper(), legible(f.codigo));
            celdas(i, f);
            f.falta = 0;
            r += f;
        }
    for (const procesos::Bloque &b : t->bloques()) {
        Renglon p;
        p.tipo = QStringLiteral("proceso");
        p.fila = b.fila;
        p.clave = claveDe(b);
        p.nombre = legible(p.clave);
        p.abierto = abierto(p.clave);
        for (int j = 0; j < t->leyenda; ++j) {
            const Cuenta c = t->cols[j].clase == Suya ? contar(*t, b, {j}) : Cuenta{};
            p.celdas += c.todas ? u'b' : u' ';
            p.textos += c.todas ? QStringLiteral("%1/%2").arg(c.hechas).arg(c.todas) : QString();
            p.falta += c.todas - c.hechas;
        }
        const qsizetype sitio = r.size();
        r += p;
        if (!p.abierto)
            continue;
        int sub = -1; // solo si lleva algo debajo
        for (const int i : b.filas) {
            const procesos::Renglon &x = t->filas[i];
            if (x.clase == Sub) {
                sub = i;
                continue;
            }
            Renglon f;
            f.tipo = QStringLiteral("paso");
            f.fila = i;
            f.nombre = x.desc.isEmpty() ? x.codigo : x.desc;
            f.codigo = x.codigo;
            f.dep = x.dep;
            f.conDatos = t->tipo(i) != Casilla;
            celdas(i, f);
            if (m_ocultar && f.falta == 0)
                continue;
            if (sub >= 0 && (r.size() > sitio + 1 || !t->filas[sub].nombre.isEmpty())) {
                Renglon s;
                s.tipo = QStringLiteral("sub");
                s.fila = sub;
                s.nombre = legible(t->filas[sub].nombre);
                r += s;
            }
            sub = -1;
            r += f;
        }
    }
    poner(r);
    emit cambio();
}

void VistaProcesos::descubrir(int fila)
{
    const procesos::Tabla *t = tabla();
    if (!t)
        return;
    for (const procesos::Bloque &b : t->bloques())
        if (b.filas.contains(fila)) {
            m_aMano[m_hoja + claveDe(b)] = true;
            m_aManoFicha[claveDe(b)] = true;
        }
    ++m_version;
    rehacer();
    if (m_ocultar && filaDe(fila) < 0)
        ponerOcultar(false);
}
int VistaProcesos::filaDe(int fila) const
{
    for (int i = 0; i < m_filas.size(); ++i)
        if (m_filas[i].fila == fila)
            return i;
    return -1;
}
QString VistaProcesos::columnas() const
{
    QString r;
    if (const procesos::Tabla *t = tabla())
        for (int j = 0; j < t->leyenda; ++j)
            r += t->cols[j].clase == Hueco ? u'g' : t->cols[j].nombre.isEmpty() ? u'x' : u'c';
    while (r.endsWith(u'g')) // la separación del final no hace falta verla
        r.chop(1);
    return r;
}
QStringList VistaProcesos::titulos() const
{
    QStringList r;
    if (const procesos::Tabla *t = tabla())
        for (int j = 0; j < t->leyenda; ++j)
            r += t->cols[j].clase == Suya && t->cols[j].nombre.isEmpty() ? t->ponente(j).section(u' ', 0, 0).isEmpty() ? QStringLiteral("Ponente") : t->ponente(j).section(u' ', 0, 0) : t->cols[j].clase == Hueco ? QString() : t->cols[j].nombre;
    return r;
}
QStringList VistaProcesos::subtitulos() const
{
    QStringList r;
    if (const procesos::Tabla *t = tabla())
        for (int j = 0; j < t->leyenda; ++j) {
            QString s;
            for (const procesos::Entidad &e : t->entidades)
                if (t->actividades && e.col == j)
                    s = t->nombre(e).section(QChar(0xB7), 1);
            r += s;
        }
    return r;
}
QVariantList VistaProcesos::raras() const
{
    QVariantList r;
    for (const auto &[ln, motivo] : avisos(m_doc))
        r += QVariantMap{{QStringLiteral("ln"), ln}, {QStringLiteral("texto"), m_doc.lineas.value(ln).left(80)}, {QStringLiteral("motivo"), motivo}};
    return r;
}

// ---------- Un centro o una actividad ----------

static QString detalle(const procesos::Tabla &t, const procesos::Entidad &e)
{
    QStringList r;
    for (int k = t.actividades ? 2 : 0; k < e.datos.size(); ++k)
        if (!e.datos[k].texto.isEmpty()) {
            const QString n = nombresDeDatos().value(QString(e.datos[k].codigo).remove(u'\'').toUpper()), x = n.isEmpty() ? e.datos[k].texto : n + u' ' + e.datos[k].texto;
            if (!r.contains(x))
                r += x;
        }
    return r.join(QStringLiteral(" · "));
}
QVariantMap VistaProcesos::resumen(const procesos::Tabla &t, const procesos::Entidad &e)
{
    const QList<procesos::Bloque> bs = t.bloques();
    const int ponentes = t.bloquePonentes();
    const auto cols = [&](const procesos::Bloque &b) { return b.fila == ponentes && ponentes >= 0 ? e.columnas() : QList<int>{e.col}; };
    QVariantList tramos;
    int hechos = 0, total = 0;
    QList<procesos::Bloque> enOrden(bs.crbegin(), bs.crend());
    if (ponentes >= 0) // al final
        std::stable_partition(enOrden.begin(), enOrden.end(), [&](const auto &b) { return b.fila != ponentes; });
    for (qsizetype k = 0; k < enOrden.size(); ++k) {
        const Cuenta c = contar(t, enOrden[k], cols(enOrden[k]));
        hechos += c.hechas;
        total += c.todas;
        if (c.todas)
            tramos += QVariantMap{{QStringLiteral("n"), c.todas}, {QStringLiteral("hecho"), double(c.hechas) / c.todas}, {QStringLiteral("nombre"), legible(claveDe(enOrden[k]))}};
    }
    const int k = porDonde(t, bs, {e.col});
    QString etapa = QStringLiteral("Completo");
    if (k >= 0) {
        const Cuenta c = contar(t, bs[k], cols(bs[k]));
        etapa = legible(claveDe(bs[k])) + QStringLiteral(" · %1 de %2").arg(c.hechas).arg(c.todas);
    }
    return {{QStringLiteral("col"), e.col}, {QStringLiteral("nombre"), t.nombre(e)}, {QStringLiteral("detalle"), detalle(t, e)}, {QStringLiteral("etapa"), etapa}, {QStringLiteral("etiqueta"), e.etiqueta},
            {QStringLiteral("hechos"), hechos}, {QStringLiteral("total"), total}, {QStringLiteral("tramos"), tramos}};
}
QVariantList VistaProcesos::entidades() const
{
    QVariantList r;
    if (const procesos::Tabla *t = tabla())
        for (const procesos::Entidad &e : t->entidades)
            r += resumen(*t, e);
    return r;
}
int VistaProcesos::vecina(int col, int pasos) const
{
    const procesos::Tabla *t = tabla();
    if (!t || t->entidades.isEmpty())
        return -1;
    int k = 0;
    while (k < t->entidades.size() - 1 && t->entidades[k].col != col)
        ++k;
    return t->entidades[(k + pasos + t->entidades.size()) % t->entidades.size()].col;
}
int VistaProcesos::duena(int col) const
{
    const procesos::Tabla *t = tabla();
    const procesos::Entidad *e = t ? t->de(col) : nullptr;
    return e ? e->col : -1;
}

QVariantMap VistaProcesos::ficha(int col)
{
    const procesos::Tabla *t = tabla();
    const procesos::Entidad *e = t ? t->de(col) : nullptr;
    if (!e)
        return {};
    if (const QString de = hojaDe(*t) + e->etiqueta + QString::number(t->filas.size()); de != m_solosFichaDe) {
        m_solosFichaDe = de;
        m_solosFicha = aMedias(*t, {e->col});
        m_aManoFicha.clear();
    }
    QVariantMap r = resumen(*t, *e);
    QVariantList bloques;
    const int ponentes = t->bloquePonentes();
    for (const procesos::Bloque &b : t->bloques()) {
        const bool dePonentes = b.fila == ponentes && ponentes >= 0;
        const QList<int> cols = dePonentes ? e->columnas() : QList<int>{e->col};
        const Cuenta c = contar(*t, b, cols);
        const QString clave = claveDe(b), m = modo(m_hoja, clave);
        const bool abre = m_aManoFicha.contains(clave) ? m_aManoFicha[clave] : m.isEmpty() ? m_solosFicha.contains(clave) : m == QLatin1String("a");
        QVariantList partes;
        for (qsizetype k = 0; abre && k < cols.size(); ++k) {
            QVariantList pasos;
            QString sub;
            bool haySub = false;
            for (const int i : b.filas) {
                if (t->filas[i].clase == Sub) {
                    sub = legible(t->filas[i].nombre);
                    haySub = true;
                    continue;
                }
                const QChar l = letra(*t, i, cols[k]);
                if (l == u' ' || (m_ocultar && l != u'p' && l != u'h'))
                    continue;
                if (haySub && (!pasos.isEmpty() || !sub.isEmpty()))
                    pasos += QVariantMap{{QStringLiteral("tipo"), QStringLiteral("sub")}, {QStringLiteral("nombre"), sub}, {QStringLiteral("fila"), -1}, {QStringLiteral("col"), -1}, {QStringLiteral("estado"), QString()}, {QStringLiteral("valor"), QString()}, {QStringLiteral("dep"), false}, {QStringLiteral("casilla"), false}};
                haySub = false;
                const procesos::Renglon &x = t->filas[i];
                pasos += QVariantMap{{QStringLiteral("tipo"), QStringLiteral("paso")}, {QStringLiteral("nombre"), x.desc.isEmpty() ? x.codigo : x.desc}, {QStringLiteral("fila"), i}, {QStringLiteral("col"), cols[k]},
                                     {QStringLiteral("estado"), QString(l)}, {QStringLiteral("valor"), valorDe(*t, i, cols[k])}, {QStringLiteral("dep"), x.dep}, {QStringLiteral("casilla"), t->tipo(i) == Casilla}};
            }
            QString quien;
            if (dePonentes) {
                quien = t->ponente(cols[k]);
                if (quien.isEmpty())
                    quien = t->estado(b.filas.value(0, b.fila), cols[k]) == NoAplica ? tr("Sin ponente") : tr("Ponente %1").arg(k + 1);
            }
            if (!pasos.isEmpty())
                partes += QVariantMap{{QStringLiteral("ponente"), quien}, {QStringLiteral("col"), cols[k]}, {QStringLiteral("pasos"), pasos}};
        }
        if (c.todas || !m_ocultar)
            bloques += QVariantMap{{QStringLiteral("clave"), clave}, {QStringLiteral("nombre"), legible(clave)}, {QStringLiteral("abierto"), abre}, {QStringLiteral("hechos"), c.hechas}, {QStringLiteral("total"), c.todas}, {QStringLiteral("partes"), partes}};
    }
    r.insert(QStringLiteral("bloques"), bloques);
    return r;
}

QVariantMap VistaProcesos::paso(int fila) const
{
    const procesos::Tabla *t = tabla();
    if (!t || fila < 0 || fila >= t->filas.size() || t->filas[fila].clase != Paso)
        return {};
    QVariantList cuales;
    int quedan = 0;
    for (const procesos::Entidad &e : t->entidades) {
        int n = 0;
        for (const int c : e.columnas()) {
            const QChar l = letra(*t, fila, c);
            ++n;
            if (l == u' ')
                continue;
            quedan += l == u'p' || l == u'h';
            cuales += QVariantMap{{QStringLiteral("col"), c}, {QStringLiteral("nombre"), t->nombre(e) + (n > 1 ? QStringLiteral(" · ") + (t->ponente(c).isEmpty() ? tr("ponente %1").arg(n) : t->ponente(c)) : QString())},
                                  {QStringLiteral("estado"), QString(l)}, {QStringLiteral("valor"), valorDe(*t, fila, c)}};
        }
    }
    const procesos::Renglon &x = t->filas[fila];
    return {{QStringLiteral("nombre"), x.desc.isEmpty() ? x.codigo : x.desc}, {QStringLiteral("codigo"), QString(x.codigo).remove(u'\'')}, {QStringLiteral("dep"), x.dep}, {QStringLiteral("casilla"), t->tipo(fila) == Casilla},
            {QStringLiteral("quedan"), quedan}, {QStringLiteral("cuales"), cuales}};
}

QVariantMap VistaProcesos::celda(int fila, int col) const
{
    const procesos::Tabla *t = tabla();
    if (!t || fila < 0 || fila >= t->filas.size() || col < 0 || col >= t->leyenda || t->cols[col].clase != Suya)
        return {};
    static const char *const clases[] = {"casilla", "horas", "desplazamiento", "importe", "texto"};
    const procesos::Renglon &x = t->filas[fila];
    const procesos::Entidad *e = t->de(col);
    Horas h;
    if (!leerHoras(x.celdas[col], &h))
        leerHoras(x.codigo, &h);
    return {{QStringLiteral("nombre"), !x.desc.isEmpty() ? x.desc : x.clase == Dato ? nombresDeDatos().value(x.codigo.toUpper(), legible(x.codigo)) : x.codigo}, {QStringLiteral("de"), e ? t->nombre(*e) + (e->col != col || !t->ponente(col).isEmpty() ? QStringLiteral(" · ") + t->ponente(col) : QString()) : QString()},
            {QStringLiteral("clase"), x.clase == Dato ? QStringLiteral("dato") : QString::fromLatin1(clases[t->tipo(fila)])}, {QStringLiteral("estado"), QString(letra(*t, fila, col))}, {QStringLiteral("texto"), valorDe(*t, fila, col)},
            {QStringLiteral("ancho"), t->cols[col].ancho}, {QStringLiteral("horas"), h.horas > 0 ? QString::number(h.horas).replace(u'.', u',') : QString()}, {QStringLiteral("tarifa"), h.tarifa ? h.tarifa : 60},
            {QStringLiteral("suma"), fila == filaDeGastos(*t) ? sumaDeGastos(*t, col) : QString()}, {QStringLiteral("gastos"), fila == filaDeGastos(*t)}};
}
QVariantMap VistaProcesos::calcular(const QString &horas, int tarifa, int ancho) const
{
    bool ok = false;
    const double n = QString(horas).trimmed().replace(u',', u'.').toDouble(&ok);
    if (!ok || n <= 0 || n > 999)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("texto"), QString()}, {QStringLiteral("importe"), QString()}};
    return {{QStringLiteral("ok"), true}, {QStringLiteral("texto"), escribirHoras({n, tarifa}, ancho)}, {QStringLiteral("importe"), importeDe({n, tarifa})}};
}
QString VistaProcesos::importe(const QString &escrito)
{
    bool ok = false;
    const double n = QString(escrito).remove(u'€').trimmed().replace(u',', u'.').toDouble(&ok);
    return ok && n >= 0 ? QString::number(n, 'f', 2).replace(u'.', u',') : QString();
}

// ---------- Plegar ----------

void VistaProcesos::plegar(const QString &clave)
{
    m_aMano[m_hoja + clave] = !abierto(clave);
    rehacer();
}
void VistaProcesos::plegarTodo(bool si)
{
    if (const procesos::Tabla *t = tabla())
        for (const procesos::Bloque &b : t->bloques())
            m_aMano[m_hoja + claveDe(b)] = !si;
    rehacer();
}
void VistaProcesos::plegarEnFicha(const QString &clave)
{
    const QString m = modo(m_hoja, clave);
    m_aManoFicha[clave] = !(m_aManoFicha.contains(clave) ? m_aManoFicha[clave] : m.isEmpty() ? m_solosFicha.contains(clave) : m == QLatin1String("a"));
    ++m_version;
    emit cambio();
}
QVariantList VistaProcesos::bloques(const QString &hoja) const
{
    QVariantList r;
    for (const procesos::Tabla &t : m_doc.tablas)
        if (hojaDe(t) == hoja) {
            for (const procesos::Bloque &b : t.bloques())
                r += QVariantMap{{QStringLiteral("clave"), claveDe(b)}, {QStringLiteral("nombre"), legible(claveDe(b))}, {QStringLiteral("modo"), modo(hoja, claveDe(b))}};
            break;
        }
    return r;
}
void VistaProcesos::ponerModo(const QString &hoja, const QString &clave, const QString &m)
{
    const QString k = QStringLiteral("procesos/plegado-") + hoja + u'/' + clave;
    if (m.isEmpty())
        Preferencias::ajustes().remove(k);
    else
        Preferencias::ajustes().setValue(k, m);
    m_aMano.remove(hoja + clave);
    m_aManoFicha.remove(clave);
    ++m_version;
    rehacer();
}

// ---------- Cambiar ----------

QString VistaProcesos::impedimento()
{
    if (!m_documento || !m_texto || !tabla())
        return tr("Los procesos no están abiertos.");
    if (m_documento->soloLectura())
        return tr("Está abierta en solo lectura.");
    if (m_documento->conflicto())
        return tr("La nota tiene cambios de fuera: resuélvelos antes.");
    if (texto() != m_leido) {
        m_sucio = true;
        mirar();
        return tr("La tabla acaba de cambiar. Prueba otra vez.");
    }
    return {};
}
QVariantMap VistaProcesos::aplicar(const procesos::Resultado &r, const QString &mensaje)
{
    if (!r.error.isEmpty())
        return respuesta(false, r.error);
    if (r.texto == m_leido)
        return respuesta(true, {});
    m_documento->cambiarTexto(r.texto);
    m_sucio = true;
    mirar();
    return respuesta(true, mensaje);
}
static Estado elQueSigue(Estado e) { return e == Pendiente ? Hecho : e == Hecho ? NoAplica : Pendiente; }
static Estado deLetra(const QString &s) { return s == QLatin1String("d") ? Hecho : s == QLatin1String("n") ? NoAplica : Pendiente; }

QVariantMap VistaProcesos::marcar(const QVariantList &cuales, const QString &estado)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    const procesos::Tabla *t = tabla();
    QList<procesos::Cambio> l;
    for (const QVariant &v : cuales) {
        const QVariantMap m = v.toMap();
        const int f = m.value(QStringLiteral("fila")).toInt(), c = m.value(QStringLiteral("col")).toInt();
        if (f < 0 || f >= t->filas.size() || t->filas[f].clase != Paso)
            continue;
        const Estado e = t->estado(f, c);
        if (e == Pendiente || e == Hecho || e == NoAplica)
            l.append({f, c, Pendiente});
    }
    if (l.isEmpty())
        return respuesta(false, tr("Ahí no hay casillas que marcar."));
    const Estado a = !estado.isEmpty() ? deLetra(estado) : elQueSigue(t->estado(l[0].fila, l[0].col));
    int cambian = 0;
    for (procesos::Cambio &c : l) {
        c.a = a;
        cambian += t->estado(c.fila, c.col) != a;
    }
    const QString que = a == Hecho ? tr("hecha(s)") : a == NoAplica ? tr("no aplica") : tr("vacía(s)");
    return aplicar(conGastos(m_doc, m_tabla, procesos::marcar(m_doc, m_tabla, l)), cambian == 1 ? tr("1 casilla: %1").arg(QString(que).remove(QLatin1String("(s)"))) : tr("%1 casillas: %2").arg(cambian).arg(QString(que).remove(u'(').remove(u')')));
}
QVariantMap VistaProcesos::marcarUna(int fila, int col, const QString &estado)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    const procesos::Tabla *t = tabla();
    if (fila < 0 || fila >= t->filas.size())
        return respuesta(false, {});
    const Estado a = !estado.isEmpty() ? deLetra(estado) : elQueSigue(t->estado(fila, col));
    QString aviso;
    const auto r = conGastos(m_doc, m_tabla, ponerEstado(m_doc, m_tabla, fila, col, a), &aviso);
    return aplicar(r, aviso); // se ve en su sitio: sin decir nada más
}
QVariantMap VistaProcesos::ponerValor(int fila, int col, const QString &texto)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    QString aviso;
    const auto r = conGastos(m_doc, m_tabla, ponerTexto(m_doc, m_tabla, fila, col, texto), &aviso);
    return aplicar(r, aviso.isEmpty() ? tr("Guardado") : aviso);
}
void VistaProcesos::deshacer()
{
    if (!m_documento)
        return;
    m_documento->deshacer(false);
    m_sucio = true;
    mirar();
}

// ---------- Organizar ----------

QVariantMap VistaProcesos::cambiar(const std::function<procesos::Resultado()> &hacer, const QString &mensaje)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    m_solosDe.clear(); // con otras filas, otra vez lo que está a medias; lo desplegado a mano se queda
    return aplicar(hacer(), mensaje);
}
QVariantList VistaProcesos::columnasOrden() const
{
    QVariantList r;
    const procesos::Tabla *t = tabla();
    if (!t)
        return r;
    int ultimo = -1;
    for (int j = 0; j < t->leyenda; ++j)
        if (t->cols[j].clase == Hueco)
            ultimo = j;
    for (int j = 0; j < t->leyenda; ++j) {
        if (t->cols[j].clase == Hueco) {
            r += QVariantMap{{QStringLiteral("clase"), QStringLiteral("hueco")}, {QStringLiteral("col"), j}, {QStringLiteral("nombre"), j == ultimo ? tr("Final de la tabla") : tr("Separación")}, {QStringLiteral("detalle"), QString()}, {QStringLiteral("ponentes"), QVariantList()}, {QStringLiteral("fijo"), j == ultimo}};
            continue;
        }
        for (const procesos::Entidad &e : t->entidades)
            if (e.col == j) {
                QVariantList p;
                const QList<int> cols = t->actividades ? e.columnas() : QList<int>();
                for (const int c : cols)
                    if (cols.size() > 1 || !t->ponente(c).isEmpty())
                        p += QVariantMap{{QStringLiteral("col"), c}, {QStringLiteral("nombre"), t->ponente(c).isEmpty() ? tr("Ponente sin nombre") : t->ponente(c)}, {QStringLiteral("extra"), c != e.col}};
                r += QVariantMap{{QStringLiteral("clase"), QStringLiteral("entidad")}, {QStringLiteral("col"), j}, {QStringLiteral("nombre"), t->nombre(e)}, {QStringLiteral("detalle"), detalle(*t, e)}, {QStringLiteral("ponentes"), p}, {QStringLiteral("fijo"), false}, {QStringLiteral("cabecera"), e.nombre}};
            }
    }
    return r;
}
QVariantList VistaProcesos::filasOrden() const
{
    QVariantList r;
    if (const procesos::Tabla *t = tabla())
        for (int i = 0; i < t->filas.size(); ++i) {
            const procesos::Renglon &x = t->filas[i];
            if (x.clase != Proceso && x.clase != Sub && x.clase != Paso)
                continue;
            r += QVariantMap{{QStringLiteral("clase"), x.clase == Proceso ? QStringLiteral("proceso") : x.clase == Sub ? QStringLiteral("sub") : QStringLiteral("paso")}, {QStringLiteral("fila"), i}, {QStringLiteral("codigo"), x.codigo},
                             {QStringLiteral("nombre"), x.clase == Paso ? x.desc : legible(x.nombre)}, {QStringLiteral("dep"), x.dep}, {QStringLiteral("conDatos"), x.clase == Paso && t->tipo(i) != Casilla}};
        }
    return r;
}
QStringList VistaProcesos::etiquetasLibres(const QString &escrito) const
{
    const procesos::Tabla *t = tabla();
    if (!t || !m_boveda)
        return {};
    const QString q = sinTildes(QString(escrito).remove(u'#')).trimmed();
    static const QRegularExpression deCentro(QStringLiteral("^-[^·]+?-{3,}$")), deActividad(QStringLiteral("^-[^·]+·[^·]+·.*[^·].*$"));
    QList<std::pair<int, QString>> l;
    for (const QString &e : m_boveda->todasLasEtiquetas()) {
        int k = -1, c = -1;
        if (!(t->actividades ? deActividad : deCentro).match(e).hasMatch() || hallarEtiqueta(m_doc, e, &k, &c))
            continue;
        if (const int n = q.isEmpty() ? 0 : parecido(q, sinTildes(e)); n >= 0)
            l.append({n, u'#' + e});
    }
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList r;
    for (const auto &x : std::as_const(l))
        r += x.second;
    return r;
}
QStringList VistaProcesos::personasLibres(int col, const QString &escrito) const
{
    QStringList ya;
    if (const procesos::Tabla *t = tabla())
        if (const procesos::Entidad *e = t->de(col))
            for (const int c : e->columnas())
                ya += t->ponente(c);
    const QString q = sinTildes(QString(escrito).remove(u'@')).trimmed();
    QList<std::pair<int, QString>> l;
    if (m_boveda)
        for (const datos::Persona &p : m_boveda->datos()->arroba())
            if (const int n = q.isEmpty() ? 0 : parecido(q, sinTildes(p.nombre)); n >= 0 && !ya.contains(p.nombre))
                l.append({n, p.nombre});
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList r;
    for (const auto &x : std::as_const(l))
        if (!r.contains(x.second))
            r += x.second;
    return r;
}
QString VistaProcesos::leida(const QString &etiqueta) const
{
    procesos::Etiqueta e;
    const procesos::Tabla *t = tabla();
    if (!t || !leerEtiqueta(etiqueta, &e) || t->actividades == e.tipo.isEmpty())
        return {};
    return t->actividades ? QStringList{e.centro, e.tipo, e.titulo}.join(QStringLiteral(" · ")) : e.centro;
}
QStringList VistaProcesos::otrosDatos() const
{
    QStringList r;
    int n = 0;
    if (const procesos::Tabla *t = tabla())
        for (const procesos::Renglon &x : t->filas)
            if (x.clase == Dato && ++n > (t->actividades ? 2 : 0))
                r += !x.desc.isEmpty() ? x.desc : nombresDeDatos().value(x.codigo.toUpper(), legible(x.codigo));
    return r;
}
QVariantMap VistaProcesos::anadirEntidad(const QString &etiqueta, const QStringList &otros, int en)
{
    const procesos::Tabla *t = tabla();
    const bool act = t && t->actividades;
    QVariantMap r = cambiar([&] { return act ? nuevaActividad(m_doc, etiqueta, otros, en) : nuevoCentro(m_doc, etiqueta, otros, en); }, act ? tr("Actividad añadida") : tr("Centro añadido"));
    int k = -1, c = -1;
    r.insert(QStringLiteral("col"), r.value(QStringLiteral("ok")).toBool() && hallarEtiqueta(m_doc, etiqueta, &k, &c) ? c : -1);
    return r;
}
// «Ana María Ruiz Gil» → Ana María y Ruiz, cortados a lo que cabe.
static QStringList enDos(const QString &persona, int ancho)
{
    static const QRegularExpression centro(QStringLiteral("\\s*\\(.*$"));
    const QStringList p = QString(persona).remove(u'@').remove(centro).simplified().split(u' ', Qt::SkipEmptyParts);
    const qsizetype n = p.size() > 3 ? 2 : 1;
    return {p.mid(0, n).join(u' ').left(ancho).trimmed(), p.value(n).left(ancho)};
}
QVariantMap VistaProcesos::anadirPonente(int col, const QString &persona)
{
    return cambiar([&]() -> procesos::Resultado {
        procesos::Documento d = m_doc;
        const procesos::Tabla &antes = d.tablas[m_tabla];
        const procesos::Entidad *e = antes.de(col);
        if (!e)
            return {{}, tr("No encuentro esa actividad")};
        // El primero que esté sin nombre; si todos lo tienen, una columna más.
        int donde = -1;
        const int b = antes.bloquePonentes();
        QList<int> filas;
        for (int i = b + 1; b >= 0 && i < antes.filas.size() && antes.filas[i].clase != Proceso && filas.size() < 2; ++i)
            if (antes.filas[i].clase == Paso)
                filas += i;
        for (const int c : e->columnas())
            if (donde < 0 && !persona.isEmpty() && !filas.isEmpty() && antes.estado(filas[0], c) == Pendiente)
                donde = c;
        if (donde < 0) {
            const procesos::Resultado r = nuevoPonente(d, m_tabla, e->col, &donde);
            if (!r.error.isEmpty() || persona.isEmpty())
                return r;
            d = leer(r.texto);
        }
        const QStringList dos = enDos(persona, d.tablas[m_tabla].ancho);
        for (qsizetype i = 0; i < filas.size(); ++i)
            if (!dos.value(i).isEmpty()) {
                const procesos::Resultado r = ponerTexto(d, m_tabla, filas[i], donde, dos[i]);
                if (!r.error.isEmpty())
                    return r;
                d = leer(r.texto);
            }
        return {d.lineas.join(u'\n'), {}};
    }, tr("Ponente añadido"));
}
QVariantMap VistaProcesos::quitarColumna(int col)
{
    const procesos::Tabla *t = tabla();
    const bool hueco = t && col >= 0 && col < t->cols.size() && t->cols[col].clase == Hueco;
    const procesos::Entidad *e = t ? t->de(col) : nullptr;
    const QString que = hueco ? tr("Separación quitada") : !e ? QString() : e->col == col ? tr("%1, fuera de la tabla").arg(t->nombre(*e)) : tr("Ponente quitado");
    return cambiar([&] { return hueco ? quitarHueco(m_doc, m_tabla, col) : procesos::quitarColumna(m_doc, m_tabla, col); }, que);
}
QString VistaProcesos::loQueSePierde(int col, int fila) const
{
    const procesos::Tabla *t = tabla();
    if (!t)
        return {};
    const procesos::Entidad *e = col >= 0 ? t->de(col) : nullptr;
    const QList<int> cols = col < 0 ? suyas(*t) : e && e->col == col ? e->columnas() : QList<int>{col};
    int hechas = 0, valores = 0;
    for (int i = 0; i < t->filas.size(); ++i)
        if (t->filas[i].clase == Paso && (fila < 0 || fila == i))
            for (const int c : cols) {
                hechas += t->estado(i, c) == Hecho;
                valores += t->estado(i, c) == ConValor;
            }
    QStringList r;
    if (hechas)
        r += hechas == 1 ? tr("1 casilla hecha") : tr("%1 casillas hechas").arg(hechas);
    if (valores)
        r += valores == 1 ? tr("1 dato escrito") : tr("%1 datos escritos").arg(valores);
    return r.join(tr(" y "));
}
QVariantMap VistaProcesos::moverColumna(int col, int en)
{
    const procesos::Tabla *t = tabla();
    if (!t || col < 0 || col >= t->cols.size() || t->cols[col].clase != Hueco)
        return cambiar([&] { return moverEntidad(m_doc, m_tabla, col, en); }, {});
    if (en == col || en == col + 1)
        return respuesta(true, {});
    return cambiar([&]() -> procesos::Resultado { // quitarla de aquí y ponerla allí
        const procesos::Resultado r = quitarHueco(m_doc, m_tabla, col);
        return r.error.isEmpty() ? procesos::ponerHueco(leer(r.texto), m_tabla, en > col ? en - 1 : en) : r;
    }, {});
}
QVariantMap VistaProcesos::ponerHueco(int en) { return cambiar([&] { return procesos::ponerHueco(m_doc, m_tabla, en); }, tr("Separación añadida")); }
QVariantMap VistaProcesos::renombrar(int col, const QString &nombre) { return cambiar([&] { return renombrarEntidad(m_doc, m_tabla, col, nombre); }, tr("Nombre cambiado")); }
QVariantMap VistaProcesos::anadirFila(int tras, const QString &clase, const QString &codigo, const QString &nombre)
{
    QVariantMap r = cambiar([&] { return clase == QLatin1String("paso") ? nuevoPaso(m_doc, m_tabla, tras, codigo, nombre) : nuevaRaya(m_doc, m_tabla, tras, clase == QLatin1String("proceso"), nombre); }, clase == QLatin1String("paso") ? tr("Paso añadido") : tr("Apartado añadido"));
    r.insert(QStringLiteral("fila"), tras + 1);
    return r;
}
QVariantMap VistaProcesos::cambiarFila(int fila, const QString &codigo, const QString &nombre) { return cambiar([&] { return editarFila(m_doc, m_tabla, fila, codigo, nombre); }, {}); }
QVariantMap VistaProcesos::moverFila(int fila, int antes) { return cambiar([&] { return procesos::moverFila(m_doc, m_tabla, fila, antes); }, {}); }
int VistaProcesos::dondeCae(int fila, int antes) const { return tabla() ? procesos::dondeCae(*tabla(), fila, antes) : -1; }
QVariantMap VistaProcesos::quitarFila(int fila) { return cambiar([&] { return procesos::quitarFila(m_doc, m_tabla, fila); }, tr("Fila quitada")); }
QVariantList VistaProcesos::grupos() const
{
    QVariantList r;
    const procesos::Tabla *t = tabla();
    if (!t)
        return r;
    for (const procesos::Bloque &b : t->bloques()) {
        QString sub;
        QVariantList filas;
        int hechas = 0;
        const auto cerrar = [&] {
            if (!filas.isEmpty()) {
                const procesos::Renglon &a = t->filas[filas.first().toInt()], &z = t->filas[filas.last().toInt()];
                const auto n = [](const procesos::Renglon &x) { return x.desc.isEmpty() ? x.codigo : x.desc; };
                r += QVariantMap{{QStringLiteral("nombre"), legible(claveDe(b)) + (sub.isEmpty() ? QString() : QStringLiteral(" › ") + legible(sub))}, {QStringLiteral("detalle"), filas.size() == 1 ? n(a) : tr("de «%1» a «%2»").arg(n(z), n(a))}, {QStringLiteral("filas"), filas}, {QStringLiteral("hechas"), hechas}};
            }
            filas.clear();
            hechas = 0;
        };
        for (const int i : b.filas) {
            if (t->filas[i].clase == Sub) {
                cerrar();
                sub = t->filas[i].nombre;
                continue;
            }
            filas += i;
            for (const int c : suyas(*t))
                hechas += t->estado(i, c) == Hecho;
        }
        cerrar();
    }
    return r;
}
QVariantMap VistaProcesos::vaciar(const QVariantList &filas)
{
    QList<int> l;
    for (const QVariant &f : filas)
        l += f.toInt();
    return cambiar([&] { return procesos::vaciar(m_doc, m_tabla, l); }, tr("Año reiniciado: casillas vacías otra vez"));
}

// ---------- Buscar ----------

static bool salteado(const QString &aguja, const QString &pajar)
{
    qsizetype k = 0;
    for (const QChar c : pajar)
        if (k < aguja.size() && c == aguja[k])
            ++k;
    return k == aguja.size();
}
static QString palabras(const QString &s) // «#-ROBLE·cur·RADIO···» → «roble cur radio»
{
    static const QRegularExpression signos(QStringLiteral("[·\\-_#@]+"));
    return sinTildes(s).replace(signos, QStringLiteral(" ")).simplified();
}

QList<Fila> VistaProcesos::hallar(const QString &texto, const QString &consulta, int nota, const QStringList &personas)
{
    QStringList etiquetas, quienes, libres;
    for (const QString &p : consulta.simplified().split(u' ', Qt::SkipEmptyParts)) {
        if (p.startsWith(u'#') && p.size() > 1)
            etiquetas += palabras(p);
        else if (p.startsWith(u'@') && p.size() > 1)
            quienes += palabras(p).split(u' ', Qt::SkipEmptyParts);
        else if (!p.startsWith(QLatin1String("ruta:")) && p.size() + (p != QLatin1String("#") && p != QLatin1String("@")) > 1)
            libres += palabras(QString(p).remove(u'"'));
    }
    libres.removeAll(QString());
    if (etiquetas.isEmpty() && quienes.isEmpty() && libres.isEmpty())
        return {};
    // Por trozos seguidos; las letras salteadas, solo en los nombres cortos y desde tres letras.
    const auto en = [](const QStringList &que, const QString &donde, bool sueltas) {
        return std::all_of(que.cbegin(), que.cend(), [&](const QString &w) {
            if (donde.contains(w))
                return true;
            if (!sueltas || w.size() < 3)
                return false;
            const QStringList l = donde.split(u' ');
            return std::any_of(l.cbegin(), l.cend(), [&](const QString &x) { return x.size() < 24 && salteado(w, x); });
        });
    };
    const procesos::Documento d = leer(texto);
    QList<Fila> r;
    int pasos = 0, cruces = 0;
    for (int k = 0; k < d.tablas.size(); ++k) {
        const procesos::Tabla &t = d.tablas[k];
        for (const procesos::Entidad &e : t.entidades) {
            const QString nombre = palabras(t.nombre(e));
            // Cada etiqueta es entera de aquí, o de su centro.
            if (!std::all_of(etiquetas.cbegin(), etiquetas.cend(), [&](const QString &x) { return en(x.split(u' '), nombre, true); }))
                continue;
            QStringList suyos, dudosos;
            for (const int c : t.actividades ? e.columnas() : QList<int>()) {
                const QString p = t.ponente(c);
                if (p.isEmpty() || sinTildes(p).startsWith(QLatin1String("ponente")))
                    continue;
                suyos += p;
                const QStringList cortado = palabras(p).split(u' ');
                // Los nombres están cortados: si varias personas encajan con lo que se ve, solo es posible.
                const int quien = int(std::count_if(personas.cbegin(), personas.cend(), [&](const QString &x) {
                    const QStringList l = palabras(x).split(u' ');
                    return std::all_of(cortado.cbegin(), cortado.cend(), [&](const QString &w) { return std::any_of(l.cbegin(), l.cend(), [&](const QString &y) { return y.startsWith(w); }); });
                }));
                if (!quienes.isEmpty() && std::all_of(quienes.cbegin(), quienes.cend(), [&](const QString &w) {
                        return std::any_of(cortado.cbegin(), cortado.cend(), [&](const QString &y) { return y.startsWith(w) || (y.size() >= t.ancho && w.startsWith(y)) || (w.size() > 2 && salteado(w, y)); });
                    }))
                    dudosos += quien > 1 ? tr("%1 (posible)").arg(p) : p;
            }
            if (!quienes.isEmpty() && dudosos.isEmpty()) {
                // El segundo apellido no cabe en la tabla: basta con que encaje todo lo que se ve.
                for (const QString &p : std::as_const(suyos)) {
                    const QStringList cortado = palabras(p).split(u' ');
                    if (cortado.size() > 1 && std::all_of(cortado.cbegin(), cortado.cend(), [&](const QString &y) { return std::any_of(quienes.cbegin(), quienes.cend(), [&](const QString &w) { return w.startsWith(y); }); }))
                        dudosos += tr("%1 (posible)").arg(p);
                }
                if (dudosos.isEmpty())
                    continue;
            }
            if (!en(libres, nombre + u' ' + palabras(detalle(t, e) + u' ' + suyos.join(u' ')) + (t.actividades ? QStringLiteral(" actividad") : QStringLiteral(" centro")), false)) {
                // «roble informe final», «#roble importe»: lo que no es suyo, de un paso: la casilla en la que se cruzan.
                QStringList resto;
                bool alguna = !etiquetas.isEmpty() || !quienes.isEmpty();
                for (const QString &w : std::as_const(libres))
                    if (w.size() > 2 && nombre.contains(w))
                        alguna = true;
                    else
                        resto += w;
                for (int i = 0; alguna && !resto.isEmpty() && i < t.filas.size() && cruces < 40; ++i) {
                    const procesos::Renglon &x = t.filas[i];
                    if (x.clase != Paso || !en(resto, palabras(x.desc + u' ' + x.codigo), false))
                        continue;
                    for (const int c : e.columnas()) {
                        const QChar l = letra(t, i, c);
                        const QString quien = t.ponente(c);
                        if (l == u' ' || (!quienes.isEmpty() && !dudosos.contains(quien) && !dudosos.contains(tr("%1 (posible)").arg(quien))))
                            continue;
                        QStringList q{t.nombre(e)};
                        if (t.actividades && i > t.bloquePonentes() && !quien.isEmpty())
                            q += quien;
                        q += l == u'd' ? tr("hecho") : l == u'n' ? tr("no aplica") : l == u'p' ? tr("pendiente") : valorDe(t, i, c);
                        ++cruces;
                        r.append({x.desc.isEmpty() ? x.codigo : x.desc, q.join(QStringLiteral(" · ")), QStringLiteral("proceso"), nota, Celda + k * 1000000 + i * 1000 + c, 0});
                    }
                }
                continue;
            }
            const QVariantMap m = resumen(t, e);
            QStringList p{m.value(QStringLiteral("etapa")).toString()};
            if (const QStringList &l = quienes.isEmpty() ? suyos : dudosos; !l.isEmpty())
                p += l.join(QStringLiteral(", "));
            // Lleva al ponente buscado o, si no, al paso por el que va.
            int fila = -1, col = e.col;
            const QList<procesos::Bloque> bs = t.bloques();
            const auto delBloque = [&](int b, bool pendiente) { // de abajo arriba, que es el orden en que se hacen
                for (qsizetype i = bs[b].filas.size() - 1; i >= 0 && fila < 0; --i)
                    if (const int f = bs[b].filas[i]; t.filas[f].clase == Paso && (letra(t, f, col) == u'p' || letra(t, f, col) == u'h' || (!pendiente && letra(t, f, col) != u' ')))
                        fila = f;
            };
            if (!quienes.isEmpty() && !dudosos.isEmpty()) {
                const QString quien = QString(dudosos.first()).remove(tr("%1 (posible)").arg(QString()));
                for (const int c : e.columnas())
                    if (t.ponente(c) == quien)
                        col = c;
                for (fila = t.bloquePonentes() + 1; fila < t.filas.size() && t.filas[fila].clase != Paso; ++fila) { }
            } else if (const int b = porDonde(t, bs, {e.col}); b >= 0) {
                delBloque(b, true);
            } else if (!bs.isEmpty()) {
                delBloque(0, false);
            }
            r.append({t.nombre(e), p.join(QStringLiteral(" · ")), QStringLiteral("proceso"), nota, Celda + k * 1000000 + qBound(0, fila, 999) * 1000 + col, 0});
        }
        if (!etiquetas.isEmpty() || !quienes.isEmpty())
            continue;
        for (int i = 0; i < t.filas.size() && pasos < 12; ++i) {
            const procesos::Renglon &x = t.filas[i];
            if (x.clase != Paso || !en(libres, palabras(x.desc + u' ' + x.codigo), false))
                continue;
            int quedan = 0;
            for (const int c : suyas(t))
                quedan += letra(t, i, c) == u'p' || letra(t, i, c) == u'h';
            ++pasos;
            r.append({x.desc.isEmpty() ? x.codigo : x.desc, (t.actividades ? tr("Paso de actividades") : tr("Paso de centros")) + (quedan ? tr(" · falta en %1").arg(quedan) : tr(" · hecho en todos")), QStringLiteral("proceso"), nota, x.linea, 0});
        }
    }
    if (!r.isEmpty())
        r.prepend({tr("Procesos"), {}, QStringLiteral("seccion")});
    return r;
}
QVariantMap VistaProcesos::hallado(int linea) const
{
    int tabla = -1, col = -1, fila = -1;
    if (linea >= Celda) {
        tabla = (linea - Celda) / 1000000;
        fila = (linea - Celda) / 1000 % 1000;
        col = (linea - Celda) % 1000;
    } else {
        for (int k = 0; k < m_doc.tablas.size(); ++k)
            for (int i = 0; i < m_doc.tablas[k].filas.size(); ++i)
                if (m_doc.tablas[k].filas[i].linea == linea) {
                    tabla = k;
                    fila = i;
                    // La primera que falte o, si no falta ninguna, la primera.
                    for (const QString &cuales : {QStringLiteral("ph"), QStringLiteral("dnv")})
                        for (const int c : suyas(m_doc.tablas[k]))
                            if (col < 0 && cuales.contains(letra(m_doc.tablas[k], i, c)))
                                col = c;
                }
    }
    return {{QStringLiteral("hoja"), tabla >= 0 && tabla < m_doc.tablas.size() ? hojaDe(m_doc.tablas[tabla]) : QString()}, {QStringLiteral("col"), col}, {QStringLiteral("fila"), fila}};
}

// ---------- A la par con el texto ----------

// Dónde están las «|» de una línea, sin contar las escritas con «\\».
static QList<int> rayas(const QString &s)
{
    QList<int> r;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == u'\\')
            ++i;
        else if (s[i] == u'|')
            r += i;
    }
    return r;
}
QVariantMap VistaProcesos::zonaDe(int fila, int col) const
{
    const procesos::Tabla *t = tabla();
    const QTextBlock b = t && m_texto && fila >= 0 && fila < t->filas.size() ? m_texto->findBlockByNumber(t->filas[fila].linea) : QTextBlock();
    int desde = -1, largo = 0;
    if (b.isValid()) {
        const QList<int> r = rayas(b.text());
        desde = b.position();
        largo = b.length() - 1;
        if (col >= 0 && col + 1 < r.size()) {
            desde = b.position() + r[col] + 1;
            largo = r[col + 1] - r[col] - 1;
        }
    }
    return {{QStringLiteral("desde"), desde}, {QStringLiteral("largo"), largo}};
}
QVariantMap VistaProcesos::celdaEn(int posicion)
{
    mirar();
    const QTextBlock b = m_texto ? m_texto->findBlock(posicion) : QTextBlock();
    if (b.isValid())
        for (const procesos::Tabla &t : std::as_const(m_doc.tablas))
            for (int i = 0; i < t.filas.size(); ++i)
                if (t.filas[i].linea == b.blockNumber()) {
                    const QList<int> r = rayas(b.text());
                    int col = -1;
                    while (col + 1 < r.size() && r[col + 1] < posicion - b.position())
                        ++col;
                    if (col >= t.leyenda || (col >= 0 && t.cols[col].clase != Suya))
                        col = -1;
                    return {{QStringLiteral("hoja"), hojaDe(t)}, {QStringLiteral("fila"), i}, {QStringLiteral("col"), col}};
                }
    return {{QStringLiteral("hoja"), QString()}, {QStringLiteral("fila"), -1}, {QStringLiteral("col"), -1}};
}
QString VistaProcesos::sitio(const QString &hoja, int fila, int col) const
{
    for (const procesos::Tabla &t : m_doc.tablas) {
        if (hojaDe(t) != hoja)
            continue;
        QStringList r;
        for (const procesos::Entidad &e : t.entidades)
            if (e.columnas().contains(col)) {
                r += t.nombre(e);
                if (e.col != col || !e.extras.isEmpty())
                    r += t.ponente(col).isEmpty() ? tr("Ponente sin nombre") : t.ponente(col);
            }
        if (fila >= 0 && fila < t.filas.size()) {
            const procesos::Renglon &x = t.filas[fila];
            const QString n = x.clase == Proceso || x.clase == Sub ? legible(x.nombre) : !x.desc.isEmpty() ? x.desc : nombresDeDatos().value(x.codigo.toUpper(), legible(x.codigo));
            if (!n.isEmpty())
                r += n;
        }
        return r.join(QStringLiteral(" › "));
    }
    return {};
}

// ---------- Dibujar una fila ----------

static QChar enSitio(const QString &s, int i) { return i < s.size() ? s[i] : QChar(u' '); }

FilaDeCasillas::FilaDeCasillas(QQuickItem *padre) : QQuickPaintedItem(padre)
{
    setAntialiasing(true);
    connect(this, &FilaDeCasillas::cambio, this, [this] {
        double w = 0;
        for (const QChar c : std::as_const(m_columnas))
            w += c == u'g' ? Separacion : m_ancho;
        setImplicitWidth(w);
        update();
    });
}
qreal FilaDeCasillas::xDe(int col) const
{
    double x = 0;
    for (int i = 0; i < col && i < m_columnas.size(); ++i)
        x += m_columnas[i] == u'g' ? Separacion : m_ancho;
    return x;
}
int FilaDeCasillas::columnaEn(qreal x) const
{
    double a = 0;
    for (int i = 0; i < m_columnas.size(); ++i) {
        const double w = m_columnas[i] == u'g' ? Separacion : m_ancho;
        if (x >= a && x < a + w)
            return m_columnas[i] == u'g' || enSitio(m_celdas, i) == u' ' ? -1 : i;
        a += w;
    }
    return -1;
}
void FilaDeCasillas::paint(QPainter *p)
{
    const Tema *t = Tema::actual();
    p->setRenderHint(QPainter::Antialiasing);
    QFont f = p->font();
    f.setPixelSize(12);
    p->setFont(f);
    const double h = height(), lado = Tema::tactil() ? 22 : 18;
    double x = 0;
    for (int i = 0; i < m_columnas.size(); ++i) {
        if (m_columnas[i] == u'g') {
            x += Separacion;
            continue;
        }
        const QRectF r(x, 0, m_ancho, h);
        x += m_ancho;
        const QChar c = enSitio(m_celdas, i);
        if (c == u' ')
            continue;
        const QRectF marco = r.adjusted(1.5, 1.5, -1.5, -1.5);
        const auto suave = [](QColor q, double a) { q.setAlphaF(a); return q; };
        const QColor fondo = c == u'd' || c == u'v' ? suave(t->positivo(), m_oscuro ? 0.24 : 0.2) : c == u'n' ? suave(t->neutro(), m_oscuro ? 0.2 : 0.18) : QColor(Qt::transparent);
        if (fondo.alpha()) {
            p->setPen(Qt::NoPen);
            p->setBrush(fondo);
            p->drawRoundedRect(marco, 4, 4);
        }
        if (enSitio(m_elegidas, i) == u'1') {
            p->setPen(QPen(t->acento(), 1.5));
            p->setBrush(suave(t->acento(), 0.35));
            p->drawRoundedRect(marco, 4, 4);
        } else if (m_sobre == i && c != u'b') {
            p->setPen(Qt::NoPen);
            p->setBrush(fondo.alpha() ? fondo : t->sobre());
            p->drawRoundedRect(marco, 4, 4);
        }
        if (m_foco == i) {
            p->setPen(QPen(t->acento(), 2));
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(marco, 4, 4);
        }
        const QPointF m = r.center();
        const QRectF caja(m.x() - lado / 2, m.y() - lado / 2, lado, lado);
        if (c == u'd') {
            p->setPen(QPen(suave(t->positivo(), 0.75), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPolyline(QPolygonF{caja.topLeft() + QPointF(lado * 0.26, lado * 0.53), caja.topLeft() + QPointF(lado * 0.44, lado * 0.7), caja.topLeft() + QPointF(lado * 0.75, lado * 0.33)});
        } else if (c == u'p') {
            p->setPen(QPen(suave(t->tenue(), 0.65), 1.3, m_dep ? Qt::DashLine : Qt::SolidLine)); // a trazos, lo que depende de otros
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(caja.adjusted(2, 2, -2, -2), 4, 4);
        } else if (c == u'n') {
            p->setPen(QPen(suave(t->neutro(), 0.75), 1.8, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(m - QPointF(5, 0), m + QPointF(5, 0));
        } else if (c == u'b') { // un proceso: cuánto lleva
            const QStringList q = m_textos.value(i).split(u'/');
            const double parte = q.size() == 2 && q[1].toInt() ? double(q[0].toInt()) / q[1].toInt() : 0;
            p->setPen(parte >= 1 ? t->positivo() : parte > 0 ? t->texto() : t->tenue());
            p->drawText(r.adjusted(0, 0, 0, -8), Qt::AlignCenter, m_textos.value(i));
            const QRectF barra(r.x() + 12, h - 10, r.width() - 24, 4);
            p->setPen(Qt::NoPen);
            p->setBrush(t->borde());
            p->drawRoundedRect(barra, 2, 2);
            if (parte > 0) {
                p->setBrush(parte >= 1 ? t->positivo() : t->acento());
                p->drawRoundedRect(QRectF(barra.x(), barra.y(), qMax(4.0, barra.width() * parte), 4), 2, 2);
            }
        } else {
            p->setPen(c == u'h' ? t->acento() : c == u't' ? t->tenue() : t->texto());
            p->drawText(r.adjusted(3, 0, -3, 0), Qt::AlignCenter, p->fontMetrics().elidedText(m_textos.value(i), Qt::ElideRight, int(m_ancho) - 6));
        }
    }
}
