#include "vistatarjetas.h"

#include "progreso.h"
#include "texto.h"

#include <QDateTime>
#include <QQuickTextDocument>
#include <QRandomGenerator>
#include <QSet>
#include <QTextBlock>

#include <algorithm>

static qint64 ahora() { return QDateTime::currentMSecsSinceEpoch(); }
static QVariantMap respuesta(bool ok, const QString &mensaje, const QString &clave = {}) { return {{QStringLiteral("ok"), ok}, {QStringLiteral("mensaje"), mensaje}, {QStringLiteral("clave"), clave}}; }
template<typename T> static void barajar(QList<T> &l) { std::shuffle(l.begin(), l.end(), *QRandomGenerator::global()); }

VistaTarjetas::VistaTarjetas(QObject *padre) : QObject(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(250);
    connect(&m_espera, &QTimer::timeout, this, &VistaTarjetas::mirar);
    if (auto *p = Progreso::actual())
        connect(p, &Progreso::cambio, this, &VistaTarjetas::cambioEstados);
}

void VistaTarjetas::ponerDocumento(Editor *d)
{
    if (d == m_documento)
        return;
    m_documento = d;
    m_sucio = true;
    emit cambioEditor();
    mirar();
}
void VistaTarjetas::ponerEditor(QObject *e)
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
                QMetaObject::invokeMethod(this, &VistaTarjetas::mirar, Qt::QueuedConnection);
            else
                m_espera.start();
        });
    m_sucio = true;
    emit cambioEditor();
    mirar();
}
void VistaTarjetas::ponerActiva(bool si)
{
    if (si == m_activa)
        return;
    m_activa = si;
    emit cambioActiva();
    mirar();
}

void VistaTarjetas::mirar()
{
    if (!m_sucio)
        return;
    m_espera.stop();
    const bool puede = m_texto && m_documento && mazo::puedeSerlo(m_documento->nombre(), m_texto->firstBlock().text());
    if (puede && m_es && !m_activa)
        return; // cuando se vea
    const QString t = puede ? m_documento->texto() : QString();
    mazo::Mazo m = puede ? mazo::leer(t) : mazo::Mazo();
    m_sucio = false;
    if (m.es) {
        m_mazo = std::move(m);
        m_leido = t;
    } else {
        m_mazo = {};
        m_leido.clear();
    }
    const bool es = m_mazo.es;
    ++m_version;
    if (es != m_es) {
        m_es = es;
        emit cambioEs();
    }
    rellenar();
    emit cambio();
}

int VistaTarjetas::cuantas() const { return int(std::count_if(m_mazo.cartas.cbegin(), m_mazo.cartas.cend(), [](const mazo::Carta &c) { return !c.pregunta.isEmpty(); })); }
QString VistaTarjetas::nombre() const
{
    auto *p = Progreso::actual();
    if (!m_documento || !p)
        return {};
    return p->mazoDe(m_documento->externa() ? p->nombreDe(m_documento->ruta(), m_documento->nombre()) : m_documento->ruta());
}
QJsonObject VistaTarjetas::estado(const mazo::Carta &c) const
{
    auto *p = Progreso::actual();
    return p ? p->estado(nombre(), c.id) : QJsonObject();
}
const mazo::Carta *VistaTarjetas::de(const QString &clave) const
{
    const int i = m_mazo.de(clave);
    return i < 0 ? nullptr : &m_mazo.cartas[i];
}

// ---------- Estudiar ----------

QVariant VistaTarjetas::ajuste(const QString &clave, const QVariant &defecto) const { return Progreso::actual() ? Progreso::actual()->ajuste(clave, defecto) : defecto; }
void VistaTarjetas::ponerAjuste(const QString &clave, const QVariant &valor)
{
    if (auto *p = Progreso::actual())
        p->ponerAjuste(clave, valor);
    emit cambioEstados();
}

QVariantMap VistaTarjetas::resumen()
{
    auto *p = Progreso::actual();
    const qint64 t = ahora();
    int n[4] = {};
    for (const mazo::Carta &c : std::as_const(m_mazo.cartas))
        if (!c.pregunta.isEmpty())
            ++n[mazo::situacion(estado(c), t)];
    const int hoy = p ? p->nuevasHoy(nombre()) : 0;
    QVariantMap test = p ? p->test(nombre()).toVariantMap() : QVariantMap();
    if (!test.isEmpty()) {
        test.insert(QStringLiteral("dia"), QDateTime::fromMSecsSinceEpoch(qint64(test.value(QStringLiteral("fecha")).toDouble())).toString(QStringLiteral("d/M/yyyy")));
        QStringList quedan;
        const QStringList f = test.value(QStringLiteral("falladas")).toStringList();
        for (const mazo::Carta &c : std::as_const(m_mazo.cartas))
            if (f.contains(c.id))
                quedan += c.id;
        test.insert(QStringLiteral("quedan"), quedan.size());
    }
    return {{QStringLiteral("total"), cuantas()}, {QStringLiteral("nuevas"), n[mazo::Nueva]}, {QStringLiteral("aprendiendo"), n[mazo::Aprendiendo]}, {QStringLiteral("repasar"), n[mazo::Repasar]}, {QStringLiteral("aprendidas"), n[mazo::Aprendida]},
            {QStringLiteral("hoy"), hoy}, {QStringLiteral("cola"), cola(false).size()}, {QStringLiteral("traido"), p && p->traido()}, {QStringLiteral("test"), test}};
}

