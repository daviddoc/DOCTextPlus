#include "progreso.h"

#include "disco.h"
#include "red.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QLocale>
#include <QPointer>
#include <QStandardPaths>

static QPointer<Progreso> elActual;
Progreso *Progreso::actual() { return elActual; }

static const QLatin1String Mazos("mazos"), Tarjetas("tarjetas"), Hoy("hoy"), Ajustes("ajustes"), Desde("desde"), Test("test");
static QString fechaDeHoy() { return QLocale::c().toString(QDate::currentDate(), QStringLiteral("ddd MMM dd yyyy")); } // como la escribe DOCText

Progreso::Progreso(QObject *padre) : QObject(padre)
{
    elActual = this;
    m_espera.setSingleShot(true);
    m_espera.setInterval(800);
    connect(&m_espera, &QTimer::timeout, this, &Progreso::guardar);
}
Progreso::~Progreso() { ya(); }

QString Progreso::archivo() const
{
    return !m_raiz.isEmpty() && m_escribible ? m_raiz + QStringLiteral("/.doctext/tarjetas-plus.json") : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/tarjetas.json");
}
void Progreso::ponerBoveda(const QString &raiz, bool escribible)
{
    if (raiz == m_raiz && escribible == m_escribible)
        return;
    ya();
    m_raiz = raiz;
    m_escribible = escribible;
    m_leido = m_traido = m_avisado = false; // se lee cuando haga falta
    m_datos = {};
    emit cambio();
}

QString Progreso::nombreDe(const QString &archivo, const QString &nombre) const
{
    return !m_raiz.isEmpty() && archivo.startsWith(m_raiz + QLatin1Char('/')) ? archivo.mid(m_raiz.size() + 1) : QStringLiteral("ext:") + nombre;
}

QString Progreso::mazoDe(const QString &nombre)
{
    leer();
    const bool fuera = nombre.startsWith(QLatin1String("ext:"));
    const QString archivo = fuera ? nombre.mid(4) : nombre.section(QLatin1Char('/'), -1);
    const QJsonObject l = m_datos.value(Mazos).toObject();
    QStringList iguales; // los de la bóveda que se llaman así
    for (auto m = l.begin(); m != l.end(); ++m)
        if (!m.key().startsWith(QLatin1String("ext:")) && m.key() != nombre && m.key().section(QLatin1Char('/'), -1) == archivo)
            iguales += m.key();
    if (fuera)
        return iguales.size() == 1 ? iguales.first() : nombre;
    const QString otro = QStringLiteral("ext:") + archivo; // lo estudiado antes en el móvil se une
    if (iguales.isEmpty() && l.contains(otro)) {
        const QJsonObject antes = m_datos;
        fundir(m_datos, QJsonObject{{Mazos, QJsonObject{{nombre, l.value(otro)}}}});
        if (m_datos != antes)
            m_espera.start();
    }
    return nombre;
}

static QJsonObject objeto(const QString &archivo, bool *hay = nullptr)
{
    const Contenido c = leerNota(archivo);
    if (hay)
        *hay = c.existe || c.sinRespuesta;
    return c.existe && c.legible ? QJsonDocument::fromJson(c.texto.toUtf8()).object() : QJsonObject();
}
void Progreso::leer()
{
    if (m_leido)
        return;
    m_leido = true;
    bool hay = false;
    m_datos = objeto(archivo(), &hay);
    if (!hay && !m_raiz.isEmpty()) {
        m_datos = objeto(m_raiz + QStringLiteral("/.doctext/plugins/tarjetas/data.json"));
        m_traido = !m_datos.value(Mazos).toObject().isEmpty();
    }
}

void Progreso::fundir(QJsonObject &en, const QJsonObject &otro)
{
    QJsonObject mios = en.value(Mazos).toObject();
    const QJsonObject suyos = otro.value(Mazos).toObject();
    for (auto m = suyos.begin(); m != suyos.end(); ++m) {
        QJsonObject a = mios.value(m.key()).toObject();
        const QJsonObject b = m->toObject();
        const double desde = qMax(a.value(Desde).toDouble(), b.value(Desde).toDouble()); // lo de antes de reiniciar no vuelve
        QJsonObject ta = a.value(Tarjetas).toObject();
        const QJsonObject tb = b.value(Tarjetas).toObject();
        const auto cuando = [](const QJsonValue &v) { return v.toObject().value(QLatin1String("v")).toDouble(); };
        for (auto t = tb.begin(); t != tb.end(); ++t)
            if (cuando(*t) > cuando(ta.value(t.key())))
                ta.insert(t.key(), *t);
        for (const QString &k : ta.keys())
            if (cuando(ta.value(k)) < desde)
                ta.remove(k);
        a.insert(Tarjetas, ta);
        if (desde > 0)
            a.insert(Desde, desde);
        const auto fecha = [](const QJsonObject &o) { return o.value(Test).toObject().value(QLatin1String("fecha")).toDouble(); };
        if (fecha(b) > qMax(fecha(a), desde))
            a.insert(Test, b.value(Test));
        mios.insert(m.key(), a);
    }
    en.insert(Mazos, mios);
}

