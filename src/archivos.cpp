// Lo de la bóveda que no son notas (adjuntos y archivos de texto) y las notas sueltas.
#include "boveda.h"
#include "red.h"
#include "externos.h"
#include "texto.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace {

QString nombreEn(const QString &ruta) { return ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1); }

QString carpetaDeSueltas()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/sueltas");
}

} // namespace

QString Boveda::claseDe(const QString &ruta) const
{
    if (esMarkdown(ruta))
        return QStringLiteral("nota");
    if (const QString t = tipoDeAdjunto(ruta); !t.isEmpty())
        return t;
    return esTextoPlano(ruta) ? QStringLiteral("texto") : QStringLiteral("otro");
}

QList<Editor *> Boveda::abiertosEn(const QString &ruta) const
{
    QList<Editor *> r;
    const QString entera = m_raiz + QLatin1Char('/') + ruta;
    for (Editor *e : m_sesion->documentos()->lista())
        if (e->ruta() == entera || e->ruta().startsWith(entera + QLatin1Char('/')))
            r += e;
    return r;
}

QString Boveda::anotacionesDe(const QString &ruta) const
{
    const QString a = ruta + QStringLiteral(".notas.md");
    return m_indice && !esCarpeta(ruta) && m_indice->numeroDe(a) >= 0 ? a : QString();
}

Mudanza Boveda::mudanzaDe(const QString &ruta, const QString &destino) const
{
    Mudanza m = [&] {
        if (!esOtro(ruta))
            return Mudanza(m_indice->rutas(), ruta, destino, m_raiz);
        const QString otro = m_indice->adjuntos.value(sinTildes(nombreEn(destino)));
        return Mudanza::deArchivo(m_indice->rutas(), ruta, destino, m_raiz, m_indice->adjuntos.value(sinTildes(nombreEn(ruta))) == ruta, otro.isEmpty() || otro == ruta);
    }();
    // Sus anotaciones van con él.
    if (const QString a = anotacionesDe(ruta); !a.isEmpty()) {
        m.anotaciones = int(m.antes.indexOf(a));
        m.despues[m.anotaciones] = destino + QStringLiteral(".notas.md");
        m.nombresDespues = Nombres(m.despues);
        m.fuenteAntes = nombreEn(ruta);
        m.fuenteDespues = nombreEn(destino);
    }
    return m;
}

// ---------- Adjuntar ----------

QString Boveda::enlaceA(const QString &ruta) const
{
    if (!m_indice)
        return {};
    if (const int n = m_indice->numeroDe(ruta); n >= 0)
        return QStringLiteral("[[") + m_indice->textoEnlace(n) + QStringLiteral("]]");
    return (tipoDeAdjunto(ruta).isEmpty() ? QStringLiteral("[[") : QStringLiteral("![[")) + m_indice->textoAdjunto(ruta) + QStringLiteral("]]");
}