QStringList VistaTarjetas::cola(bool adelantar)
{
    auto *p = Progreso::actual();
    const qint64 t = ahora();
    const bool azar = ajuste(QStringLiteral("aleatorio"), true).toBool();
    QStringList de[4];
    for (const mazo::Carta &c : std::as_const(m_mazo.cartas))
        if (!c.pregunta.isEmpty())
            de[mazo::situacion(estado(c), t)] += c.clave;
    if (azar) {
        barajar(de[mazo::Nueva]);
        barajar(de[mazo::Repasar]);
    }
    // Primero lo que se está aprendiendo, luego lo que toca hoy y al final lo nuevo.
    const int quedan = qMax(0, ajuste(QStringLiteral("nuevasDia"), 20).toInt() - (p ? p->nuevasHoy(nombre()) : 0));
    QStringList r = de[mazo::Aprendiendo] + de[mazo::Repasar] + de[mazo::Nueva].mid(0, quedan);
    if (adelantar && r.isEmpty()) {
        r = de[mazo::Aprendida];
        if (azar)
            barajar(r);
        else
            std::stable_sort(r.begin(), r.end(), [&](const QString &a, const QString &b) { return estado(*this->de(a)).value(QLatin1String("d")).toDouble() < estado(*this->de(b)).value(QLatin1String("d")).toDouble(); });
        r = r.mid(0, 20);
    }
    return r;
}

QVariantMap VistaTarjetas::carta(const QString &clave) const
{
    const mazo::Carta *c = de(clave);
    if (!c)
        return {};
    return {{QStringLiteral("clave"), c->clave}, {QStringLiteral("pregunta"), c->pregunta}, {QStringLiteral("opciones"), c->opciones}, {QStringLiteral("indice"), c->indice},
            {QStringLiteral("correcta"), c->indice >= 0 ? c->opciones[c->indice] : c->correcta}, {QStringLiteral("explicacion"), c->explicacion}, {QStringLiteral("pista"), c->pista},
            {QStringLiteral("claves"), c->claves}, {QStringLiteral("tambien"), c->tambien.join(QStringLiteral(" · "))}, {QStringLiteral("numero"), c->fila + 1}};
}
QString VistaTarjetas::intervalo(const QString &clave, int nota) const
{
    const mazo::Carta *c = de(clave);
    return c ? mazo::intervalo(estado(*c), nota, ahora()) : QString();
}
QVariantMap VistaTarjetas::calificar(const QString &clave, int nota)
{
    const mazo::Carta *c = de(clave);
    auto *p = Progreso::actual();
    if (!c || !p)
        return {};
    const QJsonObject antes = estado(*c);
    p->poner(nombre(), c->id, mazo::calificar(antes, nota, ahora()));
    if (antes.isEmpty())
        p->sumarNueva(nombre(), 1);
    emit cambioEstados();
    return {{QStringLiteral("clave"), clave}, {QStringLiteral("id"), c->id}, {QStringLiteral("estado"), antes.toVariantMap()}, {QStringLiteral("nota"), nota}};
}
void VistaTarjetas::descalificar(const QVariantMap &antes)
{
    auto *p = Progreso::actual();
    if (!p || antes.isEmpty())
        return;
    QJsonObject e = QJsonObject::fromVariantMap(antes.value(QStringLiteral("estado")).toMap());
    if (e.isEmpty())
        p->sumarNueva(nombre(), -1);
    p->poner(nombre(), antes.value(QStringLiteral("id")).toString(), e);
    emit cambioEstados();
}
bool VistaTarjetas::acierta(const QString &clave, const QString &escrita) const
{
    const mazo::Carta *c = de(clave);
    return c && mazo::acierta(*c, escrita);
}

