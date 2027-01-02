#include "anotar.h"

#include "notasdoc.h"

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimeZone>

#include <functional>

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

namespace {

QString hora(const QDateTime &d) { return d.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss'Z'")); }
int paginaDe(const QString &ancla)
{
    static const QRegularExpression re(QStringLiteral("^(?:page=|L)(\\d+)"));
    const auto m = re.match(ancla);
    return m.hasMatch() ? m.captured(1).toInt() : -1;
}
QString sinCortes(QString s)
{
    static const QRegularExpression re(QStringLiteral("[\\s\\-\\x{2010}\\x{2011}\\x{00AD}]+"));
    return s.remove(re);
}

// Un archivo de notas sin ninguna todavía.
notasdoc::Documento nuevo(const QString &tipo, const QString &archivo, const QDateTime &ahora)
{
    notasdoc::Documento d;
    d.cab.tipo = tipo;
    d.cab.titulo = archivo.left(archivo.lastIndexOf(u'.') > 0 ? archivo.lastIndexOf(u'.') : archivo.size());
    d.cab.fuente = archivo;
    const QStringList nn = nombres({});
    for (int i = 1; i <= 6; ++i)
        d.cab.categorias.insert(QString::number(i), nn[i]);
    d.cab.app = QStringLiteral("DOCTextPlus");
    d.cab.actualizado = hora(ahora);
    d.titulo = d.cab.titulo;
    return d;
}

// Las líneas de lo que va detrás del título.
QStringList lineasDe(const notasdoc::Documento &d)
{
    const QString entero = notasdoc::escribir(d), titulo = QStringLiteral("\n# ");
    const qsizetype t = entero.indexOf(titulo), cuerpo = entero.indexOf(QStringLiteral("\n\n"), t + titulo.size());
    return entero.mid(cuerpo + 2).chopped(1).split(u'\n');
}

// Lo que va detrás de cada cosa: «true» si va después de lo nuevo.
using DespuesNota = std::function<bool(const notasdoc::Nota &)>;
using DespuesSeccion = std::function<bool(const notasdoc::Seccion &)>;

// Pone la anotación en su sitio: en la última sección que empieza antes, delante de la primera que va después.
QString meter(const QString &texto, notasdoc::Nota n, const Escrito &e, const DespuesNota &trasNota, const DespuesSeccion &trasSeccion)
{
    notasdoc::Documento d;
    notasdoc::leer(texto, d);
    QSet<QString> usados;
    for (const notasdoc::Nota &x : std::as_const(d.notas))
        usados.insert(x.id);
    for (const notasdoc::Seccion &x : std::as_const(d.secciones))
        usados.insert(x.id);
    for (auto it = d.cab.borradas.cbegin(); it != d.cab.borradas.cend(); ++it)
        usados.insert(it.key());
    n.titulo = e.titulo.simplified();
    n.nota = limpio(e.texto);
    n.cat = qBound(0, e.cat, 8);
    n.o = QStringLiteral("doctextplus");
    n.m = e.ahora.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    n.id = notasdoc::idDe(n, &usados);
    notasdoc::Documento uno;
    uno.cab.fuente = d.cab.fuente;
    uno.titulo = QStringLiteral("x");
    uno.notas = {n};
    const QStringList suyas = lineasDe(uno);

    int sec = -1;
    for (int k = 0; k < d.secciones.size(); ++k)
        if (!trasSeccion(d.secciones[k]))
            sec = k;
    QStringList l = texto.split(u'\n');
    int donde = -1;
    bool hay = false;
    for (const notasdoc::Nota &x : std::as_const(d.notas)) {
        if (!x.padre.isEmpty() || qMax(x.sec, -1) != sec)
            continue;
        hay = true;
        if (trasNota(x)) {
            donde = x.linea;
            break;
        }
    }
    if (donde >= 0) {
        for (int k = 0; k < suyas.size(); ++k)
            l.insert(donde + k, suyas[k]);
    } else {
        // Al final de su sección.
        const int fin = sec + 1 < d.secciones.size() ? d.secciones[sec + 1].linea : int(l.size());
        int k = fin;
        while (k > 0 && l[k - 1].trimmed().isEmpty())
            --k;
        l.remove(k, fin - k);
        // Seguida de las otras anotaciones; tras cualquier otra cosa, con un renglón en blanco.
        QStringList trozo = suyas;
        if (!(hay && (l[k - 1].startsWith(u' ') || l[k - 1].startsWith(QLatin1String("- [")))))
            trozo.prepend(QString());
        trozo += QString();
        for (int j = 0; j < trozo.size(); ++j)
            l.insert(k + j, trozo[j]);
    }
    // De la cabecera, quién y cuándo.
    for (int k = 1; k < l.size() && l[k] != QLatin1String("---"); ++k) {
        if (l[k].startsWith(QLatin1String("app:")))
            l[k] = QStringLiteral("app: \"DOCTextPlus\"");
        else if (l[k].startsWith(QLatin1String("actualizado:")))
            l[k] = QStringLiteral("actualizado: ") + hora(e.ahora);
    }
    return l.join(u'\n');
}

// Lo que hay, listo para añadirle; vacío si no es de los nuestros.
QString base(const QString &previo, const notasdoc::Documento &vacio, QString *error)
{
    if (previo.trimmed().isEmpty())
        return notasdoc::escribir(vacio);
    notasdoc::Documento d;
    if (notasdoc::leer(previo, d) != notasdoc::Bien) {
        if (error)
            *error = QStringLiteral("El archivo de notas que hay no es del formato común: no se toca.");
        return {};
    }
    return QString(previo).replace(QLatin1String("\r\n"), QLatin1String("\n"));
}

} // namespace

QString audio(const QString &previo, const Audio &a, QString *error)
{
    notasdoc::Documento vacio = nuevo(QStringLiteral("audio"), a.archivo, a.ahora);
    if (a.duracion > 0)
        vacio.cab.duracion = QString::number(a.duracion / 1000);
    const QString t = base(previo, vacio, error);
    if (t.isEmpty())
        return {};
    const qint64 segundo = qMax<qint64>(0, a.ms) / 1000;
    notasdoc::Nota n;
    n.ancla = QStringLiteral("t=%1").arg(segundo);
    n.etiqueta = reloj(segundo);
    return meter(t, n, a, [&](const notasdoc::Nota &x) { return segundoDe(x.ancla) > segundo; }, [&](const notasdoc::Seccion &x) { return segundoDe(x.ancla) > segundo; });
}

QString documento(const QString &previo, const Sitio &p, QString *error)
{
    notasdoc::Documento vacio = nuevo(p.esTexto ? QStringLiteral("texto") : QStringLiteral("pdf"), p.archivo, p.ahora);
    if (p.conIndice)
        vacio.cab.estructura = QStringLiteral("indice");
    QString t = base(previo, vacio, error);
    if (t.isEmpty())
        return {};
    const QString cita = p.cita.simplified();
    notasdoc::Documento d;
    notasdoc::leer(t, d);
    if (!cita.isEmpty())
        for (const notasdoc::Nota &x : std::as_const(d.notas))
            if (paginaDe(x.ancla) == p.pagina && sinCortes(x.cita) == sinCortes(cita)) {
                if (error)
                    *error = QStringLiteral("Ese texto ya está anotado.");
                return {};
            }
    const auto trasSeccion = [&](const notasdoc::Seccion &x) {
        const int q = paginaDe(x.ancla);
        if (p.esTexto)
            return p.seccionesDebajo.contains(x.titulo.simplified());
        return q > p.pagina || (q == p.pagina && p.seccionesDebajo.contains(x.titulo.simplified()));
    };
    // Los capítulos del índice que falten, cada uno en su sitio.
    for (const Capitulo &c : p.capitulos) {
        notasdoc::leer(t, d);
        int donde = -1;
        bool esta = false;
        for (const notasdoc::Seccion &x : std::as_const(d.secciones)) {
            const int q = paginaDe(x.ancla);
            esta = esta || ((q == c.pagina || (p.esTexto && !c.repetido)) && x.titulo.simplified() == c.titulo.simplified());
            if (donde < 0 && ((!p.esTexto && q > c.pagina) || trasSeccion(x)))
                donde = x.linea;
        }
        if (esta)
            continue;
        notasdoc::Seccion s;
        s.nivel = qBound(1, c.nivel, 3);
        s.titulo = c.titulo.simplified();
        s.ancla = (p.esTexto ? QStringLiteral("L%1") : QStringLiteral("page=%1")).arg(c.pagina);
        notasdoc::Documento uno;
        uno.cab.fuente = d.cab.fuente;
        uno.titulo = QStringLiteral("x");
        uno.secciones = {s};
        QStringList l = t.split(u'\n');
        if (donde < 0) {
            while (!l.isEmpty() && l.last().trimmed().isEmpty())
                l.removeLast();
            l += QStringList{QString(), lineasDe(uno).join(u'\n'), QString()};
        } else {
            l.insert(donde, QString());
            l.insert(donde, lineasDe(uno).join(u'\n'));
        }
        t = l.join(u'\n');
    }
    notasdoc::Nota n;
    n.ancla = (p.esTexto ? QStringLiteral("L%1") : QStringLiteral("page=%1")).arg(p.pagina);
    if (p.esTexto && p.hasta > p.pagina)
        n.ancla += QStringLiteral("-L%1").arg(p.hasta);
    n.etiqueta = (p.esTexto ? QStringLiteral("l. %1") : QStringLiteral("p. %1")).arg(p.pagina);
    n.cita = cita;
    return meter(t, n, p, [&](const notasdoc::Nota &x) {
        const int q = paginaDe(x.ancla);
        if (p.esTexto)
            return p.debajo.contains(x.id);
        return q > p.pagina || (q == p.pagina && p.debajo.contains(x.id));
    }, trasSeccion);
}

} // namespace anotar
