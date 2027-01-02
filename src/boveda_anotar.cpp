#include "anotar.h"
#include "boveda.h"
#include "disco.h"
#include "externos.h"
#include "indice.h"
#include "notasdoc.h"
#include "sesion.h"
#include "texto.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

QStringList Boveda::nombresDeCategorias() const { return anotar::nombres(m_datos.carpeta()); }

static const QLatin1String COLA(".notas.md");
static QString carpetaAparte() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/anotaciones"); }

QStringList Boveda::archivosDeNotas() const
{
    QStringList r;
    if (m_indice)
        for (const Nota &n : m_indice->notas)
            if (n.ruta.endsWith(QLatin1String(".notas.md")))
                r += m_raiz + u'/' + n.ruta;
    for (const QFileInfo &f : QDir(carpetaAparte()).entryInfoList({QStringLiteral("*.notas.md")}, QDir::Files))
        r += f.filePath();
    return r;
}

// Al lado del documento; si no se puede (viene de una nube, o la carpeta no deja), en los datos del programa.
QString Boveda::rutaDeNotas(const QString &archivo) const
{
    if (archivo.isEmpty())
        return {};
    const QString real = esDireccion(archivo) ? Externos::rutaReal(archivo) : Externos::esCopia(archivo) ? QString() : archivo;
    if (!real.isEmpty()) {
        const QString al = real + COLA;
        if ((!m_raiz.isEmpty() && real.startsWith(m_raiz + u'/')) || QFileInfo::exists(al) || QFileInfo(QFileInfo(real).path()).isWritable())
            return al;
    }
    return carpetaAparte() + u'/' + Externos::nombre(archivo) + COLA;
}

bool Boveda::notasAparte(const QString &archivo) const { return rutaDeNotas(archivo).startsWith(carpetaAparte() + u'/'); }

QString Boveda::originalDe(const QString &notas) const
{
    if (!notas.endsWith(COLA))
        return notas;
    if (notas.startsWith(carpetaAparte() + u'/'))
        return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")).value(QStringLiteral("anotaciones-aparte/") + QFileInfo(notas).fileName().chopped(COLA.size())).toString();
    return notas.chopped(COLA.size());
}

// De dónde es lo que se guarda aparte: así se puede volver a él desde la lista.
void Boveda::recordarOriginal(const QString &archivo)
{
    if (!archivo.isEmpty() && notasAparte(archivo))
        QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")).setValue(QStringLiteral("anotaciones-aparte/") + Externos::nombre(archivo), archivo);
}

QVariantMap Boveda::anotarTexto(const QString &archivo, const QVariantMap &d, const QString &titulo, const QString &texto, int cat)
{
    const QString contenido = d.value(QStringLiteral("contenido")).toString(), nombre = Externos::nombre(archivo);
    const bool md = esMarkdown(nombre);
    const Localizador l(contenido);
    anotar::Sitio p;
    p.esTexto = true;
    int a = 0, b = 0; // en el texto
    if (d.contains(QStringLiteral("linea"))) { // desde la lectura: lo que se lee y por dónde
        p.cita = d.value(QStringLiteral("cita")).toString().simplified();
        const int linea = d.value(QStringLiteral("linea")).toInt();
        const auto t = l.tramo(QStringLiteral("L%1").arg(linea + 1), p.cita);
        a = t.first >= 0 ? t.first : l.inicioDe(linea);
        b = t.first >= 0 ? t.second : a;
    } else {
        a = qBound(0, d.value(QStringLiteral("desde")).toInt(), int(contenido.size()));
        b = qBound(a, d.value(QStringLiteral("hasta")).toInt(), int(contenido.size()));
        while (a < b && contenido[a].isSpace())
            ++a;
        while (b > a && contenido[b - 1].isSpace())
            --b;
        const QString trozo = contenido.mid(a, b - a);
        p.cita = md ? citaDeMarkdown(trozo) : trozo.simplified();
    }
    p.titulo = titulo;
    p.texto = texto;
    p.cat = cat;
    p.ahora = QDateTime::currentDateTimeUtc();
    p.archivo = nombre;
    const int linea = l.lineaDe(a);
    p.pagina = linea + 1;
    p.hasta = b > a ? l.lineaDe(b - 1) + 1 : p.pagina;
    QList<Encabezado> titulos;
    if (md) {
        Nota n;
        QStringList etiquetas;
        analizarNota(contenido, n, etiquetas);
        for (Encabezado e : std::as_const(n.encabezados))
            if (e.nivel <= 3) {
                e.texto = citaDeMarkdown(e.texto);
                titulos += e;
            }
        p.conIndice = !titulos.isEmpty();
    }
    const auto repetido = [&](const QString &t) { return std::count_if(titulos.cbegin(), titulos.cend(), [&](const Encabezado &e) { return e.texto == t; }) > 1; };
    int en = -1;
    for (int i = 0; i < titulos.size(); ++i) {
        if (titulos[i].linea <= linea)
            en = i;
        else if (!repetido(titulos[i].texto))
            p.seccionesDebajo.insert(titulos[i].texto);
    }
    for (int i = en, tope = 9; i >= 0; --i)
        if (titulos[i].nivel < tope) {
            tope = titulos[i].nivel;
            p.capitulos.prepend({titulos[i].texto, titulos[i].nivel, titulos[i].linea + 1, repetido(titulos[i].texto)});
        }
    return escribirNotas(archivo, [p, l, linea, a, titulos](const QString &previo, QString *error) mutable {
        notasdoc::Documento doc;
        if (!previo.trimmed().isEmpty() && notasdoc::leer(previo, doc) == notasdoc::Bien) {
            // Dónde está ahora cada una: las líneas han podido moverse.
            for (const notasdoc::Nota &n : std::as_const(doc.notas)) {
                static const QRegularExpression re(QStringLiteral("^L(\\d+)"));
                const auto t = n.cita.isEmpty() ? std::pair<int, int>{-1, -1} : l.tramo(n.ancla, n.cita);
                const int donde = t.first >= 0 ? t.first : l.inicioDe(re.match(n.ancla).captured(1).toInt() - 1);
                if (t.first == a && !p.cita.isEmpty() && n.cita == p.cita) {
                    if (error)
                        *error = QStringLiteral("Ese texto ya está anotado.");
                    return QString();
                }
                if (donde > a)
                    p.debajo.insert(n.id);
            }
            // Las secciones que ya no están en el texto, por la línea que tenían.
            for (const notasdoc::Seccion &x : std::as_const(doc.secciones)) {
                const bool esta = std::any_of(titulos.cbegin(), titulos.cend(), [&](const Encabezado &e) { return e.texto == x.titulo.simplified(); });
                static const QRegularExpression re(QStringLiteral("^L(\\d+)"));
                if (!esta && re.match(x.ancla).captured(1).toInt() > linea + 1)
                    p.seccionesDebajo.insert(x.titulo.simplified());
            }
        }
        return anotar::documento(previo, p, error);
    });
}

