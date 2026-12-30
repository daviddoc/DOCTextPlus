#include "disco.h"
#include "red.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <QStorageInfo>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUrl>

#include <memory>

namespace {

const QByteArray Bom = QByteArrayLiteral("\xEF\xBB\xBF");

QString tr(const char *s)
{
    return QCoreApplication::translate("disco", s);
}

// Los mensajes de Qt salen en inglés o no dicen nada: los habituales, con nuestras palabras.
QString motivo(const QFileDevice &f)
{
    if (const QStorageInfo disco(QFileInfo(f.fileName()).absolutePath()); disco.isValid() && disco.bytesAvailable() < 1024 * 1024)
        return tr("El disco está lleno.");
    switch (f.error()) {
    case QFileDevice::PermissionsError:
        return tr("No hay permiso para escribir en la carpeta.");
    case QFileDevice::RenameError:
        return tr("Otro programa está usando el archivo.");
    default:
        return tr("No se puede escribir en la carpeta (%1).").arg(f.errorString());
    }
}

// Lo que llegó de una unidad de red cuando ya no se le esperaba: puede ser solo lenta, y así la próxima vez sirve.
struct Tarde {
    Contenido c;
    QDateTime cuando;
};
QMutex cerrojo;
QHash<QString, Tarde> tarde;

} // namespace

QByteArray huellaDe(const QByteArray &datos)
{
    return QCryptographicHash::hash(datos, QCryptographicHash::Sha256);
}

static Contenido leerYa(const QString &archivo)
{
    Contenido c;
    QFile f(archivo);
    c.existe = f.exists();
    if (!c.existe || !f.open(QIODevice::ReadOnly))
        return c;
    const QByteArray datos = f.readAll();
    return f.error() == QFileDevice::NoError ? contenidoDe(datos) : c;
}

Contenido leerNota(const QString &archivo)
{
    if (!red::lejos(archivo))
        return leerYa(archivo);
    {
        const QMutexLocker l(&cerrojo);
        if (const Tarde t = tarde.take(archivo); t.cuando.isValid() && t.cuando.msecsTo(QDateTime::currentDateTime()) < 5000)
            return t.c;
    }
    const auto r = std::make_shared<Contenido>();
    if (red::hacer(archivo, [r, archivo](const std::atomic_bool &dejado) {
            *r = leerYa(archivo);
            if (dejado && r->legible) {
                const QMutexLocker l(&cerrojo);
                tarde.insert(archivo, {*r, QDateTime::currentDateTime()});
            }
        }))
        return *r;
    Contenido c;
    c.existe = c.sinRespuesta = true; // que no conteste no quiere decir que no esté
    return c;
}

Contenido contenidoDe(QByteArray datos)
{
    Contenido c;
    c.existe = c.legible = true;
    c.huella = huellaDe(datos);
    if (datos.startsWith(Bom)) {
        c.formato.bom = true;
        datos.remove(0, Bom.size());
    }
    QStringDecoder leer(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless | QStringDecoder::Flag::ConvertInitialBom);
    c.texto = leer(datos);
    c.utf8 = !leer.hasError();
    const auto crlf = c.texto.count(QLatin1String("\r\n"));
    c.formato.crlf = crlf > 0 && crlf * 2 >= c.texto.count(QLatin1Char('\n'));
    c.texto.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    return c;
}

QByteArray codificar(const QString &texto, const Formato &formato)
{
    QString s = texto;
    if (formato.crlf)
        s.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
    return (formato.bom ? Bom : QByteArray()) + s.toUtf8();
}