QVariantList VistaTarjetas::preguntas(int cuantas, bool azar, bool azarOpciones, bool soloFalladas)
{
    QList<const mazo::Carta *> l;
    const QStringList falladas = soloFalladas && Progreso::actual() ? Progreso::actual()->test(nombre()).value(QLatin1String("falladas")).toVariant().toStringList() : QStringList();
    for (const mazo::Carta &c : std::as_const(m_mazo.cartas))
        if (!c.pregunta.isEmpty() && (!soloFalladas || falladas.contains(c.id)))
            l += &c;
    if (azar)
        barajar(l);
    if (cuantas > 0)
        l = l.mid(0, cuantas);
    QVariantList r;
    for (const mazo::Carta *c : std::as_const(l)) {
        QVariantList orden;
        for (int i = 0; i < c->opciones.size(); ++i)
            orden += i;
        if (azarOpciones)
            barajar(orden);
        r += QVariantMap{{QStringLiteral("clave"), c->clave}, {QStringLiteral("orden"), orden}};
    }
    return r;
}
void VistaTarjetas::apuntarTest(int aciertos, int total, const QStringList &falladas)
{
    QStringList ids;
    for (const QString &k : falladas)
        ids += k.section(QLatin1Char('.'), 0, 0);
    if (auto *p = Progreso::actual())
        p->ponerTest(nombre(), QJsonObject{{QStringLiteral("fecha"), ahora()}, {QStringLiteral("aciertos"), aciertos}, {QStringLiteral("total"), total}, {QStringLiteral("falladas"), QJsonValue::fromVariant(ids)}});
    emit cambioEstados();
}
void VistaTarjetas::reiniciar()
{
    if (auto *p = Progreso::actual())
        p->reiniciar(nombre());
    rellenar();
    emit cambioEstados();
}

// ---------- Editar ----------

