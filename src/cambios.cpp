// Boveda: cambiar lo mismo en muchas notas (reemplazar un texto, renombrar una etiqueta) y deshacerlo.
#include "boveda.h"
#include "hallar.h"
#include "texto.h"

#include <QElapsedTimer>
#include <QThreadPool>

namespace {

constexpr int Tope = 10000; // cambios de una vez

QString cuantos(int n, const QString &uno, const QString &varios)
{
    return QLocale(QLocale::Spanish).toString(n) + QLatin1Char(' ') + (n == 1 ? uno : varios);
}

} // namespace

// Busca en todas las notas, en otro hilo. «hacer» da los cambios de cada texto.
void Boveda::preparar(Reemplazos &donde, const QString &carpeta, const std::function<QList<Cambio>(const QString &)> &hacer)
{
    std::shared_ptr<std::atomic_bool> &cancelar = &donde == &m_renombres ? m_cancelarRenombre : m_cancelarReemplazo;
    if (cancelar)
        *cancelar = true;
    cancelar = std::make_shared<std::atomic_bool>(false);
    if (!hacer || !m_indice || m_raiz.isEmpty()) {
        donde.poner({});
        return;
    }
    donde.ponerBuscando(true);
    // Lo que se está escribiendo, al disco. Lo que no se pueda guardar no se toca.
    QHash<QString, QString> enPantalla;
    QSet<QString> sinGuardar;
    for (Editor *e : m_sesion->documentos()->lista()) {
        if (m_indice->numeroDe(e->ruta()) < 0)
            continue;
        if (esEjemplo())
            enPantalla.insert(e->ruta(), e->texto());
        else if (e->dejar(), e->sinGuardar())
            sinGuardar += e->ruta();
    }
    QThreadPool::globalInstance()->start([this, &donde, hacer, cancelar = cancelar, indice = m_indice, enPantalla, sinGuardar, filtro = sinTildes(carpeta).trimmed()] {
        QList<Reemplazos::Grupo> grupos;
        int total = 0;
        for (const Nota &n : indice->notas) {
            if (*cancelar)
                return;
            if (!filtro.isEmpty() && !sinTildes(carpetaDe(n.ruta)).contains(filtro))
                continue;
            Contenido c;
            if (enPantalla.contains(n.ruta))
                c.texto = enPantalla.value(n.ruta);
            else
                c = leerNota(indice->raiz + QLatin1Char('/') + n.ruta);
            const QList<Cambio> cambios = hacer(c.texto);
            if (cambios.isEmpty())
                continue;
            Reemplazos::Grupo g{n.ruta, c.huella, {}, {}};
            if (sinGuardar.contains(n.ruta))
                g.aviso = tr("sin guardar: no se tocará");
            else if (c.existe && (!c.utf8 || huellaDe(codificar(c.texto, c.formato)) != c.huella))
                g.aviso = tr("solo lectura: no se tocará");
            else
                g.casos = Reemplazos::casosDe(c.texto, cambios);
            grupos.append(std::move(g));
            total += int(cambios.size());
            if (total > Tope)
                break;
        }
        QMetaObject::invokeMethod(this, [this, &donde, cancelar, grupos, total] {
            if (!*cancelar)
                donde.poner(grupos, {}, total > Tope);
        }, Qt::QueuedConnection);
    });
}

void Boveda::buscarCambios(const QString &texto, const QString &pone, bool caso, bool palabra, bool regex, const QString &carpeta)
{
    const Busca b{texto, pone, caso, palabra, regex};
    QString error;
    const QRegularExpression re = expresionDe(b, &error);
    if (!re.isValid()) {
        preparar(m_reemplazos, {}, {});
        if (!error.isEmpty())
            m_reemplazos.poner({}, tr("Esa expresión no vale: %1").arg(error));
        return;
    }
    preparar(m_reemplazos, carpeta, [re, b](const QString &t) { return hallar(t, re, b, Tope + 1); });
}

QString Boveda::buscarEtiqueta(const QString &vieja, const QString &escrita)
{
    const QString nueva = etiquetaLimpia(escrita);
    if (vieja.isEmpty() || nueva.isEmpty() || nueva == vieja) {
        preparar(m_renombres, {}, {});
        return nueva.isEmpty() && !escrita.trimmed().isEmpty() ? tr("Vale con letras, números, _ - y /, y al menos una letra.") : QString();
    }
    preparar(m_renombres, {}, [vieja, nueva](const QString &t) { return cambiosDeEtiqueta(t, vieja, nueva); });
    return {};
}