void Progreso::guardar()
{
    if (!m_leido)
        return;
    const QString a = archivo();
    bool hay = false;
    const QJsonObject otro = objeto(a, &hay);
    fundir(m_datos, otro); // puede haber llegado lo de otro equipo
    m_datos.insert(QLatin1String("v"), 1);
    const QByteArray d = QJsonDocument(m_datos).toJson(QJsonDocument::Compact);
    QString error;
    if (hay ? !escribirSeguro(a, d, &error) : !crearArchivo(a, d, &error)) {
        if (!m_avisado) // una vez basta
            emit fallo(tr("No se puede guardar el progreso de las tarjetas: %1").arg(error));
        m_avisado = true;
    } else {
        m_avisado = false;
    }
}
void Progreso::ya()
{
    if (m_espera.isActive()) {
        m_espera.stop();
        guardar();
    }
}

void Progreso::ponerMazo(const QString &m, const QJsonObject &o)
{
    QJsonObject l = m_datos.value(Mazos).toObject();
    l.insert(m, o);
    m_datos.insert(Mazos, l);
    m_espera.start();
}
void Progreso::mudar(const QString &desde, const QString &hasta)
{
    leer();
    QJsonObject l = m_datos.value(Mazos).toObject();
    bool si = false;
    for (const QString &k : l.keys())
        if (k == desde || k.startsWith(desde + QLatin1Char('/'))) {
            l.insert(hasta + k.mid(desde.size()), l.take(k));
            si = true;
        }
    if (si) {
        m_datos.insert(Mazos, l);
        m_espera.start();
    }
}

QJsonObject Progreso::estado(const QString &m, const QString &id)
{
    leer();
    return mazo(m).value(Tarjetas).toObject().value(id).toObject();
}
void Progreso::poner(const QString &m, const QString &id, const QJsonObject &estado)
{
    leer();
    QJsonObject o = mazo(m), t = o.value(Tarjetas).toObject();
    if (estado.isEmpty())
        t.remove(id);
    else
        t.insert(id, estado);
    o.insert(Tarjetas, t);
    ponerMazo(m, o);
}
void Progreso::cambiarId(const QString &m, const QString &de, const QString &a)
{
    const QJsonObject e = estado(m, de);
    if (de == a || e.isEmpty())
        return;
    if (estado(m, a).isEmpty())
        poner(m, a, e);
}
int Progreso::nuevasHoy(const QString &m)
{
    leer();
    const QJsonObject h = m_datos.value(Hoy).toObject();
    return h.value(QLatin1String("fecha")).toString() == fechaDeHoy() ? h.value(QLatin1String("nuevas")).toObject().value(m).toInt() : 0;
}
void Progreso::sumarNueva(const QString &m, int cuantas)
{
    const int n = qMax(0, nuevasHoy(m) + cuantas);
    QJsonObject h = m_datos.value(Hoy).toObject();
    QJsonObject l = h.value(QLatin1String("fecha")).toString() == fechaDeHoy() ? h.value(QLatin1String("nuevas")).toObject() : QJsonObject();
    l.insert(m, n);
    m_datos.insert(Hoy, QJsonObject{{QStringLiteral("fecha"), fechaDeHoy()}, {QStringLiteral("nuevas"), l}});
    m_espera.start();
}
QJsonObject Progreso::test(const QString &m)
{
    leer();
    return mazo(m).value(Test).toObject();
}
void Progreso::ponerTest(const QString &m, const QJsonObject &t)
{
    leer();
    QJsonObject o = mazo(m);
    o.insert(Test, t);
    ponerMazo(m, o);
}
void Progreso::reiniciar(const QString &m)
{
    leer();
    ponerMazo(m, QJsonObject{{QStringLiteral("tarjetas"), QJsonObject()}, {QStringLiteral("desde"), QDateTime::currentMSecsSinceEpoch()}});
    sumarNueva(m, -nuevasHoy(m));
}
QVariant Progreso::ajuste(const QString &clave, const QVariant &defecto)
{
    leer();
    const QJsonValue v = m_datos.value(Ajustes).toObject().value(clave);
    return v.isUndefined() || v.isNull() ? defecto : v.toVariant();
}
void Progreso::ponerAjuste(const QString &clave, const QVariant &valor)
{
    leer();
    QJsonObject a = m_datos.value(Ajustes).toObject();
    a.insert(clave, QJsonValue::fromVariant(valor));
    m_datos.insert(Ajustes, a);
    m_espera.start();
}
