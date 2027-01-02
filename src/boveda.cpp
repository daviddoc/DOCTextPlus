#include "boveda.h"
#include "preferencias.h"
#include "red.h"

#include "agenda.h"
#include "vistaagenda.h"
#include "vistaprocesos.h"
#include "sugerir.h"
#include "enlaces.h"
#include "externos.h"
#include "texto.h"

#include <QDateTime>
#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QLocale>
#include <QPointer>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QTextDocument>
#include <QThreadPool>

#include <algorithm>
#include <cstdlib>
#include <utility>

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
    connect(&m_vigia, &Vigia::carpeta, this, [this] { m_calma.start(); });
    connect(red::aviso(), &red::Aviso::cayo, this, [this] {
        m_aviso = red::mensaje() + tr(" Puedes seguir escribiendo: queda a salvo en este equipo y se guarda cuando vuelva.");
        if (m_estado == QLatin1String("cargando"))
            m_resumen = red::mensaje() + tr(" Se abrirá cuando vuelva.");
        emit cambioEstado();
    });
    connect(red::aviso(), &red::Aviso::volvio, this, [this] {
        m_aviso.clear();
        emit cambioEstado();
        for (Editor *e : m_sesion->documentos()->lista())
            e->volver();
        refrescar();
    });
    m_reintento.setInterval(15000);
    connect(&m_reintento, &QTimer::timeout, this, [this] {
        for (Editor *e : m_sesion->documentos()->lista())
            if (!red::caida(esExterna(e->ruta()) ? e->ruta() : m_raiz))
                e->volver();
    });
    m_reintento.start();
    connect(m_sesion, &Sesion::guardada, this, [this](const QString &r) { releer({r}); });
    connect(m_sesion, &Sesion::cambiadaFuera, this, [this](const QString &r) { releer({r}); });
    connect(m_sesion, &Sesion::creada, this, [this] { refrescar(); });
    m_sesion->entorno()->historialExternas = std::make_shared<Historial>(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), QStringLiteral("externas"));
    m_sesion->entorno()->quedo = [yo = QPointer<Boveda>(this)](const QString &r) {
        if (yo && !yo->m_pendientes.contains(r)) {
            yo->m_pendientes += r;
            emit yo->cambioEstado();
        }
    };
    connect(m_sesion, &Sesion::guardada, this, [this] { podar(false); });
    connect(m_sesion, &Sesion::textoCambiado, this, [this](const QString &r) {
        analizarExterna(r);
        emit cambioIndice();
        if (m_sesion->actual()->ruta() == r)
            mostrarFicha();
    });
    connect(m_sesion, &Sesion::cambioActual, this, [this] {
        emit cambioIndice();
        mostrarFicha();
        if (m_pendientes.removeAll(m_sesion->actual()->ruta()))
            emit cambioEstado();
    });
    connect(&m_datos, &Datos::cambio, this, [this] { mostrarFicha(); });
    m_datos.ocupado = [this](const QString &a) { const Editor *e = m_sesion->documentos()->de(a); return e && e->sinGuardar(); };
    connect(&m_datos, &Datos::escrito, this, [this](const QString &a, const QString &antes) {
        if (!antes.trimmed().isEmpty())
            m_sesion->entorno()->historialExternas->anotar(a, antes, true);
        if (Editor *e = m_sesion->documentos()->de(a))
            e->comprobarDisco();
    });
    connect(m_sesion, &Sesion::guardada, this, [this](const QString &r) {
        if (esExterna(r) && r.startsWith(m_datos.carpeta() + QLatin1Char('/')))
            mirarDatos();
    });
    connect(&m_pasos, &QTimer::timeout, this, [this] { pasoDeCambios(30); });
    // La memoria de las notas cerradas vuelve al sistema; si no, el programa se la queda por si acaso.
    m_recoger.setSingleShot(true);
    connect(&m_recoger, &QTimer::timeout, this, [] { devolverMemoria(); });
    connect(m_sesion, &Sesion::soltada, this, [this] { m_recoger.start(1500); });
    connect(m_sesion, &Sesion::guardada, this, [this] { m_recoger.start(20000); }); // al parar de escribir
    connect(&m_arbol, &Arbol::cambioAbiertas, this, [this] {
        if (!esEjemplo() && !m_raiz.isEmpty())
            ajustes().setValue(QStringLiteral("abiertas/") + QString::fromLatin1(m_raiz.toUtf8().toHex()), m_arbol.abiertas());
    });
}

Boveda::~Boveda()
{
    terminarCambios();
    for (const auto &c : {m_cancelarReemplazo, m_cancelarRenombre})
        if (c)
            *c = true;
    *m_cancelarCarga = true;
    *m_cancelarBusqueda = true;
    // Con la red caída puede no acabar nunca. Lo escrito y las pestañas ya están apuntados en este equipo.
    while (!QThreadPool::globalInstance()->waitForDone(4000))
        if (red::algunaCaida())
            std::_Exit(0);
}

QString Boveda::nombre() const
{
    return m_raiz.isEmpty() ? (m_indice ? tr("Sin bóveda") : QString()) : esEjemplo() ? tr("Bóveda de ejemplo") : QDir(m_raiz).dirName();
}

void Boveda::ponerEstado(const QString &estado, const QString &error)
{
    m_estado = estado;
    m_error = error;
    emit cambioEstado();
}

bool Boveda::sinRed() const { return red::algunaCaida(); }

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
    // Primero, lista para los archivos sueltos; la bóveda se carga detrás.
    abrirSinBoveda();
    if (const QString ultima = ajustes().value(QStringLiteral("boveda")).toString(); !ultima.isEmpty() && QFileInfo(ultima).isReadable())
        abrir(ultima);
#else
    if (!argumento.isEmpty() && red::esArchivo(QFileInfo(argumento).absoluteFilePath())) {
        abrirSinBoveda();
        abrirExterna(QFileInfo(argumento).absoluteFilePath());
    } else if (!argumento.isEmpty())
        abrir(argumento);
    else if (const QString ultima = ajustes().value(QStringLiteral("boveda")).toString(); !ultima.isEmpty())
        abrir(ultima);
#endif
}

void Boveda::abrirEjemplo()
{
    cargar(Ejemplo);
}

void Boveda::olvidarCambios()
{
    m_cambiado = {};
    preparar(m_reemplazos, {}, {});
    preparar(m_renombres, {}, {});
    emit cambioTarea();
}

QStringList Boveda::bovedas() const
{
    QStringList l = ajustes().value(QStringLiteral("bovedas")).toStringList();
    if (const QString u = ajustes().value(QStringLiteral("boveda")).toString(); !u.isEmpty() && !l.contains(u))
        l.prepend(u);
    return l;
}

void Boveda::olvidarBoveda(const QString &ruta)
{
    if (ruta == m_raiz)
        return;
    QStringList l = bovedas();
    l.removeAll(ruta);
    QSettings a = ajustes();
    a.setValue(QStringLiteral("bovedas"), l);
    if (a.value(QStringLiteral("boveda")).toString() == ruta)
        a.remove(QStringLiteral("boveda"));
    emit cambioBovedas();
}

void Boveda::abrirSinBoveda()
{
    terminarCambios();
    *m_cancelarCarga = true;
    m_cancelarCarga = std::make_shared<std::atomic_bool>(false);
    *m_cancelarBusqueda = true;
    m_refrescando = m_otraVez = false;
    m_raiz.clear();
    m_historial.reset();
    m_escribible = false;
    m_ultima = {};
    olvidarCambios();
    m_consulta.clear();
    m_resultados.poner({});
    m_arbol.ponerAbiertas({});
    m_sesion->ponerBoveda({}, false, false, nullptr, {});
    m_pendientes = m_sesion->entorno()->historialExternas->pendientes();
    podar(true);
    mirarDatos();
    poner(std::make_shared<Indice>());
    emit cambioMudanza();
    ponerEstado(QStringLiteral("lista"));
    emit abierta();
}

