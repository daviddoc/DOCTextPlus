#include "boveda.h"
#include "enlaces.h"
#include "texto.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QLocale>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QThreadPool>

#include <algorithm>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {

const QString Ejemplo = QStringLiteral(":/ejemplo");

// La última carpeta se apunta en los ajustes del programa, fuera de la bóveda.
QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}

void devolverMemoria()
{
#ifdef __GLIBC__
    malloc_trim(0); // lo usado al leer las notas vuelve al sistema
#endif
}

QString plural(int n, const QString &uno, const QString &varios)
{
    return QLocale(QLocale::Spanish).toString(n) + QLatin1Char(' ') + (n == 1 ? uno : varios);
}

QString conMarcas(const LineaEncontrada &l)
{
    QString s;
    int pos = 0;
    for (auto [a, largo] : l.marcas) {
        s += l.texto.mid(pos, a - pos).toHtmlEscaped();
        s += QStringLiteral("<font color=\"\uE000\"><b>") + l.texto.mid(a, largo).toHtmlEscaped() + QLatin1String("</b></font>");
        pos = a + largo;
    }
    return s + l.texto.mid(pos).toHtmlEscaped();
}

} // namespace

Boveda::Boveda(Sesion *sesion, QObject *padre)
    : QObject(padre)
    , m_sesion(sesion)
    , m_cancelarCarga(std::make_shared<std::atomic_bool>(false))
    , m_cancelarBusqueda(std::make_shared<std::atomic_bool>(false))
{
    m_calma.setSingleShot(true);
    m_calma.setInterval(800); // OneDrive suele traer varios archivos seguidos
    connect(&m_calma, &QTimer::timeout, this, &Boveda::refrescar);
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, this, [this] { m_calma.start(); });
    connect(m_sesion, &Sesion::guardada, this, [this](const QString &r) { releer({r}); });
    connect(m_sesion, &Sesion::cambiadaFuera, this, [this](const QString &r) { releer({r}); });
    connect(m_sesion, &Sesion::creada, this, [this] { refrescar(); });
    connect(m_sesion, &Sesion::cambioActual, this, [this] {
        emit cambioIndice();
        mostrarFicha();
        if (m_pendientes.removeAll(m_sesion->actual()->ruta()))
            emit cambioEstado();
    });
    connect(&m_arbol, &Arbol::cambioAbiertas, this, [this] {
        if (!esEjemplo() && !m_raiz.isEmpty())
            ajustes().setValue(QStringLiteral("abiertas/") + QString::fromLatin1(m_raiz.toUtf8().toHex()), m_arbol.abiertas());
    });
}

Boveda::~Boveda()
{
    *m_cancelarCarga = true;
    *m_cancelarBusqueda = true;
    QThreadPool::globalInstance()->waitForDone();
}

QString Boveda::nombre() const
{
    return m_raiz.isEmpty() ? QString() : esEjemplo() ? tr("Bóveda de ejemplo") : QDir(m_raiz).dirName();
}

void Boveda::ponerEstado(const QString &estado, const QString &error)
{
    m_estado = estado;
    m_error = error;
    emit cambioEstado();
}

void Boveda::ponerBuscando(bool si)
{
    if (m_buscando == si)
        return;
    m_buscando = si;
    emit cambioBuscando();
}

void Boveda::abrirInicial(const QString &argumento)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(argumento)
    abrirEjemplo();
#else
    if (!argumento.isEmpty())
        abrir(argumento);
    else if (const QString ultima = ajustes().value(QStringLiteral("boveda")).toString(); !ultima.isEmpty())
        abrir(ultima);
#endif
}

void Boveda::abrirEjemplo()
{
    cargar(Ejemplo);
}

void Boveda::abrir(const QString &carpeta)
{
    QString c = carpeta.trimmed();
    if (c.isEmpty())
        return;
    if (c == QLatin1String("~") || c.startsWith(QLatin1String("~/")))
        c.replace(0, 1, QDir::homePath());
    cargar(QDir(QDir::fromNativeSeparators(c)).absolutePath());
}

