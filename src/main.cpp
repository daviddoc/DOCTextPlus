#include "ayudas.h"
#include "contador.h"
#include "progreso.h"
#include "visor.h"
#include "viaje.h"
#include "marcasnotas.h"
#include "panelanotaciones.h"
#include "vistaanotaciones.h"
#include "vistatarjetas.h"
#include "boveda.h"
#include "descanso.h"
#include "emojis.h"
#include "exportar.h"
#include "externos.h"
#include "hallador.h"
#include "lectura.h"
#include "numeros.h"
#include "preferencias.h"
#include "rueda.h"
#include "selector.h"
#include "sesion.h"
#include "teclas.h"
#include "red.h"
#include "tema.h"
#include "unica.h"
#include "vistaagenda.h"
#include "vistaprocesos.h"

#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QUrl>
#include <QVariantMap>

#include <cstdlib>

int main(int argc, char *argv[])
{
    Descanso::preparar();
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // Sin la tarjeta gráfica ocupa unos 50 MB menos y se mueve igual. Se cambia en Ajustes, o con las variables de Qt.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND") && qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND") && !Preferencias().valor(QStringLiteral("con-grafica"), false).toBool())
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
#endif
    // El tamaño de la interfaz. El texto de las notas lleva el suyo aparte (ver Tema::letra).
    if (const int e = Tema::escalaPuesta(); e != 100 && qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR")) {
        qputenv("QT_SCALE_FACTOR", QByteArray::number(e / 100.0));
        qputenv("DOCTEXT_ESCALA", QByteArray::number(e / 100.0));
    }
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DOCTextPlus"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("DOCText Plus"));
    QGuiApplication::setDesktopFileName(QStringLiteral("es.doc.doctextplus"));

    // DOCText Plus [--otra] [archivo o carpeta]. Con «--otra», en una ventana aparte aunque ya haya una.
    QString argumento = QGuiApplication::arguments().value(1);
    Unica unica;
    if (argumento == QLatin1String("--otra"))
        argumento = QGuiApplication::arguments().value(2);
    else if (!unica.primera(argumento.isEmpty() ? QString() : QFileInfo(argumento).absoluteFilePath()))
        return 0;

#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    QIcon icono(QStringLiteral(":/recursos/app/icono-48.png"));
    icono.addFile(QStringLiteral(":/recursos/app/icono-128.png"));
    QGuiApplication::setWindowIcon(icono);
#endif

    QGuiApplication::setApplicationVersion(QStringLiteral(VERSION_APP));
    for (const char *f : {"", "-Bold", "-Oblique", "-BoldOblique"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/recursos/fuentes/DejaVuSansMono%1.ttf").arg(QLatin1String(f)));

    Preferencias::traer();
    Tema tema;
    Sesion sesion;
    Boveda boveda(&sesion);
    Externos externos;
    Exportador exportador(&boveda);
    Selector selector;
    Teclas teclas;
    Preferencias prefs;
    Viaje viaje;
    Progreso progreso; // de las tarjetas
    Visor visorPdf;
    Visor moduloAudio(Visor::Audio);
    for (const auto s : {&Tema::cambio, &Tema::cambioLetra, &Tema::cambioCursor, &Tema::cambioAncho})
        QObject::connect(&tema, s, &viaje, &Viaje::tocar);
    QObject::connect(&teclas, &Teclas::cambio, &viaje, &Viaje::tocar);
    QObject::connect(&prefs, &Preferencias::cambiado, &viaje, &Viaje::tocar);
    const auto deBoveda = [&] {
        const QString raiz = boveda.esEjemplo() ? QString() : boveda.ruta();
        viaje.ponerBoveda(raiz, boveda.escribible());
        progreso.ponerBoveda(raiz, boveda.escribible());
    };
    QObject::connect(&boveda, &Boveda::mudada, &progreso, [&](const QString &desde, const QString &hasta) { progreso.mudar(desde, hasta); });
    QObject::connect(&boveda, &Boveda::abierta, &viaje, deBoveda);
    QObject::connect(&boveda, &Boveda::cambioEstado, &viaje, deBoveda);
    QObject::connect(&viaje, &Viaje::traidos, &tema, &Tema::releer);
    QObject::connect(&viaje, &Viaje::traidos, &teclas, &Teclas::releer);
    qmlRegisterType<Ayudas>("DOCText", 1, 0, "Ayudas");
    qmlRegisterType<Contador>("DOCText", 1, 0, "Contador");
    qmlRegisterType<Emojis>("DOCText", 1, 0, "ListaEmojis");
    qmlRegisterType<Hallador>("DOCText", 1, 0, "Hallador");
    qmlRegisterType<Lectura>("DOCText", 1, 0, "Lectura");
    qmlRegisterType<Numeros>("DOCText", 1, 0, "Numeros");
    qmlRegisterType<VistaAnotaciones>("DOCText", 1, 0, "VistaAnotaciones");
    qmlRegisterType<MarcasNotas>("DOCText", 1, 0, "MarcasNotas");
    qmlRegisterType<PanelAnotaciones>("DOCText", 1, 0, "FuenteDeAnotaciones");
    qmlRegisterType<VistaAgenda>("DOCText", 1, 0, "VistaAgenda");
    qmlRegisterType<VistaProcesos>("DOCText", 1, 0, "VistaProcesos");
    qmlRegisterType<VistaTarjetas>("DOCText", 1, 0, "VistaTarjetas");
    qmlRegisterType<FilaDeCasillas>("DOCText", 1, 0, "FilaDeCasillas");
    qmlRegisterType<DiasDelMes>("DOCText", 1, 0, "DiasDelMes");
    QQmlApplicationEngine motor;
    motor.addImageProvider(QStringLiteral("icono"), new Iconos);
    motor.rootContext()->setContextProperty(QStringLiteral("tema"), &tema);
    motor.rootContext()->setContextProperty(QStringLiteral("prefs"), &prefs);
    motor.rootContext()->setContextProperty(QStringLiteral("viaje"), &viaje);
    motor.rootContext()->setContextProperty(QStringLiteral("visorPdf"), &visorPdf);
    motor.rootContext()->setContextProperty(QStringLiteral("moduloAudio"), &moduloAudio);
    motor.rootContext()->setContextProperty(QStringLiteral("progreso"), &progreso);
    motor.rootContext()->setContextProperty(QStringLiteral("exportador"), &exportador);
    motor.setInitialProperties({{QStringLiteral("boveda"), QVariant::fromValue(&boveda)},
                                {QStringLiteral("sesion"), QVariant::fromValue(&sesion)},
                                {QStringLiteral("selector"), QVariant::fromValue(&selector)},
                                {QStringLiteral("externos"), QVariant::fromValue(&externos)},
                                {QStringLiteral("teclas"), QVariant::fromValue(&teclas)}});
    motor.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (motor.rootObjects().isEmpty())
        return 1;

    if (auto *v = qobject_cast<QQuickWindow *>(motor.rootObjects().constFirst())) {
        new Rueda(v);
#ifndef Q_OS_ANDROID
        new Descanso(&motor, v);
        QObject::connect(&unica, &Unica::pedido, v, [v](const QString &ruta) {
            v->setWindowStates(v->windowStates() & ~Qt::WindowMinimized);
            v->raise();
            v->requestActivate();
            if (!ruta.isEmpty())
                QMetaObject::invokeMethod(v, "abrirDeFuera", Q_ARG(QVariant, ruta), Q_ARG(QVariant, red::esCarpeta(ruta)));
        });
#endif
    }

    boveda.abrirInicial(argumento);

    externos.recoger(); // lo que otra app haya pedido abrir mientras arrancaba
#ifdef Q_OS_ANDROID
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &sesion, [&](Qt::ApplicationState e) {
        if (e != Qt::ApplicationActive)
        {
            app.inputMethod()->commit(); // la palabra a medias
            sesion.alSalir();
            viaje.ya();
            progreso.ya();
        }
    });
#endif

    const int fin = QGuiApplication::exec();
    if (!terminarEncargos(8000)) // una nube que no contesta: lo escrito ya está a salvo aquí
        std::_Exit(fin);
    return fin;
}
