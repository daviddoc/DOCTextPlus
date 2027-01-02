#include "anotar.h"
#include "boveda.h"
#include "disco.h"
#include "sesion.h"

#include <QDir>
#include <QFileInfo>

QStringList Boveda::nombresDeCategorias() const { return anotar::nombres(m_datos.carpeta()); }

QStringList Boveda::archivosDeNotas() const
{
    QStringList r;
    if (m_indice)
        for (const Nota &n : m_indice->notas)
            if (n.ruta.endsWith(QLatin1String(".notas.md")))
                r += n.ruta;
    return r;
}

QString Boveda::archivoDeNotas(const QString &archivo) const
{
    const QString n = archivo + QStringLiteral(".notas.md");
    return !archivo.isEmpty() && !archivo.startsWith(QLatin1String("content:")) && QFileInfo(n).isFile() ? n : QString();
}

QVariantMap Boveda::anotarAudio(const QString &archivo, qint64 ms, qint64 duracion, const QString &titulo, const QString &texto, int cat)
{
    anotar::Audio a;
    a.titulo = titulo;
    a.texto = texto;
    a.cat = cat;
    a.ahora = QDateTime::currentDateTimeUtc();
    a.archivo = QFileInfo(archivo).fileName();
    a.ms = ms;
    a.duracion = duracion;
    return escribirNotas(archivo, [a](const QString &previo, QString *error) { return anotar::audio(previo, a, error); });
}

QVariantMap Boveda::anotarPdf(const QString &archivo, const QVariantMap &d, const QString &titulo, const QString &texto, int cat)
{
    anotar::Pdf p;
    p.titulo = titulo;
    p.texto = texto;
    p.cat = cat;
    p.ahora = QDateTime::currentDateTimeUtc();
    p.archivo = QFileInfo(archivo).fileName();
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
    return escribirNotas(archivo, [p](const QString &previo, QString *error) { return anotar::pdf(previo, p, error); });
}

// «anotado»: de lo que hay (o nada) a lo que tiene que quedar; vacío y el porqué, si no se puede.
QVariantMap Boveda::escribirNotas(const QString &archivo, const std::function<QString(const QString &, QString *)> &anotado)
{
    const auto no = [](const QString &porque) { return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("mensaje"), porque}}; };
    if (archivo.startsWith(QLatin1String("content:")))
        return no(tr("Abierto desde otra aplicación no se puede anotar: las notas van al lado del archivo."));
    const QString destino = archivo + QStringLiteral(".notas.md");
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
