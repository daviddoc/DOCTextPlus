// Dos veces el mismo programa: la segunda le pasa el encargo a la primera y no se abre.
#include "unica.h"

#include <QCoreApplication>
#include <QProcess>
#include <QTimer>

#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    Unica u;
    const bool primera = u.primera(a.value(1));
    if (a.size() > 1)
        return primera ? 7 : 0;
#ifdef CON_PORTAL
    if (qEnvironmentVariableIsEmpty("DBUS_SESSION_BUS_ADDRESS")) {
        std::puts("(sin probar: no hay D-Bus)");
        return 0;
    }
#endif
    QString llegado;
    QObject::connect(&u, &Unica::pedido, &app, [&](const QString &r) { llegado = r; });
    const QString ruta = QStringLiteral("/notas/Año ñu.md");
    QProcess otra;
    QObject::connect(&otra, &QProcess::finished, &app, [&] { QTimer::singleShot(200, &app, &QCoreApplication::quit); });
    otra.start(app.applicationFilePath(), {ruta});
    QTimer::singleShot(15000, &app, &QCoreApplication::quit);
    app.exec();
    const bool bien = primera && otra.exitStatus() == QProcess::NormalExit && otra.exitCode() == 0 && llegado == ruta;
    std::printf("unica: %s\n", bien ? "bien" : "MAL");
    return bien ? 0 : 1;
}
