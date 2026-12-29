#include "selector.h"

#ifdef CON_PORTAL
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

static const QString Servicio = QStringLiteral("org.freedesktop.portal.Desktop");
static const QString Peticion = QStringLiteral("org.freedesktop.portal.Request");
#endif

void Selector::pedirCarpeta(const QString &titulo)
{
#ifdef CON_PORTAL
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit sinPortal();
        return;
    }
    if (!m_peticion.isEmpty())
        bus.disconnect(Servicio, m_peticion, Peticion, QStringLiteral("Response"), this, SLOT(respuesta(uint, QVariantMap)));
    // La respuesta puede llegar antes que el resultado de la llamada: se escucha antes de pedir.
    const QString testigo = QStringLiteral("doctextplus%1_%2").arg(QCoreApplication::applicationPid()).arg(++m_numero);
    const QString quien = bus.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
    m_peticion = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(quien, testigo);
    bus.connect(Servicio, m_peticion, Peticion, QStringLiteral("Response"), this, SLOT(respuesta(uint, QVariantMap)));

    QDBusMessage m = QDBusMessage::createMethodCall(Servicio, QStringLiteral("/org/freedesktop/portal/desktop"),
                                                    QStringLiteral("org.freedesktop.portal.FileChooser"), QStringLiteral("OpenFile"));
    m << QString() << titulo
      << QVariantMap{{QStringLiteral("handle_token"), testigo}, {QStringLiteral("directory"), true},
                     {QStringLiteral("modal"), true}, {QStringLiteral("multiple"), false}};
    auto *espera = new QDBusPendingCallWatcher(bus.asyncCall(m), this);
    connect(espera, &QDBusPendingCallWatcher::finished, this, [this, espera] {
        const QDBusPendingReply<QDBusObjectPath> r = *espera;
        espera->deleteLater();
        if (r.isError())
            emit sinPortal();
        else if (const QString ruta = r.value().path(); ruta != m_peticion) { // portales antiguos
            QDBusConnection::sessionBus().connect(Servicio, ruta, Peticion, QStringLiteral("Response"), this, SLOT(respuesta(uint, QVariantMap)));
            m_peticion = ruta;
        }
    });
#else
    Q_UNUSED(titulo)
    emit sinPortal();
#endif
}

void Selector::respuesta(uint codigo, const QVariantMap &datos)
{
    if (codigo != 0)
        return; // cancelado
    const QStringList uris = datos.value(QStringLiteral("uris")).toStringList();
    if (!uris.isEmpty())
        emit elegida(QUrl(uris.first()));
}