void Boveda::cargar(const QString &raiz)
{
    *m_cancelarCarga = true;
    *m_cancelarBusqueda = true;
    m_calma.stop();
    m_refrescando = m_otraVez = false;
    ponerBuscando(false);
    const auto cancelar = m_cancelarCarga = std::make_shared<std::atomic_bool>(false);
    m_resumen = tr("Leyendo…");
    ponerEstado(QStringLiteral("cargando"));

    QThreadPool::globalInstance()->start([this, raiz, cancelar] {
        auto indice = Indice::construir(raiz, *cancelar, [&](int hechas, int total) {
            QMetaObject::invokeMethod(this, [this, cancelar, hechas, total] {
                if (*cancelar)
                    return;
                m_resumen = tr("Leyendo %1 de %2…").arg(hechas).arg(total);
                emit cambioEstado();
            }, Qt::QueuedConnection);
        });
        QMetaObject::invokeMethod(this, [this, raiz, cancelar, indice] {
            if (*cancelar)
                return;
            if (!indice) {
                ponerResumen();
                ponerEstado(m_indice ? QStringLiteral("lista") : QString(), tr("No se puede leer la carpeta: %1").arg(raiz));
                return;
            }
            m_raiz = raiz;
            m_historial.reset();
            m_pendientes.clear();
            m_escribible = false;
            if (!esEjemplo()) {
                m_historial = std::make_shared<Historial>(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), raiz);
                QSettings a = ajustes();
                a.setValue(QStringLiteral("boveda"), raiz);
                m_escribible = a.value(QStringLiteral("escribir")).toStringList().contains(raiz);
                QThreadPool::globalInstance()->start([h = m_historial] { h->podar(); });
            }
            m_sesion->ponerBoveda(raiz, m_escribible, esEjemplo(), m_historial,
                                  [this](const QString &r) { return m_indice && m_indice->numeroDe(r) >= 0; });
            m_arbol.ponerAbiertas(esEjemplo() ? QStringList() : ajustes().value(QStringLiteral("abiertas/") + QString::fromLatin1(raiz.toUtf8().toHex())).toStringList());
            m_filtroNotas.clear();
            m_filtroEtiquetas.clear();
            m_consulta.clear();
            m_resultados.poner({});
            poner(indice);
            if (m_historial)
                for (const QString &r : m_historial->pendientes())
                    if (m_indice->numeroDe(r) >= 0)
                        m_pendientes += r;
            ponerEstado(QStringLiteral("lista"));
            emit abierta();
            m_sesion->restaurar();
            devolverMemoria();
        }, Qt::QueuedConnection);
    });
}

void Boveda::permitirEscribir(bool si)
{
    if (esEjemplo() || m_raiz.isEmpty() || si == m_escribible)
        return;
    if (!si && !m_sesion->atascada().isEmpty())
        return;
    m_escribible = si;
    QSettings a = ajustes();
    QStringList con = a.value(QStringLiteral("escribir")).toStringList();
    con.removeAll(m_raiz);
    if (si)
        con += m_raiz;
    a.setValue(QStringLiteral("escribir"), con);
    m_sesion->ponerPermiso(si);
    ponerResumen();
    emit cambioEstado();
}

// Cambia de índice sin que la interfaz lo note: las listas solo se tocan si hay algo distinto.
void Boveda::poner(std::shared_ptr<const Indice> indice)
{
    m_indice = std::move(indice);
    m_todasEtiquetas = m_indice->resumenEtiquetas();
    ponerArbol();
    filtrarNotas(m_filtroNotas);
    filtrarEtiquetas(m_filtroEtiquetas);
    m_aviso.clear();
    if (!m_indice->ilegibles.isEmpty()) {
        QStringList primeras = m_indice->ilegibles.mid(0, 3);
        for (QString &p : primeras)
            if (p.isEmpty())
                p = tr("la carpeta principal");
        m_aviso = tr("No se puede leer: %1").arg(primeras.join(QStringLiteral(", ")));
        if (m_indice->ilegibles.size() > 3)
            m_aviso += tr(" y %1 más").arg(m_indice->ilegibles.size() - 3);
    }
    ponerResumen();
    vigilar();
    emit cambioIndice();
    emit cambioEstado();
    mostrarFicha();
}

