#include "editor.h"
#include "diferencias.h"
#include "externos.h"
#include "red.h"
#include "teclado.h"
#include "tema.h"
#include "texto.h"

#include <QDateTime>
#include <QPointer>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>

namespace {

// toPlainText() cambia los espacios duros por normales: se perderían al guardar. Este, no.
QString textoCrudo(const QTextDocument *d)
{
    QString s = d->toRawText();
    s.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    s.replace(QChar::LineSeparator, QLatin1Char('\n')); // Mayús+Intro
    return s;
}

// Deja el documento con ese texto cambiando solo lo que es distinto.
void ponerIgual(QTextDocument *d, const QString &nuevo)
{
    cambiarTrozo(d, 0, d->characterCount() - 1, nuevo);
}

} // namespace

void cambiarTrozo(QTextDocument *d, int desde, int hasta, const QString &nuevo, bool junto)
{
    const QString viejo = textoCrudo(d).mid(desde, hasta - desde);
    struct Trozo {
        qsizetype en, quitar, de, poner; // en el viejo y en el nuevo
    };
    // Lo distinto entre dos trozos, sin partir un emoji por la mitad.
    const auto distinto = [&](qsizetype a, qsizetype largoA, qsizetype b, qsizetype largoB) {
        qsizetype ini = 0, fin = 0;
        const qsizetype tope = qMin(largoA, largoB);
        while (ini < tope && viejo[a + ini] == nuevo[b + ini])
            ++ini;
        while (fin < tope - ini && viejo[a + largoA - 1 - fin] == nuevo[b + largoB - 1 - fin])
            ++fin;
        if (ini > 0 && viejo[a + ini - 1].isHighSurrogate())
            --ini;
        if (fin > 0 && viejo[a + largoA - fin].isLowSurrogate())
            --fin;
        return Trozo{a + ini, largoA - fin - ini, b + ini, largoB - fin - ini};
    };
    const Trozo todo = distinto(0, viejo.size(), 0, nuevo.size());
    if (!todo.quitar && !todo.poner)
        return;
    QList<Trozo> trozos;
    const QChar salto = QLatin1Char('\n');
    if (const auto lineas = QStringView(viejo).mid(todo.en, todo.quitar).count(salto); lineas && lineas == QStringView(nuevo).mid(todo.de, todo.poner).count(salto)) {
        // Línea a línea: lo que está en una que no cambia (un cursor, un pliegue) no se mueve.
        qsizetype a = todo.en, b = todo.de;
        const qsizetype finA = a + todo.quitar, finB = b + todo.poner;
        for (qsizetype i = 0; i <= lineas; ++i) {
            const qsizetype sa = i < lineas ? viejo.indexOf(salto, a) : finA, sb = i < lineas ? nuevo.indexOf(salto, b) : finB;
            if (const Trozo t = distinto(a, sa - a, b, sb - b); t.quitar || t.poner)
                trozos += t;
            a = sa + 1;
            b = sb + 1;
        }
    } else {
        trozos += todo;
    }
    QTextCursor c(d);
    const bool juntos = junto || trozos.size() > 1 || (todo.quitar && todo.poner); // si no, lo escrito seguido se deshace seguido
    if (junto)
        c.joinPreviousEditBlock();
    else if (juntos)
        c.beginEditBlock();
    for (auto i = trozos.size() - 1; i >= 0; --i) { // de abajo arriba: lo de antes no se mueve
        const Trozo &t = trozos[i];
        c.setPosition(int(desde + t.en));
        c.setPosition(int(desde + t.en + t.quitar), QTextCursor::KeepAnchor);
        if (t.poner)
            c.insertText(nuevo.mid(t.de, t.poner));
        else
            c.removeSelectedText();
    }
    if (juntos)
        c.endEditBlock();
}

