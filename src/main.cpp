#include "boveda.h"
#include "editor.h"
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

    Editor editorNota;
    Boveda boveda(&editorNota);
    QQmlApplicationEngine motor;
    motor.setInitialProperties({{QStringLiteral("boveda"), QVariant::fromValue(&boveda)},
                                {QStringLiteral("nota"), QVariant::fromValue(&editorNota)}});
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

    editorNota.conectar(editor, documento->textDocument());

    // DOCText Plus [carpeta]
    boveda.abrirInicial(QGuiApplication::arguments().value(1));

    return QGuiApplication::exec();
}
