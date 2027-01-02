#include "externos.h"
#include "texto.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QMimeDatabase>
#include <QDir>
#include <QPointer>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

Externos::Puente Externos::puente;

namespace {

Externos *elUnico = nullptr;
QHash<QString, bool> escribibles;
QHash<QString, QString> vistos; // dirección → nombre
QHash<QString, QString> traidos; // dirección → copia que espera a que se adjunte

QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}

#ifdef Q_OS_ANDROID
constexpr const char *Clase = "es/doc/doctextplus/Actividad";

QString falloJava()
{
    return QJniObject::callStaticObjectMethod(Clase, "fallo", "()Ljava/lang/String;").toString();
}

void avisar(JNIEnv *, jclass)
{
    if (elUnico)
        QMetaObject::invokeMethod(elUnico, &Externos::recoger, Qt::QueuedConnection);
}

QJniObject aBytes(const QByteArray &datos)
{
    QJniEnvironment env;
    const jbyteArray a = env->NewByteArray(jsize(datos.size()));
    env->SetByteArrayRegion(a, 0, jsize(datos.size()), reinterpret_cast<const jbyte *>(datos.constData()));
    return QJniObject::fromLocalRef(a);
}

bool leerJava(const QString &uri, QByteArray *datos)
{
    const QJniObject r = QJniObject::callStaticObjectMethod(Clase, "leer", "(Ljava/lang/String;)[B", QJniObject::fromString(uri).object<jstring>());
    if (!r.isValid())
        return false;
    QJniEnvironment env;
    const auto a = r.object<jbyteArray>();
    datos->resize(env->GetArrayLength(a));
    env->GetByteArrayRegion(a, 0, jsize(datos->size()), reinterpret_cast<jbyte *>(datos->data()));
    return true;
}

bool dejaJava(const QString &uri)
{
    return QJniObject::callStaticMethod<jboolean>(Clase, "deja", "(Ljava/lang/String;)Z", QJniObject::fromString(uri).object<jstring>());
}

bool escribirJava(const QString &uri, const QByteArray &datos, QString *error)
{
    const bool bien = QJniObject::callStaticMethod<jboolean>(Clase, "escribir", "(Ljava/lang/String;[B)Z",
                                                             QJniObject::fromString(uri).object<jstring>(), aBytes(datos).object<jbyteArray>());
    if (!bien && error)
        *error = Externos::tr("No se puede escribir en el archivo original (%1).").arg(falloJava());
    return bien;
}
#endif

} // namespace

// Nunca se destruye: si una nube no contesta, cerrar el programa no puede quedarse esperándola.
static QThreadPool *hilo()
{
    static QThreadPool *p = [] {
        auto *q = new QThreadPool;
        q->setMaxThreadCount(1);
        return q;
    }();
    return p;
}

std::shared_ptr<Encargo> encargar(std::function<std::function<void()>()> trabajo)
{
    auto e = std::make_shared<Encargo>();
    hilo()->start([e, trabajo = std::move(trabajo)] {
        e->m_fin = trabajo();
        e->m_hecho.release();
        QMetaObject::invokeMethod(qApp, [e] { e->entregar(); }, Qt::QueuedConnection);
    });
    return e;
}

void Encargo::entregar()
{
    if (m_entregado)
        return;
    m_entregado = true;
    const auto fin = std::move(m_fin);
    m_fin = nullptr;
    if (fin)
        fin();
}

bool Encargo::esperar(int ms)
{
    if (!m_entregado) {
        if (!m_hecho.tryAcquire(1, ms))
            return false;
        m_hecho.release();
        entregar();
    }
    return true;
}

bool terminarEncargos(int ms)
{
    return hilo()->waitForDone(ms);
}

bool esDireccion(const QString &ruta)
{
    return ruta.startsWith(QLatin1String("content://"));
}

bool esExterna(const QString &ruta)
{
    return esDireccion(ruta) || ruta.startsWith(QLatin1Char('/'))
        || (ruta.size() > 2 && ruta[1] == QLatin1Char(':') && ruta[2] == QLatin1Char('/')); // C:/
}

Contenido leerCualquiera(const QString &archivo)
{
    if (!esDireccion(archivo))
        return leerNota(archivo);
    QByteArray datos;
    if (Externos::puente.leer && Externos::puente.leer(archivo, &datos))
        return contenidoDe(datos);
    Contenido c;
    c.existe = true; // que no se deje leer no quiere decir que no esté
    return c;
}

