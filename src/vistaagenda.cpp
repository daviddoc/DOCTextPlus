#include "vistaagenda.h"

#include "preferencias.h"
#include "tema.h"

#include "nombres.h"
#include "texto.h"

#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QTextBlock>

#include <QPainter>
#include <QSettings>
#include <algorithm>

using namespace agenda;
using RE = QRegularExpression;

QDateTime VistaAgenda::ahoraFija;

static const char *const DiaCorto[] = {"lun", "mar", "mié", "jue", "vie", "sáb", "dom"};
static const char *const DiaLargo[] = {"Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado", "Domingo"};
static const char *const MesCorto[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
static const char *const MesLargo[] = {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio", "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"};
static const QStringList &clases()
{
    static const QStringList c{QStringLiteral("tarea"), QStringLiteral("evento"), QStringLiteral("espera"), QStringLiteral("difusion")};
    return c;
}
static QString letrero(Clase c)
{
    static const QStringList l{QStringLiteral("Tarea"), QStringLiteral("Evento"), QStringLiteral("En espera"), QStringLiteral("Difusión")};
    return l[c];
}
static QString numeroYMes(const QString &dia, const QString &hoy)
{
    const QDate d = QDate::fromString(dia, Qt::ISODate);
    QString s = QString::number(d.day()) + u' ' + QLatin1String(MesCorto[d.month() - 1]);
    if (qAbs(entre(hoy, dia)) > 300)
        s += u' ' + QString::number(d.year());
    return s;
}

VistaAgenda::VistaAgenda(QObject *padre) : QAbstractListModel(padre), m_hoy(ahora().date().toString(Qt::ISODate))
{
    m_vista = Preferencias::ajustes().value(QStringLiteral("agendaVista"), Tema::tactil() ? QStringLiteral("lista") : QStringLiteral("semana")).toString();
    m_espera.setSingleShot(true);
    m_espera.setInterval(150);
    connect(&m_espera, &QTimer::timeout, this, &VistaAgenda::mirar);
    m_minuto.setInterval(30000);
    connect(&m_minuto, &QTimer::timeout, this, [this] {
        if (const QString h = ahora().date().toString(Qt::ISODate); h != m_hoy)
            m_sucio = true;
        mirar();
        rehacer(); // la raya de la hora
    });
}

void VistaAgenda::ponerEditor(QObject *e)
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
            // Recién abierta se mira ya; al escribir, en una pausa.
            if (!m_es || !m_activa || m_texto->isEmpty())
                QMetaObject::invokeMethod(this, &VistaAgenda::mirar, Qt::QueuedConnection);
            else
                m_espera.start();
        });
    m_sucio = true;
    emit cambioEditor();
    mirar();
}

void VistaAgenda::ponerActiva(bool si)
{
    if (si == m_activa)
        return;
    m_activa = si;
    if (si)
        m_minuto.start();
    else
        m_minuto.stop();
    emit cambioActiva();
    mirar();
}
void VistaAgenda::ponerFiltro(const QString &f)
{
    if (f == m_filtro)
        return;
    m_filtro = f;
    ++m_version;
    emit cambioFiltro();
    rehacer();
}
void VistaAgenda::ponerBusca(const QString &b)
{
    if (b == m_busca)
        return;
    m_busca = b;
    ++m_version;
    rehacer();
    emit cambioFiltro();
}
void VistaAgenda::ponerDesde(const QString &d)
{
    if (d == m_desde)
        return;
    m_desde = d;
    emit cambioDesde();
    rehacer();
}

void VistaAgenda::ponerVista(const QString &v)
{
    if (v == m_vista)
        return;
    m_vista = v;
    Preferencias::ajustes().setValue(QStringLiteral("agendaVista"), v);
    emit cambioVista();
}

QString VistaAgenda::texto() const { return m_texto ? m_texto->toPlainText() : QString(); }

void VistaAgenda::mirar()
{
    if (!m_sucio)
        return;
    m_espera.stop();
    // La mayoría de las notas se descarta por su primera línea.
    const bool puede = m_texto && m_texto->firstBlock().text() == QLatin1String("---");
    QString t;
    bool es = false;
    if (puede) {
        t = texto();
        // Mientras se ve no deja de serlo por un cambio a medias.
        es = esAgenda(t);
    }
    if (es != m_es) {
        m_es = es;
        emit cambioEs();
    }
    if (!m_es || !m_activa) {
        if (!m_es) {
            m_sucio = false;
            m_leido.clear();
            m_doc = {};
            poner({});
        }
        return; // se leerá al enseñarla
    }
    m_sucio = false;
    m_hoy = ahora().date().toString(Qt::ISODate);
    m_leido = t;
    m_doc = leer(t, m_hoy);
    ++m_version;
    rehacer();
    if (m_boveda && m_documento)
        m_boveda->ponerCuentas(m_documento->ruta(), cuentas());
}

// ---------- Filas ----------

bool VistaAgenda::Renglon::igual(const Renglon &o) const
{
    return tipo == o.tipo && titulo == o.titulo && detalle == o.detalle && dia == o.dia && clase == o.clase && hora == o.hora && horaFin == o.horaFin && texto == o.texto
        && proyecto == o.proyecto && personas == o.personas && fecha == o.fecha && subs == o.subs && avance == o.avance && tarde == o.tarde && ultimo == o.ultimo && grupo == o.grupo;
}

QVariant VistaAgenda::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_filas.size())
        return {};
    const Renglon &f = m_filas[i.row()];
    switch (papel) {
    case Tipo: return f.tipo;
    case Titulo: return f.titulo;
    case Detalle: return f.detalle;
    case Dia: return f.dia;
    case Ln: return f.ln;
    case Que: return f.clase;
    case Hora: return f.hora;
    case HoraFin: return f.horaFin;
    case Texto: return f.texto;
    case Proyecto: return f.proyecto;
    case Personas: return f.personas;
    case Fecha: return f.fecha;
    case Tarde: return f.tarde;
    case Subtareas: return f.subs;
    case Avance: return f.avance;
    case Ultimo: return f.ultimo;
    case Grupo: return f.grupo;
    }
    return {};
}
QHash<int, QByteArray> VistaAgenda::roleNames() const
{
    return {{Tipo, "tipo"}, {Titulo, "titulo"}, {Detalle, "detalle"}, {Dia, "dia"}, {Ln, "ln"}, {Que, "clase"}, {Hora, "hora"}, {HoraFin, "horaFin"}, {Texto, "texto"},
            {Proyecto, "proyecto"}, {Personas, "personas"}, {Fecha, "fecha"}, {Tarde, "tarde"}, {Subtareas, "subtareas"}, {Avance, "avance"}, {Ultimo, "ultimo"}, {Grupo, "grupo"}};
}

// Solo se rehace lo distinto: la lista no salta y lo que se mueve se ve moverse.
void VistaAgenda::poner(QList<Renglon> nuevas)
{
    qsizetype a = 0, b = 0;
    const qsizetype n = m_filas.size(), m = nuevas.size();
    while (a < n && a < m && m_filas[a].igual(nuevas[a]))
        ++a;
    while (b < n - a && b < m - a && m_filas[n - 1 - b].igual(nuevas[m - 1 - b]))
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
    bool lineas = false;
    for (qsizetype i = 0; i < m; ++i)
        if (m_filas[i].ln != nuevas[i].ln) {
            m_filas[i].ln = nuevas[i].ln;
            lineas = true;
        }
    if (lineas && m)
        emit dataChanged(index(0), index(int(m - 1)), {Ln});
}

