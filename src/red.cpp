#include "red.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <sys/statvfs.h>
#include <unistd.h>
#endif

namespace red {

Prueba prueba;

namespace {

struct Unidad {
    QThreadPool hilo; // uno: si se queda parado, lo demás no se amontona
    bool caida = false;
    std::atomic_int paciencia{0}; // si resulta ser solo lenta, la próxima vez se la espera más
};

// Nunca se destruyen: su hilo puede estar parado cuando se cierra el programa.
QHash<QString, Unidad *> &unidades()
{
    static auto *u = new QHash<QString, Unidad *>;
    return *u;
}

bool enPantalla()
{
    return qApp && QThread::currentThread() == qApp->thread();
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)

bool tipoLejano(const QByteArray &tipo)
{
    static const QList<QByteArray> tipos{"cifs", "smb3", "smbfs", "nfs", "nfs4", "afs", "ceph", "glusterfs", "9p", "davfs", "coda", "ncpfs", "autofs", "vboxsf"};
    return tipos.contains(tipo) || tipo.startsWith("fuse."); // sshfs, rclone, las de KDE y GNOME…; NTFS es «fuseblk»
}

struct Montaje {
    QByteArray punto;
    bool lejos = false;
};
QList<Montaje> montajes;
QHash<QString, QString> sabidas; // carpeta → su unidad
QElapsedTimer leidos;

void leerMontajes()
{
    if (leidos.isValid() && leidos.elapsed() < 2000)
        return;
    leidos.start();
    montajes.clear();
    sabidas.clear();
    QFile f(QStringLiteral("/proc/self/mounts"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const QByteArray &l : f.readAll().split('\n')) {
        const auto p = l.split(' ');
        if (p.size() < 3)
            continue;
        QByteArray punto = p[1];
        for (const auto &[a, b] : {std::pair{"\\040", " "}, {"\\011", "\t"}, {"\\012", "\n"}, {"\\134", "\\"}})
            punto.replace(a, b);
        montajes.append({punto, tipoLejano(p[2])});
    }
}

// La unidad de red en la que está, siguiendo los enlaces a mano: preguntar por la ruta entera ya podría dejarnos parados.
QString buscarUnidad(const QString &ruta)
{
    QList<QByteArray> faltan = QFile::encodeName(QDir::cleanPath(ruta)).split('/');
    QByteArray hecha;
    int saltos = 0;
    while (!faltan.isEmpty()) {
        const QByteArray c = faltan.takeFirst();
        if (c.isEmpty() || c == ".")
            continue;
        if (c == "..") {
            hecha.truncate(qMax(qsizetype(0), hecha.lastIndexOf('/')));
            continue;
        }
        const QByteArray sigue = hecha + '/' + c;
        for (auto m = montajes.crbegin(); m != montajes.crend(); ++m) // el último montado en un sitio es el que vale
            if (m->punto == sigue) {
                if (m->lejos)
                    return QFile::decodeName(sigue);
                break;
            }
        char destino[4096];
        const auto n = readlink(sigue.constData(), destino, sizeof destino);
        if (n > 0 && ++saltos < 40) {
            const QByteArray d(destino, int(n));
            if (d.startsWith('/'))
                hecha.clear();
            faltan = d.split('/') + faltan;
        } else {
            hecha = sigue;
        }
    }
    return {};
}

QString unidadDe(const QString &ruta)
{
    if (!ruta.startsWith(QLatin1Char('/')))
        return {};
    leerMontajes();
    if (std::none_of(montajes.cbegin(), montajes.cend(), [](const Montaje &m) { return m.lejos; }))
        return {};
    if (const auto it = sabidas.constFind(ruta); it != sabidas.cend())
        return *it;
    return *sabidas.insert(ruta, buscarUnidad(ruta));
}

// statvfs va siempre hasta el servidor; lo demás puede salir de lo que el sistema recuerda.
bool preguntarYa(const QString &unidad)
{
    struct statvfs s;
    return statvfs(QFile::encodeName(unidad).constData(), &s) == 0;
}

#elif defined(Q_OS_WIN)

QString unidadDe(const QString &ruta)
{
    const QString r = QDir::fromNativeSeparators(ruta);
    if (r.startsWith(QLatin1String("//")))
        return r.section(QLatin1Char('/'), 0, 3); // //equipo/carpeta
    if (r.size() < 2 || r[1] != QLatin1Char(':'))
        return {};
    const QString raiz = r.left(2).toUpper() + QLatin1Char('\\');
    return GetDriveTypeW(reinterpret_cast<const wchar_t *>(raiz.utf16())) == DRIVE_REMOTE ? raiz.left(2) : QString();
}

bool preguntarYa(const QString &unidad)
{
    const QString raiz = QDir::toNativeSeparators(unidad) + QLatin1Char('\\');
    ULARGE_INTEGER libre;
    return GetDiskFreeSpaceExW(reinterpret_cast<const wchar_t *>(raiz.utf16()), &libre, nullptr, nullptr);
}

#else

QString unidadDe(const QString &) { return {}; }
bool preguntarYa(const QString &) { return true; }

#endif

QString claveDe(const QString &ruta)
{
    if (prueba.lejos)
        return prueba.lejos(ruta) ? QStringLiteral("prueba") : QString();
    return unidadDe(ruta);
}

Unidad *unidad(const QString &clave)
{
    Unidad *&u = unidades()[clave];
    if (!u) {
        u = new Unidad;
        u->hilo.setMaxThreadCount(1);
    }
    return u;
}

bool sondear(const QString &clave)
{
    if (prueba.atasco)
        prueba.atasco();
    return prueba.lejos || preguntarYa(clave);
}

// Hasta que conteste. Va detrás de lo que se haya quedado parado.
void vigilar(const QString &clave)
{
    Unidad *u = unidad(clave);
    u->hilo.start([u, clave] {
        const bool bien = sondear(clave);
        QMetaObject::invokeMethod(qApp, [u, clave, bien] {
            if (!bien) {
                QTimer::singleShot(5000, qApp, [clave] { vigilar(clave); });
                return;
            }
            u->caida = false;
            emit aviso()->volvio();
        }, Qt::QueuedConnection);
    });
}

void caer(const QString &clave)
{
    Unidad *u = unidad(clave);
    if (u->caida)
        return;
    u->caida = true;
    vigilar(clave);
    // Puede ser en mitad de un guardado: se avisa después.
    QMetaObject::invokeMethod(aviso(), &Aviso::cayo, Qt::QueuedConnection);
}

struct Paso {
    QElapsedTimer reloj;
    QSemaphore hecho;
    std::atomic_bool dejado{false};
};

} // namespace

Aviso *aviso()
{
    static auto *a = new Aviso;
    return a;
}

QString mensaje()
{
    return QCoreApplication::translate("red", "La unidad de red no responde.");
}

bool lejos(const QString &ruta)
{
    return enPantalla() && !claveDe(ruta).isEmpty();
}

bool caida(const QString &ruta)
{
    if (!enPantalla())
        return false;
    const Unidad *u = unidades().value(claveDe(ruta));
    return u && u->caida;
}

bool algunaCaida()
{
    const auto &u = unidades();
    return std::any_of(u.cbegin(), u.cend(), [](const Unidad *x) { return x->caida; });
}

bool hacer(const QString &ruta, std::function<void(const std::atomic_bool &)> trabajo, int ms)
{
    const QString clave = enPantalla() ? claveDe(ruta) : QString();
    if (clave.isEmpty()) {
        const std::atomic_bool no{false};
        trabajo(no);
        return true;
    }
    Unidad *u = unidad(clave);
    if (u->caida)
        return false;
    const auto p = std::make_shared<Paso>();
    p->reloj.start();
    u->hilo.start([p, u, trabajo = std::move(trabajo)] {
        if (prueba.atasco)
            prueba.atasco();
        trabajo(p->dejado);
        if (const auto t = p->reloj.elapsed(); p->dejado && t < 5000)
            u->paciencia = int(t * 2);
        p->hecho.release();
    });
    if (p->hecho.tryAcquire(1, qMax(ms, u->paciencia.load())))
        return true;
    p->dejado = true;
    caer(clave);
    return false;
}

bool responde(const QString &ruta)
{
    const QString clave = enPantalla() ? claveDe(ruta) : QString();
    if (clave.isEmpty())
        return true;
    const auto bien = std::make_shared<bool>(false);
    return hacer(ruta, [bien, clave](const std::atomic_bool &) { *bien = prueba.lejos || preguntarYa(clave); }) && *bien;
}

void preguntar(const QString &ruta, QObject *quien, std::function<void()> luego)
{
    const QString clave = claveDe(ruta);
    if (clave.isEmpty()) {
        luego();
        return;
    }
    Unidad *u = unidad(clave);
    if (u->caida)
        return;
    const auto contesta = std::make_shared<bool>(false);
    u->hilo.start([clave, contesta, quien = QPointer<QObject>(quien), luego = std::move(luego)] {
        sondear(clave);
        QMetaObject::invokeMethod(qApp, [contesta, quien, luego] {
            *contesta = true;
            if (quien)
                luego(); // aunque diga que no está: eso ya no para a nadie, y quien pregunta lo sabrá decir
        }, Qt::QueuedConnection);
    });
    QTimer::singleShot(qMax(1500, u->paciencia.load()), qApp, [clave, contesta] {
        if (!*contesta)
            caer(clave);
    });
}

static bool mirar(const QString &ruta, bool si_no, bool (*que)(const QString &))
{
    const auto r = std::make_shared<bool>(false);
    return hacer(ruta, [r, ruta, que](const std::atomic_bool &) { *r = que(ruta); }) ? *r : si_no;
}

bool existe(const QString &ruta, bool si_no)
{
    return mirar(ruta, si_no, [](const QString &r) { return QFileInfo::exists(r); });
}

bool esArchivo(const QString &ruta, bool si_no)
{
    return mirar(ruta, si_no, [](const QString &r) { return QFileInfo(r).isFile(); });
}

bool esCarpeta(const QString &ruta, bool si_no)
{
    return mirar(ruta, si_no, [](const QString &r) { return QFileInfo(r).isDir(); });
}

} // namespace red