Editor::Editor(std::shared_ptr<Entorno> entorno, QObject *padre)
    : QObject(padre)
    , m_entorno(std::move(entorno))
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(1000);
    connect(&m_espera, &QTimer::timeout, this, [this] {
        if (!m_sinGuardar)
            return;
        if (m_entorno->automatico && !m_conflicto && !m_borrada && !direccion())
            guardar();
        else if (historial() && !enMemoria()) // sin guardado automático, o si es de otra app (se escribe al salir): al menos, que no se pierda
            historial()->ponerRecuperacion(m_ruta, textoEntero());
    });
    m_contar.setSingleShot(true);
    m_contar.setInterval(300);
    connect(&m_contar, &QTimer::timeout, this, &Editor::contar);
    m_mirar.setSingleShot(true);
    m_mirar.setInterval(400); // da tiempo a que el otro programa termine de escribir
    connect(&m_mirar, &QTimer::timeout, this, &Editor::comprobarDisco);
    connect(&m_entorno->vigia, &Vigia::archivo, this, [this](const QString &cual) {
        if (cual == m_vigilado)
            m_mirar.start();
    });
}

Editor::~Editor()
{
    if (enMemoria() && abierta() && m_documento)
        m_entorno->enMemoria.insert(m_ruta, textoEntero());
    if (!m_vigilado.isEmpty())
        m_entorno->vigia.quitar(m_vigilado);
}

void Editor::conectar(QObject *textEdit, QTextDocument *documento)
{
    m_textEdit = textEdit;
    m_documento = documento;
    connect(documento, &QTextDocument::contentsChanged, this, [this] {
        m_contar.start();
        if (!m_documento->isRedoAvailable()) // los pasos que ya no existen
            m_unidos.removeIf([n = m_documento->availableUndoSteps()](const auto &u) { return u.second > n; });
        reflejar(m_documento);
        if (!m_cargando && m_documento->isModified())
            tocada();
    });
}

