#include "boveda.h"
#include "enlaces.h"
#include "texto.h"

#include <QDir>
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
        s += QLatin1String("<font color=\"#38bdf8\"><b>") + l.texto.mid(a, largo).toHtmlEscaped() + QLatin1String("</b></font>");
        pos = a + largo;
    }
    return s + l.texto.mid(pos).toHtmlEscaped();
}

} // namespace

Boveda::Boveda(Editor *editor, QObject *padre)
    : QObject(padre)
    , m_editor(editor)
    , m_cancelarCarga(std::make_shared<std::atomic_bool>(false))
    , m_cancelarBusqueda(std::make_shared<std::atomic_bool>(false))
{
    m_calma.setSingleShot(true);
    m_calma.setInterval(800); // OneDrive suele traer varios archivos seguidos
    connect(&m_calma, &QTimer::timeout, this, &Boveda::refrescar);
    connect(&m_vigia, &QFileSystemWatcher::directoryChanged, this, [this] { m_calma.start(); });
    connect(m_editor, &Editor::guardada, this, [this](const QString &r) { releer({r}); });
    connect(m_editor, &Editor::cambiadaFuera, this, [this](const QString &r) { releer({r}); });
    connect(m_editor, &Editor::creada, this, [this] { refrescar(); });
    connect(m_editor, &Editor::cambioNota, this, [this] {
        emit cambioIndice();
        mostrarFicha();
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
            m_editor->ponerBoveda(raiz, m_escribible, esEjemplo(), m_historial);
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
            devolverMemoria();
        }, Qt::QueuedConnection);
    });
}

void Boveda::permitirEscribir(bool si)
{
    if (esEjemplo() || m_raiz.isEmpty() || si == m_escribible)
        return;
    if (!si && !m_editor->dejar())
        return;
    m_escribible = si;
    QSettings a = ajustes();
    QStringList con = a.value(QStringLiteral("escribir")).toStringList();
    con.removeAll(m_raiz);
    if (si)
        con += m_raiz;
    a.setValue(QStringLiteral("escribir"), con);
    m_editor->ponerPermiso(si);
    ponerResumen();
    emit cambioEstado();
}

// Cambia de índice sin que la interfaz lo note: las listas solo se tocan si hay algo distinto.
void Boveda::poner(std::shared_ptr<const Indice> indice)
{
    m_indice = std::move(indice);
    m_todasEtiquetas = m_indice->resumenEtiquetas();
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
    m_editor->comprobarDisco();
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
    return m_indice && m_editor->abierta() ? m_indice->numeroDe(m_editor->ruta()) : -1;
}

void Boveda::abrirNota(int nota)
{
    if (!valida(nota))
        return;
    const QString ruta = m_indice->notas[nota].ruta;
    m_editor->abrir(ruta);
    if (m_pendientes.removeAll(ruta))
        emit cambioEstado();
}

// ---------- Operaciones ----------

QString Boveda::destinoValido(const QString &escrita, QString *ruta) const
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    QString r = limpiarRuta(escrita);
    if (esMarkdown(r))
        r = limpiarRuta(r.left(r.lastIndexOf(QLatin1Char('.'))));
    if (r.isEmpty())
        return tr("Escribe un nombre.");
    *ruta = r + QStringLiteral(".md");
    // OneDrive y Windows no distinguen mayúsculas: «nota» y «Nota» chocarían.
    for (const Nota &n : m_indice->notas)
        if (n.ruta != m_renombrando && n.ruta.compare(*ruta, Qt::CaseInsensitive) == 0)
            return tr("Ya existe una nota con ese nombre.");
    return {};
}