bool Boveda::hayEtiqueta(const QString &nombre) const
{
    const QString clave = etiquetaLimpia(nombre).toLower();
    return std::any_of(m_todasEtiquetas.cbegin(), m_todasEtiquetas.cend(), [&](const Etiqueta &e) { return e.clave == clave; });
}

bool Boveda::etiquetaEnBase(const QString &nombre) const
{
    const QStringList &l = m_datos.etiquetas();
    return std::any_of(l.cbegin(), l.cend(), [&](const QString &t) { return esDeEtiqueta(t, nombre); });
}

QString Boveda::aplicarCambios()
{
    if (m_reemplazos.demasiados())
        return tr("Son demasiados cambios de una vez. Afina la búsqueda o elige una carpeta.");
    return empezar(m_reemplazos, tr("el reemplazo"));
}

QString Boveda::renombrarEtiqueta(const QString &vieja, const QString &escrita)
{
    const QString nueva = etiquetaLimpia(escrita);
    if (nueva.isEmpty() || vieja.isEmpty() || vieja == nueva)
        return tr("Escribe un nombre nuevo.");
    if (m_renombres.demasiados() || m_renombres.buscando())
        return m_renombres.buscando() ? tr("Aún se está buscando.") : tr("Son demasiados cambios de una vez.");
    if (const QString e = empezar(m_renombres, tr("el cambio de #%1").arg(vieja)); !e.isEmpty())
        return e;
    if (etiquetaEnBase(vieja)) {
        m_tarea->baseAntes = m_datos.textoEtiquetas();
        const QString e = m_datos.renombrarEtiqueta(vieja, nueva);
        if (e.isEmpty())
            m_tarea->baseDespues = m_datos.textoEtiquetas();
        else
            m_tarea->notaBase = e;
    }
    return {};
}

QString Boveda::empezar(const Reemplazos &de, const QString &que)
{
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    terminarCambios();
    m_tarea = std::make_unique<Tarea>();
    m_tarea->que = que;
    for (const Reemplazos::Grupo &g : de.grupos()) {
        Reemplazos::Grupo x{g.ruta, g.huella, g.aviso, {}};
        for (const Reemplazos::Caso &c : g.casos)
            if (c.si)
                x.casos.append({c.cambio, c.linea, {}, true});
        if (!x.casos.isEmpty())
            m_tarea->grupos.append(std::move(x));
        else if (!x.aviso.isEmpty())
            m_tarea->saltadas += nombreDeNota(x.ruta);
    }
    m_pasos.start();
    emit cambioTarea();
    return {};
}

QString Boveda::deshacerCambios()
{
    if (!puedeDeshacerCambios())
        return tr("No hay ningún reemplazo que deshacer.");
    if (!m_escribible)
        return tr("La bóveda está abierta en solo lectura.");
    terminarCambios();
    m_tarea = std::make_unique<Tarea>();
    m_tarea->deshacer = true;
    m_tarea->que = m_cambiado.que;
    m_pasos.start();
    emit cambioTarea();
    return {};
}

QString Boveda::avance() const
{
    if (!m_tarea)
        return {};
    return (m_tarea->deshacer ? tr("Deshaciendo %1 de %2…") : tr("Cambiando %1 de %2…"))
        .arg(m_tarea->i).arg(m_tarea->deshacer ? m_cambiado.notas.size() : m_tarea->grupos.size());
}

void Boveda::terminarCambios()
{
    while (m_tarea)
        pasoDeCambios(-1);
}

