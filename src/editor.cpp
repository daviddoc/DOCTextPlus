#include "editor.h"
#include "diferencias.h"
#include "texto.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>
#include <QTextCursor>
#include <QTextDocument>

namespace {

// toPlainText() cambia los espacios duros por normales: se perderían al guardar. Este, no.
QString textoCrudo(const QTextDocument *d)
{
    QString s = d->toRawText();
    s.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    s.replace(QChar::LineSeparator, QLatin1Char('\n')); // Mayús+Intro
    return s;
}

QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}

} // namespace

Editor::Editor(QObject *padre)
    : QObject(padre)
{
    m_automatico = ajustes().value(QStringLiteral("guardadoAutomatico"), true).toBool();
    m_espera.setSingleShot(true);
    m_espera.setInterval(1000);
    connect(&m_espera, &QTimer::timeout, this, [this] {
        if (!m_sinGuardar)
            return;
        if (m_automatico && !m_conflicto && !m_borrada)
            guardar();
        else if (m_historial && !m_memoria) // sin guardado automático: al menos, que no se pierda
            m_historial->ponerRecuperacion(m_ruta, texto());
    });
    m_mirar.setSingleShot(true);
    m_mirar.setInterval(400); // da tiempo a que el otro programa termine de escribir
    connect(&m_mirar, &QTimer::timeout, this, &Editor::comprobarDisco);
    connect(&m_vigia, &QFileSystemWatcher::fileChanged, this, [this] { m_mirar.start(); });
}

void Editor::conectar(QObject *textEdit, QTextDocument *documento)
{
    m_textEdit = textEdit;
    m_documento = documento;
    connect(documento, &QTextDocument::contentsChanged, this, [this] {
        if (!m_cargando && m_documento->isModified())
            tocada();
    });
}

void Editor::ponerBoveda(const QString &raiz, bool permiso, bool memoria, std::shared_ptr<Historial> historial)
{
    cerrar();
    m_enMemoria.clear();
    m_raiz = raiz;
    m_permiso = permiso;
    m_memoria = memoria;
    m_historial = std::move(historial);
}

void Editor::ponerPermiso(bool si)
{
    if (m_permiso == si)
        return;
    m_permiso = si;
    if (abierta())
        abrir(m_ruta);
}

void Editor::ponerAutomatico(bool si)
{
    if (m_automatico == si)
        return;
    m_automatico = si;
    ajustes().setValue(QStringLiteral("guardadoAutomatico"), si);
    if (si && m_sinGuardar)
        m_espera.start();
    emit cambioAjustes();
}

QString Editor::titulo() const
{
    return nombreDeNota(m_ruta);
}

QString Editor::estado() const
{
    if (!abierta())
        return {};
    if (m_memoria)
        return tr("Ejemplo: no se guarda");
    if (m_borrada)
        return tr("Borrada fuera");
    if (m_conflicto)
        return tr("Sin guardar: cambió fuera");
    if (!m_error.isEmpty() && m_sinGuardar)
        return tr("No se ha podido guardar");
    if (m_soloLectura)
        return m_motivo;
    return m_sinGuardar ? tr("Sin guardar") : tr("Guardado");
}

QString Editor::texto() const
{
    return m_documento ? textoCrudo(m_documento) : QString();
}

void Editor::ponerTexto(const QString &texto)
{
    m_cargando = true;
    if (m_textEdit)
        m_textEdit->setProperty("text", texto);
    m_documento->setModified(false);
    m_cargando = false;
}

