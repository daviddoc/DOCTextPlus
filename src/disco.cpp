#include "disco.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QStringDecoder>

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

} // namespace

QByteArray huellaDe(const QByteArray &datos)
{
    return QCryptographicHash::hash(datos, QCryptographicHash::Sha256);
}

Contenido leerNota(const QString &archivo)
{
    Contenido c;
    QFile f(archivo);
    c.existe = f.exists();
    if (!c.existe || !f.open(QIODevice::ReadOnly))
        return c;
    QByteArray datos = f.readAll();
    c.legible = f.error() == QFileDevice::NoError;
    if (!c.legible)
        return c;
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

bool escribirSeguro(const QString &archivo, const QByteArray &datos, QString *error)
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
    if (!f.commit())
        return fallo(motivo(f));
    QFile leido(archivo);
    if (!leido.open(QIODevice::ReadOnly) || leido.readAll() != datos)
        return fallo(tr("Lo guardado no coincide con lo que hay en el disco."));
    return true;
}

bool crearArchivo(const QString &archivo, const QByteArray &datos, QString *error)
{
    const auto fallo = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (!QDir().mkpath(QFileInfo(archivo).absolutePath()))
        return fallo(tr("No se puede crear la carpeta."));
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