QVariantMap Boveda::adjuntarCon(const QString &nota, const QStringList &nombres, const std::function<bool(int, const QString &, QString *)> &copiar)
{
    const auto fin = [](const QString &texto, int cuantos, const QString &error) {
        return QVariantMap{{QStringLiteral("texto"), texto}, {QStringLiteral("cuantos"), cuantos}, {QStringLiteral("error"), error}};
    };
    if (!m_indice || m_raiz.isEmpty() || esEjemplo() || notaDe(nota) < 0)
        return fin({}, 0, tr("Para adjuntar archivos hace falta una nota de una bóveda."));
    if (!m_escribible)
        return fin({}, 0, tr("La bóveda está abierta en solo lectura."));
    const QString junto = carpetaDe(nota).isEmpty() ? QString() : carpetaDe(nota) + QLatin1Char('/');
    QStringList puestos, fallos; // «puestos»: rutas en la bóveda
    for (int k = 0; k < nombres.size(); ++k) {
        if (nombres[k].startsWith(QLatin1Char('/'))) { // ya es de la bóveda: solo se enlaza
            puestos += nombres[k].mid(1);
            continue;
        }
        const auto punto = nombres[k].lastIndexOf(QLatin1Char('.'));
        const QString base = punto > 0 ? nombres[k].left(punto) : nombres[k], ext = punto > 0 ? nombres[k].mid(punto) : QString();
        QString error = tr("Ya hay demasiados con ese nombre."), ruta;
        for (int i = 1; i < 1000; ++i) {
            const QString suyo = QString(base).replace(QRegularExpression(QStringLiteral("[/#]")), QStringLiteral(" ")) + (i > 1 ? QStringLiteral(" %1").arg(i) : QString()) + ext;
            if (const QString e = destinoValido(junto + QStringLiteral("adjuntos/") + suyo, &ruta); !e.isEmpty()) {
                error = e;
                break;
            }
            if (red::existe(m_raiz + QLatin1Char('/') + ruta))
                continue;
            error.clear();
            if (copiar(k, m_raiz + QLatin1Char('/') + ruta, &error))
                puestos += ruta;
            else if (error.isEmpty())
                error = tr("no se ha podido copiar");
            break;
        }
        if (!error.isEmpty())
            fallos += QStringLiteral("«%1»: %2").arg(nombres[k], error);
    }
    if (!puestos.isEmpty())
        ponerAlDia();
    QStringList lineas;
    for (const QString &r : std::as_const(puestos)) {
        if (!tipoDeAdjunto(r).isEmpty()) {
            lineas += enlaceA(r);
        } else if (notaDe(r) >= 0) {
            lineas += enlaceA(r);
        } else { // cualquier otra cosa, con un enlace normal desde la nota
            QString desde = QDir(QStringLiteral("/") + carpetaDe(nota)).relativeFilePath(QLatin1Char('/') + r);
            for (const auto &[a, b] : {std::pair{"%", "%25"}, {" ", "%20"}, {"(", "%28"}, {")", "%29"}, {"#", "%23"}})
                desde.replace(QLatin1String(a), QLatin1String(b));
            lineas += QStringLiteral("[%1](%2)").arg(nombreEn(r).remove(QRegularExpression(QStringLiteral("[\\[\\]]"))), desde);
        }
    }
    return fin(lineas.join(QLatin1Char('\n')), int(puestos.size()), fallos.isEmpty() ? QString() : tr("No se ha adjuntado %1").arg(fallos.join(QStringLiteral("; "))));
}

QVariantMap Boveda::adjuntar(const QStringList &archivos, const QString &nota)
{
    QStringList nombres;
    for (const QString &a : archivos) {
        const QString real = esDireccion(a) ? Externos::rutaReal(a) : QDir::cleanPath(QDir::fromNativeSeparators(a));
        const bool suyo = !m_raiz.isEmpty() && real.startsWith(m_raiz + QLatin1Char('/')) && red::esArchivo(real);
        nombres += suyo ? real.mid(m_raiz.size()) : Externos::nombre(a);
    }
    return adjuntarCon(nota, nombres, [&](int k, const QString &hasta, QString *error) { return Externos::copiar(archivos[k], hasta, error); });
}

QVariantMap Boveda::adjuntarImagen(const QString &nota)
{
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    // Si ya viene en PNG o JPG, tal cual; si no, se convierte.
    QByteArray datos;
    QString ext = QStringLiteral(".png");
    if (m && m->hasFormat(QStringLiteral("image/png"))) {
        datos = m->data(QStringLiteral("image/png"));
    } else if (m && m->hasFormat(QStringLiteral("image/jpeg"))) {
        datos = m->data(QStringLiteral("image/jpeg"));
        ext = QStringLiteral(".jpg");
    }
    const QImage imagen = datos.isEmpty() && m ? qvariant_cast<QImage>(m->imageData()) : QImage();
    const QString nombre = tr("Imagen pegada ") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")) + ext;
    return adjuntarCon(nota, {nombre}, [&](int, const QString &hasta, QString *error) {
        if (!datos.isEmpty())
            return crearArchivo(hasta, datos, error);
        return !imagen.isNull() && QDir().mkpath(QFileInfo(hasta).absolutePath()) && imagen.save(hasta, "PNG");
    });
}

// ---------- Notas sueltas ----------