void Editor::reemplazar(const QString &nuevo)
{
    const QString viejo = texto();
    qsizetype ini = 0, fin = 0;
    const qsizetype tope = qMin(viejo.size(), nuevo.size());
    while (ini < tope && viejo[ini] == nuevo[ini])
        ++ini;
    while (fin < tope - ini && viejo[viejo.size() - 1 - fin] == nuevo[nuevo.size() - 1 - fin])
        ++fin;
    // Sin partir un emoji por la mitad.
    if (ini > 0 && viejo[ini - 1].isHighSurrogate())
        --ini;
    if (fin > 0 && viejo[viejo.size() - fin].isLowSurrogate())
        --fin;
    if (ini == viejo.size() && viejo.size() == nuevo.size())
        return;
    m_cargando = true;
    QTextCursor c(m_documento);
    c.beginEditBlock();
    c.setPosition(int(ini));
    c.setPosition(int(viejo.size() - fin), QTextCursor::KeepAnchor);
    c.insertText(nuevo.mid(ini, nuevo.size() - ini - fin));
    c.endEditBlock();
    m_cargando = false;
}

void Editor::abrir(const QString &ruta)
{
    cerrar();
    m_ruta = ruta;
    if (m_memoria) {
        m_soloLectura = false;
        ponerTexto(m_enMemoria.contains(ruta) ? m_enMemoria.value(ruta) : leerNota(archivo()).texto);
        emit cambioNota();
        avisar();
        return;
    }
    const Contenido c = leerNota(archivo());
    cargarDe(c);
    vigilar();

    // ¿Quedó algo sin guardar la última vez?
    bool hay = false;
    const QString rescate = m_historial ? m_historial->recuperacion(ruta, &hay) : QString();
    if (hay && !m_soloLectura) {
        if (rescate == c.texto) {
            m_historial->quitarRecuperacion(ruta);
        } else {
            reemplazar(rescate);
            m_sinGuardar = true;
            m_conflicto = true; // que decida él, viendo las diferencias
            m_recuperada = true;
        }
    }
    emit cambioNota();
    avisar();
}

void Editor::cargarDe(const Contenido &c)
{
    m_formato = c.formato;
    m_huella = c.huella;
    m_borrada = !c.existe;
    m_motivo.clear();
    ponerTexto(c.texto);
    if (!c.existe || !c.legible)
        m_motivo = tr("No se puede leer");
    else if (!c.utf8)
        m_motivo = tr("Solo lectura: no está en UTF-8");
    else if (codificar(texto(), m_formato) != codificar(c.texto, m_formato) || huellaDe(codificar(c.texto, m_formato)) != c.huella)
        m_motivo = tr("Solo lectura: tiene saltos de línea mezclados"); // guardarla cambiaría líneas que no has tocado
    else if (!m_permiso)
        m_motivo = tr("Solo lectura");
    else if (!QFileInfo(archivo()).isWritable())
        m_motivo = tr("Solo lectura: el archivo está protegido");
    m_soloLectura = !m_motivo.isEmpty();
}

void Editor::cerrar()
{
    m_espera.stop();
    m_mirar.stop();
    if (!m_vigia.files().isEmpty())
        m_vigia.removePaths(m_vigia.files());
    if (m_memoria && abierta())
        m_enMemoria.insert(m_ruta, texto());
    m_ruta.clear();
    m_error.clear();
    m_huella.clear();
    m_sinGuardar = m_conflicto = m_borrada = m_recuperada = false;
    m_soloLectura = true;
    if (m_documento)
        ponerTexto({});
    emit cambioNota();
    avisar();
}

void Editor::renombrada(const QString &nueva)
{
    m_ruta = nueva;
    m_enMemoria.clear();
    vigilar();
    emit cambioNota();
}

void Editor::vigilar()
{
    if (!m_vigia.files().isEmpty())
        m_vigia.removePaths(m_vigia.files());
    if (abierta() && !m_memoria && QFile::exists(archivo()))
        m_vigia.addPath(archivo());
}

void Editor::tocada()
{
    if (!abierta() || m_memoria || m_soloLectura)
        return;
    m_espera.start();
    if (!m_sinGuardar) {
        m_sinGuardar = true;
        avisar();
    }
}

