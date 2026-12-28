#include "resaltador.h"

#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickTextDocument>
#include <QUrl>
#include <QVariantMap>

// Fase 1: solo notas inventadas que van dentro del programa.
// No se lee ni se escribe ningún archivo del usuario.
static QString leerNota(const QString &nombre)
{
    QFile archivo(QStringLiteral(":/notas/") + nombre);
    if (!archivo.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(archivo.readAll());
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DOCTextPlus"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("DOCText Plus"));
    QGuiApplication::setDesktopFileName(QStringLiteral("es.doc.doctextplus"));

    QQmlApplicationEngine motor;
    motor.setInitialProperties({
        {QStringLiteral("notaCorta"), leerNota(QStringLiteral("corta.md"))},
        {QStringLiteral("notaLarga"), leerNota(QStringLiteral("larga.md"))},
    });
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

    return QGuiApplication::exec();
}
