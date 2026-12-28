#include "boveda.h"
#include "resaltador.h"

#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickTextDocument>
#include <QUrl>
#include <QVariantMap>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DOCTextPlus"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("DOCText Plus"));
    QGuiApplication::setDesktopFileName(QStringLiteral("es.doc.doctextplus"));

    Boveda boveda;
    QQmlApplicationEngine motor;
    motor.setInitialProperties({{QStringLiteral("boveda"), QVariant::fromValue(&boveda)}});
    motor.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (motor.rootObjects().isEmpty())
        return 1;

    QObject *editor = motor.rootObjects().constFirst()->findChild<QObject *>(QStringLiteral("editor"));
    if (!editor)
        return 1;
    auto *documento = editor->property("textDocument").value<QQuickTextDocument *>();
    if (!documento)
        return 1;
    // El documento es el dueño del resaltador y lo borra al cerrarse.
    new Resaltador(documento->textDocument(), editor->property("font").value<QFont>().pixelSize());

    // DOCText Plus [carpeta]
    boveda.abrirInicial(QGuiApplication::arguments().value(1));

    return QGuiApplication::exec();
}