void Boveda::ponerResumen()
{
    m_resumen = m_indice ? plural(int(m_indice->notas.size()), tr("nota"), tr("notas"))
            + (esEjemplo() || m_escribible ? QString() : tr(" · solo lectura")) : QString();
}

void Boveda::vigilar()
{
    const QStringList antes = m_vigia.directories();
    QStringList ahora;
    if (!esEjemplo())
        ahora = m_indice->carpetas.mid(0, 4000);
    QStringList sobran, faltan;
    const QSet<QString> a(antes.cbegin(), antes.cend()), b(ahora.cbegin(), ahora.cend());
    for (const QString &c : antes)
        if (!b.contains(c))
            sobran += c;
    for (const QString &c : std::as_const(ahora))
        if (!a.contains(c))
            faltan += c;
    if (!sobran.isEmpty())
        m_vigia.removePaths(sobran);
    if (!faltan.isEmpty())
        m_vigia.addPaths(faltan);
}

void Boveda::releer(const QStringList &rutas)
{
    if (!m_indice || esEjemplo())
        return;
    if (m_refrescando) { // hay una lectura en marcha que puede traer lo viejo
        m_otraVez = true;
        return;
    }
    poner(Indice::releer(m_indice, rutas));
}

void Boveda::refrescar()
{
    if (!m_indice || esEjemplo() || m_estado != QLatin1String("lista"))
        return;
    for (Editor *e : m_sesion->documentos()->lista())
        e->comprobarDisco();
    if (m_refrescando) {
        m_otraVez = true;
        return;
    }
    m_refrescando = true;
    const auto cancelar = m_cancelarCarga;
    QThreadPool::globalInstance()->start([this, cancelar, anterior = m_indice] {
        auto indice = Indice::construir(anterior->raiz, *cancelar, {}, anterior);
        QMetaObject::invokeMethod(this, [this, cancelar, indice] {
            if (*cancelar)
                return;
            m_refrescando = false;
            if (!indice || (indice->notas.isEmpty() && !m_indice->notas.isEmpty())) {
                // Todo desaparece de golpe: es más fácil que se haya desconectado la unidad que haberlo borrado todo.
                m_aviso = tr("La carpeta de la bóveda no responde o está vacía. Se mantiene la última lista.");
                emit cambioEstado();
            } else {
                poner(indice);
                if (!m_consulta.isEmpty())
                    buscar(m_consulta);
                devolverMemoria();
            }
            if (m_otraVez) {
                m_otraVez = false;
                refrescar();
            }
        }, Qt::QueuedConnection);
    });
}

int Boveda::notaActual() const
{
    return m_indice ? m_indice->numeroDe(m_sesion->actual()->ruta()) : -1;
}

int Boveda::puntos(const QString &consulta, const QString &texto) const
{
    return parecido(sinTildes(consulta).simplified(), sinTildes(texto));
}

void Boveda::ponerArbol()
{
    QStringList carpetas;
    for (const QString &c : m_indice->carpetas)
        carpetas += c.mid(m_indice->raiz.size() + 1);
    m_arbol.poner(m_indice->rutas(), carpetas);
}

// ---------- Operaciones ----------

bool Boveda::esCarpeta(const QString &ruta) const
{
    return !ruta.isEmpty() && m_indice->numeroDe(ruta) < 0 && QFileInfo(m_raiz + QLatin1Char('/') + ruta).isDir();
}

QStringList Boveda::notasEn(const QString &ruta) const
{
    if (m_indice->numeroDe(ruta) >= 0)
        return {ruta};
    QStringList r;
    for (const Nota &n : m_indice->notas)
        if (n.ruta.startsWith(ruta + QLatin1Char('/')))
            r += n.ruta;
    return r;
}