static QString conFormato(const Elemento &e, const Documento &d)
{
    static const RE cuenta(QStringLiteral("(^|\\s)#countdown(?=\\s|$)"), RE::CaseInsensitiveOption), marca(QStringLiteral("==([^=]+?)==")),
        direccion(QStringLiteral("https?://(?:www\\.)?([^\\s<]{1,42})([^\\s<]*)")), tipo(QStringLiteral("(^|\\s)#([A-ZÁÉÍÓÚÑ][A-ZÁÉÍÓÚÑ0-9_-]*)"));
    QString t = QString(e.texto).remove(cuenta).trimmed().toHtmlEscaped();
    t.replace(marca, QStringLiteral("<b>\\1</b>"));
    t.replace(direccion, QStringLiteral("\\1"));
    QString r;
    qsizetype p = 0;
    for (auto it = tipo.globalMatch(t); it.hasNext();) {
        const auto m = it.next();
        QString color;
        for (const auto &[nombre, c] : d.tipos)
            if (nombre == m.captured(2) && c.startsWith(u'#'))
                color = c;
        r += t.mid(p, m.capturedStart() - p) + m.captured(1) + (color.isEmpty() ? QStringLiteral("<b>%1</b>").arg(m.captured(2)) : QStringLiteral("<font color=\"%1\"><b>%2</b></font>").arg(color.toHtmlEscaped(), m.captured(2)));
        p = m.capturedEnd();
    }
    return r + t.mid(p);
}

VistaAgenda::Renglon VistaAgenda::filaDe(const Elemento &e, bool conFecha) const
{
    Renglon f;
    f.tipo = QStringLiteral("elemento");
    f.ln = e.ln;
    f.dia = e.dia;
    f.clase = clases()[e.clase];
    f.hora = e.hora;
    f.horaFin = e.horaFin;
    f.texto = conFormato(e, m_doc);
    if (f.texto.isEmpty())
        f.texto = QStringLiteral("<i>Sin asunto</i>");
    QStringList p;
    for (const QString &x : e.proyectos)
        p += corto(x);
    f.proyecto = p.join(QStringLiteral(", "));
    f.personas = e.personas.join(QStringLiteral(", "));
    f.tarde = e.clase != Evento && !e.dia.isEmpty() && e.dia < m_hoy;
    if (e.clase == Espera && !e.dia.isEmpty()) {
        const int n = entre(e.dia, m_hoy);
        f.fecha = n <= 0 ? nombreDia(e.dia) : n == 1 ? tr("hace 1 día") : tr("hace %1 días").arg(n);
        f.tarde = n >= m_doc.avisoEspera;
    } else if ((conFecha || f.tarde) && !e.dia.isEmpty()) {
        f.fecha = nombreDia(e.dia);
    }
    if (!e.fin.isEmpty())
        f.fecha = tr("hasta el %1").arg(numeroYMes(e.fin, m_hoy));
    int hechas = 0, todas = 0;
    static const RE sub(QStringLiteral("^\\s*[-*+]\\s+\\[([ xX])\\]"));
    for (const QString &n : e.notas)
        if (const auto m = sub.match(n); m.hasMatch()) {
            ++todas;
            hechas += m.captured(1) != QLatin1String(" ");
        }
    if (todas)
        f.subs = QStringLiteral("%1/%2").arg(hechas).arg(todas);
    return f;
}

static QString queda(int n) { return n == 0 ? QStringLiteral("acaba hoy") : n == 1 ? QStringLiteral("queda 1 día") : QStringLiteral("quedan %1 días").arg(n); }
VistaAgenda::Renglon VistaAgenda::filaPeriodo(const Elemento &e) const
{
    Renglon p = filaDe(e, false);
    const int todo = entre(e.dia, e.fin), n = entre(m_hoy, e.fin);
    p.tipo = QStringLiteral("periodo");
    p.detalle = n < 0 ? tr("acabó el %1").arg(numeroYMes(e.fin, m_hoy)) : e.dia > m_hoy ? tr("del %1 al %2").arg(numeroYMes(e.dia, m_hoy), numeroYMes(e.fin, m_hoy)) : queda(n);
    p.avance = todo > 0 ? qBound(0.0, double(todo - n) / todo, 1.0) : 1;
    return p;
}

bool VistaAgenda::pasa(const Elemento &e) const
{
    return (m_filtro == QLatin1String("tarea") ? e.clase != Evento : m_filtro != QLatin1String("evento") || e.clase == Evento) && (m_busca.isEmpty() || coincide(e, m_busca));
}

static bool enElDia(const Elemento &a, const Elemento &b)
{
    if (a.hora.isEmpty() != b.hora.isEmpty())
        return a.hora.isEmpty();
    return a.hora.isEmpty() ? (a.periodo() ? 0 : a.clase == Evento ? 2 : 1) < (b.periodo() ? 0 : b.clase == Evento ? 2 : 1) : a.hora < b.hora;
}