QString Boveda::abrirExterna(const QString &escrita)
{
    QString ruta = esDireccion(escrita) ? escrita : QDir::cleanPath(QDir::fromNativeSeparators(escrita));
    // Si resulta ser una nota de la bóveda, se abre como tal.
    const QString real = esDireccion(ruta) ? Externos::rutaReal(ruta) : ruta;
    if (!m_raiz.isEmpty() && real.startsWith(m_raiz + QLatin1Char('/'))
        && (notaDe(real.mid(m_raiz.size() + 1)) >= 0 || (real.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive) && QFileInfo::exists(real)))) {
        abrirAparte(real.mid(m_raiz.size() + 1));
        return {};
    }
    const QString nombre = Externos::nombre(ruta);
    m_trayendo = false;
    if (esDireccion(ruta) && !m_sesion->documentos()->de(ruta)) {
        // Puede estar en una nube lenta: se espera un poco y, si no llega, se abre cuando llegue.
        const auto respuesta = std::make_shared<QString>();
        const auto ya = std::make_shared<bool>(true);
        const auto e = encargar([ruta, nombre, respuesta, ya, yo = QPointer<Boveda>(this)] {
            return [c = leerCualquiera(ruta), ruta, nombre, respuesta, ya, yo] {
                if (!yo)
                    return;
                if (!c.legible)
                    *respuesta = tr("No se puede leer «%1».").arg(nombre);
                else if (QStringView(c.texto).left(8000).contains(QChar(0)))
                    *respuesta = tr("«%1» no es un archivo de texto.").arg(nombre);
                else {
                    auto &traidas = yo->m_sesion->entorno()->traidas;
                    if (!yo->m_sesion->documentos()->de(ruta))
                        traidas.insert(ruta, c);
                    yo->abrirAparte(ruta);
                    traidas.remove(ruta);
                }
                if (!*ya)
                    emit yo->externaTraida(ruta, *respuesta);
            };
        });
        m_trayendo = !e->esperar(250);
        *ya = !m_trayendo;
        return *respuesta;
    }
    if (ruta.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive)) {
        abrirAparte(ruta);
        return {};
    }
    if (!m_sesion->documentos()->de(ruta)) {
        const auto largo = std::make_shared<qint64>(0);
        if (!red::hacer(ruta, [largo, ruta](const std::atomic_bool &) { *largo = QFileInfo(ruta).size(); }))
            return red::mensaje();
        if (*largo > 16 * 1024 * 1024)
            return tr("«%1» es demasiado grande para abrirlo aquí.").arg(nombre);
        const Contenido c = leerCualquiera(ruta);
        if (c.sinRespuesta)
            return red::mensaje();
        if (!c.existe)
            return tr("«%1» ya no está ahí.").arg(nombre);
        if (!c.legible)
            return tr("No se puede leer «%1».").arg(nombre);
        if (QStringView(c.texto).left(8000).contains(QChar(0)))
            return tr("«%1» no es un archivo de texto.").arg(nombre);
    }
    abrirAparte(ruta);
    return {};
}

// Quita versiones viejas de los dos historiales; con la app abierta, como mucho cada seis horas.
void Boveda::podar(bool ahora)
{
    if (!ahora && m_podado.isValid() && m_podado.elapsed() < 6 * 3600 * 1000)
        return;
    m_podado.start();
    for (const auto &h : {m_historial, m_sesion->entorno()->historialExternas})
        if (h)
            QThreadPool::globalInstance()->start([h] { h->podar(); });
}

// En su propia pestaña; si ya la tiene, se va a ella.
void Boveda::abrirAparte(const QString &ruta)
{
    if (m_sesion->abierta(ruta))
        m_sesion->irA(ruta);
    else
        m_sesion->abrir(ruta, m_sesion->cuantas() > 0);
}

QString Boveda::guardarEnBoveda(const QString &nombre, const QString &texto)
{
    QString base = nombreDeNota(nombre);
    if (base.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive))
        base.chop(4);
    for (int i = 1; i < 100; ++i) {
        QString ruta, error;
        if (const QString e = destinoValido(i == 1 ? base : QStringLiteral("%1 %2").arg(base).arg(i), &ruta); !e.isEmpty())
            return e;
        ruta += QStringLiteral(".md");
        if (!choque({}, ruta).isEmpty())
            continue;
        if (!crearArchivo(m_raiz + QLatin1Char('/') + ruta, texto.toUtf8(), &error))
            return error;
        m_porMostrar = ruta;
        ponerAlDia();
        QTimer::singleShot(0, this, [this, ruta] { emit notaCreada(ruta); });
        return {};
    }
    return tr("Ya existe una nota con ese nombre.");
}

void Boveda::analizarExterna(const QString &ruta)
{
    const Editor *e = m_sesion->documentos()->de(ruta);
    if (!e) {
        m_externas.remove(ruta);
        return;
    }
    Externa x;
    x.nota.ruta = ruta;
    if (esMarkdown(e->nombre())) {
        analizarNota(e->texto(), x.nota, x.etiquetas);
        for (Enlace &l : x.nota.enlaces)
            l.destino = m_indice ? m_indice->resolver(l.texto, notaDe(ruta)) : -1;
    }
    if (const int n = notaDe(ruta); n >= 0)
        x.nota.entrantes = m_indice->notas[n].entrantes;
    m_externas.insert(ruta, x);
}

const Nota *Boveda::notaDeRuta(const QString &ruta) const
{
    if (esExterna(ruta)) {
        const auto it = m_externas.constFind(ruta);
        return it == m_externas.cend() ? nullptr : &it->nota;
    }
    // Sin guardar, los títulos pueden haber cambiado de línea.
    if (const Editor *e = m_sesion->documentos()->de(ruta); e && e->sinGuardar())
        if (const auto it = m_externas.constFind(ruta); it != m_externas.cend())
            return &it->nota;
    const int n = notaDe(ruta);
    return n >= 0 ? &m_indice->notas[n] : nullptr;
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
    terminarCambios();
    *m_cancelarCarga = true;
    *m_cancelarBusqueda = true;
    m_calma.stop();
    m_refrescando = m_otraVez = false;
    ponerBuscando(false);
    const auto cancelar = m_cancelarCarga = std::make_shared<std::atomic_bool>(false);
    m_resumen = tr("Leyendo…");
    ponerEstado(QStringLiteral("cargando"));
    if (red::lejos(raiz))
        red::preguntar(raiz, this, [] {}); // si no contesta, que se diga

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
                if (suelta()) {
                    m_aviso = m_error;
                    emit cambioEstado();
                } else if (m_indice) {
                    emit sinAbrir(m_error);
                }
                return;
            }
            terminarCambios();
            m_raiz = raiz;
            m_historial.reset();
            m_pendientes.clear();
            for (const QString &r : m_sesion->entorno()->historialExternas->pendientes())
                if (!m_sesion->documentos()->de(r))
                    m_pendientes += r;
            m_escribible = false;
            if (!esEjemplo()) {
                m_historial = std::make_shared<Historial>(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), raiz);
                QSettings a = ajustes();
                QStringList lista = bovedas();
                lista.removeAll(raiz);
                lista.prepend(raiz);
                a.setValue(QStringLiteral("bovedas"), lista);
                a.setValue(QStringLiteral("boveda"), raiz);
                m_escribible = a.value(QStringLiteral("escribir")).toStringList().contains(raiz);
            }
            podar(true);
            m_sesion->ponerBoveda(raiz, m_escribible, esEjemplo(), m_historial,
                                  [this](const QString &r) {
                                      if (r.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive)) // los PDF no van en el índice de notas
                                          return QFileInfo::exists(m_raiz + QLatin1Char('/') + r);
                                      return m_indice && m_indice->numeroDe(r) >= 0;
                                  });
            mirarDatos();
            m_arbol.ponerAbiertas(esEjemplo() ? QStringList() : ajustes().value(QStringLiteral("abiertas/") + QString::fromLatin1(raiz.toUtf8().toHex())).toStringList());
            m_filtroFicha.clear();
            m_porMostrar.clear();
            m_ultima = {};
            olvidarCambios();
            emit cambioBovedas();
            emit cambioMudanza();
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
    terminarCambios();
    m_escribible = si;
    QSettings a = ajustes();
    QStringList con = a.value(QStringLiteral("escribir")).toStringList();
    con.removeAll(m_raiz);
    if (si)
        con += m_raiz;
    a.setValue(QStringLiteral("escribir"), con);
    m_sesion->ponerPermiso(si);
    mirarDatos();
    ponerResumen();
    emit cambioEstado();
}

// Cambia de índice sin que la interfaz lo note: las listas solo se tocan si hay algo distinto.
void Boveda::poner(std::shared_ptr<const Indice> indice)
{
    m_indice = std::move(indice);
    m_todasEtiquetas = m_indice->resumenEtiquetas();
    ponerArbol();
    for (const QString &r : m_externas.keys())
        analizarExterna(r); // sus enlaces pueden llevar ahora a otra nota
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
    leerCuentas();
    if (!m_porMostrar.isEmpty() && (m_indice->numeroDe(m_porMostrar) >= 0 || esOtro(m_porMostrar) || m_indice->carpetas.contains(m_raiz + QLatin1Char('/') + m_porMostrar)))
        QTimer::singleShot(0, this, [this, r = std::exchange(m_porMostrar, {})] { emit aparecida(r); });
}