QString Boveda::destinoValido(const QString &escrita, QString *ruta) const
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    *ruta = limpiarRuta(escrita);
    if (ruta->isEmpty())
        return tr("Escribe un nombre.");
    return {};
}

QString Boveda::darDestino(const QString &ruta, const QString &escrita, QString *destino) const
{
    if (const QString e = destinoValido(escrita, destino); !e.isEmpty())
        return e;
    const bool carpeta = !ruta.isEmpty() && esCarpeta(ruta);
    if (!carpeta) {
        if (esMarkdown(*destino))
            *destino = limpiarRuta(destino->left(destino->lastIndexOf(QLatin1Char('.'))));
        if (destino->isEmpty())
            return tr("Escribe un nombre.");
        *destino += ruta.isEmpty() ? QStringLiteral(".md") : ruta.mid(ruta.lastIndexOf(QLatin1Char('.'))); // conserva «.markdown»
    }
    if (!ruta.isEmpty() && *destino == ruta)
        return tr("Es el nombre que ya tiene.");
    if (carpeta && destino->startsWith(ruta + QLatin1Char('/')))
        return tr("Una carpeta no se puede meter dentro de sí misma.");
    // OneDrive y Windows no distinguen mayúsculas: «nota» y «Nota» chocarían.
    const auto choca = [&](const QString &r) { return r != ruta && r.compare(*destino, Qt::CaseInsensitive) == 0; };
    for (const Nota &n : m_indice->notas)
        if (choca(n.ruta))
            return tr("Ya existe una nota con ese nombre.");
    for (const QString &c : m_indice->carpetas)
        if (choca(c.mid(m_raiz.size() + 1)))
            return tr("Ya existe una carpeta con ese nombre.");
    if (QFileInfo::exists(m_raiz + QLatin1Char('/') + *destino) && destino->compare(ruta, Qt::CaseInsensitive) != 0)
        return tr("Ya existe algo con ese nombre.");
    return {};
}

QString Boveda::crear(const QString &escrita)
{
    QString ruta;
    if (const QString e = darDestino({}, escrita, &ruta); !e.isEmpty())
        return e;
    QString error;
    if (!crearArchivo(m_raiz + QLatin1Char('/') + ruta, {}, &error))
        return error;
    // Se espera al índice nuevo para poder abrirla.
    auto conexion = std::make_shared<QMetaObject::Connection>();
    *conexion = connect(this, &Boveda::cambioIndice, this, [this, ruta, conexion] {
        if (m_indice->numeroDe(ruta) < 0)
            return;
        disconnect(*conexion);
        emit notaCreada(ruta);
    });
    refrescar();
    return {};
}

QString Boveda::crearCarpeta(const QString &escrita)
{
    QString ruta;
    if (const QString e = destinoValido(escrita, &ruta); !e.isEmpty())
        return e;
    for (const QString &c : m_indice->carpetas)
        if (c.mid(m_raiz.size() + 1).compare(ruta, Qt::CaseInsensitive) == 0)
            return tr("Ya existe una carpeta con ese nombre.");
    if (QFileInfo::exists(m_raiz + QLatin1Char('/') + ruta) || !QDir().mkpath(m_raiz + QLatin1Char('/') + ruta))
        return tr("No se puede crear la carpeta.");
    m_arbol.desplegar(carpetaDe(ruta));
    refrescar();
    return {};
}

QString Boveda::prepararMudanza(const QString &ruta, const QString &escrita)
{
    m_afectadas.poner({});
    QString destino;
    if (const QString e = darDestino(ruta, escrita, &destino); !e.isEmpty())
        return e;
    const Mudanza m(m_indice->rutas(), ruta, destino, m_raiz);
    QList<Fila> filas;
    for (int i = 0; i < m_indice->notas.size(); ++i) {
        const auto n = cambiosDeEnlaces(textoDe(i), i, m).size();
        if (n)
            filas.append({nombreDeNota(m_indice->notas[i].ruta), plural(int(n), tr("enlace"), tr("enlaces")), QStringLiteral("aviso"), i});
    }
    m_afectadas.poner(std::move(filas));
    return {};
}

