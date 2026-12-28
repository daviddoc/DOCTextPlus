#include "boveda.h"
#include "texto.h"

#include <QDir>
#include <QElapsedTimer>
#include <QLocale>
#include <QSettings>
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

Boveda::Boveda(QObject *padre)
    : QObject(padre)
    , m_cancelarCarga(std::make_shared<std::atomic_bool>(false))
    , m_cancelarBusqueda(std::make_shared<std::atomic_bool>(false))
{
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
    else if (const QString ultima = ajustes().value(QStringLiteral("ultimaBoveda")).toString(); !ultima.isEmpty())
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
    ponerBuscando(false);
    const auto cancelar = m_cancelarCarga = std::make_shared<std::atomic_bool>(false);
    m_resumen = tr("Leyendo…");
    ponerEstado(QStringLiteral("cargando"));

    QThreadPool::globalInstance()->start([this, raiz, cancelar] {
        QElapsedTimer reloj;
        reloj.start();
        auto indice = Indice::construir(raiz, *cancelar, [&](int hechas, int total) {
            QMetaObject::invokeMethod(this, [this, cancelar, hechas, total] {
                if (*cancelar)
                    return;
                m_resumen = tr("Leyendo %1 de %2…").arg(hechas).arg(total);
                emit cambioEstado();
            }, Qt::QueuedConnection);
        });
        const double segundos = double(reloj.elapsed()) / 1000;
        QMetaObject::invokeMethod(this, [this, raiz, cancelar, indice, segundos] {
            if (*cancelar)
                return;
            if (!indice) {
                m_resumen.clear();
                ponerEstado(m_indice ? QStringLiteral("lista") : QString(), tr("No se puede leer la carpeta: %1").arg(raiz));
                return;
            }
            m_indice = indice;
            m_raiz = raiz;
            m_cambiadas.clear();
            m_todasEtiquetas = m_indice->resumenEtiquetas();
            if (!esEjemplo())
                ajustes().setValue(QStringLiteral("ultimaBoveda"), raiz);
            m_resumen = tr("%1, leídas en %2 s").arg(plural(int(m_indice->notas.size()), tr("nota"), tr("notas")),
                                                    QLocale(QLocale::Spanish).toString(segundos, 'f', 1));
            if (m_indice->ilegibles)
                m_resumen += tr(" (%1 sin poder leer)").arg(m_indice->ilegibles);
            m_resultados.poner({});
            m_ficha.poner({});
            filtrarNotas({});
            filtrarEtiquetas({});
            ponerEstado(QStringLiteral("lista"));
            emit abierta();
            devolverMemoria();
        }, Qt::QueuedConnection);
    });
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
    if (!m_indice || texto.trimmed().isEmpty()) {
        ponerBuscando(false);
        m_resultados.poner({});
        return;
    }
    const auto cancelar = m_cancelarBusqueda = std::make_shared<std::atomic_bool>(false);
    ponerBuscando(true);
    QThreadPool::globalInstance()->start([this, texto, cancelar, indice = m_indice, cambiadas = m_cambiadas] {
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
        QMetaObject::invokeMethod(this, [this, cancelar, filas] {
            if (*cancelar)
                return;
            m_resultados.poner(filas);
            ponerBuscando(false);
            devolverMemoria();
        }, Qt::QueuedConnection);
    });
}

void Boveda::mostrarFicha(int nota)
{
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

QString Boveda::tituloDe(int nota) const
{
    return valida(nota) ? nombreDeNota(m_indice->notas[nota].ruta) : QString();
}

QString Boveda::textoDe(int nota) const
{
    if (!valida(nota))
        return {};
    const auto it = m_cambiadas.constFind(nota);
    return it != m_cambiadas.cend() ? *it : leerTexto(m_indice->archivo(nota));
}

void Boveda::recordar(int nota, const QString &texto)
{
    if (!valida(nota))
        return;
    if (leerTexto(m_indice->archivo(nota)) == texto)
        m_cambiadas.remove(nota);
    else
        m_cambiadas.insert(nota, texto);
}

int Boveda::enlaceEn(const QString &texto, int posicion, int desde) const
{
    if (!valida(desde) || posicion < 0 || posicion > texto.size())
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