void VistaAgenda::rehacer()
{
    if (!m_es || !m_activa)
        return;
    QList<Renglon> r;
    const auto grupo = [&](const QString &titulo, const QString &detalle, const QString &dia, QList<Renglon> suyas, const QString &tipo = {}) {
        Renglon g;
        g.tipo = QStringLiteral("grupo");
        g.titulo = titulo;
        g.detalle = detalle;
        g.dia = dia;
        g.clase = tipo;
        // Lo que se suelta en el grupo va a donde él diga; en las atrasadas no se suelta nada.
        g.grupo = tipo == QLatin1String("dia") ? QStringLiteral("dia:") + dia : tipo == QLatin1String("atrasadas") ? QString() : tipo;
        for (Renglon &f : suyas)
            f.grupo = g.grupo;
        r += g;
        if (!suyas.isEmpty())
            suyas.last().ultimo = true;
        r += suyas;
    };

    QList<Elemento> vivas;
    for (const Elemento &e : std::as_const(m_doc.elementos))
        if (!e.hecha && pasa(e))
            vivas += e;
    const auto porDia = [](const Elemento &a, const Elemento &b) { return a.dia != b.dia ? a.dia < b.dia : a.hora < b.hora; };

    // Lo de cada día, de hoy en adelante o desde el elegido, si es de antes.
    // Buscando algo, todo lo que coincida, también lo pasado, y sin días vacíos.
    const bool busca = !m_busca.isEmpty();
    const QString desde = busca ? QStringLiteral("0000") : m_desde.isEmpty() ? m_hoy : qMin(m_desde, m_hoy);
    QList<Elemento> tarde;
    for (const Elemento &e : std::as_const(vivas))
        if ((e.clase == Tarea || e.clase == Difusion) && !e.dia.isEmpty() && e.dia < desde)
            tarde += e;
    std::stable_sort(tarde.begin(), tarde.end(), porDia);
    if (!tarde.isEmpty()) {
        QList<Renglon> f;
        for (const Elemento &e : std::as_const(tarde))
            f += filaDe(e, true);
        grupo(tr("Atrasadas"), QString::number(f.size()), m_hoy, f, QStringLiteral("atrasadas"));
    }

    // Un periodo que ya ha empezado se ve hoy, con lo que queda; y también en el día elegido, si entra en él.
    QMap<QString, QList<Elemento>> dias;
    dias.insert(m_hoy, {});
    dias.insert(agenda::mas(m_hoy, 1), {});
    if (!m_desde.isEmpty())
        dias.insert(m_desde, {});
    QMap<QString, Elemento> periodos; // por su clave: el que empieza antes
    for (const Elemento &e : std::as_const(vivas)) {
        if (e.periodo()) {
            const QString k = clavePeriodo(e);
            if (const auto it = periodos.find(k); it == periodos.end() || e.dia < it->dia)
                periodos.insert(k, e);
        } else if (e.clase == Evento) {
            QString d = qMax(e.dia, desde);
            const QString fin = e.fin.isEmpty() ? e.dia : e.fin;
            for (int n = 0; d <= fin && n < 60; ++n, d = agenda::mas(d, 1))
                dias[d] += e;
        } else if (e.clase != Espera && !e.dia.isEmpty() && e.dia >= desde) {
            dias[e.dia] += e;
        }
    }
    QList<Elemento> enMarcha;
    for (const Elemento &e : std::as_const(periodos)) {
        if (!m_desde.isEmpty() && m_desde != m_hoy && e.dia < m_desde && e.fin >= m_desde)
            dias[m_desde].prepend(e);
        if (e.fin < m_hoy) {
            if (e.dia >= desde)
                dias[e.dia].prepend(e);
            continue;
        }
        if (e.dia <= m_hoy)
            enMarcha += e;
        else
            dias[e.dia].prepend(e);
    }
    std::stable_sort(enMarcha.begin(), enMarcha.end(), [](const Elemento &a, const Elemento &b) { return a.fin < b.fin; });
    const QString hora = ahora().time().toString(QStringLiteral("HH:mm"));
    for (auto it = dias.begin(); it != dias.end(); ++it) {
        const QString &d = it.key();
        QList<Elemento> &l = it.value();
        // Lo que no tiene hora, delante.
        std::stable_sort(l.begin(), l.end(), enElDia);
        QList<Renglon> f;
        if (d == m_hoy)
            for (const Elemento &e : std::as_const(enMarcha)) {
                f += filaPeriodo(e);
            }
        bool raya = d != m_hoy;
        for (const Elemento &e : std::as_const(l)) {
            if (!raya && !e.hora.isEmpty() && e.hora > hora) {
                Renglon a;
                a.tipo = QStringLiteral("ahora");
                a.titulo = hora;
                f += a;
                raya = true;
            }
            f += filaDe(e, false);
        }
        if (busca && f.isEmpty())
            continue;
        if (l.isEmpty()) {
            Renglon n;
            n.tipo = QStringLiteral("nada");
            n.titulo = tr("Nada previsto.");
            f += n;
        }
        const int n = entre(m_hoy, d), s = semanaDe(d);
        const QString largo = QString::fromUtf8(DiaLargo[s]), cuando = numeroYMes(d, m_hoy) + (m_doc.festivos.contains(d) ? tr(" · festivo") : QString());
        grupo(n == 0 ? tr("Hoy") : n == 1 ? tr("Mañana") : n == -1 ? tr("Ayer") : largo, n > -2 && n < 2 ? largo.toLower() + u' ' + cuando : cuando, d, f, QStringLiteral("dia"));
    }

    const auto suelto = [&](const QString &titulo, const QString &tipo, auto cuales, bool conFecha) {
        QList<Elemento> l;
        for (const Elemento &e : std::as_const(vivas))
            if (cuales(e))
                l += e;
        if (conFecha)
            std::stable_sort(l.begin(), l.end(), [&](const Elemento &a, const Elemento &b) { return (a.dia.isEmpty() ? QStringLiteral("9") : a.dia) < (b.dia.isEmpty() ? QStringLiteral("9") : b.dia); });
        if (l.isEmpty())
            return;
        QList<Renglon> f;
        for (const Elemento &e : std::as_const(l))
            f += filaDe(e, true);
        grupo(titulo, QString::number(f.size()), {}, f, tipo);
    };
    suelto(tr("Sin fecha"), QStringLiteral("tarea"), [](const Elemento &e) { return e.clase == Tarea && e.dia.isEmpty() && e.categoria.isEmpty(); }, false);
    for (const QString &c : std::as_const(m_doc.categorias))
        suelto(c, QStringLiteral("cat:") + c, [&](const Elemento &e) { return e.clase == Tarea && e.dia.isEmpty() && e.categoria == c; }, false);
    suelto(tr("En espera"), QStringLiteral("espera"), [](const Elemento &e) { return e.clase == Espera; }, true);
    suelto(tr("Difusión"), QStringLiteral("difusion"), [](const Elemento &e) { return e.clase == Difusion && e.dia.isEmpty(); }, false);
    poner(r);
    emit cambio();
}

QVariantList VistaAgenda::raras() const
{
    QVariantList r;
    for (const Elemento &e : m_doc.elementos)
        if (const QString m = dudosa(e); !m.isEmpty())
            r += QVariantMap{{QStringLiteral("ln"), e.ln}, {QStringLiteral("texto"), e.texto.left(90)}, {QStringLiteral("motivo"), m}};
    return r;
}

// ---------- Las otras vistas ----------

static QString plano(const Elemento &e)
{
    static const RE marcas(QStringLiteral("=="));
    const QString t = VistaAgenda::sinCuenta(e.texto).remove(marcas).simplified();
    return !t.isEmpty() ? t : e.proyectos.isEmpty() ? QStringLiteral("Sin asunto") : corto(e.proyectos[0]);
}
QVariantMap VistaAgenda::mapa(const Elemento &e, bool conFecha) const
{
    const Renglon f = e.periodo() ? filaPeriodo(e) : filaDe(e, conFecha);
    return {{QStringLiteral("tipo"), f.tipo}, {QStringLiteral("ln"), f.ln}, {QStringLiteral("dia"), f.dia}, {QStringLiteral("clase"), f.clase}, {QStringLiteral("hora"), f.hora}, {QStringLiteral("horaFin"), f.horaFin},
            {QStringLiteral("texto"), f.texto}, {QStringLiteral("proyecto"), f.proyecto}, {QStringLiteral("personas"), f.personas}, {QStringLiteral("fecha"), f.fecha}, {QStringLiteral("tarde"), f.tarde},
            {QStringLiteral("subtareas"), f.subs}, {QStringLiteral("detalle"), f.detalle}, {QStringLiteral("avance"), f.avance}, {QStringLiteral("plano"), plano(e)}};
}
QList<Elemento> VistaAgenda::cosasDe(const QString &dia) const
{
    QList<Elemento> r;
    for (const Elemento &e : m_doc.elementos)
        if (!e.hecha && !e.periodo() && e.clase != Espera && !e.dia.isEmpty() && (e.dia == dia || (e.clase == Evento && e.dia < dia && e.fin >= dia)) && pasa(e))
            r += e;
    std::stable_sort(r.begin(), r.end(), enElDia);
    return r;
}
QList<Elemento> VistaAgenda::periodosDe(const QString &desde, const QString &hasta) const
{
    QMap<QString, Elemento> r;
    for (const Elemento &e : m_doc.elementos)
        if (!e.hecha && e.periodo() && e.dia <= hasta && e.fin >= desde && pasa(e))
            if (const QString k = clavePeriodo(e); !r.contains(k) || e.dia < r[k].dia)
                r.insert(k, e);
    return r.values();
}
QVariantList VistaAgenda::periodos(const QString &desde, int dias) const
{
    QVariantList r;
    for (const Elemento &e : periodosDe(desde, agenda::mas(desde, dias - 1)))
        r += mapa(e, false);
    return r;
}
QVariantList VistaAgenda::delDia(const QString &dia, bool conPeriodos) const
{
    QVariantList r = conPeriodos ? periodos(dia, 1) : QVariantList();
    for (const Elemento &e : cosasDe(dia))
        r += mapa(e, false);
    return r;
}