QString Boveda::mudar(const QString &ruta, const QString &escrita)
{
    QString destino;
    if (const QString e = darDestino(ruta, escrita, &destino); !e.isEmpty())
        return e;
    // Todo lo abierto, guardado antes: así se trabaja sobre lo que hay en el disco.
    if (const QString r = m_sesion->atascada(); !r.isEmpty())
        return tr("Antes hay que guardar «%1».").arg(nombreDeNota(r));
    for (Editor *e : m_sesion->documentos()->lista())
        if (e->sinGuardar())
            return tr("Antes hay que resolver los cambios de «%1».").arg(e->titulo());

    const bool carpeta = esCarpeta(ruta);
    const Mudanza m(m_indice->rutas(), ruta, destino, m_raiz);
    const QString desde = m_raiz + QLatin1Char('/') + ruta, hasta = m_raiz + QLatin1Char('/') + destino;
    if (!QDir().mkpath(QFileInfo(hasta).absolutePath()))
        return tr("No se puede crear la carpeta.");
    // En Windows no se puede mover una carpeta que se está vigilando.
    if (carpeta) {
        QStringList dentro;
        for (const QString &c : m_vigia.directories())
            if (c == desde || c.startsWith(desde + QLatin1Char('/')))
                dentro += c;
        if (!dentro.isEmpty())
            m_vigia.removePaths(dentro);
    }
    // rename() no pisa nada que exista. Cambiar solo mayúsculas va en dos pasos.
    const auto renombrar = [&](const QString &a, const QString &b) { return carpeta ? QDir().rename(a, b) : QFile::rename(a, b); };
    bool bien = false;
    if (ruta.compare(destino, Qt::CaseInsensitive) == 0) {
        const QString paso = hasta + QStringLiteral(".renombrando");
        bien = renombrar(desde, paso);
        if (bien && !renombrar(paso, hasta)) {
            renombrar(paso, desde);
            bien = false;
        }
    } else {
        bien = renombrar(desde, hasta);
    }
    if (!bien) {
        vigilar();
        return carpeta ? tr("No se puede mover la carpeta. ¿La está usando otro programa?") : tr("No se puede renombrar la nota.");
    }

    QHash<QString, QString> cambiadas;
    for (int i = 0; i < m.antes.size(); ++i)
        if (m.seMuda(i)) {
            cambiadas.insert(m.antes[i], m.despues[i]);
            m_historial->mover(m.antes[i], m.despues[i]);
        }
    if (carpeta)
        m_arbol.renombrada(ruta, destino);
    m_sesion->renombradas(cambiadas);

    // Los enlaces. Cada nota se lee del disco en este momento, no de lo que se sabía.
    QStringList fallos;
    for (int i = 0; i < m.despues.size(); ++i) {
        const QString &r = m.despues[i];
        const Contenido c = leerNota(m_raiz + QLatin1Char('/') + r);
        if (!c.legible)
            continue;
        const auto cambios = cambiosDeEnlaces(c.texto, i, m);
        if (cambios.isEmpty())
            continue;
        QString error;
        if (!c.utf8 || huellaDe(codificar(c.texto, c.formato)) != c.huella) {
            fallos += r;
            continue;
        }
        m_historial->anotar(r, c.texto, true);
        if (!escribirSeguro(m_raiz + QLatin1Char('/') + r, codificar(aplicar(c.texto, cambios), c.formato), &error))
            fallos += r;
    }
    refrescar(); // también relee las notas abiertas
    if (!fallos.isEmpty())
        return tr("Hecho, pero no se han podido actualizar los enlaces de: %1").arg(fallos.join(QStringLiteral(", ")));
    return {};
}