// Palabras: letras y cifras seguidas; un guion o un apóstrofo en medio no las parte. Como en DOCText.
void Editor::contar()
{
    if (!m_documento)
        return;
    int palabras = 0;
    for (QTextBlock b = m_documento->begin(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        bool dentro = false;
        for (qsizetype i = 0; i < t.size(); ++i) {
            const QChar c = t[i];
            const bool letra = c.isLetterOrNumber() || c.isSurrogate();
            if (letra && !dentro && (!c.isSurrogate() || QChar::isLetterOrNumber(c.isHighSurrogate() && i + 1 < t.size() ? QChar::surrogateToUcs4(c, t[i + 1]) : 0))) {
                ++palabras;
                dentro = true;
            } else if (!letra) {
                const bool une = c == QLatin1Char('-') || c == QLatin1Char('\'') || c == QChar(0x2019);
                if (!(dentro && une && i + 1 < t.size() && t[i + 1].isLetterOrNumber()))
                    dentro = false;
            }
        }
    }
    m_palabras = palabras;
    m_caracteres = m_documento->characterCount() - 1;
    emit cambioCuenta();
}

void Editor::recargarPermiso()
{
    if (abierta() && !m_sinGuardar && !direccion()) // lo de otra app no depende de la bóveda
        abrir(QString(m_ruta));
}

void Editor::cambiaAutomatico()
{
    if (m_entorno->automatico && m_sinGuardar)
        m_espera.start();
}

QString Editor::titulo() const
{
    return nombreDeNota(externa() ? Externos::nombre(m_ruta) : m_ruta);
}

QString Editor::nombre() const
{
    return Externos::nombre(m_ruta);
}

bool Editor::externa() const
{
    return esExterna(m_ruta);
}

bool Editor::direccion() const
{
    return esDireccion(m_ruta);
}

bool Editor::hayCarpeta() const
{
    const QString c = externa() ? QFileInfo(m_ruta).absolutePath() : m_entorno->raiz;
    const auto hay = std::make_shared<bool>(false);
    return red::hacer(c, [hay, c, basta = externa()](const std::atomic_bool &) { *hay = QFileInfo(c).isDir() && (basta || !QDir(c).isEmpty()); }) && *hay;
}

QString Editor::estado() const
{
    if (!abierta())
        return {};
    if (enMemoria())
        return tr("Ejemplo: no se guarda");
    if (m_borrada)
        return tr("Borrada fuera");
    if (m_conflicto)
        return tr("Sin guardar: cambió fuera");
    if (m_subida)
        return tr("Guardando…");
    if (!m_error.isEmpty() && m_sinGuardar)
        return tr("No se ha podido guardar");
    if (m_soloLectura)
        return m_motivo;
    if (m_sinGuardar && direccion() && m_entorno->automatico)
        return tr("Se guardará al salir");
    return m_sinGuardar ? tr("Sin guardar") : tr("Guardado");
}

// En el móvil, la palabra que se está escribiendo aún no es parte del texto: al guardar no puede faltar.
QString Editor::textoEntero() const
{
    QString t = texto();
    if (!Tema::tactil() || !m_documento)
        return t;
    int puesto = 0;
    for (QTextBlock b = m_documento->begin(); b.isValid(); b = b.next()) {
        const QString medias = b.layout()->preeditAreaText();
        if (medias.isEmpty())
            continue;
        t.insert(b.position() + b.layout()->preeditAreaPosition() + puesto, medias);
        puesto += int(medias.size());
    }
    return t;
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
    else // el del panel de anotaciones no se ve
        m_documento->setPlainText(texto);
    m_documento->setModified(false);
    m_cargando = false;
}

void Editor::reemplazar(const QString &nuevo)
{
    teclado::soltar(true);
    m_cargando = true;
    ponerIgual(m_documento, nuevo);
    m_cargando = false;
}

void Editor::sinContar(const std::function<void()> &cambio)
{
    const bool antes = m_cargando, modificada = m_documento->isModified();
    m_cargando = true;
    cambio();
    m_documento->setModified(modificada);
    m_cargando = antes;
}

void Editor::cambiarTexto(const QString &nuevo)
{
    int primero = -1;
    const auto mirar = connect(m_documento, &QTextDocument::contentsChange, this, [&](int en, int, int) { primero = primero < 0 ? en : qMin(primero, en); });
    ponerIgual(m_documento, nuevo);
    disconnect(mirar);
    if (primero >= 0)
        emit cambiadoEn(primero);
}

// ---------- La misma nota en varios paneles ----------

void Editor::anadirEspejo(QTextDocument *espejo)
{
    espejo->setUndoRedoEnabled(false); // deshacer lo lleva el principal
    ponerIgual(espejo, texto());
    m_espejos.append(espejo);
    connect(espejo, &QTextDocument::contentsChanged, this, [this, espejo] { reflejar(espejo); });
}

void Editor::quitarEspejo(QTextDocument *espejo)
{
    espejo->disconnect(this);
    m_espejos.removeAll(espejo);
}

// Lo que cambia en uno, en los demás. Solo se toca el trozo distinto, así que cada cual conserva su cursor.
void Editor::reflejar(QTextDocument *desde)
{
    if (m_reflejando || m_espejos.isEmpty() || !m_documento)
        return;
    m_reflejando = true;
    const QString t = textoCrudo(desde);
    if (desde != m_documento)
        ponerIgual(m_documento, t);
    for (const auto &e : std::as_const(m_espejos))
        if (e && e != desde)
            ponerIgual(e, t);
    m_reflejando = false;
}

void Editor::completar(const std::function<void()> &cambio)
{
    const int antes = m_documento->availableUndoSteps();
    cambio();
    if (const int ahora = m_documento->availableUndoSteps(); antes && ahora > antes)
        m_unidos.append({antes, ahora});
}

void Editor::agrupar(const QList<int> &cortes)
{
    for (qsizetype i = 2; i < cortes.size(); ++i)
        if (const std::pair<int, int> p{cortes[i - 1], cortes[i]}; p.first < p.second && !m_unidos.contains(p))
            m_unidos.append(p);
}

int Editor::deshacer(bool rehacer)
{
    if (!m_documento || m_soloLectura || !(rehacer ? m_documento->isRedoAvailable() : m_documento->isUndoAvailable()))
        return -1;
    QTextCursor cursor(m_documento);
    // Con varios cambios a la vez, Qt no dice dónde y devuelve el principio: vale el primero de ellos.
    int primero = -1;
    const auto mirar = connect(m_documento, &QTextDocument::contentsChange, this, [&](int en, int, int) { primero = primero < 0 ? en : qMin(primero, en); });
    for (bool sigue = true; sigue;) {
        const int antes = m_documento->availableUndoSteps();
        if (rehacer)
            m_documento->redo(&cursor);
        else
            m_documento->undo(&cursor);
        const int ahora = m_documento->availableUndoSteps();
        sigue = ahora != antes && (rehacer ? m_documento->isRedoAvailable() : m_documento->isUndoAvailable())
            && std::any_of(m_unidos.cbegin(), m_unidos.cend(), [&](const auto &u) { return u.first == ahora && (rehacer || u.second == antes); });
    }
    disconnect(mirar);
    const int donde = qMin(cursor.position() ? cursor.position() : qMax(0, primero), m_documento->characterCount() - 1);
    emit cambiadoEn(qMin(qMax(0, primero), m_documento->characterCount() - 1));
    return donde;
}

void Editor::abrir(const QString &ruta)
{
    limpiar();
    m_ruta = ruta;
    if (pdf()) {
        m_soloLectura = true;
        ponerTexto({});
        emit cambioNota();
        avisar();
        return;
    }
    if (enMemoria()) {
        m_soloLectura = false;
        ponerTexto(m_entorno->enMemoria.contains(ruta) ? m_entorno->enMemoria.value(ruta) : leerCualquiera(archivo()).texto);
        emit cambioNota();
        avisar();
        return;
    }
    if (!direccion() || m_entorno->traidas.contains(ruta)) {
        llegada(direccion() ? m_entorno->traidas.take(ruta) : leerCualquiera(archivo()));
        return;
    }
    m_abriendo = true;
    m_motivo = tr("Abriendo…");
    ponerTexto({});
    const auto e = m_bajada = encargar([ruta, vez = m_vez, quien = QPointer<Editor>(this)] {
        return [c = leerCualquiera(ruta), vez, quien] {
            if (quien && quien->m_vez == vez) {
                quien->m_bajada.reset();
                quien->m_abriendo = false;
                quien->llegada(c);
            }
        };
    });
    if (!e->esperar(250)) {
        emit cambioNota();
        avisar();
    }
}

void Editor::llegada(const Contenido &c)
{
    const QString ruta = m_ruta;
    cargarDe(c);
    vigilar();

    // ¿Quedó algo sin guardar la última vez?
    bool hay = false;
    const QString rescate = historial() ? historial()->recuperacion(ruta, &hay) : QString();
    if (hay && externa() && !c.legible && !c.sinRespuesta) {
        // Android ya no deja leer el original (el permiso se pierde al cerrar la app): lo escrito sí está.
        m_soloLectura = false;
        m_motivo.clear();
        ponerTexto(rescate);
        m_sinGuardar = m_borrada = m_recuperada = true;
    } else if (hay && (!m_soloLectura || (direccion() && c.utf8 && rescate != c.texto))) { // aunque ya no deje escribir, que se vea lo suyo
        m_soloLectura = false;
        m_motivo.clear();
        if (rescate == c.texto) {
            historial()->quitarRecuperacion(ruta);
        } else {
            reemplazar(rescate);
            m_sinGuardar = true;
            m_conflicto = true; // que decida él, viendo las diferencias
            m_recuperada = true;
            if (direccion())
                m_delDisco = c;
        }
    }
    emit cambioNota();
    avisar();
}

bool Editor::puedeEscribirse() const
{
    if (direccion())
        return Externos::escribible(m_ruta);
    const auto si = std::make_shared<bool>(true); // si la unidad deja de contestar justo ahora, ya se verá al guardar
    red::hacer(archivo(), [si, a = archivo()](const std::atomic_bool &) { *si = QFileInfo(a).isWritable(); });
    return *si;
}

void Editor::cargarDe(const Contenido &c)
{
    m_formato = c.formato;
    m_huella = c.huella;
    m_borrada = !c.existe;
    m_motivo.clear();
    m_lineaEnorme = false;
    for (qsizetype i = 0; !m_lineaEnorme && c.texto.size() - i > 500000;) {
        const qsizetype fin = c.texto.indexOf(QLatin1Char('\n'), i);
        m_lineaEnorme = (fin < 0 ? c.texto.size() : fin) - i > 500000;
        i = fin < 0 ? c.texto.size() : fin + 1;
    }
    ponerTexto(c.texto);
    m_sinLeer = c.sinRespuesta;
    if (c.sinRespuesta)
        m_motivo = red::mensaje();
    else if (!c.existe || !c.legible)
        m_motivo = tr("No se puede leer");
    else if (!c.utf8)
        m_motivo = tr("Solo lectura: no está en UTF-8");
    else if (codificar(texto(), m_formato) != codificar(c.texto, m_formato) || huellaDe(codificar(c.texto, m_formato)) != c.huella)
        m_motivo = tr("Solo lectura: tiene saltos de línea mezclados"); // guardarla cambiaría líneas que no has tocado
    else if (!m_entorno->permiso && (!externa() || (!m_entorno->raiz.isEmpty() && m_ruta.startsWith(m_entorno->raiz + QLatin1Char('/')))))
        m_motivo = tr("Solo lectura");
    else if (!puedeEscribirse())
        m_motivo = tr("Solo lectura: el archivo está protegido");
    m_soloLectura = !m_motivo.isEmpty();
}

void Editor::limpiar()
{
    m_espera.stop();
    m_mirar.stop();
    m_error.clear();
    m_huella.clear();
    m_enviada.clear();
    m_sinLeer = false;
    m_sinGuardar = m_conflicto = m_borrada = m_recuperada = m_aparcada = m_abriendo = false;
    m_soloLectura = true;
    // Lo que siga en camino acaba por su cuenta.
    ++m_vez;
    m_subida.reset();
    m_bajada.reset();
    m_delDisco.reset();
}

void Editor::renombrada(const QString &nueva)
{
    m_ruta = nueva;
    vigilar();
    emit cambioNota();
}

void Editor::vigilar()
{
    if (!m_vigilado.isEmpty())
        m_entorno->vigia.quitar(m_vigilado);
    m_vigilado.clear();
    if (abierta() && !enMemoria() && !direccion()) {
        m_vigilado = archivo();
        m_entorno->vigia.poner(m_vigilado);
    }
}

void Editor::tocada()
{
    if (!abierta() || enMemoria() || m_soloLectura)
        return;
    // Espera a que pare de escribir, pero no más de diez segundos.
    if (!m_espera.isActive() || m_desde.elapsed() < 10000) {
        if (!m_espera.isActive())
            m_desde.start();
        m_espera.start();
    }
    m_aparcada = false;
    if (!m_sinGuardar) {
        m_sinGuardar = true;
        avisar();
    }
}

void Editor::marcarGuardada(const QByteArray &huella)
{
    m_huella = huella;
    m_enviada.clear();
    m_sinGuardar = m_conflicto = m_borrada = m_recuperada = m_aparcada = false;
    m_error.clear();
    m_espera.stop();
    m_documento->setModified(false);
    if (historial())
        historial()->quitarRecuperacion(m_ruta);
    vigilar(); // al sustituir el archivo se pierde la vigilancia
    avisar();
}

bool Editor::fallar(const QString &error)
{
    m_error = error;
    if (historial())
        historial()->ponerRecuperacion(m_ruta, textoEntero());
    avisar();
    return false;
}

bool Editor::guardar()
{
    m_espera.stop();
    if (!abierta() || enMemoria() || !m_sinGuardar)
        return true;
    if (m_soloLectura)
        return fallar(m_motivo);
    if (m_recuperada)
        return false; // hay que elegir antes
    const QByteArray datos = codificar(textoEntero(), m_formato);
    const QByteArray huella = huellaDe(datos);
    if (direccion())
        return subir(datos, huella);
    const Contenido ahora = leerCualquiera(archivo());
    if (ahora.sinRespuesta)
        return fallar(red::mensaje());
    if (!ahora.existe) {
        // La nota no está. Si falta la bóveda entera, es que se ha desconectado.
        m_borrada = hayCarpeta();
        return fallar(m_borrada ? tr("La nota ya no está en la bóveda.") : tr("No se encuentra la bóveda. ¿Se ha desconectado?"));
    }
    if (!ahora.legible)
        return fallar(tr("No se puede leer la nota en el disco."));
    if (ahora.huella == huella) { // ya está así
        marcarGuardada(huella);
        return true;
    }
    if (!m_enviada.isEmpty() && ahora.huella == m_enviada)
        m_huella = m_enviada; // la otra vez no contestó a tiempo, pero sí se guardó
    if (ahora.huella != m_huella) {
        m_conflicto = true;
        return fallar(tr("La nota ha cambiado fuera del programa."));
    }
    if (historial())
        historial()->anotar(m_ruta, ahora.texto);
    QString error;
    m_enviada = huella;
    if (!escribirCualquiera(archivo(), datos, &error))
        return fallar(error);
    marcarGuardada(huella);
    emit guardada(m_ruta);
    return true;
}

void Editor::volver()
{
    if (m_sinLeer) {
        abrir(QString(m_ruta));
        emit cambiadaFuera(m_ruta);
    } else if (m_sinGuardar && !m_error.isEmpty() && m_entorno->automatico && !m_conflicto && !m_borrada && !m_recuperada && !m_soloLectura && !direccion() && !enMemoria()) {
        guardar();
    }
}

// Verdadero: guardada, o en camino. Antes queda una copia aquí, así que la pestaña se puede cerrar sin esperar.
bool Editor::subir(const QByteArray &datos, const QByteArray &huella)
{
    if (m_subida && m_subiendo == huella)
        return true;
    Subida s;
    s.datos = datos;
    s.huella = huella;
    s.texto = textoEntero();
    s.numero = ++m_numero;
    const auto h = m_entorno->historialExternas;
    if (h)
        h->ponerRecuperacion(m_ruta, s.texto);
    QList<QByteArray> valen{m_huella};
    if (m_subida)
        valen += m_subiendo;
    m_subiendo = huella;
    const auto e = m_subida = encargar([s, h, valen, ruta = m_ruta, vez = m_vez, quien = QPointer<Editor>(this), entorno = std::weak_ptr<Entorno>(m_entorno)]() mutable {
        // Lo que dejamos a medias la última vez no es un cambio de fuera. Solo se toca en este hilo.
        static QHash<QString, QByteArray> aMedias;
        s.disco = leerCualquiera(ruta);
        if (!s.disco.legible) {
            s.que = Subida::SinLeer;
        } else if (s.disco.huella != s.huella) {
            if (!valen.contains(s.disco.huella) && aMedias.value(ruta) != s.disco.huella) {
                s.que = Subida::Cambiada;
            } else {
                if (h)
                    h->anotar(ruta, s.disco.texto, true); // no hay copia temporal: la versión de antes siempre se apunta
                if (escribirCualquiera(ruta, s.datos, &s.error)) {
                    aMedias.remove(ruta);
                } else {
                    s.que = Subida::Mal;
                    if (const Contenido c = leerCualquiera(ruta); c.legible) {
                        s.disco = c;
                        aMedias.insert(ruta, c.huella);
                    }
                }
            }
        }
        return [s, h, ruta, vez, quien, entorno] {
            if (quien && quien->m_vez == vez) {
                quien->subida(s);
                return;
            }
            // Su pestaña ya no está. La copia se quita solo si es la de esto.
            bool hay = false;
            if (s.que != Subida::Bien) {
                if (const auto x = entorno.lock(); x && x->quedo)
                    x->quedo(ruta);
            } else if (h && h->recuperacion(ruta, &hay) == s.texto && hay) {
                h->quitarRecuperacion(ruta);
            }
        };
    });
    if (e->esperar(250))
        return !m_sinGuardar || m_subida != nullptr;
    avisar();
    return true;
}

void Editor::subida(const Subida &s)
{
    if (s.numero <= m_llegado)
        return; // ya se sabe de una posterior
    m_llegado = s.numero;
    if (s.numero < m_numero) { // hay otra detrás: decide esa
        if (s.que == Subida::Bien)
            m_huella = s.huella;
        return;
    }
    m_subida.reset();
    switch (s.que) {
    case Subida::Bien:
        m_delDisco.reset();
        if (codificar(textoEntero(), m_formato) == s.datos) {
            marcarGuardada(s.huella);
        } else { // ha seguido escribiendo
            m_huella = s.huella;
            m_conflicto = m_borrada = m_recuperada = false;
            m_error.clear();
            if (historial())
                historial()->ponerRecuperacion(m_ruta, textoEntero());
            avisar();
        }
        emit guardada(m_ruta);
        break;
    case Subida::SinLeer:
        fallar(tr("La otra app ya no deja usar el archivo original."));
        break;
    case Subida::Cambiada:
        m_conflicto = true;
        m_delDisco = s.disco;
        fallar(tr("La nota ha cambiado fuera del programa."));
        break;
    case Subida::Mal:
        if (s.disco.legible)
            m_huella = s.disco.huella;
        fallar(s.error);
        break;
    }
}

bool Editor::dejar()
{
    if (!m_sinGuardar || m_aparcada)
        return true;
    if (!m_entorno->automatico && !m_conflicto && !m_borrada) {
        // Sin guardado automático decide la persona, salvo que lo de aquí sea igual que lo del disco.
        if (huellaDe(codificar(textoEntero(), m_formato)) == m_huella)
            return guardar();
        if (historial())
            historial()->ponerRecuperacion(m_ruta, textoEntero());
        return false;
    }
    return guardar();
}

void Editor::descartar()
{
    if (!m_sinGuardar)
        return;
    if (historial()) {
        historial()->anotar(m_ruta, textoEntero(), true);
        historial()->quitarRecuperacion(m_ruta);
    }
    m_sinGuardar = m_conflicto = m_recuperada = m_aparcada = false;
    m_error.clear();
    m_espera.stop();
    // Si la nota sigue abierta, que enseñe lo que hay en el disco y no lo descartado.
    if (direccion() && !m_delDisco) {
        m_huella.clear();
        m_documento->setModified(false);
        comprobarDisco();
        avisar();
        return;
    }
    if (const Contenido c = direccion() ? *m_delDisco : leerCualquiera(archivo()); c.legible && c.utf8) {
        m_huella = c.huella;
        m_formato = c.formato;
        reemplazar(c.texto);
    }
    m_delDisco.reset();
    m_documento->setModified(false);
    avisar();
}

bool Editor::aparcar()
{
    if (!m_sinGuardar)
        return true;
    if (!historial() || !historial()->ponerRecuperacion(m_ruta, textoEntero()))
        return false;
    m_aparcada = true;
    m_espera.stop();
    return true;
}

void Editor::alSalir()
{
    if (!m_sinGuardar || enMemoria() || m_soloLectura)
        return;
    if (m_entorno->automatico && !m_conflicto && !m_borrada && !m_recuperada && guardar()) {
        if (const auto e = m_subida) // Android puede parar la app en cuanto no se ve
            e->esperar(1500);
        return;
    }
    if (historial())
        historial()->ponerRecuperacion(m_ruta, textoEntero());
}

void Editor::comprobarDisco()
{
    if (!abierta() || enMemoria() || m_recuperada || pdf())
        return;
    if (!direccion()) {
        mirado(leerCualquiera(archivo()));
        return;
    }
    if (m_sinGuardar || m_subida || m_bajada)
        return; // se mira al ir a escribir
    m_bajada = encargar([ruta = m_ruta, vez = m_vez, quien = QPointer<Editor>(this)] {
        return [c = leerCualquiera(ruta), vez, quien] {
            if (!quien || quien->m_vez != vez)
                return;
            quien->m_bajada.reset();
            if (!quien->m_sinGuardar && !quien->m_subida)
                quien->mirado(c);
        };
    });
}

void Editor::mirado(const Contenido &c)
{
    if (!c.existe) {
        const bool falta = hayCarpeta();
        if (falta && !m_borrada) {
            m_borrada = true;
            if (historial())
                historial()->ponerRecuperacion(m_ruta, textoEntero());
            avisar();
        }
        return;
    }
    if (!c.legible)
        return;
    if (!m_enviada.isEmpty() && c.huella == m_enviada)
        m_huella = m_enviada;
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
    if (huellaDe(codificar(textoEntero(), m_formato)) == c.huella) {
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
    QList<Fila> f = ::diferencias(textoEntero(), direccion() ? m_delDisco.value_or(Contenido()).texto : leerCualquiera(archivo()).texto);
    marcarPalabras(f);
    m_diferencias.poner(std::move(f));
}

bool Editor::quedarseLaMia()
{
    if (direccion()) {
        if (m_delDisco)
            m_huella = m_delDisco->huella;
        return subir(codificar(textoEntero(), m_formato), huellaDe(codificar(textoEntero(), m_formato)));
    }
    const Contenido c = leerCualquiera(archivo());
    QString error;
    const QByteArray datos = codificar(textoEntero(), m_formato);
    if (c.existe && !c.legible)
        return fallar(c.sinRespuesta ? red::mensaje() : tr("No se puede leer la nota en el disco."));
    if (c.existe && historial())
        historial()->anotar(m_ruta, c.texto, true); // la otra versión no se pierde
    m_enviada = huellaDe(datos);
    const bool bien = c.existe ? escribirCualquiera(archivo(), datos, &error) : crearArchivo(archivo(), datos, &error);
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
    const QString ruta = m_ruta;
    abrir(ruta);
    emit cambiadaFuera(ruta);
}

QString Editor::guardarAparte()
{
    if (direccion())
        return {}; // no hay «al lado» donde dejarla
    const QString carpeta = externa() ? QString() : m_entorno->raiz + QLatin1Char('/');
    const QString base = m_ruta.left(m_ruta.lastIndexOf(QLatin1Char('.')));
    const QString marca = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm"));
    QString error;
    for (int i = 1; i < 50; ++i) {
        const QString ruta = base + tr(" (mi versión %1)").arg(marca) + (i > 1 ? QStringLiteral(" %1").arg(i) : QString()) + (externa() ? m_ruta.mid(base.size()) : QStringLiteral(".md"));
        if (red::existe(carpeta + ruta))
            continue;
        if (!crearArchivo(carpeta + ruta, codificar(textoEntero(), m_formato), &error))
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
    if (historial() && abierta()) {
        const QLocale es(QLocale::Spanish);
        for (const auto &v : historial()->versiones(m_ruta)) {
            const auto palabras = Historial::leer(v.archivo).split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
            filas.append({es.toString(v.fecha, QStringLiteral("d MMM yyyy, H:mm")), tr("%1 palabras").arg(palabras), QStringLiteral("version")});
        }
    }
    m_versiones.poner(std::move(filas));
}

QString Editor::textoDeVersion(int fila) const
{
    if (!historial() || !abierta())
        return {};
    const auto v = historial()->versiones(m_ruta);
    return fila >= 0 && fila < v.size() ? Historial::leer(v[fila].archivo) : QString();
}

void Editor::restaurarVersion(int fila)
{
    if (!historial() || !abierta() || m_soloLectura || m_conflicto || m_borrada)
        return;
    const auto v = historial()->versiones(m_ruta);
    if (fila < 0 || fila >= v.size())
        return;
    bool bien = false;
    const QString viejo = Historial::leer(v[fila].archivo, &bien);
    if (!bien)
        return;
    historial()->anotar(m_ruta, textoEntero(), true); // lo de ahora también queda apuntado
    reemplazar(viejo);
    m_documento->setModified(true);
    tocada();
}