void Boveda::ponerResumen()
{
    m_resumen = m_raiz.isEmpty() ? tr("Sin bóveda") : m_indice ? plural(int(m_indice->notas.size()), tr("nota"), tr("notas"))
            + (esEjemplo() || m_escribible ? QString() : tr(" · solo lectura")) : QString();
}

void Boveda::vigilar()
{
    m_vigia.carpetas(esEjemplo() ? QStringList() : m_indice->carpetas.mid(0, 4000));
}

void Boveda::releer(const QStringList &rutas)
{
    if (!m_indice || esEjemplo() || m_raiz.isEmpty() || (rutas.size() == 1 && esExterna(rutas.first())))
        return;
    if (m_refrescando) { // hay una lectura en marcha que puede traer lo viejo
        m_otraVez = true;
        return;
    }
    const auto nuevo = std::make_shared<std::shared_ptr<const Indice>>();
    if (red::hacer(m_raiz, [nuevo, anterior = m_indice, rutas](const std::atomic_bool &) { *nuevo = Indice::releer(anterior, rutas); }, 4000))
        poner(*nuevo);
}

void Boveda::refrescar()
{
    if (!m_indice || esEjemplo() || m_estado != QLatin1String("lista") || red::caida(m_raiz))
        return;
    red::preguntar(m_raiz, this, [this] { refrescarYa(); });
}