QString Boveda::crear(const QString &escrita)
{
    QString ruta;
    m_renombrando.clear();
    if (const QString e = destinoValido(escrita, &ruta); !e.isEmpty())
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

QString Boveda::prepararRenombrar(const QString &escrita)
{
    m_afectadas.poner({});
    QString ruta;
    m_renombrando = m_editor->ruta();
    if (const QString e = destinoValido(escrita, &ruta); !e.isEmpty())
        return e;
    const int nota = notaActual();
    if (nota < 0)
        return tr("No hay ninguna nota abierta.");
    const QString actual = m_editor->ruta();
    if (esMarkdown(actual) && !actual.endsWith(QLatin1String(".md")))
        ruta = ruta.left(ruta.size() - 3) + actual.mid(actual.lastIndexOf(QLatin1Char('.'))); // conserva «.markdown»
    if (ruta == actual)
        return tr("Es el nombre que ya tiene.");
    const QString destino = m_raiz + QLatin1Char('/') + ruta;
    if (QFile::exists(destino) && ruta.compare(actual, Qt::CaseInsensitive) != 0)
        return tr("Ya existe una nota con ese nombre.");
    const Mudanza m(m_indice->rutas(), nota, ruta, m_raiz);
    QList<Fila> filas;
    for (int i = 0; i < m_indice->notas.size(); ++i) {
        if (i != nota && m_indice->notas[i].enlaces.isEmpty())
            continue; // sin enlaces no hay nada que cambiar
        const auto n = cambiosDeEnlaces(textoDe(i), i, m).size();
        if (n)
            filas.append({nombreDeNota(m_indice->notas[i].ruta), plural(int(n), tr("enlace"), tr("enlaces")), QStringLiteral("aviso"), i});
    }
    m_afectadas.poner(std::move(filas));
    return {};
}

QString Boveda::renombrar(const QString &escrita)
{
    if (const QString e = prepararRenombrar(escrita); !e.isEmpty())
        return e;
    if (m_editor->soloLectura())
        return tr("Esta nota es de solo lectura.");
    if (!m_editor->guardar())
        return m_editor->error();
    QString ruta;
    destinoValido(escrita, &ruta);
    const QString actual = m_editor->ruta();
    ruta = ruta.left(ruta.size() - 3) + actual.mid(actual.lastIndexOf(QLatin1Char('.')));
    const int nota = notaActual();
    const Mudanza m(m_indice->rutas(), nota, ruta, m_raiz);
    const QString desde = m_raiz + QLatin1Char('/') + actual, hasta = m_raiz + QLatin1Char('/') + ruta;

    if (!QDir().mkpath(QFileInfo(hasta).absolutePath()))
        return tr("No se puede crear la carpeta.");
    // QFile::rename no pisa un archivo que exista. Cambiar solo mayúsculas va en dos pasos.
    if (actual.compare(ruta, Qt::CaseInsensitive) == 0) {
        const QString paso = hasta + QStringLiteral(".renombrando");
        if (!QFile::rename(desde, paso))
            return tr("No se puede renombrar la nota.");
        if (!QFile::rename(paso, hasta)) {
            QFile::rename(paso, desde);
            return tr("No se puede renombrar la nota.");
        }
    } else if (!QFile::rename(desde, hasta)) {
        return tr("No se puede renombrar la nota.");
    }
    m_historial->mover(actual, ruta);
    m_editor->renombrada(ruta);

    // Los enlaces de las demás. Cada nota se lee del disco en este momento, no de lo que se sabía.
    QStringList fallos;
    for (int i = 0; i < m_indice->notas.size(); ++i) {
        const QString r = m.despues[i];
        if (i != nota && m_indice->notas[i].enlaces.isEmpty())
            continue;
        const Contenido c = leerNota(m_raiz + QLatin1Char('/') + r);
        if (!c.legible)
            continue;
        const auto cambios = cambiosDeEnlaces(c.texto, i, m);
        if (cambios.isEmpty())
            continue;
        QString error;
        const QByteArray original = codificar(c.texto, c.formato);
        if (!c.utf8 || huellaDe(original) != c.huella) {
            fallos += r;
            continue;
        }
        m_historial->anotar(r, c.texto, true);
        if (!escribirSeguro(m_raiz + QLatin1Char('/') + r, codificar(aplicar(c.texto, cambios), c.formato), &error))
            fallos += r;
    }
    m_editor->comprobarDisco(); // por si la propia nota también tenía enlaces que cambiar
    refrescar();
    if (!fallos.isEmpty())
        return tr("La nota se ha renombrado, pero no se han podido actualizar los enlaces de: %1").arg(fallos.join(QStringLiteral(", ")));
    return {};
}

int Boveda::cuantasEnlazan() const
{
    const int n = notaActual();
    if (n < 0)
        return 0;
    QSet<int> origenes;
    for (const Entrante &e : m_indice->notas[n].entrantes)
        origenes.insert(e.origen);
    return int(origenes.size());
}

QString Boveda::borrar(bool paraSiempre)
{
    if (!m_escribible || !m_editor->abierta())
        return tr("La bóveda está abierta en solo lectura.");
    const QString ruta = m_editor->ruta();
    const QString archivo = m_raiz + QLatin1Char('/') + ruta;
    // Una versión en el historial antes que nada: la del disco y, si es distinta, la de la pantalla.
    const Contenido c = leerNota(archivo);
    if (c.existe) {
        if (!c.legible || !m_historial->anotar(ruta, c.texto, true))
            return tr("No se ha podido guardar una copia antes de borrar, así que no se borra.");
        if (m_editor->sinGuardar())
            m_historial->anotar(ruta, m_editor->texto(), true);
        if (paraSiempre) {
            if (!QFile::remove(archivo))
                return tr("No se puede borrar la nota.");
        } else if (!QFile::moveToTrash(archivo)) {
            return QStringLiteral("sin papelera");
        }
    }
    m_historial->quitarRecuperacion(ruta);
    m_editor->cerrar();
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
    if (const int n = notaActual(); n >= 0)
        cambiadas.insert(n, m_editor->texto());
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
    return nota == notaActual() ? m_editor->texto() : leerTexto(m_indice->archivo(nota));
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