void VistaTarjetas::filtrar(const QString &texto)
{
    m_filtro = texto;
    rellenar();
}
void VistaTarjetas::rellenar()
{
    QList<Fila> filas;
    QList<std::pair<int, int>> orden;
    const QString q = sinTildes(m_filtro).simplified();
    for (int i = 0; i < m_mazo.cartas.size(); ++i) {
        const mazo::Carta &c = m_mazo.cartas[i];
        int n = 0;
        if (!q.isEmpty()) {
            n = parecido(q, sinTildes(c.pregunta));
            n = n >= 0 ? n + 1000 : parecido(q, sinTildes(c.correcta + u' ' + c.opciones.join(QLatin1Char(' '))));
            if (n < 0)
                continue;
        }
        orden.append({-n, i});
    }
    std::stable_sort(orden.begin(), orden.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    const qint64 t = ahora();
    for (const auto &[n, i] : std::as_const(orden)) {
        const mazo::Carta &c = m_mazo.cartas[i];
        const QJsonObject e = estado(c);
        const mazo::Situacion s = mazo::situacion(e, t);
        const int dias = e.value(QLatin1String("i")).toInt();
        filas.append({c.pregunta.isEmpty() ? tr("(sin pregunta)") : c.pregunta.simplified(), s == mazo::Nueva ? tr("nueva") : s == mazo::Aprendiendo ? tr("aprendiendo") : s == mazo::Repasar ? tr("toca hoy") : dias == 1 ? tr("cada día") : tr("cada %1 días").arg(dias), QStringLiteral("carta"), -1, i});
    }
    m_fichas.poner(std::move(filas));
}
QString VistaTarjetas::claveEn(int linea) const { return m_mazo.cartas.value(linea).clave; }
int VistaTarjetas::filaDe(const QString &clave) const
{
    const int n = m_mazo.de(clave);
    for (int i = 0; n >= 0 && i < m_fichas.filas().size(); ++i)
        if (m_fichas.filas()[i].linea == n)
            return i;
    return -1;
}

QVariantList VistaTarjetas::campos(const QString &clave) const
{
    QVariantList r;
    const mazo::Carta *c = de(clave);
    if (!c)
        return r;
    const auto uno = [&](int columna, const QString &nombre, const QString &clase, const QString &valor) {
        r += QVariantMap{{QStringLiteral("columna"), columna}, {QStringLiteral("nombre"), nombre}, {QStringLiteral("clase"), clase}, {QStringLiteral("valor"), valor}};
    };
    QSet<int> puestas;
    for (int k = 0; k < mazo::Cuantas; ++k) {
        const int j = m_mazo.col[k];
        if (j < 0)
            continue;
        puestas.insert(j);
        const auto cual = mazo::Columna(k);
        if (cual == mazo::Opciones)
            uno(j, mazo::nombreDe(cual), QStringLiteral("opciones"), c->opciones.join(QLatin1Char('\n')));
        else if (cual == mazo::Correcta) // si tiene opciones, se elige una
            uno(j, mazo::nombreDe(cual), QStringLiteral("respuesta"), m_mazo.valor(c->fila, j));
        else
            uno(j, mazo::nombreDe(cual), cual == mazo::Tipo || cual == mazo::Tambien ? QStringLiteral("corto") : QStringLiteral("largo"), m_mazo.valor(c->fila, j));
    }
    for (int j = 0; j < m_mazo.cabecera.size(); ++j)
        if (!puestas.contains(j))
            uno(j, m_mazo.cabecera[j], QStringLiteral("corto"), m_mazo.valor(c->fila, j));
    return r;
}

QString VistaTarjetas::impedimento()
{
    if (!m_documento || !m_es)
        return tr("El mazo no está abierto.");
    if (m_documento->soloLectura())
        return tr("Está abierto en solo lectura.");
    if (m_documento->conflicto())
        return tr("El archivo tiene cambios de fuera: resuélvelos antes.");
    if (m_documento->texto() != m_leido) {
        m_sucio = true;
        mirar();
    }
    return m_es ? QString() : tr("El archivo ha cambiado y ya no es un mazo.");
}
QVariantMap VistaTarjetas::aplicar(const QString &nuevo, const QString &clave, const QString &mensaje)
{
    if (nuevo != m_leido) {
        m_documento->cambiarTexto(nuevo);
        m_sucio = true;
        mirar();
    }
    return respuesta(true, mensaje, clave);
}

QVariantMap VistaTarjetas::poner(const QString &clave, int columna, const QString &valor)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e, clave);
    const mazo::Carta *c = de(clave);
    if (!c)
        return respuesta(false, tr("Esa tarjeta ya no está."), clave);
    const int fila = c->fila;
    const QString id = c->id;
    if (columna == m_mazo.col[mazo::Pregunta] && valor.trimmed().isEmpty())
        return respuesta(false, tr("La pregunta no puede quedar vacía."), clave);
    if (columna == m_mazo.col[mazo::Opciones]) {
        QStringList l;
        for (const QString &x : valor.split(QLatin1Char('\n')))
            if (!x.trimmed().isEmpty())
                l += x.trimmed();
        aplicar(mazo::cambiarOpciones(m_leido, m_mazo, fila, l), clave);
    } else {
        aplicar(mazo::cambiar(m_leido, m_mazo, fila, columna, valor), clave);
    }
    if (fila >= m_mazo.cartas.size())
        return respuesta(false, tr("El archivo ha quedado mal. Deshaz el cambio."), clave);
    const mazo::Carta &n = m_mazo.cartas[fila];
    if (n.id != id) // la pregunta se ha retocado: sigue siendo la misma tarjeta
        if (auto *p = Progreso::actual()) {
            p->cambiarId(nombre(), id, n.id);
            rellenar();
        }
    return respuesta(true, {}, n.clave);
}
QVariantMap VistaTarjetas::anadir()
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    aplicar(mazo::anadir(m_leido, m_mazo), {});
    return respuesta(m_es, {}, m_mazo.cartas.isEmpty() ? QString() : m_mazo.cartas.constLast().clave);
}
QVariantMap VistaTarjetas::duplicar(const QString &clave)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    const mazo::Carta *c = de(clave);
    if (!c)
        return respuesta(false, tr("Esa tarjeta ya no está."));
    const int f = c->fila;
    aplicar(mazo::duplicar(m_leido, m_mazo, f), {});
    return respuesta(true, tr("Tarjeta duplicada. Cambia la pregunta: es lo que la distingue."), m_mazo.cartas.value(f + 1).clave);
}
QVariantMap VistaTarjetas::borrar(const QString &clave)
{
    if (const QString e = impedimento(); !e.isEmpty())
        return respuesta(false, e);
    const mazo::Carta *c = de(clave);
    if (!c)
        return respuesta(false, tr("Esa tarjeta ya no está."));
    return aplicar(mazo::borrar(m_leido, m_mazo, c->fila), {}, tr("Tarjeta borrada."));
}
void VistaTarjetas::deshacer()
{
    if (!m_documento)
        return;
    m_documento->deshacer(false);
    m_sucio = true;
    mirar();
}

QVariantMap VistaTarjetas::zonaDe(const QString &clave) const
{
    const mazo::Carta *c = de(clave);
    if (!c || !m_documento || m_sucio)
        return {{QStringLiteral("desde"), -1}, {QStringLiteral("largo"), 0}};
    const mazo::Renglon &f = m_mazo.filas[c->fila];
    return {{QStringLiteral("desde"), f.a}, {QStringLiteral("largo"), f.b - f.a}};
}
QString VistaTarjetas::claveDe(int posicion)
{
    mirar();
    for (const mazo::Carta &c : std::as_const(m_mazo.cartas))
        if (const mazo::Renglon &f = m_mazo.filas[c.fila]; posicion >= f.a && posicion <= f.b)
            return c.clave;
    return {};
}
