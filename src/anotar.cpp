#include "anotar.h"

#include "notasdoc.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimeZone>

namespace anotar {
namespace {

QString reloj(qint64 s)
{
    const QString resto = QStringLiteral("%1").arg(s % 60, 2, 10, QLatin1Char('0'));
    if (s < 3600)
        return QStringLiteral("%1:%2").arg(s / 60, 2, 10, QLatin1Char('0')).arg(resto);
    return QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(resto);
}

qint64 segundoDe(const QString &ancla)
{
    static const QRegularExpression re(QStringLiteral("^t=(\\d+)"));
    const auto m = re.match(ancla);
    return m.hasMatch() ? m.captured(1).toLongLong() : -1;
}

QString limpio(const QString &texto)
{
    QStringList l = QString(texto).replace(QChar(0x2028), u'\n').replace(QChar(0x2029), u'\n').replace(u'\t', QLatin1String("    ")).split(u'\n');
    for (QString &x : l)
        while (!x.isEmpty() && x.back().isSpace())
            x.chop(1);
    while (!l.isEmpty() && l.first().isEmpty())
        l.removeFirst();
    while (!l.isEmpty() && l.last().isEmpty())
        l.removeLast();
    return l.join(u'\n');
}

} // namespace

QStringList nombres(const QString &carpeta)
{
    QStringList n{QStringLiteral("Sin categoría"), QStringLiteral("Idea clave"), QStringLiteral("Definición"), QStringLiteral("Duda"),
                  QStringLiteral("Ejemplo"), QStringLiteral("Acción"), QStringLiteral("Cita"), QStringLiteral("Libre 7"), QStringLiteral("Libre 8")};
    QFile f(carpeta + QStringLiteral("/categorias.md"));
    if (!carpeta.isEmpty() && f.open(QIODevice::ReadOnly)) {
        static const QRegularExpression re(QStringLiteral("^\\s*\\|\\s*([0-8])\\s*\\|\\s*([^|]*?)\\s*\\|"));
        for (const QString &l : QString::fromUtf8(f.readAll()).split(u'\n'))
            if (const auto m = re.match(l); m.hasMatch() && !m.captured(2).isEmpty())
                n[m.captured(1).toInt()] = m.captured(2);
    }
    return n;
}

QString audio(const QString &previo, const Audio &a, QString *error)
{
    notasdoc::Documento d;
    const bool hay = !previo.trimmed().isEmpty();
    if (hay && notasdoc::leer(previo, d) != notasdoc::Bien) {
        if (error)
            *error = QStringLiteral("El archivo de notas que hay no es del formato común: no se toca.");
        return {};
    }
    const QString ahora = a.ahora.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    const qint64 segundo = qMax<qint64>(0, a.ms) / 1000;

    QSet<QString> usados;
    for (const notasdoc::Nota &n : std::as_const(d.notas))
        usados.insert(n.id);
    for (const notasdoc::Seccion &s : std::as_const(d.secciones))
        usados.insert(s.id);
    for (auto it = d.cab.borradas.cbegin(); it != d.cab.borradas.cend(); ++it)
        usados.insert(it.key());

    notasdoc::Nota n;
    n.ancla = QStringLiteral("t=%1").arg(segundo);
    n.etiqueta = reloj(segundo);
    n.titulo = a.titulo.simplified();
    n.nota = limpio(a.texto);
    n.cat = qBound(0, a.cat, 8);
    n.o = QStringLiteral("doctextplus");
    n.m = ahora;
    n.id = notasdoc::idDe(n, &usados);

    notasdoc::Documento uno;
    uno.cab.tipo = QStringLiteral("audio");
    uno.cab.titulo = a.archivo.left(a.archivo.lastIndexOf(u'.') > 0 ? a.archivo.lastIndexOf(u'.') : a.archivo.size());
    uno.cab.fuente = hay && !d.cab.fuente.isEmpty() ? d.cab.fuente : a.archivo;
    if (a.duracion > 0)
        uno.cab.duracion = QString::number(a.duracion / 1000);
    const QStringList nn = nombres({});
    for (int i = 1; i <= 6; ++i)
        uno.cab.categorias.insert(QString::number(i), nn[i]);
    uno.cab.app = QStringLiteral("DOCTextPlus");
    uno.cab.actualizado = a.ahora.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss'Z'"));
    uno.titulo = uno.cab.titulo;
    uno.notas = {n};
    const QString entero = notasdoc::escribir(uno);
    if (!hay)
        return entero;

    const QString titulo = QStringLiteral("\n# ");
    const qsizetype t = entero.indexOf(titulo), cuerpo = entero.indexOf(QStringLiteral("\n\n"), t + titulo.size());
    const QStringList suyas = entero.mid(cuerpo + 2).chopped(1).split(u'\n');

    QStringList l = QString(previo).replace(QLatin1String("\r\n"), QLatin1String("\n")).split(u'\n');
    // Delante de la primera de las de arriba que vaya más tarde; si ninguna, al final.
    int donde = -1;
    for (const notasdoc::Nota &x : std::as_const(d.notas))
        if (x.padre.isEmpty() && segundoDe(x.ancla) > segundo) {
            donde = x.linea;
            break;
        }
    if (donde >= 0) {
        for (int k = 0; k < suyas.size(); ++k)
            l.insert(donde + k, suyas[k]);
    } else {
        while (!l.isEmpty() && l.last().trimmed().isEmpty())
            l.removeLast();
        // Seguida de las otras anotaciones; tras cualquier otra cosa, con un renglón en blanco.
        const bool seguida = !d.notas.isEmpty() && (l.last().startsWith(QLatin1Char(' ')) || l.last().startsWith(QLatin1String("- [")));
        if (!seguida)
            l += QString();
        l += suyas;
        l += QString();
    }
    // De la cabecera, quién y cuándo.
    for (int k = 1; k < l.size() && l[k] != QLatin1String("---"); ++k) {
        if (l[k].startsWith(QLatin1String("app:")))
            l[k] = QStringLiteral("app: \"DOCTextPlus\"");
        else if (l[k].startsWith(QLatin1String("actualizado:")))
            l[k] = QStringLiteral("actualizado: ") + uno.cab.actualizado;
    }
    return l.join(u'\n');
}

} // namespace anotar