void Boveda::refrescarYa()
{
    if (!m_indice || esEjemplo() || m_estado != QLatin1String("lista"))
        return;
    mirarDatos();
    for (Editor *e : m_sesion->documentos()->lista())
        e->comprobarDisco();
    if (m_raiz.isEmpty())
        return;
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

void Boveda::ponerAlDia()
{
    if (!m_indice || esEjemplo() || m_raiz.isEmpty())
        return;
    // Una lectura que ya estuviera en marcha puede traer lo de antes: se descarta.
    *m_cancelarCarga = true;
    m_cancelarCarga = std::make_shared<std::atomic_bool>(false);
    m_refrescando = m_otraVez = false;
    m_calma.stop();
    for (Editor *e : m_sesion->documentos()->lista())
        e->comprobarDisco();
    const auto nuevo = std::make_shared<std::shared_ptr<const Indice>>();
    if (!red::hacer(m_raiz, [nuevo, raiz = m_raiz, cancelar = m_cancelarCarga, anterior = m_indice](const std::atomic_bool &) {
            *nuevo = Indice::construir(raiz, *cancelar, {}, anterior);
        }, 20000))
        return; // se hará cuando vuelva
    const auto indice = *nuevo;
    if (!indice) {
        refrescar();
        return;
    }
    poner(indice);
    if (!m_consulta.isEmpty())
        buscar(m_consulta);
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
    QStringList textos, adjuntos;
    for (const QString &o : m_indice->otros)
        (tipoDeAdjunto(o).isEmpty() ? textos : adjuntos) += o;
    m_arbol.poner(m_indice->rutas(), carpetas, textos, adjuntos);
}

// ---------- Operaciones ----------

bool Boveda::esCarpeta(const QString &ruta) const
{
    // Solo de dentro de la bóveda: ni «..», ni «.», ni rutas enteras.
    if (ruta.isEmpty() || ruta == QLatin1String(".") || ruta == QLatin1String("..") || ruta.startsWith(QLatin1String("../")) || QDir::isAbsolutePath(ruta) || QDir::cleanPath(ruta) != ruta)
        return false;
    return m_indice->numeroDe(ruta) < 0 && red::esCarpeta(m_raiz + QLatin1Char('/') + ruta);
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

// Las carpetas que ya existen se dejan como se llaman; solo se limpia el nombre de lo que se va a crear.
QString Boveda::destinoValido(const QString &escrita, QString *ruta) const
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    if (!red::responde(m_raiz))
        return red::mensaje();
    const QStringList partes = escrita.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString hay;
    int i = 0;
    for (; i + 1 < partes.size(); ++i) {
        const QString prueba = m_raiz + QLatin1Char('/') + hay + partes[i];
        QString esta;
        for (const QString &c : m_indice->carpetas) // igual, o distinta solo en mayúsculas: para OneDrive y Windows es la misma
            if (c == prueba || (esta.isEmpty() && c.compare(prueba, Qt::CaseInsensitive) == 0))
                esta = c;
        if (esta.isEmpty())
            break;
        hay = esta.mid(m_raiz.size() + 1) + QLatin1Char('/');
    }
    const QString resto = limpiarRuta(partes.mid(i).join(QLatin1Char('/')));
    if (resto.isEmpty())
        return tr("Escribe un nombre.");
    *ruta = hay + resto;
    return {};
}

QString Boveda::darDestino(const QString &ruta, const QString &escrita, QString *destino) const
{
    if (const QString e = destinoValido(escrita, destino); !e.isEmpty())
        return e;
    const bool carpeta = !ruta.isEmpty() && esCarpeta(ruta);
    if (!carpeta) {
        const QString donde = carpetaDe(*destino);
        QString nombre = destino->mid(donde.isEmpty() ? 0 : donde.size() + 1);
        const QString suya = ruta.isEmpty() ? QString() : ruta.mid(ruta.lastIndexOf(QLatin1Char('.')));
        if (ruta.isEmpty() || esMarkdown(ruta) ? esMarkdown(nombre) : nombre.endsWith(suya, Qt::CaseInsensitive))
            nombre = limpiarRuta(nombre.left(nombre.lastIndexOf(QLatin1Char('.'))));
        if (nombre.isEmpty())
            return tr("Escribe un nombre.");
        *destino = (donde.isEmpty() ? QString() : donde + QLatin1Char('/')) + nombre
            + (ruta.isEmpty() ? QStringLiteral(".md") : ruta.mid(ruta.lastIndexOf(QLatin1Char('.')))); // conserva «.markdown»
    }
    // Si solo cambia de carpeta, el nombre queda tal cual, aunque lleve signos raros.
    if (!ruta.isEmpty()) {
        const auto ultimo = [](const QString &r) { return r.mid(r.lastIndexOf(QLatin1Char('/')) + 1); };
        const QString era = ultimo(ruta), es = ultimo(escrita);
        if (es == era || (!carpeta && es == era.left(era.lastIndexOf(QLatin1Char('.')))))
            *destino = destino->left(destino->lastIndexOf(QLatin1Char('/')) + 1) + era;
    }
    return choque(ruta, *destino);
}

QString Boveda::choque(const QString &ruta, const QString &destino) const
{
    if (destino == ruta)
        return tr("Es el nombre que ya tiene.");
    if (!ruta.isEmpty() && esCarpeta(ruta) && destino.startsWith(ruta + QLatin1Char('/')))
        return tr("Una carpeta no se puede meter dentro de sí misma.");
    // OneDrive y Windows no distinguen mayúsculas: «nota» y «Nota» chocarían.
    const auto choca = [&](const QString &r) { return r != ruta && r.compare(destino, Qt::CaseInsensitive) == 0; };
    for (const Nota &n : m_indice->notas)
        if (choca(n.ruta))
            return tr("Ya existe una nota con ese nombre.");
    for (const QString &c : m_indice->carpetas)
        if (choca(c.mid(m_raiz.size() + 1)))
            return tr("Ya existe una carpeta con ese nombre.");
    if (QFileInfo::exists(m_raiz + QLatin1Char('/') + destino) && destino.compare(ruta, Qt::CaseInsensitive) != 0)
        return tr("Ya existe algo con ese nombre.");
    return {};
}

QString Boveda::crear(const QString &escrita, const QString &texto)
{
    QString ruta;
    if (const QString e = darDestino({}, escrita, &ruta); !e.isEmpty())
        return e;
    QString error;
    if (!crearArchivo(m_raiz + QLatin1Char('/') + ruta, texto.toUtf8(), &error))
        return error;
    m_porMostrar = ruta;
    ponerAlDia();
    QTimer::singleShot(0, this, [this, ruta] {
        if (notaDe(ruta) >= 0)
            emit notaCreada(ruta);
    });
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
    m_porMostrar = ruta;
    ponerAlDia();
    return {};
}

QString Boveda::prepararMudanza(const QString &ruta, const QString &escrita)
{
    m_afectadas.poner({});
    QString destino;
    if (const QString e = darDestino(ruta, escrita, &destino); !e.isEmpty())
        return e;
    const Mudanza m = mudanzaDe(ruta, destino);
    QList<Fila> filas;
    for (int i = 0; i < m_indice->notas.size(); ++i) {
        const auto n = cambiosDeEnlaces(textoDe(i), i, m).size();
        if (n)
            filas.append({nombreDeNota(m_indice->notas[i].ruta), plural(int(n), tr("enlace"), tr("enlaces")), QStringLiteral("aviso"), i});
    }
    m_afectadas.poner(std::move(filas));
    return {};
}

// Lo que se va a mover tiene que estar guardado. Lo demás se guarda si se puede; lo que no, se queda como está.
QString Boveda::guardado(const QString &ruta)
{
    const QStringList suyas = notasEn(ruta);
    for (Editor *e : m_sesion->documentos()->lista()) {
        e->dejar();
        if (e->sinGuardar() && suyas.contains(e->ruta()))
            return e->ruta() == ruta ? tr("«%1» está sin guardar: guárdala antes de moverla o cambiarle el nombre.").arg(e->titulo())
                                     : tr("Dentro está «%1», que está sin guardar. Guárdala antes.").arg(e->titulo());
    }
    for (Editor *e : abiertosEn(ruta))
        if (e->sinGuardar())
            return tr("«%1» está sin guardar: guárdalo antes.").arg(e->nombre());
    return {};
}

QString Boveda::mudar(const QString &ruta, const QString &escrita)
{
    terminarCambios();
    QString destino;
    if (!m_indice || (m_indice->numeroDe(ruta) < 0 && !esCarpeta(ruta) && !esOtro(ruta)))
        return tr("Ya no está ahí.");
    if (const QString e = darDestino(ruta, escrita, &destino); !e.isEmpty())
        return e;
    if (const QString e = guardado(ruta); !e.isEmpty())
        return e;
    if (const QString a = anotacionesDe(ruta); !a.isEmpty()) {
        if (const QString e = guardado(a); !e.isEmpty())
            return e;
        if (const QString e = choque(a, destino + QStringLiteral(".notas.md")); !e.isEmpty())
            return tr("No se puede: ya hay otras anotaciones con ese nombre.");
    }
    QStringList fallos;
    if (const QString e = mudarA(ruta, destino, &fallos); !e.isEmpty())
        return e;
    emit mudada(ruta, destino, fallos.join(QStringLiteral(", ")));
    return {};
}

QString Boveda::deshacerMudanza()
{
    terminarCambios();
    if (!puedeDeshacer())
        return tr("No hay nada que deshacer.");
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    if (!red::responde(m_raiz))
        return red::mensaje();
    const Hecha u = m_ultima;
    if (!QFileInfo::exists(m_raiz + QLatin1Char('/') + u.hasta))
        return tr("Ya no está donde se dejó, así que no se puede deshacer.");
    if (const QString e = choque(u.hasta, u.desde); !e.isEmpty())
        return e;
    if (const QString e = guardado(u.hasta); !e.isEmpty())
        return e;
    if (const QString a = anotacionesDe(u.hasta); !a.isEmpty())
        if (const QString e = guardado(a); !e.isEmpty())
            return e;
    // Las notas que nadie ha tocado desde entonces vuelven a su texto exacto.
    QList<Hecha::Nota> intactas;
    for (const Hecha::Nota &n : u.notas)
        if (const Editor *e = m_sesion->documentos()->de(n.ruta); !(e && e->sinGuardar()) && leerNota(m_raiz + QLatin1Char('/') + n.ruta).huella == n.huella)
            intactas += n;
    QStringList fallos;
    if (const QString e = mudarA(u.hasta, u.desde, &fallos); !e.isEmpty())
        return e;
    for (const Hecha::Nota &n : std::as_const(intactas)) {
        const bool dentro = n.ruta == u.hasta || n.ruta.startsWith(u.hasta + QLatin1Char('/'));
        const QString r = dentro ? u.desde + n.ruta.mid(u.hasta.size()) : n.ruta == u.hasta + QStringLiteral(".notas.md") ? u.desde + QStringLiteral(".notas.md") : n.ruta;
        QString error;
        if (escribirSeguro(m_raiz + QLatin1Char('/') + r, codificar(n.antes.texto, n.antes.formato), &error))
            fallos.removeAll(r);
    }
    for (const QString &c : u.carpetas)
        QDir().rmdir(m_raiz + QLatin1Char('/') + c); // solo si ha quedado vacía
    m_ultima = {};
    emit cambioMudanza();
    ponerAlDia();
    emit deshecha(u.desde);
    return {};
}

// Mueve de verdad. «destino» ya está comprobado y se usa tal cual.
QString Boveda::mudarA(const QString &ruta, const QString &destino, QStringList *fallos)
{
    Hecha hecha{ruta, destino, {}, {}};
    for (QString c = carpetaDe(destino); !c.isEmpty() && !QFileInfo::exists(m_raiz + QLatin1Char('/') + c); c = carpetaDe(c))
        hecha.carpetas += c;
    const bool carpeta = esCarpeta(ruta);
    const Mudanza m = mudanzaDe(ruta, destino);
    const QString desde = m_raiz + QLatin1Char('/') + ruta, hasta = m_raiz + QLatin1Char('/') + destino;
    const bool nota = m_indice->numeroDe(ruta) >= 0;
    QHash<QString, QString> cambiadas;
    for (const Editor *e : abiertosEn(ruta))
        cambiadas.insert(e->ruta(), hasta + e->ruta().mid(desde.size()));
    const bool acompanan = m.anotaciones >= 0;
    const QString notas = QStringLiteral(".notas.md");
    if (acompanan)
        for (const Editor *e : abiertosEn(ruta + notas))
            cambiadas.insert(e->ruta(), hasta + notas);
    if (!QDir().mkpath(QFileInfo(hasta).absolutePath()))
        return tr("No se puede crear la carpeta.");
    // En Windows no se puede mover una carpeta que se está vigilando.
    if (carpeta)
        m_vigia.soltarCarpeta(desde);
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
        return carpeta ? tr("No se puede mover la carpeta. ¿La está usando otro programa?") : nota ? tr("No se puede renombrar la nota.") : tr("No se puede mover el archivo.");
    }
    if (acompanan && !QFile::rename(desde + notas, hasta + notas)) {
        renombrar(hasta, desde); // las dos cosas o ninguna
        vigilar();
        return tr("No se pueden mover sus anotaciones. ¿Las está usando otro programa?");
    }

    for (int i = 0; i < m.antes.size(); ++i)
        if (m.seMuda(i)) {
            cambiadas.insert(m.antes[i], m.despues[i]);
            m_historial->mover(m.antes[i], m.despues[i]);
        }
    for (Cambiada &c : m_cambiado.notas)
        c.ruta = cambiadas.value(c.ruta, c.ruta);
    if (carpeta)
        m_arbol.renombrada(ruta, destino);
    m_sesion->renombradas(cambiadas);

    // Los enlaces. Cada nota se lee del disco en este momento, no de lo que se sabía.
    for (int i = 0; i < m.despues.size(); ++i) {
        const QString &r = m.despues[i];
        // Con cambios sin guardar, el enlace se cambia en lo que se está escribiendo. Su archivo no se toca.
        if (Editor *e = m_sesion->documentos()->de(r); e && e->sinGuardar()) {
            const QString t = e->texto();
            if (const auto cambios = cambiosDeEnlaces(t, i, m); !cambios.isEmpty()) {
                if (e->soloLectura())
                    *fallos += r;
                else
                    e->cambiarTexto(aplicar(t, cambios));
            }
            continue;
        }
        const Contenido c = leerNota(m_raiz + QLatin1Char('/') + r);
        if (!c.legible)
            continue;
        const auto cambios = cambiosDeEnlaces(c.texto, i, m);
        if (cambios.isEmpty())
            continue;
        QString error;
        if (!c.utf8 || huellaDe(codificar(c.texto, c.formato)) != c.huella) {
            *fallos += r;
            continue;
        }
        m_historial->anotar(r, c.texto, true);
        const QByteArray nuevo = codificar(aplicar(c.texto, cambios), c.formato);
        if (escribirSeguro(m_raiz + QLatin1Char('/') + r, nuevo, &error))
            hecha.notas.append({r, c, huellaDe(nuevo)});
        else
            *fallos += r;
    }
    m_ultima = std::move(hecha);
    emit cambioMudanza();
    m_porMostrar = destino;
    ponerAlDia(); // también relee las notas abiertas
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
    } else if (esOtro(ruta)) { // quién lo usa: a quién habría que cambiarle el enlace
        const Mudanza m = mudanzaDe(ruta, ruta + QStringLiteral(".x"));
        for (int i = 0; i < m_indice->notas.size(); ++i)
            if (!cambiosDeEnlaces(textoDe(i), i, m).isEmpty())
                origenes.insert(i);
    }
    r.insert(QStringLiteral("carpeta"), esCarpeta(ruta));
    r.insert(QStringLiteral("notas"), int(notas.size()));
    r.insert(QStringLiteral("otros"), archivos);
    r.insert(QStringLiteral("enlazan"), int(origenes.size()));
    return r;
}