bool escribirCualquiera(const QString &archivo, const QByteArray &datos, QString *error)
{
    if (!esDireccion(archivo))
        return escribirSeguro(archivo, datos, error);
    if (!Externos::puente.escribir || !Externos::puente.escribir(archivo, datos, error))
        return false;
    // La otra app puede decir que sí y no haberlo guardado bien.
    QByteArray leido;
    if (Externos::puente.leer(archivo, &leido) && leido == datos)
        return true;
    if (error)
        *error = Externos::tr("Lo guardado no coincide con lo que hay en el archivo original.");
    return false;
}

Externos::Externos(QObject *padre)
    : QObject(padre)
{
    elUnico = this;
#ifdef Q_OS_ANDROID
    puente = {leerJava, escribirJava, dejaJava};
    QJniEnvironment env;
    env.registerNativeMethods(Clase, {{"avisar", "()V", reinterpret_cast<void *>(avisar)}});
#endif
}

Externos::~Externos()
{
    if (elUnico == this)
        elUnico = nullptr;
}

bool Externos::android()
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

void Externos::apuntar(const QString &ruta, const QString &nombre, bool escribe)
{
    escribibles.insert(ruta, escribe);
    if (!esDireccion(ruta) || nombre.isEmpty())
        return;
    vistos.insert(ruta, nombre);
    // Las últimas: hacen falta otro día si queda algo sin guardar.
    QSettings a = ajustes();
    QStringList l = a.value(QStringLiteral("externos/nombres")).toStringList();
    const QString fila = ruta + QLatin1Char('\n') + nombre;
    l.removeAll(fila);
    l.prepend(fila);
    a.setValue(QStringLiteral("externos/nombres"), l.mid(0, 60));
}

QString Externos::nombre(const QString &ruta)
{
    if (!esDireccion(ruta))
        return ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1);
    if (const auto it = vistos.constFind(ruta); it != vistos.cend())
        return *it;
    const QStringList l = ajustes().value(QStringLiteral("externos/nombres")).toStringList();
    for (const QString &f : l)
        if (f.section(QLatin1Char('\n'), 0, 0) == ruta)
            return *vistos.insert(ruta, f.section(QLatin1Char('\n'), 1));
    const QString fin = QUrl::fromPercentEncoding(ruta.toUtf8());
    return fin.mid(fin.lastIndexOf(QLatin1Char('/')) + 1);
}

bool Externos::escribible(const QString &ruta)
{
    if (!esDireccion(ruta))
        return QFileInfo(ruta).isWritable();
    // Si la app se cerró y ha vuelto, se le pregunta a Android: el permiso puede seguir.
    if (const auto it = escribibles.constFind(ruta); it != escribibles.cend() && *it)
        return true;
    return puente.deja && *escribibles.insert(ruta, puente.deja(ruta));
}

QString Externos::rutaReal(const QString &direccion)
{
    // DOCFiles+ pone la ruta en la dirección; el selector de Android, el disco y la ruta.
    static const QString docfiles = QStringLiteral("content://es.doc.docfilesplus.work/storage/");
    static const QString android = QStringLiteral("content://com.android.externalstorage.documents/document/");
    if (direccion.startsWith(docfiles))
        return QStringLiteral("/storage/") + QUrl::fromPercentEncoding(direccion.mid(docfiles.size()).toUtf8());
    if (direccion.startsWith(android)) {
        const QString id = QUrl::fromPercentEncoding(direccion.mid(android.size()).toUtf8());
        const QString disco = id.section(QLatin1Char(':'), 0, 0), resto = id.section(QLatin1Char(':'), 1);
        return (disco == QLatin1String("primary") ? QStringLiteral("/storage/emulated/0/") : QStringLiteral("/storage/%1/").arg(disco)) + resto;
    }
    return {};
}

static QString carpetaDeCopias() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/abiertos"); }

bool Externos::esCopia(const QString &ruta) { return ruta.startsWith(carpetaDeCopias() + u'/'); }