void Editor::marcarGuardada(const QByteArray &huella)
{
    m_huella = huella;
    m_sinGuardar = m_conflicto = m_borrada = m_recuperada = false;
    m_error.clear();
    m_espera.stop();
    m_documento->setModified(false);
    if (m_historial)
        m_historial->quitarRecuperacion(m_ruta);
    vigilar(); // al sustituir el archivo se pierde la vigilancia
    avisar();
}

bool Editor::fallar(const QString &error)
{
    m_error = error;
    if (m_historial)
        m_historial->ponerRecuperacion(m_ruta, texto());
    avisar();
    return false;
}

bool Editor::guardar()
{
    m_espera.stop();
    if (!abierta() || m_memoria || !m_sinGuardar)
        return true;
    if (m_soloLectura)
        return fallar(m_motivo);
    if (m_recuperada)
        return false; // hay que elegir antes
    const QByteArray datos = codificar(texto(), m_formato);
    const QByteArray huella = huellaDe(datos);
    const Contenido ahora = leerNota(archivo());
    if (!ahora.existe) {
        // La nota no está. Si falta la bóveda entera, es que se ha desconectado.
        m_borrada = QFileInfo(m_raiz).isDir() && !QDir(m_raiz).isEmpty();
        return fallar(m_borrada ? tr("La nota ya no está en la bóveda.") : tr("No se encuentra la bóveda. ¿Se ha desconectado?"));
    }
    if (!ahora.legible)
        return fallar(tr("No se puede leer la nota en el disco."));
    if (ahora.huella == huella) { // ya está así
        marcarGuardada(huella);
        return true;
    }
    if (ahora.huella != m_huella) {
        m_conflicto = true;
        return fallar(tr("La nota ha cambiado fuera del programa."));
    }
    if (m_historial)
        m_historial->anotar(m_ruta, ahora.texto);
    QString error;
    if (!escribirSeguro(archivo(), datos, &error))
        return fallar(error);
    marcarGuardada(huella);
    emit guardada(m_ruta);
    return true;
}

bool Editor::dejar()
{
    if (!m_sinGuardar)
        return true;
    if (!m_automatico && !m_conflicto && !m_borrada) {
        // Sin guardado automático decide la persona, salvo que lo de aquí sea igual que lo del disco.
        if (huellaDe(codificar(texto(), m_formato)) == m_huella)
            return guardar();
        if (m_historial)
            m_historial->ponerRecuperacion(m_ruta, texto());
        return false;
    }
    return guardar();
}

void Editor::descartar()
{
    if (!m_sinGuardar)
        return;
    if (m_historial) {
        m_historial->anotar(m_ruta, texto(), true);
        m_historial->quitarRecuperacion(m_ruta);
    }
    m_sinGuardar = m_conflicto = m_recuperada = false;
    m_error.clear();
    m_espera.stop();
    m_documento->setModified(false);
    avisar();
}

bool Editor::aparcar()
{
    if (!m_sinGuardar)
        return true;
    if (!m_historial || !m_historial->ponerRecuperacion(m_ruta, texto()))
        return false;
    m_sinGuardar = false;
    m_espera.stop();
    avisar();
    return true;
}

void Editor::comprobarDisco()
{
    if (!abierta() || m_memoria || m_recuperada)
        return;
    const Contenido c = leerNota(archivo());
    if (!c.existe) {
        const bool falta = QFileInfo(m_raiz).isDir() && !QDir(m_raiz).isEmpty();
        if (falta && !m_borrada) {
            m_borrada = true;
            if (m_historial)
                m_historial->ponerRecuperacion(m_ruta, texto());
            avisar();
        }
        return;
    }
    if (!c.legible)
        return;
    const bool volvio = m_borrada;
    m_borrada = false;
    if (c.huella == m_huella) {
        // Igual que lo dejamos (o el otro programa ha vuelto atrás).
        if (volvio || m_conflicto) {
            m_conflicto = false;
            m_error.clear();
            if (m_sinGuardar)
                m_espera.start();
            avisar();
        }
        vigilar();
        return;
    }
    if (!m_sinGuardar) {
        // Aquí no hay cambios: se carga lo nuevo sin mover el cursor de sitio.
        m_huella = c.huella;
        m_formato = c.formato;
        if (c.utf8 && !m_soloLectura) {
            reemplazar(c.texto);
            m_documento->setModified(false);
        } else {
            cargarDe(c);
            emit cambioNota();
        }
        vigilar();
        avisar();
        emit cambiadaFuera(m_ruta);
        return;
    }
    if (huellaDe(codificar(texto(), m_formato)) == c.huella) {
        marcarGuardada(c.huella);
        return;
    }
    if (!m_conflicto) {
        m_conflicto = true;
        fallar(tr("La nota ha cambiado fuera del programa."));
    }
    vigilar();
}