QString Boveda::borrar(const QString &ruta, bool paraSiempre)
{
    terminarCambios();
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    if (ruta.isEmpty())
        return tr("No hay nada que borrar.");
    if (!red::responde(m_raiz))
        return red::mensaje();
    const bool carpeta = esCarpeta(ruta);
    const QStringList notas = notasEn(ruta);
    if (!carpeta && m_indice->numeroDe(ruta) < 0 && !esOtro(ruta))
        return tr("Ya no existe.");
    QStringList abiertos;
    for (Editor *e : abiertosEn(ruta)) {
        e->dejar();
        if (e->sinGuardar())
            return tr("«%1» está sin guardar: guárdalo o descarta los cambios antes de borrarlo.").arg(e->nombre());
        abiertos += e->ruta();
    }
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
        m_vigia.soltarCarpeta(archivo);
    if (QFileInfo::exists(archivo)) {
        if (paraSiempre) {
            if (!(carpeta ? QDir(archivo).removeRecursively() : QFile::remove(archivo))) {
                refrescar();
                return carpeta ? tr("No se ha podido borrar toda la carpeta.") : tr("No se puede borrar el archivo.");
            }
        } else if (!aLaPapelera(archivo)) {
            vigilar();
            return QStringLiteral("sin papelera");
        }
    }
    for (const QString &n : notas)
        m_historial->quitarRecuperacion(n);
    m_sesion->olvidar(notas + abiertos);
    ponerAlDia();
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
    m_porMostrar = ruta;
    ponerAlDia();
    return {};
}

void Boveda::filtrarRapida(const QString &texto)
{
    if (!m_indice || !texto.trimmed().endsWith(QLatin1Char('/'))) {
        // «nota#título»: los títulos de las notas que se llaman así. Un nombre también puede llevar «#».
        const auto corte = texto.lastIndexOf(QLatin1Char('#'));
        if (!m_indice || corte < 1 || texto.left(corte).trimmed().isEmpty()) {
            filtrar(m_rapida, texto, 50);
            return;
        }
        const QString nota = sinTildes(texto.left(corte)).simplified(), titulo = sinTildes(texto.mid(corte + 1)).simplified();
        QList<std::pair<int, int>> notas;
        for (int i = 0; i < m_indice->notas.size(); ++i)
            if (const int n = parecido(nota, sinTildes(nombreDeNota(m_indice->notas[i].ruta))); n >= 0)
                notas.append({n, i});
        std::stable_sort(notas.begin(), notas.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        if (notas.size() > 12)
            notas.resize(12);
        QList<Fila> filas;
        for (const auto &[n, i] : std::as_const(notas)) {
            const Nota *x = notaDeRuta(m_indice->notas[i].ruta);
            QList<std::pair<int, Fila>> suyos;
            for (const Encabezado &e : x ? x->encabezados : QList<Encabezado>())
                if (const int p = titulo.isEmpty() ? 0 : parecido(titulo, sinTildes(e.texto)); p >= 0)
                    suyos.append({p, {e.texto, nombreDeNota(m_indice->notas[i].ruta), QStringLiteral("apartado"), i, e.linea, titulo.isEmpty() ? e.nivel - 1 : 0}});
            std::stable_sort(suyos.begin(), suyos.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
            for (auto &s : suyos)
                filas += std::move(s.second);
            if (filas.size() > 200)
                break;
        }
        if (filas.isEmpty())
            filtrar(m_rapida, texto, 50);
        else
            m_rapida.poner(std::move(filas));
        return;
    }
    const QString consulta = sinTildes(texto.trimmed().chopped(1)).simplified();
    QList<std::pair<int, QString>> orden;
    for (const QString &c : m_indice->carpetas) {
        const QString ruta = c.mid(m_raiz.size() + 1);
        if (ruta.isEmpty())
            continue;
        int n = 0;
        if (!consulta.isEmpty()) {
            n = parecido(consulta, sinTildes(ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1)));
            n = n >= 0 ? n + 1000 : parecido(consulta, sinTildes(ruta));
        }
        if (n >= 0)
            orden.append({n, ruta});
    }
    std::sort(orden.begin(), orden.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    if (orden.size() > 200)
        orden.resize(200);
    m_carpetasRapida.clear();
    QList<Fila> filas;
    for (const auto &[n, ruta] : std::as_const(orden)) {
        filas.append({ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1), carpetaDe(ruta), QStringLiteral("carpeta"), -1, int(m_carpetasRapida.size())});
        m_carpetasRapida += ruta;
    }
    m_rapida.poner(std::move(filas));
}

void Boveda::filtrarMazos(const QString &texto)
{
    m_rutasMazos.clear();
    QList<std::pair<int, QString>> l;
    const QString q = sinTildes(texto).simplified();
    if (m_indice)
        for (const QString &r : m_indice->otros)
            if (r.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive) || r.endsWith(QLatin1String(".tsv"), Qt::CaseInsensitive))
                if (const int n = q.isEmpty() ? 0 : parecido(q, sinTildes(r)); n >= 0)
                    l.append({-n, r});
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first < b.first : a.second.compare(b.second, Qt::CaseInsensitive) < 0; });
    QList<Fila> filas;
    for (const auto &[n, r] : std::as_const(l)) {
        filas.append({r.section(QLatin1Char('/'), -1).section(QLatin1Char('.'), 0, -2), carpetaDe(r), QStringLiteral("nota"), -1, int(m_rutasMazos.size())});
        m_rutasMazos += r;
    }
    if (filas.isEmpty())
        filas.append({tr("No hay ningún .csv en la bóveda que se parezca"), QString(), QStringLiteral("aviso")});
    m_mazos.poner(std::move(filas));
}

void Boveda::filtrarMover(const QString &texto, const QString &ruta)
{
    m_destinosMover.clear();
    QList<Fila> filas;
    if (!m_indice) {
        m_carpetasMover.poner({});
        return;
    }
    const auto carpetaDeElla = ruta.contains(QLatin1Char('/')) ? ruta.left(ruta.lastIndexOf(QLatin1Char('/'))) : QString();
    const bool esUna = esCarpeta(ruta);
    const auto dentro = [&](const QString &c) { return esUna && (c == ruta || c.startsWith(ruta + QLatin1Char('/'))); };
    QString escrita = texto.trimmed();
    while (escrita.endsWith(QLatin1Char('/')))
        escrita.chop(1);
    while (escrita.startsWith(QLatin1Char('/')))
        escrita.remove(0, 1);
    const QString consulta = sinTildes(escrita).simplified();

    QStringList todas{QString()}; // la primera, la raíz
    for (const QString &c : m_indice->carpetas)
        if (c.size() > m_raiz.size() + 1)
            todas += c.mid(m_raiz.size() + 1);
    bool existe = false;
    QList<std::pair<int, QString>> orden;
    for (const QString &c : std::as_const(todas)) {
        if (!c.isEmpty() && c.compare(escrita, Qt::CaseInsensitive) == 0)
            existe = true;
        if (c == carpetaDeElla || dentro(c))
            continue;
        int n = 0;
        if (!consulta.isEmpty()) {
            const QString nombre = c.isEmpty() ? QStringLiteral("raiz") : c.mid(c.lastIndexOf(QLatin1Char('/')) + 1);
            n = parecido(consulta, sinTildes(nombre));
            n = n >= 0 ? n + 1000 : parecido(consulta, sinTildes(c));
            if (n < 0)
                continue;
        }
        orden.append({n, c});
    }
    std::stable_sort(orden.begin(), orden.end(), [](const auto &x, const auto &y) {
        return x.first != y.first ? x.first > y.first : x.second.compare(y.second, Qt::CaseInsensitive) < 0;
    });
    for (const auto &[n, c] : std::as_const(orden)) {
        filas.append({c.isEmpty() ? tr("/ (raíz de la bóveda)") : c.mid(c.lastIndexOf(QLatin1Char('/')) + 1),
                      c.isEmpty() ? QString() : carpetaDe(c), QStringLiteral("carpeta"), -1, int(m_destinosMover.size())});
        m_destinosMover += c;
    }
    QString nueva;
    if (!escrita.isEmpty() && !existe && destinoValido(escrita, &nueva).isEmpty() && !dentro(nueva)) {
        filas.append({tr("Crear «%1» y mover allí").arg(nueva), QString(), QStringLiteral("carpeta"), -1, int(m_destinosMover.size())});
        m_destinosMover += nueva;
    }
    m_carpetasMover.poner(std::move(filas));
}