QVariantMap Boveda::nuevaSuelta(const QString &texto)
{
    const QString base = tr("Sin título");
    QString error;
    for (int i = 1; i < 1000; ++i) {
        const QString nombre = i == 1 ? base : QStringLiteral("%1 %2").arg(base).arg(i);
        if (m_indice && !m_raiz.isEmpty() && !esEjemplo() && m_escribible) {
            const QString ruta = tr("Borradores/") + nombre;
            if (red::existe(m_raiz + QLatin1Char('/') + ruta + QStringLiteral(".md")))
                continue;
            return {{QStringLiteral("error"), crear(ruta, texto)}};
        }
        const QString archivo = carpetaDeSueltas() + QLatin1Char('/') + nombre + QStringLiteral(".md");
        if (QFileInfo::exists(archivo))
            continue;
        if (!crearArchivo(archivo, texto.toUtf8(), &error))
            return {{QStringLiteral("error"), error}};
        return {{QStringLiteral("ruta"), archivo}};
    }
    return {{QStringLiteral("error"), tr("Hay demasiadas notas sin título.")}};
}

bool Boveda::esSuelta(const QString &ruta) const { return ruta.startsWith(carpetaDeSueltas() + QLatin1Char('/')); }

QVariantList Boveda::sueltas()
{
    QVariantList r;
    const auto archivos = QDir(carpetaDeSueltas()).entryInfoList({QStringLiteral("*.md")}, QDir::Files, QDir::Time);
    for (const QFileInfo &a : archivos) {
        const Editor *e = m_sesion->documentos()->de(a.filePath());
        const QString texto = e ? e->texto() : leerTexto(a.filePath());
        if (texto.trimmed().isEmpty() && !m_sesion->abierta(a.filePath())) {
            QFile::remove(a.filePath());
            continue;
        }
        const QString s = nombreSugerido(texto);
        r += QVariantMap{{QStringLiteral("ruta"), a.filePath()}, {QStringLiteral("titulo"), s.isEmpty() ? a.completeBaseName() : s},
                         {QStringLiteral("fecha"), QLocale(QLocale::Spanish).toString(a.lastModified(), QStringLiteral("d MMM yyyy, H:mm"))}};
    }
    return r;
}

void Boveda::quitarSuelta(const QString &ruta)
{
    if (!esSuelta(ruta))
        return;
    if (Editor *e = m_sesion->documentos()->de(ruta))
        e->descartar();
    m_sesion->olvidar({ruta});
    QFile::remove(ruta);
}

QString Boveda::nombreSugerido(const QString &texto)
{
    static const QRegularExpression valla(QStringLiteral("^(```|~~~|---)")), titulo(QStringLiteral("^#{1,6}\\s+")), lista(QStringLiteral("^([-*+>]|\\d+[.)])\\s+")), incrustado(QStringLiteral("!?\\[\\[[^\\]]*\\.[A-Za-z0-9]{2,5}(\\|[^\\]]*)?\\]\\]")), malos(QStringLiteral("[\\\\/:*?\"<>|#^\\[\\]]"));
    for (const QString &l : texto.split(QLatin1Char('\n'))) {
        QString s = l.trimmed();
        if (s.isEmpty() || valla.match(s).hasMatch())
            continue;
        s.remove(titulo).remove(lista).remove(incrustado).remove(malos);
        if (s = s.simplified(); !s.isEmpty() && s != QLatin1String("!"))
            return limpiarRuta(s.left(60));
    }
    return {};
}

QString Boveda::escribirEn(const QString &archivo, const QString &texto)
{
    const QString a = QDir::cleanPath(QDir::fromNativeSeparators(archivo));
    const bool dentro = !m_raiz.isEmpty() && !esEjemplo() && a.startsWith(m_raiz + QLatin1Char('/'));
    if (dentro && !m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    // Una nota abierta y sin guardar no se pisa por detrás.
    for (const Editor *e : m_sesion->documentos()->lista())
        if (e->sinGuardar() && (e->ruta() == a || (dentro && e->ruta() == a.mid(m_raiz.size() + 1))))
            return tr("«%1» está abierta y sin guardar.").arg(e->titulo());
    QString error;
    if (!escribirSeguro(a, texto.toUtf8(), &error))
        return error;
    if (dentro)
        ponerAlDia();
    return {};
}