QVariantList VistaAgenda::semana(const QString &lunes) const
{
    QVariantList r;
    QString d = lunes;
    for (int i = 0; i < 7; ++i, d = agenda::mas(d, 1)) {
        QVariantList filas;
        if (d == m_hoy) { // y las atrasadas de otras semanas
            QList<Elemento> tarde;
            for (const Elemento &e : m_doc.elementos)
                if (!e.hecha && (e.clase == Tarea || e.clase == Difusion) && !e.dia.isEmpty() && e.dia < lunes && pasa(e))
                    tarde += e;
            std::stable_sort(tarde.begin(), tarde.end(), [](const Elemento &a, const Elemento &b) { return a.dia < b.dia; });
            for (const Elemento &e : std::as_const(tarde))
                filas += mapa(e, true);
        }
        filas += delDia(d, false);
        r += QVariantMap{{QStringLiteral("titulo"), QString::fromUtf8(DiaLargo[i])}, {QStringLiteral("detalle"), numeroYMes(d, m_hoy)}, {QStringLiteral("dia"), d}, {QStringLiteral("destino"), QStringLiteral("dia:") + d},
                         {QStringLiteral("clase"), QStringLiteral("dia")}, {QStringLiteral("hoy"), d == m_hoy}, {QStringLiteral("finde"), i > 4}, {QStringLiteral("festivo"), m_doc.festivos.contains(d)},
                         {QStringLiteral("filas"), filas}};
    }
    return r;
}

QVariantList VistaAgenda::tablero() const
{
    QVariantList r;
    const auto columna = [&](const QString &titulo, const QString &destino, const QString &clase, auto cuales) {
        QList<Elemento> l;
        for (const Elemento &e : m_doc.elementos)
            if (!e.hecha && !e.periodo() && cuales(e) && pasa(e))
                l += e;
        std::stable_sort(l.begin(), l.end(), [](const Elemento &a, const Elemento &b) {
            if (a.dia.isEmpty() || b.dia.isEmpty())
                return !a.dia.isEmpty() && b.dia.isEmpty();
            return a.dia != b.dia ? a.dia < b.dia : enElDia(a, b);
        });
        QVariantList filas;
        for (const Elemento &e : std::as_const(l))
            filas += mapa(e, destino != QLatin1String("hoy") || e.dia != m_hoy);
        r += QVariantMap{{QStringLiteral("titulo"), titulo}, {QStringLiteral("detalle"), l.isEmpty() ? QString() : QString::number(l.size())}, {QStringLiteral("destino"), destino}, {QStringLiteral("dia"), destino == QLatin1String("hoy") ? m_hoy : QString()},
                         {QStringLiteral("clase"), clase}, {QStringLiteral("hoy"), destino == QLatin1String("hoy")}, {QStringLiteral("finde"), false}, {QStringLiteral("festivo"), false}, {QStringLiteral("filas"), filas}};
    };
    const auto propia = [](const Elemento &e) { return e.clase == Tarea && !e.categoria.isEmpty(); };
    columna(tr("Hoy"), QStringLiteral("hoy"), QStringLiteral("dia"), [&](const Elemento &e) {
        if (e.dia.isEmpty() || propia(e) || e.clase == Espera)
            return false;
        return e.clase == Evento ? e.dia <= m_hoy && (e.fin.isEmpty() ? e.dia : e.fin) >= m_hoy : e.clase == Tarea && e.dia <= m_hoy;
    });
    if (m_filtro != QLatin1String("evento"))
        columna(tr("Tareas"), QStringLiteral("tarea"), QStringLiteral("tarea"), [&](const Elemento &e) { return e.clase == Tarea && !propia(e) && (e.dia.isEmpty() || e.dia > m_hoy); });
    if (m_filtro != QLatin1String("tarea"))
        columna(tr("Eventos"), QStringLiteral("evento"), QStringLiteral("evento"), [&](const Elemento &e) { return e.clase == Evento && e.dia > m_hoy; });
    if (m_filtro != QLatin1String("evento")) {
        for (const QString &c : m_doc.categorias)
            columna(c, QStringLiteral("cat:") + c, QStringLiteral("cat:") + c, [&](const Elemento &e) { return e.clase == Tarea && e.categoria == c; });
        columna(tr("En espera"), QStringLiteral("espera"), QStringLiteral("espera"), [](const Elemento &e) { return e.clase == Espera; });
        columna(tr("Difusión"), QStringLiteral("difusion"), QStringLiteral("difusion"), [](const Elemento &e) { return e.clase == Difusion; });
    }
    return r;
}

QVariantList VistaAgenda::mes(const QString &primero) const
{
    QVariantList r = dias(agenda::lunes(primero), 42);
    for (QVariant &v : r) {
        QVariantMap d = v.toMap();
        const QString dia = d.value(QStringLiteral("dia")).toString();
        d.insert(QStringLiteral("filas"), delDia(dia, false));
        d.insert(QStringLiteral("periodos"), periodosDe(dia, dia).size());
        v = d;
    }
    return r;
}

// El primer mes del curso en el que cae el día.
static QString principioDeCurso(const Documento &d, const QString &dia)
{
    const int m = d.cursoDesde.mid(5, 2).toInt(), a = dia.left(4).toInt() - (dia.mid(5, 2).toInt() < m);
    return QStringLiteral("%1-%2-01").arg(a, 4, 10, QLatin1Char('0')).arg(m, 2, 10, QLatin1Char('0'));
}
QVariantList VistaAgenda::ano(const QString &dia) const
{
    QHash<QString, int> hay;
    for (const Elemento &e : m_doc.elementos)
        if (!e.hecha && !e.periodo() && e.clase != Espera && !e.dia.isEmpty() && pasa(e))
            ++hay[e.dia];
    QVariantList r;
    QDate p = QDate::fromString(principioDeCurso(m_doc, dia), Qt::ISODate);
    for (int i = 0; i < 12; ++i, p = p.addMonths(1)) {
        const QString primero = p.toString(Qt::ISODate);
        QString suyos; // una letra por día: su nivel (0-4), más 8 si es fin de semana, 16 si es festivo y 32 si es hoy
        for (int n = 0; n < p.daysInMonth(); ++n) {
            const QString d = agenda::mas(primero, n);
            const int c = hay.value(d), nivel = c < 2 ? c : c < 4 ? 2 : c < 6 ? 3 : 4;
            suyos += QChar(64 + nivel + (semanaDe(d) > 4 ? 8 : 0) + (m_doc.festivos.contains(d) ? 16 : 0) + (d == m_hoy ? 32 : 0));
        }
        r += QVariantMap{{QStringLiteral("dia"), primero}, {QStringLiteral("nombre"), QString(QString::fromLatin1(MesLargo[p.month() - 1]) + (i == 0 || p.month() == 1 ? u' ' + QString::number(p.year()) : QString()))},
                         {QStringLiteral("hueco"), semanaDe(primero)}, {QStringLiteral("dias"), suyos}};
    }
    return r;
}
QString VistaAgenda::tituloDe(const QString &vista, const QString &dia) const
{
    if (vista == QLatin1String("semana")) {
        const QString l = agenda::lunes(dia), d = agenda::mas(l, 6);
        const QString n = QString::number(l.mid(8).toInt());
        return (l.mid(5, 2) == d.mid(5, 2) ? n : n + u' ' + QLatin1String(MesCorto[l.mid(5, 2).toInt() - 1])) + QStringLiteral(" – ") + numeroYMes(d, m_hoy);
    }
    if (vista == QLatin1String("ano")) {
        const QString p = principioDeCurso(m_doc, dia);
        return p.mid(5, 2) == QLatin1String("01") ? p.left(4) : tr("Curso %1-%2").arg(p.left(4)).arg((p.left(4).toInt() + 1) % 100, 2, 10, QLatin1Char('0'));
    }
    return vista == QLatin1String("tablero") ? tr("Tablero") : nombreMes(dia);
}
QString VistaAgenda::mover(const QString &vista, const QString &dia, int pasos) const
{
    const QDate d = QDate::fromString(dia, Qt::ISODate);
    return vista == QLatin1String("semana") ? agenda::mas(dia, 7 * pasos) : (vista == QLatin1String("ano") ? d.addYears(pasos) : d.addMonths(pasos)).toString(Qt::ISODate);
}

