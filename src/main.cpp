#include "boveda.h"
#include "numeros.h"
#include "preferencias.h"
#include "selector.h"
#include "sesion.h"
#include "teclas.h"
#include "tema.h"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QVariantMap>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DOCTextPlus"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("DOCText Plus"));
    QGuiApplication::setDesktopFileName(QStringLiteral("es.doc.doctextplus"));

    QGuiApplication::setApplicationVersion(QStringLiteral(VERSION_APP));
    for (const char *f : {"", "-Bold", "-Oblique", "-BoldOblique"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/recursos/fuentes/DejaVuSansMono%1.ttf").arg(QLatin1String(f)));

    Tema tema;
    Sesion sesion;
    Boveda boveda(&sesion);
    Selector selector;
    Teclas teclas;
    Preferencias prefs;
    qmlRegisterType<Numeros>("DOCText", 1, 0, "Numeros");
    QQmlApplicationEngine motor;
    motor.addImageProvider(QStringLiteral("icono"), new Iconos);
    motor.rootContext()->setContextProperty(QStringLiteral("tema"), &tema);
    motor.rootContext()->setContextProperty(QStringLiteral("prefs"), &prefs);
    motor.setInitialProperties({{QStringLiteral("boveda"), QVariant::fromValue(&boveda)},
                                {QStringLiteral("sesion"), QVariant::fromValue(&sesion)},
                                {QStringLiteral("selector"), QVariant::fromValue(&selector)},
                                {QStringLiteral("teclas"), QVariant::fromValue(&teclas)}});
    motor.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (motor.rootObjects().isEmpty())
        return 1;

    // DOCText Plus [carpeta]
    boveda.abrirInicial(QGuiApplication::arguments().value(1));

    return QGuiApplication::exec();
}