void Editor::prepararConflicto()
{
    m_diferencias.poner(::diferencias(texto(), leerNota(archivo()).texto));
}

bool Editor::quedarseLaMia()
{
    const Contenido c = leerNota(archivo());
    QString error;
    const QByteArray datos = codificar(texto(), m_formato);
    if (c.existe && !c.legible)
        return fallar(tr("No se puede leer la nota en el disco."));
    if (c.existe && m_historial)
        m_historial->anotar(m_ruta, c.texto, true); // la otra versión no se pierde
    const bool bien = c.existe ? escribirSeguro(archivo(), datos, &error) : crearArchivo(archivo(), datos, &error);
    if (!bien)
        return fallar(error);
    const bool nueva = !c.existe;
    marcarGuardada(huellaDe(datos));
    if (nueva)
        emit creada(m_ruta);
    else
        emit guardada(m_ruta);
    return true;
}

void Editor::quedarseLaDelDisco()
{
    descartar();
    m_recuperada = false;
    const QString ruta = m_ruta;
    abrir(ruta);
    emit cambiadaFuera(ruta);
}

QString Editor::guardarAparte()
{
    const QString base = m_ruta.left(m_ruta.lastIndexOf(QLatin1Char('.')));
    const QString marca = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm"));
    QString error;
    for (int i = 1; i < 50; ++i) {
        const QString ruta = base + tr(" (mi versión %1)").arg(marca) + (i > 1 ? QStringLiteral(" %1").arg(i) : QString()) + QStringLiteral(".md");
        if (QFile::exists(m_raiz + QLatin1Char('/') + ruta))
            continue;
        if (!crearArchivo(m_raiz + QLatin1Char('/') + ruta, codificar(texto(), m_formato), &error))
            break;
        quedarseLaDelDisco();
        emit creada(ruta);
        return ruta;
    }
    fallar(error);
    return {};
}

void Editor::cargarVersiones()
{
    QList<Fila> filas;
    if (m_historial && abierta()) {
        const QLocale es(QLocale::Spanish);
        for (const auto &v : m_historial->versiones(m_ruta)) {
            const auto palabras = Historial::leer(v.archivo).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
            filas.append({es.toString(v.fecha, QStringLiteral("d MMM yyyy, H:mm")), tr("%1 palabras").arg(palabras), QStringLiteral("version")});
        }
    }
    m_versiones.poner(std::move(filas));
}

QString Editor::textoDeVersion(int fila) const
{
    if (!m_historial || !abierta())
        return {};
    const auto v = m_historial->versiones(m_ruta);
    return fila >= 0 && fila < v.size() ? Historial::leer(v[fila].archivo) : QString();
}

void Editor::restaurarVersion(int fila)
{
    if (!m_historial || !abierta() || m_soloLectura || m_conflicto || m_borrada)
        return;
    const auto v = m_historial->versiones(m_ruta);
    if (fila < 0 || fila >= v.size())
        return;
    bool bien = false;
    const QString viejo = Historial::leer(v[fila].archivo, &bien);
    if (!bien)
        return;
    m_historial->anotar(m_ruta, texto(), true); // lo de ahora también queda apuntado
    reemplazar(viejo);
    m_documento->setModified(true);
    tocada();
}