QString Boveda::abrirDatos(const QString &archivo)
{
    QString error;
    const QString a = m_datos.archivo(archivo, &error);
    return a.isEmpty() ? error : abrirExterna(a);
}

QVariantMap Boveda::snippet(int cual) const
{
    QString t = datos::expandir(m_datos.snippets().value(cual).texto, QDate::currentDate(), Preferencias().valor(QStringLiteral("fecha"), QString()).toString());
    const auto i = t.indexOf(QLatin1String("{{cursor}}"));
    if (i >= 0)
        t.remove(i, 10);
    return {{QStringLiteral("texto"), t}, {QStringLiteral("atras"), i >= 0 ? int(t.size() - i) : 0}};
}

QString Boveda::persona(int cual) const
{
    for (const datos::Persona &p : m_datos.arroba())
        if (p.fila == cual)
            return QLatin1Char('@') + p.insertar;
    return {};
}

Sugerencias Boveda::sugerencias(Contexto c, const QString &ruta, const QTextDocument *texto) const
{
    c.nota = m_indice ? m_indice->numeroDe(ruta) : -1;
    c.hora = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    if (c.antes.contains(QLatin1String("[[#"))) { // los de esta nota, tal como está ahora
        Nota n;
        QStringList nada;
        analizarNota(texto->toPlainText(), n, nada);
        c.titulos = n.encabezados;
    }
    return sugerir(c, m_indice.get(), m_todasEtiquetas, m_datos);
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

// La nota abierta que lo sea o, si no, la de la bóveda; antes la que lleve ese nombre.
static QString laQueSea(Sesion *sesion, const Indice *indice, bool Nota::*clase, bool (*es)(const QString &), QLatin1String nombre)
{
    QString abierta;
    for (Editor *e : sesion->documentos()->lista()) {
        const int n = indice ? indice->numeroDe(e->ruta()) : -1;
        if (e->abierta() && (n >= 0 ? indice->notas[n].*clase : e->documento() && es(e->texto())))
            abierta = e->ruta();
    }
    if (!abierta.isEmpty() || !indice)
        return abierta;
    QString otra;
    for (const Nota &n : indice->notas)
        if (n.*clase && (otra.isEmpty() || (!sinTildes(otra).contains(nombre) && sinTildes(n.ruta).contains(nombre))))
            otra = n.ruta;
    return otra;
}
QString Boveda::agenda() const { return laQueSea(m_sesion, m_indice.get(), &Nota::agenda, &agenda::esAgenda, QLatin1String("agenda")); }
QString Boveda::procesos() const { return laQueSea(m_sesion, m_indice.get(), &Nota::procesos, &procesos::esProcesos, QLatin1String("proceso")); }

void Boveda::ponerCuentas(const QString &ruta, const QVariantList &cuentas)
{
    if (ruta != agenda() || cuentas == m_cuentas)
        return;
    m_cuentas = cuentas;
    emit cambioCuentas();
}
void Boveda::leerCuentas()
{
    const QString ruta = agenda();
    const int n = m_indice ? m_indice->numeroDe(ruta) : -1;
    if (n < 0) {
        if (ruta.isEmpty())
            ponerCuentas(ruta, {});
        return;
    }
    const QString hoy = QDate::currentDate().toString(Qt::ISODate), clave = ruta + QLatin1Char('|') + QString::number(m_indice->notas[n].fecha) + hoy;
    if (clave == m_cuentasDe)
        return;
    m_cuentasDe = clave;
    ponerCuentas(ruta, VistaAgenda::cuentasDe(agenda::leer(leerTexto(m_indice->archivo(n)), hoy), hoy));
}

static qsizetype marcaEn(const QString &texto) // dónde empieza la «#» o la «@» del final; -1 si no hay
{
    const qsizetype i = texto.lastIndexOf(QLatin1Char(' ')) + 1;
    return i < texto.size() && (texto[i] == QLatin1Char('#') || texto[i] == QLatin1Char('@')) ? i : -1;
}
QString Boveda::completar(const QString &texto, const QString &elegida) const
{
    const qsizetype i = marcaEn(texto);
    return i < 0 ? texto : texto.left(i) + QString(elegida).replace(QLatin1Char(' '), QLatin1Char('_')) + QLatin1Char(' ');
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
    if (red::caida(m_raiz)) { // buscar lee las notas: se quedaría esperando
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
    // La agenda, aparte: de ella salen tareas y eventos, no líneas.
    const QString rutaAgenda = agenda();
    const int notaAgenda = m_indice->numeroDe(rutaAgenda);
    QString textoAgenda;
    if (const Editor *e = m_sesion->documentos()->de(rutaAgenda); e && !rutaAgenda.isEmpty())
        textoAgenda = e->texto();
    // Y los procesos, igual.
    const QString rutaProcesos = procesos();
    const int notaProcesos = m_indice->numeroDe(rutaProcesos);
    QString textoProcesos;
    if (const Editor *e = m_sesion->documentos()->de(rutaProcesos); e && !rutaProcesos.isEmpty())
        textoProcesos = e->texto();
    QStringList personas;
    for (const datos::Persona &p : datos()->arroba())
        personas += p.insertar;
    // Mientras se escribe una etiqueta o una persona, las que se parecen.
    QList<Fila> ofrecidas;
    if (const qsizetype i = marcaEn(texto); i >= 0) {
        Contexto c;
        c.antes = QStringLiteral("x ") + texto.mid(i);
        const QString puesta = sinTildes(texto.mid(i)).replace(QLatin1Char('_'), QLatin1Char(' '));
        for (const Sugerencia &s : sugerencias(c, {}, nullptr).lista) {
            const QString t = s.texto.trimmed();
            if ((s.tipo != QLatin1String("etiqueta") && s.tipo != QLatin1String("persona")) || ofrecidas.size() == 6)
                continue;
            if (sinTildes(t) == puesta) {
                ofrecidas.clear(); // ya está entera
                break;
            }
            ofrecidas.append({t, s.detalle, QStringLiteral("completa")});
        }
    }
    QThreadPool::globalInstance()->start([this, texto, cancelar, indice = m_indice, cambiadas, notaAgenda, textoAgenda, notaProcesos, textoProcesos, personas, ofrecidas] {
        auto encontrados = indice->buscar(texto, cambiadas, *cancelar);
        QList<Fila> filas = ofrecidas;
        int enAgenda = 0;
        if (notaAgenda >= 0 || !textoAgenda.isEmpty()) {
            encontrados.removeIf([&](const Resultado &r) { return r.nota == notaAgenda; });
            const QString hoy = QDate::currentDate().toString(Qt::ISODate);
            const QList<Fila> suyas = VistaAgenda::hallar(textoAgenda.isEmpty() ? leerTexto(indice->archivo(notaAgenda)) : textoAgenda, texto, hoy, notaAgenda >= 0 ? notaAgenda : -2);
            for (const Fila &f : suyas)
                enAgenda += f.tipo == QLatin1String("agenda");
            filas += suyas;
        }
        int enProcesos = 0;
        if (notaProcesos >= 0 || !textoProcesos.isEmpty()) {
            encontrados.removeIf([&](const Resultado &r) { return r.nota == notaProcesos; });
            const QList<Fila> suyas = VistaProcesos::hallar(textoProcesos.isEmpty() ? leerTexto(indice->archivo(notaProcesos)) : textoProcesos, texto, notaProcesos >= 0 ? notaProcesos : -2, personas);
            enProcesos = qMax(0, int(suyas.size()) - 1);
            filas += suyas;
        }
        const bool conGrupos = !filas.isEmpty();
        if (conGrupos && !encontrados.isEmpty())
            filas.append({tr("Notas"), {}, QStringLiteral("seccion")});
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
        QString aviso = encontrados.isEmpty() ? (enAgenda || enProcesos ? QString() : tr("Nada"))
            : tr("%1 en %2").arg(plural(veces, tr("vez"), tr("veces")), plural(int(encontrados.size()), tr("nota"), tr("notas")));
        // Con las letras salteadas o a medias, los nombres que se parecen.
        if (const QString q = sinTildes(texto).simplified(); q.size() > 1 && !q.contains(QLatin1Char('"')) && !q.contains(QLatin1Char('#')) && !q.contains(QLatin1Char(':'))) {
            QSet<int> ya;
            for (const Resultado &r : encontrados)
                ya += r.nota;
            QList<std::pair<int, int>> otras;
            for (int i = 0; i < indice->notas.size(); ++i)
                if (const int n = ya.contains(i) ? -1 : parecido(q, sinTildes(nombreDeNota(indice->notas[i].ruta))); n >= 0)
                    otras.append({n, i});
            std::stable_sort(otras.begin(), otras.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
            if (!otras.isEmpty())
                filas.append({tr("Nombres parecidos"), {}, QStringLiteral("seccion")});
            for (const auto &[n, i] : otras.mid(0, 10))
                filas.append({nombreDeNota(indice->notas[i].ruta), carpetaDe(indice->notas[i].ruta), QStringLiteral("nota"), i});
        }
        if (enProcesos)
            aviso = QString::number(enProcesos) + tr(" en procesos") + (aviso.isEmpty() ? QString() : QStringLiteral(" · ") + aviso);
        if (enAgenda)
            aviso = plural(enAgenda, tr("cosa"), tr("cosas")) + tr(" en la agenda") + (aviso.isEmpty() ? QString() : QStringLiteral(" · ") + aviso);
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

void Boveda::verFicha(int cual, const QString &filtro)
{
    m_verFicha = cual;
    m_filtroFicha = filtro;
    mostrarFicha();
}

void Boveda::mostrarFicha()
{
    if (!m_indice) {
        m_ficha.poner({});
        return;
    }
    const int nota = notaActual();
    const QString ruta = m_sesion->actual()->ruta();
    const Nota *actual = notaDeRuta(ruta);
    const QString consulta = sinTildes(m_filtroFicha).remove(QLatin1Char('#')).trimmed();
    // Todas las letras, en orden aunque no seguidas; lo más parecido, primero.
    const auto puntos = [&](const QString &texto) { return consulta.isEmpty() ? 0 : parecido(consulta, sinTildes(texto)); };
    struct Trozo { // una fila, con las que van debajo
        int puntos;
        QList<Fila> filas;
    };
    const auto juntar = [](QList<Trozo> t) {
        std::stable_sort(t.begin(), t.end(), [](const Trozo &a, const Trozo &b) { return a.puntos > b.puntos; });
        QList<Fila> r;
        for (const Trozo &x : std::as_const(t))
            r += x.filas;
        return r;
    };
    QList<Fila> filas;
    // Una sección con su cuenta; si queda vacía, se dice.
    const auto seccion = [&](const QString &titulo, const QString &nada, QList<Fila> dentro, qsizetype cuantas) {
        filas.append({titulo, QString::number(cuantas), QStringLiteral("seccion")});
        if (dentro.isEmpty())
            filas.append({consulta.isEmpty() ? nada : tr("Nada con ese filtro."), {}, QStringLiteral("aviso")});
        filas += dentro;
    };

    if (m_verFicha == Snippets || m_verFicha == Personas) {
        QList<Trozo> todos;
        if (m_verFicha == Snippets) {
            const auto &lista = m_datos.snippets();
            for (int i = 0; i < lista.size(); ++i) {
                int n = puntos(lista[i].nombre);
                if (n < 0 && sinTildes(lista[i].texto).contains(consulta))
                    n = 0; // por lo que lleva dentro
                if (n < 0)
                    continue;
                const QString corto = lista[i].texto.simplified().left(90);
                todos.append({n, {{lista[i].nombre, corto.isEmpty() ? tr("(vacío)") : corto, QStringLiteral("snippet"), -1, i}}});
            }
        } else {
            const datos::Personas &p = m_datos.personas();
            QList<datos::Persona> gente = m_datos.arroba();
            std::stable_sort(gente.begin(), gente.end(), [](const auto &a, const auto &b) { return sinTildes(a.nombre) < sinTildes(b.nombre); });
            for (const datos::Persona &x : std::as_const(gente)) {
                int n = puntos(x.nombre);
                n = n >= 0 ? n + 1000 : puntos(x.detalle);
                if (n < 0 && sinTildes(p.filas[x.fila].join(QLatin1Char(' '))).contains(consulta))
                    n = 0;
                if (n >= 0)
                    todos.append({n, {{x.nombre, x.detalle, QStringLiteral("persona"), -1, x.fila}}});
            }
        }
        filas = juntar(std::move(todos));
        if (filas.isEmpty())
            filas.append({!consulta.isEmpty() ? tr("Nada con ese filtro.") : m_verFicha == Snippets ? tr("Aún no hay snippets. Se insertan escribiendo «/» en una nota.") : tr("Aún no hay personas. Se insertan escribiendo «@» en una nota."), {}, QStringLiteral("aviso")});
    } else if (m_verFicha == Etiquetas) {
        QList<Trozo> suyas, todas, libres;
        // Las del texto abierto, aunque no esté guardado: cada una, una vez, con las veces que sale.
        QStringList escritas;
        if (const auto it = m_externas.constFind(ruta); it != m_externas.cend())
            escritas = it->etiquetas;
        else if (const Editor *e = m_sesion->actual(); !ruta.isEmpty() && esMarkdown(e->nombre()))
            for (const EtiquetaEscrita &x : etiquetasDe(e->texto()))
                escritas += x.texto;
        QHash<QString, int> veces;
        for (const QString &t : std::as_const(escritas))
            ++veces[t.toLower()];
        const auto poner = [&](QList<Trozo> &donde, const QString &t, const QString &detalle) {
            if (const int n = puntos(t); n >= 0)
                donde.append({n, {{QLatin1Char('#') + t, detalle, QStringLiteral("etiqueta")}}});
        };
        for (const QString &t : std::as_const(escritas))
            if (const int n = veces.take(t.toLower()))
                poner(suyas, t, QString::number(n));
        QSet<QString> usadas;
        for (const Etiqueta &e : std::as_const(m_todasEtiquetas)) {
            usadas += e.clave;
            poner(todas, e.texto, QString::number(e.notas));
        }
        for (const QString &t : m_datos.etiquetas())
            if (!usadas.contains(t.toLower()))
                poner(libres, t, {});
        const auto a = suyas.size(), b = todas.size(), c = libres.size();
        seccion(tr("En esta nota"), tr("Esta nota no tiene etiquetas."), juntar(std::move(suyas)), a);
        seccion(tr("En la bóveda"), tr("No hay etiquetas."), juntar(std::move(todas)), b);
        if (c)
            seccion(tr("De la lista base, sin usar"), {}, juntar(std::move(libres)), c);
    } else if (!actual) {
        filas.append({tr("No hay ninguna nota abierta."), {}, QStringLiteral("aviso")});
    } else if (m_verFicha == Esquema) {
        QList<Trozo> todos;
        for (const Encabezado &e : actual->encabezados)
            if (const int n = puntos(e.texto); n >= 0)
                todos.append({n, {{e.texto, {}, QStringLiteral("titulo"), nota, e.linea, consulta.isEmpty() ? e.nivel - 1 : 0}}});
        filas = juntar(std::move(todos));
        if (filas.isEmpty())
            filas.append({consulta.isEmpty() ? tr("Esta nota no tiene encabezados.") : tr("Nada con ese filtro."), {}, QStringLiteral("aviso")});
    } else {
        const Nota &n = *actual;
        QList<Trozo> entran, salen;
        const auto deNota = [&](const QString &r) { const int k = puntos(nombreDeNota(r)); return k >= 0 ? k + 1000 : puntos(r); };
        int previo = -1;
        QStringList lineas;
        for (const Entrante &e : n.entrantes) {
            if (m_indice->notas[e.origen].ruta == n.ruta + QLatin1String(".notas.md"))
                continue; // sus propias anotaciones: para eso está su panel
            const QString &ruta = m_indice->notas[e.origen].ruta;
            const int k = deNota(ruta);
            if (k < 0)
                continue;
            if (e.origen != previo) {
                previo = e.origen;
                lineas = textoDe(e.origen).split(QLatin1Char('\n'));
                entran.append({k, {{nombreDeNota(ruta), carpetaDe(ruta), QStringLiteral("nota"), e.origen, e.linea}}});
            }
            entran.last().filas.append({lineas.value(e.linea).trimmed().left(140).toHtmlEscaped(), {}, QStringLiteral("linea"), e.origen, e.linea, 1});
        }
        for (const Enlace &e : n.enlaces)
            if (const int k = puntos(e.texto); k >= 0)
                salen.append({k, {{e.texto, e.destino < 0 ? tr("no existe") : carpetaDe(m_indice->notas[e.destino].ruta),
                              e.destino < 0 ? QStringLiteral("rota") : QStringLiteral("nota"), e.destino}}});
        const auto a = entran.size(), b = salen.size();
        seccion(tr("Enlaces entrantes"), tr("Ninguna nota enlaza aquí."), juntar(std::move(entran)), a);
        seccion(tr("Enlaces salientes"), tr("Esta nota no enlaza a otras."), juntar(std::move(salen)), b);
    }
    m_ficha.poner(std::move(filas));
}

QVariantList Boveda::seccionesDe(const QString &ruta, int linea) const
{
    const Nota *n = notaDeRuta(ruta);
    QList<const Encabezado *> pila;
    if (n)
        for (const Encabezado &e : n->encabezados) {
            if (e.linea > linea)
                break;
            while (!pila.isEmpty() && pila.last()->nivel >= e.nivel)
                pila.removeLast();
            pila += &e;
        }
    QVariantList r;
    for (const Encabezado *e : std::as_const(pila))
        r += QVariantMap{{QStringLiteral("texto"), e->texto}, {QStringLiteral("linea"), e->linea}};
    return r;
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
    if ((desde < 0 && !m_sesion->actual()->externa()) || !m_indice || posicion < 0 || posicion > texto.size())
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
    return m_indice->resolver(sinBarra(dentro.section(QLatin1Char('|'), 0, 0)), desde);
}

QVariantMap Boveda::destinoDe(const QString &enlace, const QString &desde) const
{
    if (!m_indice)
        return {};
    const Destino partido = partirAncla(enlace);
    const auto archivo = [&]() -> QVariantMap {
        const QString a = m_indice->adjunto(enlace, carpetaDe(esExterna(desde) ? desde : m_raiz + QLatin1Char('/') + desde), true);
        return a.isEmpty() ? QVariantMap{} : QVariantMap{{QStringLiteral("archivo"), a}, {QStringLiteral("ancla"), partido.ancla}};
    };
    if (!tipoDeAdjunto(partido.archivo).isEmpty() || !tipoDeAdjunto(enlace.section(QLatin1Char('#'), 0, 0)).isEmpty())
        return archivo();
    // «#Encabezado» de un archivo de fuera: está en él mismo.
    const bool aqui = enlace.startsWith(QLatin1Char('#')) && esExterna(desde);
    const Indice::Lugar l = aqui ? Indice::Lugar{-1, enlace.mid(1)} : m_indice->lugarDe(enlace, desde);
    if (l.nota < 0 && !aqui) {
        return archivo(); // otro cualquiera: un .txt, un .epub…
    }
    int linea = -1;
    if (!l.encabezado.isEmpty())
        if (const Nota *n = notaDeRuta(aqui ? desde : m_indice->notas[l.nota].ruta)) {
            const QString clave = claveDeEncabezado(l.encabezado.section(QLatin1Char('#'), -1));
            for (const Encabezado &e : n->encabezados)
                if (claveDeEncabezado(e.texto) == clave) {
                    linea = e.linea;
                    break;
                }
        }
    // «#L42» en una nota es una línea, si no hay un encabezado que se llame así.
    return {{QStringLiteral("nota"), l.nota}, {QStringLiteral("linea"), linea}, {QStringLiteral("ancla"), linea < 0 && partido.ancla.startsWith(QLatin1Char('L'), Qt::CaseInsensitive) ? partido.ancla : QString()}};
}

Leyente Boveda::leyente() const
{
    Leyente l;
    const auto indice = m_indice;
    l.nota = [indice](const QString &destino, const QString &desde) -> Leyente::Destino {
        if (!indice)
            return {};
        const Indice::Lugar x = indice->lugarDe(destino, desde);
        if (x.nota < 0)
            return {destino.startsWith(QLatin1Char('#')), {}, {}};
        return {true, indice->notas[x.nota].ruta, x.encabezado.section(QLatin1Char('#'), -1)};
    };
    l.adjunto = [indice](const QString &destino, const QString &desde) {
        return indice ? indice->adjunto(destino, carpetaDe(esExterna(desde) ? desde : indice->raiz + QLatin1Char('/') + desde)) : QString();
    };
    l.texto = [this](const QString &ruta) { return textoDe(m_indice->numeroDe(ruta)); };
    return l;
}

Leyente Boveda::leyenteAparte() const
{
    Leyente l = leyente();
    QHash<QString, QString> abiertas;
    for (const Editor *e : m_sesion->documentos()->lista())
        abiertas.insert(e->ruta(), e->texto());
    l.texto = [indice = m_indice, abiertas](const QString &ruta) {
        if (const auto i = abiertas.constFind(ruta); i != abiertas.cend())
            return *i;
        const int n = indice ? indice->numeroDe(ruta) : -1;
        return n < 0 ? QString() : leerTexto(indice->archivo(n));
    };
    return l;
}

QStringList Boveda::notasDentro(const QString &carpeta) const
{
    QStringList r;
    if (m_indice)
        for (const Nota &n : m_indice->notas)
            if (carpeta.isEmpty() || n.ruta.startsWith(carpeta + QLatin1Char('/')))
                r += n.ruta;
    QCollator c{QLocale(QLocale::Spanish)};
    c.setNumericMode(true);
    c.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(r.begin(), r.end(), [&](const QString &a, const QString &b) {
        const QStringList x = a.split(QLatin1Char('/')), y = b.split(QLatin1Char('/'));
        qsizetype i = 0;
        while (i + 1 < x.size() && i + 1 < y.size() && x[i] == y[i])
            ++i;
        if ((i + 1 < x.size()) != (i + 1 < y.size()))
            return i + 1 < x.size(); // las carpetas, antes
        const int n = c.compare(x[i], y[i]);
        return n ? n < 0 : a < b;
    });
    return r;
}

QString Boveda::enlaceEscrito(const QString &texto, int posicion) const
{
    if (posicion < 0 || posicion > texto.size())
        return {};
    const auto a = texto.lastIndexOf(QLatin1Char('\n'), qMax(0, posicion - 1)) + 1, f = texto.indexOf(QLatin1Char('\n'), posicion);
    if (posicion < a) // al principio de una línea
        return {};
    const QString l = texto.mid(a, (f < 0 ? texto.size() : f) - a);
    const int c = posicion - int(a);
    using RE = QRegularExpression;
    static const RE wiki(QStringLiteral("!?\\[\\[([^\\]\\n]+?)\\]\\]")), md(QStringLiteral("!?\\[(?:\\\\.|[^\\]\\\\\\n])*\\]\\((?:<([^<>\\n]+)>|([^)\\s<]+))(?:\\s+(?:\"[^\"\\n]*\"|'[^'\\n]*'))?\\)")), web(QStringLiteral("(?:https?://|www\\.|mailto:)[^\\s<>\"'`|\\])]+"), RE::CaseInsensitiveOption),
        correo(QStringLiteral("[\\w.+-]+@[\\w-]+(?:\\.[\\w-]+)+")), etiqueta(QStringLiteral("(?<![\\p{L}\\p{N}_#/&\\\\])#[^\\s'!\"#$%&()*+,.:;<=>?@^`{|}~\\[\\]\\\\]+")), fuera(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));
    const auto en = [&](const RE &re, int grupo) {
        for (auto it = re.globalMatch(l); it.hasNext();)
            if (const auto m = it.next(); c >= m.capturedStart() && c <= m.capturedEnd())
                return m.captured(grupo);
        return QString();
    };
    if (const QString s = en(wiki, 1); !s.isEmpty())
        return QStringLiteral("nota:") + sinBarra(s.section(QLatin1Char('|'), 0, 0)).trimmed();
    QString s2 = en(md, 1); // entre «<» y «>», con sus espacios
    if (s2.isEmpty())
        s2 = en(md, 2);
    if (const QString &s = s2; !s.isEmpty())
        return fuera.match(s).hasMatch() ? s : QStringLiteral("nota:") + QUrl::fromPercentEncoding(s.toUtf8());
    if (QString s = en(web, 0); !s.isEmpty()) {
        while (!s.isEmpty() && QStringLiteral(".,;:!?").contains(s.back()))
            s.chop(1);
        return s.startsWith(QLatin1String("www."), Qt::CaseInsensitive) ? QStringLiteral("https://") + s : s;
    }
    if (const QString s = en(correo, 0); !s.isEmpty())
        return QStringLiteral("mailto:") + s;
    if (const QString s = en(etiqueta, 0); !s.isEmpty())
        return QStringLiteral("etiqueta:") + s;
    return {};
}

QString Boveda::citaDe(const QString &texto, const QString &destino, int linea) const { return citaDeEnlace(texto, destino, linea); }

QVariantMap Boveda::lineaDe(const QString &texto, const QString &ancla, const QString &cita) const
{
    bool hallada = true;
    const int l = lineaDeAncla(texto, ancla, cita, &hallada);
    return {{QStringLiteral("linea"), l}, {QStringLiteral("hallada"), hallada}};
}

int Boveda::lineaEn(const QString &texto, int posicion) const { return int(QStringView(texto).left(qMax(0, posicion)).count(u'\n')); }