QString VistaAgenda::sinCuenta(const QString &texto)
{
    static const RE cuenta(QStringLiteral("(^|\\s)#countdown(?=\\s|$)"), RE::CaseInsensitiveOption);
    return QString(texto).remove(cuenta).trimmed();
}
QVariantList VistaAgenda::cuentasDe(const Documento &d, const QString &hoy)
{
    struct Una { QString fin; QVariantMap m; };
    QList<Una> l;
    for (const Elemento &e : d.elementos) {
        if (e.hecha || e.dia.isEmpty() || !conCuenta(e))
            continue;
        const bool tramo = !e.fin.isEmpty() && e.fin > e.dia;
        const QString fin = tramo ? e.fin : e.dia;
        if (fin < hoy)
            continue;
        const int n = agenda::entre(hoy, fin), todo = agenda::entre(e.dia, fin);
        l.append({fin, {{QStringLiteral("ln"), e.ln}, {QStringLiteral("texto"), plano(e)}, {QStringLiteral("proyecto"), e.proyectos.isEmpty() ? QString() : corto(e.proyectos[0])}, {QStringLiteral("fin"), fin}, {QStringLiteral("queda"), n},
                        {QStringLiteral("cuando"), QString(QString::fromUtf8(DiaCorto[semanaDe(fin)]) + u' ' + numeroYMes(fin, hoy))}, {QStringLiteral("avance"), tramo ? qBound(0.0, double(todo - n) / todo, 1.0) : -1.0}}});
    }
    std::stable_sort(l.begin(), l.end(), [](const Una &a, const Una &b) { return a.fin < b.fin; });
    QVariantList r;
    for (const Una &u : std::as_const(l))
        r += u.m;
    return r;
}

// ---------- Fechas ----------

QVariantList VistaAgenda::dias(const QString &desde, int cuantos) const
{
    QHash<QString, QStringList> hay;
    const QString fin = agenda::mas(desde, cuantos);
    for (const Elemento &e : m_doc.elementos)
        if (!e.hecha && !e.periodo() && e.clase != Espera && e.dia >= desde && e.dia < fin && hay[e.dia].size() < 3)
            hay[e.dia] += clases()[e.clase];
    QVariantList r;
    QString d = desde;
    for (int i = 0; i < cuantos; ++i, d = agenda::mas(d, 1)) {
        const int s = semanaDe(d);
        r += QVariantMap{{QStringLiteral("dia"), d}, {QStringLiteral("numero"), d.mid(8).toInt()}, {QStringLiteral("letra"), s == 2 ? QStringLiteral("X") : QString(QLatin1Char(DiaLargo[s][0]))},
                         {QStringLiteral("mes"), d.mid(5, 2).toInt()}, {QStringLiteral("hoy"), d == m_hoy}, {QStringLiteral("finde"), s > 4},
                         {QStringLiteral("festivo"), m_doc.festivos.contains(d)}, {QStringLiteral("clases"), hay.value(d)}};
    }
    return r;
}
QString VistaAgenda::nombreMes(const QString &dia) const
{
    const QString m = QString::fromLatin1(MesLargo[qBound(1, dia.mid(5, 2).toInt(), 12) - 1]);
    return dia.left(4) == m_hoy.left(4) ? m : m + u' ' + dia.left(4);
}
QString VistaAgenda::nombreDia(const QString &dia) const
{
    if (dia.isEmpty())
        return {};
    const int n = entre(m_hoy, dia);
    if (n >= -1 && n <= 1)
        return n < 0 ? tr("Ayer") : n ? tr("Mañana") : tr("Hoy");
    return QString::fromUtf8(DiaCorto[semanaDe(dia)]) + u' ' + numeroYMes(dia, m_hoy);
}
int VistaAgenda::filaDeDia(const QString &dia) const
{
    for (int i = 0; i < m_filas.size(); ++i)
        if (m_filas[i].tipo == QLatin1String("grupo") && m_filas[i].clase == QLatin1String("dia") && m_filas[i].dia >= dia)
            return i;
    return -1;
}
static bool toca(const Elemento &e, const QString &a, const QString &b) { return !e.dia.isEmpty() && e.dia <= b && (e.fin.isEmpty() ? e.dia : e.fin) >= a; }
QList<const Elemento *> VistaAgenda::losHallados() const
{
    QList<const Elemento *> r;
    QHash<QString, qsizetype> periodos; // cada uno, una vez: por el que empieza antes
    for (const Elemento &e : m_doc.elementos) {
        if (e.hecha || !pasa(e))
            continue;
        if (e.periodo()) {
            const QString k = clavePeriodo(e);
            if (const auto it = periodos.constFind(k); it != periodos.cend()) {
                if (e.dia < r[*it]->dia)
                    r[*it] = &e;
                continue;
            }
            periodos.insert(k, r.size());
        }
        r += &e;
    }
    std::stable_sort(r.begin(), r.end(), [](const Elemento *a, const Elemento *b) { // sin fecha, al final
        return a->dia.isEmpty() || b->dia.isEmpty() ? !a->dia.isEmpty() && b->dia.isEmpty() : a->dia != b->dia ? a->dia < b->dia : enElDia(*a, *b);
    });
    return r;
}
QVariantList VistaAgenda::hallados() const
{
    QVariantList r;
    for (const Elemento *e : losHallados())
        r += e->ln;
    return r;
}
int VistaAgenda::halladosEn(const QString &vista, const QString &dia) const
{
    const QList<const Elemento *> l = losHallados();
    if (vista == QLatin1String("lista"))
        return int(l.size());
    QString a, b;
    if (vista == QLatin1String("semana")) {
        a = agenda::lunes(dia);
        b = agenda::mas(a, 6);
    } else if (vista == QLatin1String("mes")) {
        a = dia.left(8) + QStringLiteral("01");
        b = dia.left(8) + QStringLiteral("31");
    } else {
        a = principioDeCurso(m_doc, dia);
        b = agenda::mas(QDate::fromString(a, Qt::ISODate).addYears(1).toString(Qt::ISODate), -1);
    }
    return int(std::count_if(l.cbegin(), l.cend(), [&](const Elemento *e) {
        if (vista == QLatin1String("tablero"))
            return !e->periodo() && (e->clase != Evento || (e->fin.isEmpty() ? e->dia : e->fin) >= m_hoy);
        if (e->clase == Espera)
            return false;
        // Las atrasadas salen también hoy.
        return toca(*e, a, b) || (vista == QLatin1String("semana") && e->clase != Evento && !e->dia.isEmpty() && e->dia < a && m_hoy >= a && m_hoy <= b);
    }));
}
int VistaAgenda::halladosAntes() const
{
    const QList<const Elemento *> l = losHallados();
    return int(std::count_if(l.cbegin(), l.cend(), [&](const Elemento *e) { return !e->dia.isEmpty() && (e->fin.isEmpty() ? e->dia : e->fin) < m_hoy; }));
}
int VistaAgenda::otroHallado(int ln, const QString &dia, int paso) const
{
    const QList<const Elemento *> l = losHallados();
    if (l.isEmpty())
        return -1;
    const auto en = std::find_if(l.cbegin(), l.cend(), [&](const Elemento *e) { return e->ln == ln; });
    if (en != l.cend())
        return l[(en - l.cbegin() + paso + l.size()) % l.size()]->ln;
    // El primero desde ese día, o el último antes de él.
    const auto desde = std::find_if(l.cbegin(), l.cend(), [&](const Elemento *e) { return e->dia.isEmpty() || e->dia >= dia; });
    const qsizetype k = desde - l.cbegin() - (paso < 0);
    return l[(k + l.size()) % l.size()]->ln;
}
bool VistaAgenda::seVe(int ln) const
{
    return std::any_of(m_doc.elementos.cbegin(), m_doc.elementos.cend(), [ln](const Elemento &e) { return e.ln == ln && !e.hecha; });
}
int VistaAgenda::duena(int ln) const
{
    if (!m_texto)
        return -1;
    const auto sangria = [](const QString &s) { qsizetype n = 0; while (n < s.size() && s[n].isSpace()) ++n; return n == s.size() ? qsizetype(-1) : n; };
    QTextBlock b = m_texto->findBlockByNumber(ln);
    for (qsizetype tope = 1000; b.isValid() && tope > 0; b = b.previous()) {
        const qsizetype n = sangria(b.text());
        if (n < 0)
            return -1;
        if (n < tope) {
            if (seVe(b.blockNumber()))
                return b.blockNumber();
            tope = n;
        }
    }
    return -1;
}
int VistaAgenda::filaDe(int ln) const
{
    for (int i = 0; i < m_filas.size(); ++i)
        if (m_filas[i].ln == ln && ln >= 0)
            return i;
    return -1;
}

