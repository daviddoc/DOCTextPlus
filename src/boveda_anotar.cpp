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
    const auto no = [](const QString &porque) { return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("mensaje"), porque}}; };
    if (archivo.startsWith(QLatin1String("content:")))
        return no(tr("En este audio, abierto desde otra aplicación, no se puede escribir al lado."));
    const QString destino = archivo + QStringLiteral(".notas.md");
    const bool dentro = !m_raiz.isEmpty() && destino.startsWith(m_raiz + QLatin1Char('/'));
    if (dentro && !m_escribible)
        return no(tr("La bóveda está en solo lectura."));
    const QString ruta = dentro ? destino.mid(m_raiz.size() + 1) : destino;
    const anotar::Audio a{QFileInfo(archivo).fileName(), ms, duracion, titulo, texto, cat, QDateTime::currentDateTimeUtc()};
    const auto bien = [&] { return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("destino"), destino}}; };
    QString error;

    if (Editor *e = m_sesion->documentos()->de(ruta)) { // abierta: se cambia lo que se ve
        if (e->soloLectura() || e->conflicto() || e->borradaFuera())
            return no(tr("No se puede escribir en sus notas."));
        const QString nuevo = anotar::audio(e->texto(), a, &error);
        if (nuevo.isEmpty())
            return no(error);
        e->cambiarTexto(nuevo);
        if (!e->dejar() || e->sinGuardar())
            return no(tr("Queda anotado en su pestaña, sin guardar."));
        return bien();
    }
    if (!QFileInfo::exists(destino)) {
        const QString nuevo = anotar::audio({}, a, &error);
        if (nuevo.isEmpty() || !crearArchivo(destino, nuevo.toUtf8(), &error))
            return no(error);
        if (dentro)
            ponerAlDia();
        return bien();
    }
    const Contenido c = leerNota(destino);
    if (!c.legible || !c.utf8 || huellaDe(codificar(c.texto, c.formato)) != c.huella)
        return no(tr("No se puede escribir en sus notas."));
    const QString nuevo = anotar::audio(c.texto, a, &error);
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