void Externos::traer(const QString &direccion)
{
    const QString real = rutaReal(direccion);
    if (!real.isEmpty()) {
        QFile f(real);
        if (f.open(QIODevice::ReadOnly)) {
            emit abierta(real);
            return;
        }
    }
    const QString n = nombre(direccion);
    emit esperando(tr("Abriendo «%1»…").arg(n));
    const QString carpeta = carpetaDeCopias() + u'/' + QString::fromLatin1(QCryptographicHash::hash(direccion.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    encargar([direccion, carpeta, n, yo = QPointer<Externos>(this)]() -> std::function<void()> {
        // Las de hace más de una semana ya no hacen falta.
        for (const QFileInfo &f : QDir(carpetaDeCopias()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (f.filePath() != carpeta && f.lastModified().daysTo(QDateTime::currentDateTime()) > 7)
                QDir(f.filePath()).removeRecursively();
        const QString nueva = carpeta + QStringLiteral("/nueva.tmp"), suya = carpeta + u'/' + n;
        QFile::remove(nueva);
        QString error;
        bool bien = copiar(direccion, nueva, &error);
        if (bien) {
            QFile::remove(suya);
            bien = QFile::rename(nueva, suya);
        }
        return [yo, bien, suya, error, n] {
            if (!yo)
                return;
            if (bien)
                emit yo->abierta(suya);
            else
                emit yo->fallo(tr("No se puede abrir «%1». %2").arg(n, error));
        };
    });
}

QString Externos::titulo(const QString &ruta) const
{
    return nombreDeNota(esExterna(ruta) ? nombre(ruta) : ruta);
}

void Externos::recoger()
{
#ifdef Q_OS_ANDROID
    for (;;) {
        const QString s = QJniObject::callStaticObjectMethod(Clase, "tomar", "()Ljava/lang/String;").toString();
        if (s.isEmpty())
            return;
        const QJsonObject o = QJsonDocument::fromJson(s.toUtf8()).object();
        const QString tipo = o.value(QStringLiteral("tipo")).toString(), ruta = o.value(QStringLiteral("ruta")).toString();
        if (const QString e = o.value(QStringLiteral("error")).toString(); !e.isEmpty()) {
            emit fallo(e);
        } else if (tipo == QLatin1String("permiso")) {
            emit permiso(o.value(QStringLiteral("vale")).toBool());
        } else if (tipo == QLatin1String("adjuntos")) {
            QStringList rutas;
            for (const QJsonValue &v : o.value(QStringLiteral("rutas")).toArray()) {
                const QJsonObject a = v.toObject();
                const QString r = a.value(QStringLiteral("ruta")).toString();
                vistos.insert(r, a.value(QStringLiteral("nombre")).toString());
                rutas += r;
            }
            traerAdjuntos(rutas);
        } else if (tipo == QLatin1String("texto")) {
            emit texto(o.value(QStringLiteral("titulo")).toString(), o.value(QStringLiteral("texto")).toString());
        } else if (tipo == QLatin1String("carpeta")) {
            emit carpeta(ruta);
        } else if (tipo == QLatin1String("exportada")) {
            emit exportada(o.value(QStringLiteral("nombre")).toString());
        } else {
            apuntar(ruta, o.value(QStringLiteral("nombre")).toString(), o.value(QStringLiteral("escribe")).toBool());
            if (tipo == QLatin1String("guardada"))
                emit guardada(ruta);
            else if (const QString t = tipoDeAdjunto(nombre(ruta)); esDireccion(ruta) && (t == QLatin1String("pdf") || t == QLatin1String("audio")))
                traer(ruta);
            else
                emit abierta(ruta);
        }
    }
#endif
}

bool Externos::hayDocfiles() const
{
#ifdef Q_OS_ANDROID
    return QJniObject::callStaticMethod<jboolean>(Clase, "hayDocfiles", "()Z");
#else
    return false;
#endif
}

void Externos::elegirArchivo(int con)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "elegirArchivo", "(I)V", jint(con));
#else
    Q_UNUSED(con)
#endif
}

void Externos::elegirCarpeta()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "elegirCarpeta", "()V");
#endif
}

bool Externos::tienePermiso() const
{
#ifdef Q_OS_ANDROID
    return QJniObject::callStaticMethod<jboolean>(Clase, "tienePermiso", "()Z");
#else
    return true;
#endif
}

void Externos::pedirPermiso()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "pedirPermiso", "()V");
#endif
}

void Externos::guardarComo(const QString &nombre, const QString &texto)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "guardarComo", "(Ljava/lang/String;[B)V",
                                       QJniObject::fromString(nombre).object<jstring>(), aBytes(texto.toUtf8()).object<jbyteArray>());
#else
    Q_UNUSED(nombre)
    Q_UNUSED(texto)
#endif
}

void Externos::guardarArchivo(const QString &ruta, const QString &nombre)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "guardarArchivo", "(Ljava/lang/String;Ljava/lang/String;)V", QJniObject::fromString(ruta).object<jstring>(), QJniObject::fromString(nombre).object<jstring>());
#else
    Q_UNUSED(ruta)
    Q_UNUSED(nombre)
#endif
}