// ---------- Editar ----------

QStringList VistaAgenda::nombresDePersonas() const
{
    QStringList r;
    if (m_boveda)
        for (const datos::Persona &p : m_boveda->datos()->arroba())
            r += p.insertar;
    return r;
}
QStringList VistaAgenda::tipos() const
{
    QStringList r;
    for (const auto &t : m_doc.tipos)
        r += t.first;
    return r;
}

QVariantMap VistaAgenda::datosDe(int ln) const
{
    Elemento e;
    if (const Elemento *x = m_doc.enLinea(ln))
        e = *x;
    QVariantList subs;
    if (e.ln >= 0)
        for (const Subtarea &s : agenda::subtareas(m_leido, e))
            subs += QVariantMap{{QStringLiteral("ln"), s.ln}, {QStringLiteral("nivel"), s.nivel}, {QStringLiteral("hecha"), s.hecha}, {QStringLiteral("texto"), s.texto}};
    return {{QStringLiteral("ln"), e.ln}, {QStringLiteral("clase"), clases()[e.clase]}, {QStringLiteral("dia"), e.dia}, {QStringLiteral("fin"), e.fin}, {QStringLiteral("hora"), e.hora},
            {QStringLiteral("horaFin"), e.horaFin}, {QStringLiteral("proyectos"), e.proyectos}, {QStringLiteral("personas"), e.personas}, {QStringLiteral("texto"), sinCuenta(e.texto)},
            {QStringLiteral("categoria"), e.categoria}, {QStringLiteral("cuenta"), conCuenta(e)}, {QStringLiteral("dias"), QStringList()}, {QStringLiteral("subtareas"), subs}};
}

QVariantMap VistaAgenda::separar(const QString &escrito, bool acabado) const
{
    qsizetype corte = escrito.size();
    if (!acabado)
        corte = escrito.lastIndexOf(u' ') + 1;
    const QString antes = escrito.left(corte), resto = escrito.mid(corte);
    const Rapido r = leerRapido(antes, m_hoy, nombresDePersonas(), {}, -1);
    const bool algo = r.conFecha || r.conHora || !r.e.proyectos.isEmpty() || !r.e.personas.isEmpty();
    return {{QStringLiteral("cambio"), algo}, {QStringLiteral("texto"), !algo ? escrito : r.e.texto + (r.e.texto.isEmpty() || (resto.isEmpty() && acabado) ? QString() : QStringLiteral(" ")) + resto},
            {QStringLiteral("dia"), r.conFecha ? r.e.dia : QString()}, {QStringLiteral("fin"), r.e.fin}, {QStringLiteral("dias"), r.dias},
            {QStringLiteral("hora"), r.e.hora}, {QStringLiteral("horaFin"), r.e.horaFin}, {QStringLiteral("proyectos"), r.e.proyectos}, {QStringLiteral("personas"), r.e.personas},
            {QStringLiteral("evento"), r.conHora || !r.dias.isEmpty() || !r.e.fin.isEmpty()}};
}

QVariantList VistaAgenda::sugerir(const QString &antes) const
{
    QVariantList r;
    static const RE marca(QStringLiteral("(?:^|\\s)([#@])([^\\s#@]*)$"));
    const auto m = marca.match(antes);
    if (!m.hasMatch() || !m_boveda)
        return r;
    const auto anade = [&](const QString &titulo, const QString &detalle, const QString &tipo, const QString &texto) {
        r += QVariantMap{{QStringLiteral("titulo"), titulo}, {QStringLiteral("detalle"), detalle}, {QStringLiteral("tipo"), tipo}, {QStringLiteral("texto"), texto}};
    };
    const bool etiqueta = m.captured(1) == QLatin1String("#");
    const QString q = sinTildes(m.captured(2));
    if (etiqueta)
        for (const QString &t : tipos())
            if (q.isEmpty() || sinTildes(t).startsWith(q))
                anade(u'#' + t, tr("tipo"), QStringLiteral("tipo"), u'#' + t);
    QVariantList fechas;
    Contexto c;
    c.antes = QStringLiteral("x ") + m.captured(1) + m.captured(2);
    c.hoy = QDate::fromString(m_hoy, Qt::ISODate);
    for (const Sugerencia &s : m_boveda->sugerencias(c, {}, m_texto).lista)
        if (s.tipo == QLatin1String("etiqueta") || s.tipo == QLatin1String("persona") || s.tipo == QLatin1String("fecha")) {
            const QString t = s.texto.trimmed();
            const bool proyecto = t.startsWith(QLatin1String("#-")) || t.startsWith(QStringLiteral("#━"));
            if (s.tipo == QLatin1String("fecha"))
                fechas += QVariantMap{{QStringLiteral("titulo"), s.titulo}, {QStringLiteral("detalle"), s.detalle}, {QStringLiteral("tipo"), s.tipo}, {QStringLiteral("texto"), t}};
            else
                anade(proyecto ? corto(t) : s.titulo, s.detalle, proyecto ? QStringLiteral("proyecto") : s.tipo, t);
        }
    r += fechas; // las personas, antes
    return r;
}

// ---------- Cambios ----------

QString VistaAgenda::impedimento(int ln)
{
    if (!m_documento || !m_texto)
        return tr("La agenda no está abierta.");
    if (m_documento->soloLectura())
        return tr("Está abierta en solo lectura.");
    if (m_documento->conflicto())
        return tr("La nota tiene cambios de fuera: resuélvelos antes.");
    if (texto() != m_leido) { // ha cambiado hace un momento
        m_sucio = true;
        mirar();
        if (ln >= 0)
            return tr("La agenda acaba de cambiar. Prueba otra vez.");
    }
    if (ln >= 0 && !m_doc.enLinea(ln))
        return tr("Eso ya no está en la agenda.");
    return {};
}

static QVariantMap respuesta(bool ok, const QString &mensaje, int ln = -1)
{
    return {{QStringLiteral("ok"), ok}, {QStringLiteral("mensaje"), mensaje}, {QStringLiteral("ln"), ln}};
}