QVariantMap Boveda::resumenDe(const QString &ruta) const
{
    QVariantMap r;
    if (!m_indice)
        return r;
    const QStringList notas = notasEn(ruta);
    const QSet<QString> dentro(notas.cbegin(), notas.cend());
    QSet<int> origenes;
    for (const QString &n : notas)
        for (const Entrante &e : m_indice->notas[m_indice->numeroDe(n)].entrantes)
            if (!dentro.contains(m_indice->notas[e.origen].ruta))
                origenes.insert(e.origen);
    int archivos = 0;
    if (esCarpeta(ruta)) {
        QDirIterator it(m_raiz + QLatin1Char('/') + ruta, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            ++archivos;
        }
        archivos -= int(notas.size());
    }
    r.insert(QStringLiteral("carpeta"), esCarpeta(ruta));
    r.insert(QStringLiteral("notas"), int(notas.size()));
    r.insert(QStringLiteral("otros"), archivos);
    r.insert(QStringLiteral("enlazan"), int(origenes.size()));
    return r;
}

QString Boveda::borrar(const QString &ruta, bool paraSiempre)
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    if (ruta.isEmpty())
        return tr("No hay nada que borrar.");
    const bool carpeta = esCarpeta(ruta);
    const QStringList notas = notasEn(ruta);
    if (!carpeta && notas.isEmpty())
        return tr("Ya no existe.");
    // Una versión de cada nota en el historial antes que nada: la del disco y, si es distinta, la de la pantalla.
    for (const QString &n : notas) {
        const Contenido c = leerNota(m_raiz + QLatin1Char('/') + n);
        if (c.existe && (!c.legible || !m_historial->anotar(n, c.texto, true)))
            return tr("No se ha podido guardar una copia de «%1» antes de borrar, así que no se borra nada.").arg(nombreDeNota(n));
        if (Editor *e = m_sesion->documentos()->de(n); e && e->sinGuardar())
            m_historial->anotar(n, e->texto(), true);
    }
    const QString archivo = m_raiz + QLatin1Char('/') + ruta;
    if (carpeta)
        for (const QString &c : m_vigia.directories())
            if (c == archivo || c.startsWith(archivo + QLatin1Char('/')))
                m_vigia.removePath(c);
    if (QFileInfo::exists(archivo)) {
        if (paraSiempre) {
            if (!(carpeta ? QDir(archivo).removeRecursively() : QFile::remove(archivo))) {
                refrescar();
                return carpeta ? tr("No se ha podido borrar toda la carpeta.") : tr("No se puede borrar la nota.");
            }
        } else if (!aLaPapelera(archivo)) {
            vigilar();
            return QStringLiteral("sin papelera");
        }
    }
    for (const QString &n : notas)
        m_historial->quitarRecuperacion(n);
    m_sesion->olvidar(notas);
    refrescar();
    return {};
}

void Boveda::cargarBorradas()
{
    QList<Fila> filas;
    m_rutasBorradas.clear();
    if (m_historial) {
        QList<std::pair<QDateTime, QString>> lista;
        for (const QString &r : m_historial->conHistorial())
            if (m_indice->numeroDe(r) < 0)
                lista.append({m_historial->versiones(r).first().fecha, r});
        std::sort(lista.begin(), lista.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        const QLocale es(QLocale::Spanish);
        for (const auto &[fecha, r] : std::as_const(lista)) {
            m_rutasBorradas += r;
            filas.append({nombreDeNota(r), es.toString(fecha, QStringLiteral("d MMM yyyy, H:mm")), QStringLiteral("version")});
        }
    }
    m_borradas.poner(std::move(filas));
}

QString Boveda::textoDeBorrada(int fila) const
{
    if (!m_historial || fila < 0 || fila >= m_rutasBorradas.size())
        return {};
    const auto v = m_historial->versiones(m_rutasBorradas[fila]);
    return v.isEmpty() ? QString() : Historial::leer(v.first().archivo);
}

QString Boveda::recuperarBorrada(int fila)
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    if (!m_historial || fila < 0 || fila >= m_rutasBorradas.size())
        return tr("Elige una nota.");
    const QString ruta = m_rutasBorradas[fila];
    QString destino, error;
    if (const QString e = darDestino({}, ruta, &destino); !e.isEmpty())
        return e;
    if (!crearArchivo(m_raiz + QLatin1Char('/') + ruta, textoDeBorrada(fila).toUtf8(), &error))
        return error;
    refrescar();
    return {};
}

