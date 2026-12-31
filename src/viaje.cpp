#include "viaje.h"

#include "disco.h"
#include "preferencias.h"
#include "red.h"

#include <QFile>
#include <QJsonDocument>

namespace {
const QStringList Claves{
    QStringLiteral("temaClaro"), QStringLiteral("fuente"), QStringLiteral("cursorForma"), QStringLiteral("cursorColor"), QStringLiteral("cursorParpadeo"), QStringLiteral("anchoTexto"), QStringLiteral("atajos"),
    QStringLiteral("interfaz/ajustar"), QStringLiteral("interfaz/ver-adjuntos"), QStringLiteral("interfaz/sangria"), QStringLiteral("interfaz/nivel"), QStringLiteral("interfaz/guias"),
    QStringLiteral("interfaz/listas"), QStringLiteral("interfaz/flechas"), QStringLiteral("interfaz/fecha"), QStringLiteral("interfaz/pegar-pdf"), QStringLiteral("interfaz/contador-exceso"),
    QStringLiteral("interfaz/contador-maximo"), QStringLiteral("interfaz/nuevas"), QStringLiteral("interfaz/nuevas-carpeta"), QStringLiteral("interfaz/buscar-caso"), QStringLiteral("interfaz/buscar-palabra"),
    QStringLiteral("interfaz/buscar-regex")};
const QString Plegado = QStringLiteral("procesos/plegado-");
bool viaja(const QString &k) { return Claves.contains(k) || k.startsWith(Plegado); }
}

Viaje::Viaje(QObject *padre) : QObject(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(1500);
    connect(&m_espera, &QTimer::timeout, this, [this] { guardar(); });
}

QJsonObject Viaje::reunir()
{
    const QSettings s = Preferencias::ajustes();
    QJsonObject o;
    for (const QString &k : s.allKeys())
        if (viaja(k)) {
            const QVariant v = s.value(k);
            if (v.metaType().id() == QMetaType::QVariantMap)
                o.insert(k, QJsonObject::fromVariantMap(v.toMap()));
            else
                o.insert(k, v.toString());
        }
    return o;
}
void Viaje::aplicar(const QJsonObject &o)
{
    QSettings s = Preferencias::ajustes();
    for (const QString &k : s.allKeys()) // lo que no viene está como de fábrica en el otro equipo
        if (viaja(k) && !o.contains(k))
            s.remove(k);
    for (auto i = o.begin(); i != o.end(); ++i)
        if (viaja(i.key())) {
            if (i.key() == QLatin1String("atajos")) {
                if (i->isObject())
                    s.setValue(i.key(), i->toObject().toVariantMap());
            } else if (i->isString()) {
                s.setValue(i.key(), i->toString());
            }
        }
}

void Viaje::ponerBoveda(const QString &raiz, bool escribible)
{
    if (raiz != m_raiz)
        ya();
    const bool otra = raiz != m_raiz;
    m_raiz = raiz;
    m_escribible = escribible;
    if (!otra)
        return;
    const Contenido c = raiz.isEmpty() ? Contenido() : leerNota(archivo());
    const QJsonDocument d = c.existe && c.legible ? QJsonDocument::fromJson(c.texto.toUtf8()) : QJsonDocument();
    m_activo = c.existe && d.isObject();
    m_ultimos = d.object();
    emit cambio();
    if (m_activo) {
        aplicar(m_ultimos);
        emit traidos();
    }
}

QString Viaje::llevar(bool si)
{
    if (m_raiz.isEmpty() || !m_escribible)
        return tr("Antes hay que permitir guardar en esta bóveda.");
    if (si == m_activo)
        return {};
    QString error;
    if (si) {
        m_activo = true;
        m_ultimos = {};
        if (error = guardar(); !error.isEmpty())
            m_activo = false;
    } else {
        m_espera.stop();
        const bool bien = !red::existe(archivo()) || QFile::remove(archivo());
        if (bien)
            m_activo = false;
        else
            error = tr("No se ha podido quitar «.doctext/ajustes-plus.json».");
    }
    emit cambio();
    return error;
}
void Viaje::tocar()
{
    if (m_activo && m_escribible)
        m_espera.start();
}
void Viaje::ya()
{
    if (m_espera.isActive()) {
        m_espera.stop();
        guardar();
    }
}
QString Viaje::guardar()
{
    if (!m_activo || !m_escribible)
        return {};
    const QJsonObject o = reunir();
    if (o == m_ultimos && red::existe(archivo()))
        return {};
    const QByteArray datos = QJsonDocument(o).toJson();
    QString error;
    if (!(red::existe(archivo()) ? escribirSeguro(archivo(), datos, &error) : crearArchivo(archivo(), datos, &error)))
        return error.isEmpty() ? tr("No se han podido guardar los ajustes en la bóveda.") : error;
    m_ultimos = o;
    return {};
}
