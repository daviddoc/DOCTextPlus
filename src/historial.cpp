#include "historial.h"
#include "disco.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace {

QString clave(const QString &s)
{
    return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
}

bool escribir(const QString &archivo, const QByteArray &datos)
{
    QDir().mkpath(QFileInfo(archivo).absolutePath());
    QSaveFile f(archivo);
    return f.open(QIODevice::WriteOnly) && f.write(datos) == datos.size() && f.commit();
}

QByteArray leerBytes(const QString &archivo, bool *bien = nullptr)
{
    QFile f(archivo);
    const bool si = f.open(QIODevice::ReadOnly);
    if (bien)
        *bien = si;
    return si ? f.readAll() : QByteArray();
}

QList<Historial::Version> listar(const QString &carpeta)
{
    QList<Historial::Version> salida;
    const auto archivos = QDir(carpeta).entryInfoList({QStringLiteral("*.v")}, QDir::Files);
    for (const QFileInfo &a : archivos) {
        bool bien = false;
        const qint64 ms = a.completeBaseName().toLongLong(&bien);
        if (bien)
            salida.append({a.filePath(), QDateTime::fromMSecsSinceEpoch(ms), a.size()});
    }
    std::sort(salida.begin(), salida.end(), [](const auto &x, const auto &y) { return x.fecha > y.fecha; });
    return salida;
}

} // namespace

Historial::Historial(const QString &base, const QString &boveda)
    : m_raiz(base + QStringLiteral("/historial/") + clave(boveda))
{
}

QString Historial::carpeta(const QString &ruta) const
{
    return m_raiz + QLatin1Char('/') + clave(ruta);
}

bool Historial::anotar(const QString &ruta, const QString &texto, bool siempre, const QDateTime &ahora)
{
    const QString c = carpeta(ruta);
    const auto previas = listar(c);
    if (!previas.isEmpty()) {
        if (!siempre && previas.first().fecha.secsTo(ahora) < 600)
            return true;
        bool bien = false;
        if (leer(previas.first().archivo, &bien) == texto && bien)
            return true;
    }
    qint64 ms = ahora.toMSecsSinceEpoch();
    while (QFile::exists(c + QStringLiteral("/%1.v").arg(ms)))
        ++ms;
    return escribir(c + QStringLiteral("/ruta.txt"), ruta.toUtf8())
        && escribir(c + QStringLiteral("/%1.v").arg(ms), qCompress(texto.toUtf8()));
}

QList<Historial::Version> Historial::versiones(const QString &ruta) const
{
    return listar(carpeta(ruta));
}

QStringList Historial::conHistorial() const
{
    QStringList salida;
    const auto carpetas = QDir(m_raiz).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &c : carpetas)
        if (!listar(c.filePath()).isEmpty())
            if (const QByteArray r = leerBytes(c.filePath() + QStringLiteral("/ruta.txt")); !r.isEmpty())
                salida += QString::fromUtf8(r);
    return salida;
}

QString Historial::leer(const QString &archivo, bool *bien)
{
    bool abierto = false;
    const QByteArray datos = leerBytes(archivo, &abierto);
    if (bien)
        *bien = abierto && datos.size() >= 4;
    // Un texto vacío se comprime en cuatro bytes a cero.
    return datos.size() > 4 ? QString::fromUtf8(qUncompress(datos)) : QString();
}

void Historial::mover(const QString &desde, const QString &hasta)
{
    const QString a = carpeta(desde), b = carpeta(hasta);
    if (a == b || !QDir(a).exists())
        return;
    if (QDir(b).exists()) { // ya hubo otra nota con ese nombre: se juntan
        for (const Version &v : listar(a))
            QFile::rename(v.archivo, b + QLatin1Char('/') + QFileInfo(v.archivo).fileName());
    } else {
        QDir().rename(a, b);
    }
    escribir(b + QStringLiteral("/ruta.txt"), hasta.toUtf8());
}

bool Historial::ponerRecuperacion(const QString &ruta, const QString &texto)
{
    const QString c = carpeta(ruta);
    return escribir(c + QStringLiteral("/ruta.txt"), ruta.toUtf8())
        && escribir(c + QStringLiteral("/recuperacion.r"), qCompress(texto.toUtf8()));
}

void Historial::quitarRecuperacion(const QString &ruta)
{
    QFile::remove(carpeta(ruta) + QStringLiteral("/recuperacion.r"));
}

QString Historial::recuperacion(const QString &ruta, bool *hay) const
{
    return leer(carpeta(ruta) + QStringLiteral("/recuperacion.r"), hay);
}

QStringList Historial::pendientes() const
{
    QStringList salida;
    QDirIterator it(m_raiz, {QStringLiteral("recuperacion.r")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        salida += QString::fromUtf8(leerBytes(it.fileInfo().absolutePath() + QStringLiteral("/ruta.txt")));
    }
    return salida;
}

void Historial::podar(const QDateTime &ahora, qint64 tope)
{
    QList<Version> quedan;
    qint64 total = 0;
    const auto carpetas = QDir(m_raiz).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &c : carpetas) {
        const auto lista = listar(c.filePath());
        QSet<QString> vistos;
        for (qsizetype i = 0; i < lista.size(); ++i) {
            const Version &v = lista[i];
            const qint64 dias = v.fecha.secsTo(ahora) / 86400;
            bool sobra = false;
            if (i > 0 && dias >= 1) { // la última de cada nota se queda siempre
                const QString tramo = dias < 30 ? v.fecha.toString(QStringLiteral("yyyyMMdd"))
                                                : QStringLiteral("s%1").arg(v.fecha.date().toJulianDay() / 7);
                sobra = dias > 183 || vistos.contains(tramo);
                vistos.insert(tramo);
            }
            if (sobra) {
                QFile::remove(v.archivo);
            } else {
                total += v.tamano;
                if (i > 0)
                    quedan.append(v);
            }
        }
    }
    std::sort(quedan.begin(), quedan.end(), [](const auto &x, const auto &y) { return x.fecha < y.fecha; });
    for (const Version &v : std::as_const(quedan)) {
        if (total <= tope)
            break;
        if (QFile::remove(v.archivo))
            total -= v.tamano;
    }
}