void Boveda::filtrarNotas(const QString &texto)
{
    m_filtroNotas = texto;
    filtrar(m_notas, texto, 0);
}

void Boveda::filtrar(Lista &lista, const QString &texto, int tope)
{
    QList<Fila> filas;
    if (!m_indice) {
        lista.poner({});
        return;
    }
    const QString consulta = sinTildes(texto).simplified();
    QList<std::pair<int, int>> orden; // puntos, nota
    for (int i = 0; i < m_indice->notas.size(); ++i) {
        const QString &ruta = m_indice->notas[i].ruta;
        int puntos = 0;
        if (!consulta.isEmpty()) {
            // El nombre cuenta más que la carpeta.
            puntos = parecido(consulta, sinTildes(nombreDeNota(ruta)));
            if (puntos >= 0)
                puntos += 1000;
            else
                puntos = parecido(consulta, sinTildes(ruta));
            if (puntos < 0)
                continue;
        }
        orden.append({puntos, i});
    }
    if (!consulta.isEmpty())
        std::stable_sort(orden.begin(), orden.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    if (tope && orden.size() > tope)
        orden.resize(tope);
    filas.reserve(orden.size());
    for (auto [puntos, i] : std::as_const(orden)) {
        const QString &ruta = m_indice->notas[i].ruta;
        filas.append({nombreDeNota(ruta), carpetaDe(ruta), QStringLiteral("nota"), i});
    }
    lista.poner(std::move(filas));
}

void Boveda::filtrarEtiquetas(const QString &texto)
{
    m_filtroEtiquetas = texto;
    const QString consulta = sinTildes(texto).remove(QLatin1Char('#')).trimmed();
    QList<Fila> filas;
    for (const Etiqueta &e : std::as_const(m_todasEtiquetas))
        if (consulta.isEmpty() || sinTildes(e.texto).contains(consulta))
            filas.append({QLatin1Char('#') + e.texto, QString::number(e.notas), QStringLiteral("etiqueta")});
    m_etiquetas.poner(std::move(filas));
}

void Boveda::buscar(const QString &texto)
{
    *m_cancelarBusqueda = true;
    m_consulta = texto;
    if (!m_indice || texto.trimmed().isEmpty()) {
        ponerBuscando(false);
        m_resultados.poner({});
        return;
    }
    const auto cancelar = m_cancelarBusqueda = std::make_shared<std::atomic_bool>(false);
    ponerBuscando(true);
    // Lo que se está escribiendo aún puede no estar en el disco.
    QHash<int, QString> cambiadas;
    for (Editor *e : m_sesion->documentos()->lista())
        if (const int n = m_indice->numeroDe(e->ruta()); n >= 0 && (e->sinGuardar() || esEjemplo()))
            cambiadas.insert(n, e->texto());
    QThreadPool::globalInstance()->start([this, texto, cancelar, indice = m_indice, cambiadas] {
        const auto encontrados = indice->buscar(texto, cambiadas, *cancelar);
        QList<Fila> filas;
        constexpr int Tope = 200;
        int veces = 0;
        for (qsizetype i = 0; i < encontrados.size(); ++i) {
            const Resultado &r = encontrados[i];
            veces += r.veces;
            if (i >= Tope)
                continue;
            const QString &ruta = indice->notas[r.nota].ruta;
            filas.append({nombreDeNota(ruta), carpetaDe(ruta), QStringLiteral("nota"), r.nota,
                          r.lineas.isEmpty() ? -1 : r.lineas.first().linea});
            for (const LineaEncontrada &l : r.lineas)
                filas.append({conMarcas(l), {}, QStringLiteral("linea"), r.nota, l.linea, 1});
        }
        QString aviso = encontrados.isEmpty() ? tr("Nada")
            : tr("%1 en %2").arg(plural(veces, tr("vez"), tr("veces")), plural(int(encontrados.size()), tr("nota"), tr("notas")));
        if (encontrados.size() > Tope)
            aviso += tr(" (se ven las %1 primeras)").arg(Tope);
        filas.prepend({aviso, {}, QStringLiteral("aviso")});
        QMetaObject::invokeMethod(this, [this, cancelar, filas, indice, texto] {
            if (*cancelar)
                return;
            if (indice != m_indice) { // la bóveda ha cambiado mientras tanto: se repite
                buscar(texto);
                return;
            }
            m_resultados.poner(filas);
            ponerBuscando(false);
            devolverMemoria();
        }, Qt::QueuedConnection);
    });
}

void Boveda::mostrarFicha()
{
    const int nota = notaActual();
    QList<Fila> filas;
    if (!valida(nota)) {
        m_ficha.poner({});
        return;
    }
    const Nota &n = m_indice->notas[nota];
    const auto seccion = [&](const QString &titulo, qsizetype cuantos) {
        filas.append({titulo, QString::number(cuantos), QStringLiteral("seccion")});
    };
    seccion(tr("Encabezados"), n.encabezados.size());
    for (const Encabezado &e : n.encabezados)
        filas.append({e.texto, {}, QStringLiteral("titulo"), nota, e.linea, e.nivel - 1});

    seccion(tr("Enlaza a"), n.enlaces.size());
    for (const Enlace &e : n.enlaces)
        filas.append({e.texto, e.destino < 0 ? tr("no existe") : carpetaDe(m_indice->notas[e.destino].ruta),
                      e.destino < 0 ? QStringLiteral("rota") : QStringLiteral("nota"), e.destino});

    seccion(tr("La enlazan"), n.entrantes.size());
    int previo = -1;
    QStringList lineas;
    for (const Entrante &e : n.entrantes) {
        if (e.origen != previo) {
            previo = e.origen;
            lineas = textoDe(e.origen).split(QLatin1Char('\n'));
            const QString &ruta = m_indice->notas[e.origen].ruta;
            filas.append({nombreDeNota(ruta), carpetaDe(ruta), QStringLiteral("nota"), e.origen, e.linea});
        }
        filas.append({lineas.value(e.linea).trimmed().left(140).toHtmlEscaped(), {}, QStringLiteral("linea"), e.origen, e.linea, 1});
    }

    seccion(tr("Etiquetas"), n.etiquetas.size());
    for (int e : n.etiquetas)
        filas.append({QLatin1Char('#') + m_indice->etiquetas[e].texto, {}, QStringLiteral("etiqueta")});
    m_ficha.poner(std::move(filas));
}

QString Boveda::textoDe(int nota) const
{
    if (!valida(nota))
        return {};
    const Editor *e = m_sesion->documentos()->de(m_indice->notas[nota].ruta);
    return e ? e->texto() : leerTexto(m_indice->archivo(nota));
}

int Boveda::enlaceEn(const QString &texto, int posicion) const
{
    const int desde = notaActual();
    if (desde < 0 || posicion < 0 || posicion > texto.size())
        return -1;
    const auto inicio = texto.lastIndexOf(QLatin1String("[["), qMax(0, posicion - 1));
    if (inicio < 0)
        return -1;
    const auto fin = texto.indexOf(QLatin1String("]]"), inicio);
    if (fin < 0 || posicion > fin + 1)
        return -1;
    const QString dentro = texto.mid(inicio + 2, fin - inicio - 2);
    if (dentro.contains(QLatin1Char('\n')))
        return -1;
    return m_indice->resolver(dentro.section(QLatin1Char('|'), 0, 0), desde);
}