QVariantMap Boveda::anotarAudio(const QString &archivo, qint64 ms, qint64 duracion, const QString &titulo, const QString &texto, int cat)
{
    anotar::Audio a;
    a.titulo = titulo;
    a.texto = texto;
    a.cat = cat;
    a.ahora = QDateTime::currentDateTimeUtc();
    a.archivo = Externos::nombre(archivo);
    a.ms = ms;
    a.duracion = duracion;
    return escribirNotas(archivo, [a](const QString &previo, QString *error) { return anotar::audio(previo, a, error); });
}

QVariantMap Boveda::anotarPdf(const QString &archivo, const QVariantMap &d, const QString &titulo, const QString &texto, int cat)
{
    anotar::Sitio p;
    p.titulo = titulo;
    p.texto = texto;
    p.cat = cat;
    p.ahora = QDateTime::currentDateTimeUtc();
    p.archivo = Externos::nombre(archivo);
    p.cita = d.value(QStringLiteral("cita")).toString();
    p.pagina = d.value(QStringLiteral("pagina")).toInt();
    p.conIndice = d.value(QStringLiteral("conIndice")).toBool();
    for (const QVariant &c : d.value(QStringLiteral("capitulos")).toList()) {
        const QVariantMap m = c.toMap();
        p.capitulos += anotar::Capitulo{m.value(QStringLiteral("titulo")).toString(), m.value(QStringLiteral("nivel")).toInt(), m.value(QStringLiteral("pagina")).toInt()};
    }
    for (const QString &x : d.value(QStringLiteral("debajo")).toStringList())
        p.debajo.insert(x);
    for (const QString &x : d.value(QStringLiteral("seccionesDebajo")).toStringList())
        p.seccionesDebajo.insert(x.simplified());
    return escribirNotas(archivo, [p](const QString &previo, QString *error) { return anotar::documento(previo, p, error); });
}

// «anotado»: de lo que hay (o nada) a lo que tiene que quedar; vacío y el porqué, si no se puede.
QVariantMap Boveda::escribirNotas(const QString &archivo, const std::function<QString(const QString &, QString *)> &anotado)
{
    const auto no = [](const QString &porque) { return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("mensaje"), porque}}; };
    const QString destino = rutaDeNotas(archivo);
    recordarOriginal(archivo);
    if (notasAparte(archivo))
        QDir().mkpath(QFileInfo(destino).path());
    const bool dentro = !m_raiz.isEmpty() && destino.startsWith(m_raiz + QLatin1Char('/'));
    if (dentro && !m_escribible)
        return no(tr("La bóveda está en solo lectura."));
    const QString ruta = dentro ? destino.mid(m_raiz.size() + 1) : destino;
    const auto bien = [&] { return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("destino"), destino}}; };
    QString error;

    if (Editor *e = m_sesion->documentos()->de(ruta)) { // abierta: se cambia lo que se ve
        if (e->soloLectura() || e->conflicto() || e->borradaFuera())
            return no(tr("No se puede escribir en sus notas."));
        const QString nuevo = anotado(e->texto(), &error);
        if (nuevo.isEmpty())
            return no(error);
        e->cambiarTexto(nuevo);
        if (!e->dejar() || e->sinGuardar())
            return no(tr("Queda anotado en su pestaña, sin guardar."));
        return bien();
    }
    if (!QFileInfo::exists(destino)) {
        const QString nuevo = anotado({}, &error);
        if (nuevo.isEmpty() || !crearArchivo(destino, nuevo.toUtf8(), &error))
            return no(error);
        if (dentro)
            ponerAlDia();
        return bien();
    }
    const Contenido c = leerNota(destino);
    if (!c.legible || !c.utf8 || huellaDe(codificar(c.texto, c.formato)) != c.huella)
        return no(tr("No se puede escribir en sus notas."));
    const QString nuevo = anotado(c.texto, &error);
    if (nuevo.isEmpty())
        return no(error);
    if (dentro && m_historial && !m_historial->anotar(ruta, c.texto, true))
        return no(tr("No se ha podido guardar su versión anterior."));
    if (!escribirSeguro(destino, codificar(nuevo, c.formato), &error))
        return no(error);
    if (dentro)
        ponerAlDia();
    return bien();
}