static bool copiarDireccion(const QString &de, const QString &hasta, QString *error)
{
    QString mal;
    QDir().mkpath(QFileInfo(hasta).absolutePath());
#ifdef Q_OS_ANDROID
    if (QJniObject::callStaticMethod<jboolean>(Clase, "copiar", "(Ljava/lang/String;Ljava/lang/String;)Z",
                                               QJniObject::fromString(de).object<jstring>(), QJniObject::fromString(hasta).object<jstring>()))
        return true;
    mal = falloJava();
#else
    QByteArray datos;
    QFile f(hasta);
    if (Externos::puente.leer && Externos::puente.leer(de, &datos) && f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(datos) == datos.size())
        return true;
    mal = Externos::tr("No se puede leer.");
#endif
    if (error)
        *error = mal;
    return false;
}

void Externos::traerAdjuntos(const QStringList &rutas)
{
    QStringList lejos;
    for (const QString &r : rutas)
        if (esDireccion(r) && !QFileInfo(rutaReal(r)).isFile())
            lejos += r;
    if (lejos.isEmpty()) {
        emit adjuntos(rutas);
        return;
    }
    const QString carpeta = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/adjuntos");
    QDir(carpeta).removeRecursively(); // lo de otras veces
    traidos.clear();
    const auto e = encargar([rutas, lejos, carpeta, quien = QPointer<Externos>(this)] {
        QHash<QString, QString> copias;
        for (qsizetype i = 0; i < lejos.size(); ++i) {
            const QString a = carpeta + QLatin1Char('/') + QString::number(i);
            if (copiarDireccion(lejos[i], a, nullptr))
                copias.insert(lejos[i], a);
        }
        return [rutas, copias, quien] {
            traidos = copias;
            if (quien)
                emit quien->adjuntos(rutas);
        };
    });
    if (!e->esperar(250))
        emit esperando(tr("Trayendo los archivos…"));
}

bool Externos::copiar(const QString &de, const QString &hasta, QString *error)
{
    const auto fallo = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (QFileInfo::exists(hasta))
        return fallo(tr("Ya existe un archivo con ese nombre."));
    if (!QDir().mkpath(QFileInfo(hasta).absolutePath()))
        return fallo(tr("No se puede crear la carpeta."));
    if (const QString copia = traidos.take(de); !copia.isEmpty() && QFile::rename(copia, hasta))
        return true;
    if (esDireccion(de))
        return copiarDireccion(de, hasta, error);
    if (!QFileInfo(de).isFile())
        return fallo(tr("No es un archivo."));
    QFile f(de);
    if (!f.copy(hasta))
        return fallo(f.errorString());
    if (QFileInfo(hasta).size() == QFileInfo(de).size())
        return true;
    QFile::remove(hasta); // es nuestro y está a medias
    return fallo(tr("No se ha copiado entero."));
}

#ifdef Q_OS_ANDROID
static QString mimeDe(const QString &nombre) { return QMimeDatabase().mimeTypeForFile(nombre, QMimeDatabase::MatchExtension).name(); }
#endif

bool Externos::abrirFuera(const QString &archivo)
{
#ifdef Q_OS_ANDROID
    return QJniObject::callStaticMethod<jboolean>(Clase, "abrirFuera", "(Ljava/lang/String;Ljava/lang/String;)Z",
                                                  QJniObject::fromString(archivo).object<jstring>(), QJniObject::fromString(mimeDe(archivo)).object<jstring>());
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(archivo));
#endif
}

void Externos::elegirAdjuntos()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "elegirAdjuntos", "()V");
#endif
}

void Externos::compartirTexto(const QString &titulo, const QString &texto)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "compartirTexto", "(Ljava/lang/String;Ljava/lang/String;)V",
                                       QJniObject::fromString(titulo).object<jstring>(), QJniObject::fromString(texto).object<jstring>());
#else
    Q_UNUSED(titulo)
    Q_UNUSED(texto)
#endif
}

void Externos::compartirCopia(const QString &nombre, const QString &texto)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "compartirCopia", "(Ljava/lang/String;Ljava/lang/String;[B)V", QJniObject::fromString(nombre).object<jstring>(),
                                       QJniObject::fromString(mimeDe(nombre)).object<jstring>(), aBytes(texto.toUtf8()).object<jbyteArray>());
#else
    Q_UNUSED(nombre)
    Q_UNUSED(texto)
#endif
}

void Externos::compartirArchivo(const QString &archivo)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>(Clase, "compartirArchivo", "(Ljava/lang/String;Ljava/lang/String;)V",
                                       QJniObject::fromString(archivo).object<jstring>(), QJniObject::fromString(mimeDe(archivo)).object<jstring>());
#else
    Q_UNUSED(archivo)
#endif
}