QVariantMap VistaAgenda::aplicar(const agenda::Resultado &r, const QString &mensaje)
{
    if (!r.vale)
        return respuesta(true, {}, r.ln);
    m_documento->cambiarTexto(r.texto);
    m_sucio = true;
    mirar();
    return respuesta(true, mensaje, r.ln);
}

QVariantMap VistaAgenda::guardar(const QVariantMap &d)
{
    const int ln = d.value(QStringLiteral("ln"), -1).toInt();
    if (const QString e = impedimento(ln); !e.isEmpty())
        return respuesta(false, e);
    const Elemento *antes = m_doc.enLinea(ln);
    Elemento x = antes ? *antes : Elemento();
    const Clase clase = Clase(qMax(qsizetype(0), clases().indexOf(d.value(QStringLiteral("clase")).toString())));
    x.dia = d.value(QStringLiteral("dia")).toString();
    x.fin = d.value(QStringLiteral("fin")).toString();
    x.hora = d.value(QStringLiteral("hora")).toString();
    x.horaFin = x.hora.isEmpty() ? QString() : d.value(QStringLiteral("horaFin")).toString();
    if (!x.hora.isEmpty())
        x.incierta = false;
    x.proyectos = d.value(QStringLiteral("proyectos")).toStringList();
    x.personas = d.value(QStringLiteral("personas")).toStringList();
    x.texto = d.value(QStringLiteral("texto")).toString().simplified();
    if (d.value(QStringLiteral("cuenta")).toBool())
        x.texto = (x.texto + QStringLiteral(" #countdown")).trimmed();
    if (clase != x.clase) {
        if (clase == Evento && !x.dia.isEmpty() && x.dia < m_hoy && antes && x.dia == antes->dia)
            x.dia = m_hoy; // una tarea atrasada pasa a hoy
        const QString fin = x.fin;
        ponerClase(x, clase, m_hoy);
        if (clase == Evento)
            x.fin = fin;
    }
    x.categoria = x.clase == Tarea ? d.value(QStringLiteral("categoria")).toString() : QString();
    if (x.clase == Evento && x.dia.isEmpty()) {
        if (antes && antes->clase == Evento)
            ponerClase(x, Tarea, m_hoy); // un evento al que se le quita la fecha
        else
            x.dia = m_hoy;
    }
    QStringList notas; // las subtareas de uno nuevo
    for (const QString &s : d.value(QStringLiteral("nuevas")).toStringList())
        if (const QString t = s.simplified(); !t.isEmpty())
            notas += QStringLiteral("    - [ ] ") + t;
    if (antes)
        return aplicar(cambiar(m_leido, *antes, x, m_hoy), tr("Cambiado"));

    const QStringList dias = d.value(QStringLiteral("dias")).toStringList();
    if (dias.size() < 2)
        return aplicar(insertar(m_leido, x, notas, m_hoy), letrero(x.clase) + QStringLiteral(" · ") + (x.dia.isEmpty() ? tr("sin fecha") : nombreDia(x.dia)));
    // Una serie: «Sesión 1/3», «Sesión 2/3»…
    agenda::Resultado r{true, m_leido, -1};
    const QString base = x.texto;
    for (qsizetype i = 0; i < dias.size(); ++i) {
        x.dia = dias[i];
        x.texto = (base + u' ' + QStringLiteral("%1/%2").arg(i + 1).arg(dias.size())).trimmed();
        r = insertar(r.texto, x, notas, m_hoy);
    }
    return aplicar(r, x.clase == Evento ? tr("%1 eventos añadidos").arg(dias.size()) : tr("%1 tareas añadidas").arg(dias.size()));
}

QVariantMap VistaAgenda::accion(int ln, const QString &que, const QString &valor, const QString &otro)
{
    if (const QString e = impedimento(ln); !e.isEmpty())
        return respuesta(false, e);
    const Elemento e = *m_doc.enLinea(ln);
    Valor v{valor, otro};
    if (que.startsWith(QLatin1String("sub")) && !otro.isEmpty())
        v.ln = otro.toInt();
    const agenda::Resultado r = agenda::accion(m_leido, e, que, v, m_hoy);
    if (que == QLatin1String("sinfecha") && e.clase == Evento)
        return respuesta(false, tr("Un evento necesita una fecha."));
    static const QHash<QString, QString> dichos{{QStringLiteral("eliminar"), tr("Borrado")}, {QStringLiteral("duplicar"), tr("Duplicado")}, {QStringLiteral("hoy"), tr("Para hoy")},
                                                {QStringLiteral("hecha"), tr("Hecha")}, {QStringLiteral("sinfecha"), tr("Sin fecha")}, {QStringLiteral("subdel"), tr("Subtarea quitada")}};
    return aplicar(r, que == QLatin1String("fecha") ? nombreDia(valor) : que == QLatin1String("tipo") ? tr("Ahora: %1").arg(valor.startsWith(QLatin1String("cat:")) ? valor.mid(4) : letrero(Clase(qMax(qsizetype(0), clases().indexOf(valor)))).toLower()) : dichos.value(que));
}

QVariantMap VistaAgenda::convertir(int ln)
{
    if (const QString e = impedimento(ln); !e.isEmpty())
        return respuesta(false, e);
    const Elemento antes = *m_doc.enLinea(ln);
    Elemento x = antes;
    ponerClase(x, antes.clase == Evento ? Tarea : Evento, m_hoy);
    x.categoria.clear();
    if (x.clase == Evento && x.dia < m_hoy)
        x.dia = m_hoy;
    return aplicar(cambiar(m_leido, antes, x, m_hoy), x.clase == Evento ? tr("Ahora es un evento") : tr("Ahora es una tarea"));
}

QVariantMap VistaAgenda::enVarias(const QVariantList &lineas, const QString &que, const QString &valor)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    QList<int> l;
    for (const QVariant &v : lineas)
        l += v.toInt();
    static const QHash<QString, QString> dichos{{QStringLiteral("hoy"), tr("para hoy")}, {QStringLiteral("manana"), tr("para mañana")}, {QStringLiteral("lunes"), tr("para el lunes")}, {QStringLiteral("semana"), tr("una semana más tarde")},
                                                {QStringLiteral("sinfecha"), tr("sin fecha")}, {QStringLiteral("eliminar"), tr("borradas")}, {QStringLiteral("tipo"), tr("en su sitio")}};
    const agenda::Resultado r = agenda::enVarias(m_leido, l, que, {valor}, m_hoy);
    QVariantMap m = aplicar(r, QString::number(l.size()) + QStringLiteral(" · ") + (que == QLatin1String("fecha") ? nombreDia(valor) : dichos.value(que)));
    m.insert(QStringLiteral("ln"), -1);
    return m;
}

QVariantMap VistaAgenda::atrasadasAHoy()
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    agenda::Resultado r{false, m_leido, -1};
    int n = 0;
    for (const Elemento &e : std::as_const(m_doc.elementos)) // solo cambia su línea: las demás no se mueven
        if (!e.hecha && (e.clase == Tarea || e.clase == Difusion) && !e.dia.isEmpty() && e.dia < m_hoy)
            if (const agenda::Resultado x = agenda::accion(r.texto, e, QStringLiteral("hoy"), {}, m_hoy); x.vale) {
                r = x;
                ++n;
            }
    return aplicar(r, n == 1 ? tr("1 tarea, para hoy") : tr("%1 tareas, para hoy").arg(n));
}

