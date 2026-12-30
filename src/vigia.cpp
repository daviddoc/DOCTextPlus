#include "vigia.h"

#include <QDateTime>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSemaphore>
#include <QSet>
#include <QThread>

namespace {
QThread *hilo = nullptr;
int cuantos = 0;
}

Vigia::Vigia(QObject *padre)
    : QObject(padre)
    , m_alla(new QObject)
    , m_vigia(std::make_shared<QFileSystemWatcher *>(nullptr))
{
    if (!cuantos++) {
        hilo = new QThread;
        hilo->setObjectName(QStringLiteral("vigia"));
        hilo->start(QThread::LowPriority);
    }
    m_alla->moveToThread(hilo);
    QMetaObject::invokeMethod(m_alla, [v = m_vigia, alla = m_alla, this] {
        *v = new QFileSystemWatcher(alla);
        // Las señales van en cola a este objeto; si ya no está, se pierden.
        connect(*v, &QFileSystemWatcher::fileChanged, this, &Vigia::archivo);
        connect(*v, &QFileSystemWatcher::directoryChanged, this, &Vigia::carpeta);
    }, Qt::BlockingQueuedConnection);
}

Vigia::~Vigia()
{
    m_alla->deleteLater();
    if (--cuantos)
        return;
    hilo->quit();
    if (hilo->wait(1500)) // si está parado con una unidad de red, se queda ahí hasta que se cierre el programa
        delete hilo;
    hilo = nullptr;
}

void Vigia::poner(const QString &archivo)
{
    QMetaObject::invokeMethod(m_alla, [v = m_vigia, archivo, desde = QDateTime::currentDateTime()] {
        (*v)->addPath(archivo);
        // Lo que haya cambiado entre pedirlo y empezar a vigilar.
        if (const QDateTime m = QFileInfo(archivo).lastModified(); m >= desde && m <= QDateTime::currentDateTime())
            QMetaObject::invokeMethod(*v, "fileChanged", Q_ARG(QString, archivo));
    });
}

void Vigia::quitar(const QString &archivo)
{
    QMetaObject::invokeMethod(m_alla, [v = m_vigia, archivo] { (*v)->removePath(archivo); });
}

void Vigia::carpetas(const QStringList &ahora)
{
    QMetaObject::invokeMethod(m_alla, [v = m_vigia, ahora] {
        const QStringList antes = (*v)->directories();
        const QSet<QString> a(antes.cbegin(), antes.cend()), b(ahora.cbegin(), ahora.cend());
        QStringList sobran, faltan;
        for (const QString &c : antes)
            if (!b.contains(c))
                sobran += c;
        for (const QString &c : ahora)
            if (!a.contains(c))
                faltan += c;
        if (!sobran.isEmpty())
            (*v)->removePaths(sobran);
        if (!faltan.isEmpty())
            (*v)->addPaths(faltan);
    });
}

void Vigia::soltarCarpeta(const QString &carpeta)
{
    const auto hecho = std::make_shared<QSemaphore>();
    QMetaObject::invokeMethod(m_alla, [v = m_vigia, carpeta, hecho] {
        QStringList dentro;
        for (const QString &c : (*v)->directories())
            if (c == carpeta || c.startsWith(carpeta + QLatin1Char('/')))
                dentro += c;
        if (!dentro.isEmpty())
            (*v)->removePaths(dentro);
        hecho->release();
    });
    hecho->tryAcquire(1, 2000);
}