static bool escribirUnaVez(const QString &archivo, const QByteArray &datos, QString *error, const std::atomic_bool &dejado)
{
    const auto fallo = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    const QFileInfo info(archivo);
    if (info.exists() && !info.isWritable())
        return fallo(tr("El archivo es de solo lectura."));
    QSaveFile f(archivo);
    if (!f.open(QIODevice::WriteOnly))
        return fallo(motivo(f));
    if (f.write(datos) != datos.size() || !f.flush()) {
        const QString m = motivo(f);
        f.cancelWriting();
        return fallo(m);
    }
    if (dejado) { // la unidad ha tardado demasiado: mientras, puede haber cambiado
        f.cancelWriting();
        return fallo(red::mensaje());
    }
    if (!f.commit())
        return fallo(motivo(f));
    QFile leido(archivo);
    if (!leido.open(QIODevice::ReadOnly) || leido.readAll() != datos)
        return fallo(tr("Lo guardado no coincide con lo que hay en el disco."));
    return true;
}

static bool escribirYa(const QString &archivo, const QByteArray &datos, QString *error, const std::atomic_bool &dejado)
{
#ifdef Q_OS_WIN
    // El antivirus o el buscador de Windows pueden tener el archivo cogido un instante: se insiste un poco,
    // siempre que siga siendo el mismo.
    const QFileInfo antes(archivo);
    (void)antes.exists(), (void)antes.size(), (void)antes.lastModified(); // que lo mire ahora, no luego
    for (int espera : {30, 60, 120, 240}) {
        if (escribirUnaVez(archivo, datos, error, dejado))
            return true;
        if (dejado)
            return false;
        QThread::msleep(espera);
        const QFileInfo ahora(archivo);
        if (ahora.exists() != antes.exists() || ahora.size() != antes.size() || ahora.lastModified() != antes.lastModified() || (antes.exists() && !ahora.isWritable()))
            return false;
    }
#endif
    return escribirUnaVez(archivo, datos, error, dejado);
}

// En una unidad de red, sin quedarse esperando para siempre.
static bool conPrisa(const QString &archivo, const QByteArray &datos, QString *error, bool (*que)(const QString &, const QByteArray &, QString *, const std::atomic_bool &))
{
    if (!red::lejos(archivo)) {
        const std::atomic_bool no{false};
        return que(archivo, datos, error, no);
    }
    struct Vuelta {
        bool bien = false;
        QString error;
    };
    const auto v = std::make_shared<Vuelta>();
    const int ms = int(qMin(qsizetype(20000), 4000 + datos.size() / 100)); // una lenta también tiene que poder
    if (!red::hacer(archivo, [v, archivo, datos, que](const std::atomic_bool &dejado) { v->bien = que(archivo, datos, &v->error, dejado); }, ms)) {
        if (error)
            *error = red::mensaje();
        return false;
    }
    if (error && !v->bien)
        *error = v->error;
    return v->bien;
}

bool escribirSeguro(const QString &archivo, const QByteArray &datos, QString *error)
{
    return conPrisa(archivo, datos, error, escribirYa);
}

static bool crearYa(const QString &archivo, const QByteArray &datos, QString *error, const std::atomic_bool &dejado)
{
    const auto fallo = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (!QDir().mkpath(QFileInfo(archivo).absolutePath()))
        return fallo(tr("No se puede crear la carpeta."));
    if (dejado)
        return fallo(red::mensaje());
    QFile f(archivo);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return fallo(QFile::exists(archivo) ? tr("Ya existe una nota con ese nombre.") : motivo(f));
    if (f.write(datos) != datos.size() || !f.flush()) {
        const QString m = motivo(f);
        f.remove(); // es nuestro y está a medias
        return fallo(m);
    }
    return true;
}