// Unas cuantas notas cada vez, para que la ventana siga respondiendo.
void Boveda::pasoDeCambios(int rato)
{
    if (!m_tarea)
        return;
    QElapsedTimer reloj;
    reloj.start();
    Tarea &t = *m_tarea;
    const auto n = t.deshacer ? m_cambiado.notas.size() : t.grupos.size();
    while (t.i < n && (rato < 0 || reloj.elapsed() < rato)) {
        const bool bien = t.deshacer ? devolver(m_cambiado.notas[t.i]) : cambiarNota(t.grupos[t.i]);
        if (!bien)
            t.saltadas += nombreDeNota(t.deshacer ? m_cambiado.notas[t.i].ruta : t.grupos[t.i].ruta);
        ++t.i;
    }
    if (t.i < n) {
        emit cambioTarea();
        return;
    }
    m_pasos.stop();
    const std::unique_ptr<Tarea> hecha = std::move(m_tarea);
    QString texto;
    if (hecha->deshacer) {
        if (!m_cambiado.baseDespues.isEmpty() && m_datos.textoEtiquetas() == m_cambiado.baseDespues)
            m_datos.ponerEtiquetas(m_cambiado.baseAntes);
        const int vueltas = int(n - hecha->saltadas.size());
        texto = n || m_cambiado.baseDespues.isEmpty() ? tr("Deshecho en %1").arg(cuantos(vueltas, tr("nota"), tr("notas"))) : tr("Deshecho en la lista base");
        m_cambiado = {};
    } else {
        m_cambiado = {hecha->que, std::move(hecha->hechas), hecha->baseAntes, hecha->baseDespues};
        texto = hecha->cambios || hecha->baseDespues.isEmpty()
            ? tr("%1 en %2").arg(cuantos(hecha->cambios, tr("cambio"), tr("cambios")), cuantos(int(m_cambiado.notas.size()), tr("nota"), tr("notas")))
            : tr("Cambiada en la lista base");
        if (!hecha->notaBase.isEmpty())
            texto += tr(". La lista base sigue igual: %1").arg(hecha->notaBase);
    }
    if (const auto faltan = hecha->saltadas.size()) {
        texto += tr(". Sin tocar, porque han cambiado o no se pueden escribir: %1").arg(QStringList(hecha->saltadas.mid(0, 6)).join(QStringLiteral(", ")));
        if (faltan > 6)
            texto += tr(" y %1 más").arg(faltan - 6);
    }
    ponerAlDia();
    emit cambioTarea();
    emit cambiosHechos(texto, !hecha->deshacer && puedeDeshacerCambios(), !hecha->saltadas.isEmpty() || !hecha->notaBase.isEmpty());
}

// Si la nota no está exactamente como cuando se vio, no se toca.
bool Boveda::cambiarNota(const Reemplazos::Grupo &g)
{
    Editor *e = m_sesion->documentos()->de(g.ruta);
    if (e && (e->dejar(), e->sinGuardar() || e->conflicto() || e->borradaFuera() || e->soloLectura()))
        return false;
    const QString archivo = m_raiz + QLatin1Char('/') + g.ruta;
    const Contenido c = leerNota(archivo);
    if (!c.existe || !c.legible || !c.utf8 || c.huella != g.huella || huellaDe(codificar(c.texto, c.formato)) != c.huella)
        return false;
    QList<Cambio> cambios;
    cambios.reserve(g.casos.size());
    for (const Reemplazos::Caso &x : g.casos)
        cambios += x.cambio;
    const QByteArray nuevo = codificar(reemplazar(c.texto, cambios), c.formato);
    m_tarea->cambios += int(cambios.size());
    if (huellaDe(nuevo) == c.huella)
        return true; // se cambia por lo mismo
    QString error;
    if (!m_historial->anotar(g.ruta, c.texto, true) || !escribirSeguro(archivo, nuevo, &error)) {
        m_tarea->cambios -= int(cambios.size());
        return false;
    }
    m_tarea->hechas.append({g.ruta, qCompress(codificar(c.texto, c.formato)), huellaDe(nuevo)});
    if (e)
        e->comprobarDisco();
    return true;
}

bool Boveda::devolver(const Cambiada &n)
{
    Editor *e = m_sesion->documentos()->de(n.ruta);
    if (e && (e->dejar(), e->sinGuardar() || e->conflicto() || e->borradaFuera()))
        return false;
    const QString archivo = m_raiz + QLatin1Char('/') + n.ruta;
    const Contenido c = leerNota(archivo);
    if (!c.existe || c.huella != n.huella)
        return false;
    QString error;
    if (!m_historial->anotar(n.ruta, c.texto, true) || !escribirSeguro(archivo, qUncompress(n.antes), &error))
        return false;
    if (e)
        e->comprobarDisco();
    return true;
}