QVariantMap VistaAgenda::soltar(int ln, const QString &destino)
{
    if (const QString e = impedimento(ln); !e.isEmpty())
        return respuesta(false, e);
    const Elemento e = *m_doc.enLinea(ln);
    if (destino.startsWith(QLatin1String("dia:")) || destino == QLatin1String("hoy")) {
        const QString d = destino == QLatin1String("hoy") ? m_hoy : destino.mid(4);
        if (e.dia == d && !(destino == QLatin1String("hoy") && !e.categoria.isEmpty()))
            return respuesta(true, {}, ln);
        if (destino == QLatin1String("hoy") && !e.categoria.isEmpty()) { // de su columna a la de hoy
            Elemento x = e;
            x.categoria.clear();
            x.dia = m_hoy;
            return aplicar(cambiar(m_leido, e, x, m_hoy), nombreDia(d));
        }
        return accion(ln, QStringLiteral("fecha"), d);
    }
    if (destino == QLatin1String("evento"))
        return e.clase == Evento ? respuesta(true, {}, ln) : convertir(ln);
    if (destino == QLatin1String("tarea") && e.clase == Tarea && e.categoria.isEmpty())
        return !e.dia.isEmpty() && e.dia <= m_hoy ? accion(ln, QStringLiteral("sinfecha")) : respuesta(true, {}, ln);
    if (destino.isEmpty() || destino == (e.categoria.isEmpty() ? clases()[e.clase] : QStringLiteral("cat:") + e.categoria))
        return respuesta(true, {}, ln);
    return accion(ln, QStringLiteral("tipo"), destino);
}

QVariantMap VistaAgenda::ponerCuenta(int ln, bool si)
{
    if (const QString e = impedimento(ln); !e.isEmpty())
        return respuesta(false, e);
    const Elemento e = *m_doc.enLinea(ln);
    if (si && e.dia.isEmpty())
        return respuesta(false, tr("Para la cuenta atrás hace falta una fecha."));
    Elemento x = e;
    x.texto = sinCuenta(e.texto);
    if (si)
        x.texto = (x.texto + QStringLiteral(" #countdown")).trimmed();
    return aplicar(cambiar(m_leido, e, x, m_hoy), si ? tr("Con cuenta atrás") : tr("Sin cuenta atrás"));
}

int VistaAgenda::tareasDe(const QString &categoria) const
{
    return int(std::count_if(m_doc.elementos.cbegin(), m_doc.elementos.cend(), [&](const Elemento &e) { return e.clase == Tarea && e.categoria == categoria; }));
}
QVariantMap VistaAgenda::categoria(const QString &que, const QString &nombre, const QString &nuevo, int paso)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    const QString n = que == QLatin1String("crear") ? nombre.simplified() : nombre, otro = nuevo.simplified();
    if (que == QLatin1String("renombrar") && otro == nombre)
        return respuesta(true, {});
    if (que == QLatin1String("crear") || que == QLatin1String("renombrar"))
        if (const QString p = que == QLatin1String("crear") ? pegaDeCategoria(m_leido, n, {}, m_hoy) : pegaDeCategoria(m_leido, otro, nombre, m_hoy); !p.isEmpty())
            return respuesta(false, p);
    QString error;
    const agenda::Resultado r = agenda::categoria(m_leido, que, n, otro, paso, m_hoy, &error);
    if (!error.isEmpty())
        return respuesta(false, error);
    return aplicar(r, que == QLatin1String("crear") ? tr("Categoría «%1» creada").arg(n) : que == QLatin1String("borrar") ? tr("Categoría «%1» borrada").arg(n) : que == QLatin1String("renombrar") ? tr("Ahora se llama «%1»").arg(otro) : QString());
}

void VistaAgenda::deshacer()
{
    if (!m_documento)
        return;
    m_documento->deshacer(false);
    m_sucio = true;
    mirar();
}

QList<Fila> VistaAgenda::hallar(const QString &texto, const QString &consulta, const QString &hoy, int nota)
{
    const Documento d = leer(texto, hoy);
    QList<Elemento> pronto, sueltas, pasado;
    QSet<QString> periodos;
    for (const Elemento &e : d.elementos) {
        if (!coincide(e, consulta))
            continue;
        if (e.periodo()) {
            const QString k = clavePeriodo(e);
            if (periodos.contains(k))
                continue;
            periodos += k;
        }
        const QString fin = e.fin.isEmpty() ? e.dia : e.fin;
        (e.hecha || (e.clase == Evento && fin < hoy) ? pasado : e.dia.isEmpty() ? sueltas : pronto) += e;
    }
    const auto porDia = [](const Elemento &a, const Elemento &b) { return a.dia != b.dia ? a.dia < b.dia : a.hora < b.hora; };
    std::stable_sort(pronto.begin(), pronto.end(), porDia);
    std::stable_sort(pasado.begin(), pasado.end(), [&](const Elemento &a, const Elemento &b) { return porDia(b, a); });
    QList<Fila> r;
    static const RE marcas(QStringLiteral("==|#countdown"));
    const auto anade = [&](const QString &titulo, const QList<Elemento> &l, qsizetype tope) {
        if (l.isEmpty())
            return;
        r.append({titulo, {}, QStringLiteral("seccion")});
        for (const Elemento &e : l.mid(0, tope)) {
            QStringList p;
            if (!e.dia.isEmpty())
                p += QString::fromUtf8(DiaCorto[semanaDe(e.dia)]) + u' ' + numeroYMes(e.dia, hoy) + (e.hora.isEmpty() ? QString() : u' ' + e.hora);
            else
                p += letrero(e.clase);
            for (const QString &x : e.proyectos)
                p += corto(x);
            if (!e.personas.isEmpty())
                p += e.personas.join(QStringLiteral(", "));
            const QString t = QString(e.texto).remove(marcas).simplified();
            r.append({t.isEmpty() ? tr("Sin asunto") : t, p.join(QStringLiteral(" · ")), QStringLiteral("agenda"), nota, e.ln, 0});
        }
        if (l.size() > tope)
            r.append({tr("y %1 más").arg(l.size() - tope), {}, QStringLiteral("aviso")});
    };
    anade(tr("Agenda"), pronto + sueltas, 40);
    anade(tr("Agenda, ya pasado"), pasado, 20);
    return r;
}

DiasDelMes::DiasDelMes(QQuickItem *padre) : QQuickPaintedItem(padre)
{
    setAntialiasing(true);
    connect(this, &DiasDelMes::cambio, this, [this] { update(); });
}
void DiasDelMes::paint(QPainter *p)
{
    const Tema *t = Tema::actual();
    const double c = width() / 7;
    static const double fuerza[] = {0, 0.22, 0.42, 0.62, 0.85};
    p->setRenderHint(QPainter::Antialiasing);
    QFont f = p->font();
    f.setPixelSize(12);
    for (qsizetype i = 0; i < m_dias.size(); ++i) {
        const int v = m_dias[i].unicode() - 64, nivel = v & 7, sitio = int(i) + m_hueco;
        const bool hoy = v & 32;
        const QRectF r(sitio % 7 * c + 1, sitio / 7 * c + 1, c - 2, c - 2);
        QColor fondo = t->acento();
        fondo.setAlphaF(float(fuerza[qMin(nivel, 4)]));
        p->setBrush(nivel ? QBrush(fondo) : QBrush(Qt::NoBrush));
        p->setPen(hoy ? QPen(t->acento(), 2) : QPen(Qt::NoPen));
        if (nivel || hoy)
            p->drawRoundedRect(hoy ? r.adjusted(1, 1, -1, -1) : r, 6, 6);
        f.setBold(hoy);
        p->setFont(f);
        p->setPen(v & 16 ? t->negativo() : v & 8 && !nivel ? t->tenue() : t->texto());
        p->drawText(r, Qt::AlignCenter, QString::number(i + 1));
    }
}