bool crearArchivo(const QString &archivo, const QByteArray &datos, QString *error)
{
    return conPrisa(archivo, datos, error, crearYa);
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
// Qt se rinde si no puede crear una papelera en el mismo disco (otra partición, NTFS, red…).
// La norma de freedesktop permite usar la personal, copiando el archivo: es la que enseña Dolphin.

// Copia un archivo o una carpeta y comprueba lo copiado. No sigue enlaces simbólicos: si hay alguno, no copia.
static bool copiarTodo(const QString &desde, const QString &hasta)
{
    const QFileInfo info(desde);
    if (info.isSymLink())
        return false;
    if (!info.isDir()) {
        if (!QFile::copy(desde, hasta))
            return false;
        QFile a(desde), b(hasta);
        if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly) || a.size() != b.size())
            return false;
        while (!a.atEnd())
            if (const QByteArray trozo = a.read(1 << 20); trozo.isEmpty() || trozo != b.read(1 << 20))
                return false;
        return true;
    }
    if (!QDir().mkdir(hasta))
        return false;
    const auto dentro = QDir(desde).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &e : dentro)
        if (!copiarTodo(e.filePath(), hasta + QLatin1Char('/') + e.fileName()))
            return false;
    return true;
}

static bool quitarTodo(const QString &que)
{
    return QFileInfo(que).isDir() ? QDir(que).removeRecursively() : QFile::remove(que);
}

static bool aLaPapeleraPersonal(const QString &archivo)
{
    const QFileInfo info(archivo);
    if (!info.exists())
        return false;
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
    const QFileDevice::Permissions soloYo = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    for (const char *c : {"", "/files", "/info"}) {
        const QString carpeta = base + QLatin1String(c);
        if (!QFileInfo::exists(carpeta) && !(QDir().mkpath(carpeta) && QFile::setPermissions(carpeta, soloYo)))
            return false;
    }
    for (int i = 1; i < 1000; ++i) {
        const QString nombre = i == 1 ? info.fileName()
            : info.isDir() || info.suffix().isEmpty() ? QStringLiteral("%1 %2").arg(info.fileName()).arg(i)
                           : QStringLiteral("%1 %2.%3").arg(info.completeBaseName()).arg(i).arg(info.suffix());
        // La ficha se crea primero y sin pisar: así reserva el nombre.
        QFile ficha(base + QStringLiteral("/info/") + nombre + QStringLiteral(".trashinfo"));
        if (!ficha.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (ficha.exists())
                continue;
            return false;
        }
        const QByteArray texto = "[Trash Info]\nPath=" + QUrl::toPercentEncoding(info.absoluteFilePath(), "/")
            + "\nDeletionDate=" + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")).toLatin1() + "\n";
        const QString destino = base + QStringLiteral("/files/") + nombre;
        if (QFileInfo::exists(destino)) {
            ficha.remove();
            continue;
        }
        const bool copiado = ficha.write(texto) == texto.size() && ficha.flush() && copiarTodo(archivo, destino);
        if (copiado) {
            quitarTodo(archivo);
            return !QFileInfo::exists(archivo); // si algo se resiste, queda también en la papelera
        }
        quitarTodo(destino);
        ficha.remove();
        return false;
    }
    return false;
}
#endif

bool aLaPapelera(const QString &archivo)
{
    if (QFile::moveToTrash(archivo))
        return true;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return aLaPapeleraPersonal(archivo);
#else
    return false;
#endif
}

QString limpiarRuta(const QString &escrita)
{
    static const QRegularExpression malos(QStringLiteral(R"([\\:*?"<>|^\[\]\x00-\x1f])"));
    static const QRegularExpression reservados(QStringLiteral(R"(\A(con|prn|aux|nul|com\d|lpt\d)(\..*)?\z)"),
                                               QRegularExpression::CaseInsensitiveOption);
    QStringList partes;
    for (QString p : escrita.split(QLatin1Char('/'))) {
        p.replace(malos, QStringLiteral(" "));
        p = p.simplified();
        while (p.endsWith(QLatin1Char('.')) || p.endsWith(QLatin1Char(' ')))
            p.chop(1);
        while (p.startsWith(QLatin1Char('.')) || p.startsWith(QLatin1Char(' ')))
            p.remove(0, 1); // las que empiezan por punto quedarían ocultas
        if (p.isEmpty())
            continue;
        if (reservados.match(p).hasMatch())
            p += QLatin1Char('_');
        partes += p;
    }
    return partes.join(QLatin1Char('/'));
}
