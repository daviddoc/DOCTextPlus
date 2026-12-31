#include "sesion.h"
#include "red.h"
#include "teclado.h"
#include "externos.h"
#include "colores.h"
#include "resaltador.h"
#include "texto.h"

#include <QCryptographicHash>
#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QQuickTextDocument>
#include <QSettings>
#include <QTextDocument>

namespace {

QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}

QString claveDe(const QString &raiz)
{
    return QStringLiteral("pestanas/") + QString::fromLatin1(QCryptographicHash::hash(raiz.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

QString aTexto(const Grupo::Lugar &l)
{
    return QStringLiteral("%1|%2|%3").arg(l.cursor).arg(int(l.altura)).arg(l.ruta);
}

Grupo::Lugar deTexto(const QString &s)
{
    return {s.section(QLatin1Char('|'), 2), s.section(QLatin1Char('|'), 0, 0).toInt(), s.section(QLatin1Char('|'), 1, 1).toDouble()};
}

} // namespace

// ---------- Listas ----------

Editor *Documentos::de(const QString &ruta) const
{
    for (Editor *e : m_lista)
        if (e->ruta() == ruta)
            return e;
    return nullptr;
}

void ListaObjetos::anadir(QObject *o)
{
    beginInsertRows({}, cuantos(), cuantos());
    m_lista.append(o);
    endInsertRows();
    emit cambio();
}

void ListaObjetos::quitar(QObject *o)
{
    const int i = int(m_lista.indexOf(o));
    if (i < 0)
        return;
    beginRemoveRows({}, i, i);
    m_lista.removeAt(i);
    endRemoveRows();
    emit cambio();
}

// ---------- Un panel ----------

Grupo::Grupo(Sesion *sesion, int numero)
    : QAbstractListModel(sesion)
    , m_sesion(sesion)
    , m_numero(numero)
{
}

QVariant Grupo::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_pestanas.size())
        return {};
    const QString &ruta = m_pestanas[i.row()].aqui.ruta;
    const Editor *e = m_sesion->m_documentos.de(ruta);
    switch (papel) {
    case Titulo: return nombreDeNota(esExterna(ruta) ? Externos::nombre(ruta) : ruta);
    case Ruta: return ruta;
    case SinGuardar: return e && e->sinGuardar();
    case Problema: return e && (e->conflicto() || e->borradaFuera() || !e->error().isEmpty());
    case Activa: return i.row() == m_activa;
    case Externa: return esExterna(ruta);
    }
    return {};
}

QHash<int, QByteArray> Grupo::roleNames() const
{
    return {{Titulo, "titulo"}, {Ruta, "ruta"}, {SinGuardar, "sinGuardar"}, {Problema, "problema"}, {Activa, "activa"}, {Externa, "externa"}};
}

Editor *Grupo::actual() const
{
    Editor *e = m_activa >= 0 ? m_sesion->m_documentos.de(rutaActiva()) : nullptr;
    return e ? e : m_sesion->m_vacio.get();
}

bool Grupo::enfocado() const
{
    return m_sesion->m_foco == this;
}

void Grupo::ponerModo(int modo)
{
    if (modo == m_modo || modo < 0 || modo > 2)
        return;
    m_modo = modo;
    emit cambioModo();
    m_sesion->m_apuntar.start();
}

// ---------- Sesión ----------

Sesion::Sesion(QObject *padre)
    : QObject(padre)
    , m_entorno(std::make_shared<Entorno>())
    , m_vacio(std::make_unique<Editor>(m_entorno))
{
    m_entorno->automatico = ajustes().value(QStringLiteral("guardadoAutomatico"), true).toBool();
    m_apuntar.setSingleShot(true);
    m_apuntar.setInterval(2000);
    connect(&m_apuntar, &QTimer::timeout, this, &Sesion::apuntar);
    m_reloj.start();
    m_dormir.setInterval(30000);
    connect(&m_dormir, &QTimer::timeout, this, [this] { soltarDormidas(); });
    m_dormir.start();
    m_foco = crearGrupo();
    m_reparto = Reparto(m_foco->numero());
}

Sesion::~Sesion()
{
    const auto vistas = m_listaVistas;
    for (VistaNota *v : vistas) {
        m_vistas.quitar(v);
        delete v;
    }
    qDeleteAll(m_documentos.m_lista);
}

Grupo *Sesion::crearGrupo(int modo)
{
    auto *g = new Grupo(this, m_sigNumero++);
    g->m_modo = qBound(0, modo, 2);
    m_porNumero.insert(g->numero(), g);
    m_grupos.anadir(g);
    return g;
}

QList<Grupo *> Sesion::listaGrupos() const
{
    QList<Grupo *> l;
    for (int n : m_reparto.paneles())
        if (Grupo *g = m_porNumero.value(n))
            l += g;
    return l;
}

void Sesion::ponerAutomatico(bool si)
{
    if (m_entorno->automatico == si)
        return;
    m_entorno->automatico = si;
    ajustes().setValue(QStringLiteral("guardadoAutomatico"), si);
    for (Editor *e : m_documentos.lista())
        e->cambiaAutomatico();
    emit cambioAjustes();
}

void Sesion::ponerBoveda(const QString &raiz, bool permiso, bool memoria, std::shared_ptr<Historial> historial,
                         std::function<bool(const QString &)> existe)
{
    apuntar();
    cambiar([&] {
        for (Grupo *g : std::as_const(m_porNumero)) {
            for (int i = g->cuantas() - 1; i >= 0; --i)
                if (!esExterna(g->m_pestanas[i].aqui.ruta)) {
                    g->m_pestanas.removeAt(i);
                    if (i < g->m_activa || g->m_activa >= g->m_pestanas.size())
                        --g->m_activa;
                }
            for (Pestana &p : g->m_pestanas) {
                const auto suya = [](const Lugar &l) { return !esExterna(l.ruta); };
                p.atras.removeIf(suya);
                p.adelante.removeIf(suya);
            }
        }
        m_cerradas.clear();
    });
    m_entorno->raiz = raiz;
    m_entorno->permiso = permiso;
    m_entorno->memoria = memoria;
    m_entorno->historial = std::move(historial);
    m_entorno->enMemoria.clear();
    m_existe = std::move(existe);
}

void Sesion::ponerPermiso(bool si)
{
    if (m_entorno->permiso == si)
        return;
    m_entorno->permiso = si;
    leerLugares();
    for (Editor *e : m_documentos.lista())
        e->recargarPermiso();
    for (Grupo *g : listaGrupos())
        ponerLugar(g);
}

void Sesion::cambiar(const std::function<void()> &cambio)
{
    teclado::soltar(true); // la palabra a medias es de la nota que se deja
    leerLugares();
    struct Antes {
        QList<std::pair<int, QString>> pestanas;
        int activa = -1;
        VistaNota *vista = nullptr;
    };
    const auto foto = [this](const Grupo *g) {
        Antes a{{}, g->m_activa, vistaDe(g)};
        for (const Pestana &p : g->m_pestanas)
            a.pestanas.append({p.id, p.aqui.ruta});
        return a;
    };
    QHash<Grupo *, Antes> antes;
    for (Grupo *g : std::as_const(m_porNumero))
        antes.insert(g, foto(g));
    Grupo *const foco = m_foco;

    cambio();

    // Un panel sin pestañas se cierra, salvo que sea el único.
    for (Grupo *g : listaGrupos())
        if (g->m_pestanas.isEmpty() && m_porNumero.size() > 1) {
            const QList<Grupo *> l = listaGrupos();
            if (m_foco == g) {
                const int i = int(l.indexOf(g));
                m_foco = l[i > 0 ? i - 1 : 1];
            }
            m_reparto.quitar(g->numero());
            m_porNumero.remove(g->numero());
            for (VistaNota *v : std::as_const(m_listaVistas))
                if (v->m_grupo == g) {
                    v->m_grupo = nullptr;
                    emit v->cambioGrupo();
                }
            m_grupos.quitar(g);
            g->deleteLater();
        }
    for (Grupo *g : std::as_const(m_porNumero))
        if (g->m_activa >= 0)
            asegurar(g->rutaActiva());
    recolocar();
    for (Grupo *g : std::as_const(m_porNumero)) {
        const Antes a = antes.value(g), b = foto(g);
        if (a.pestanas != b.pestanas) {
            g->beginResetModel();
            g->endResetModel();
        } else if (a.activa != b.activa && g->cuantas()) {
            emit g->dataChanged(g->index(0), g->index(g->cuantas() - 1), {Grupo::Activa});
        }
    }
    repartirVistas();
    soltarSobrantes();
    if (foco != m_foco)
        for (Grupo *g : std::as_const(m_porNumero))
            emit g->cambioFoco();
    const auto grupos = m_porNumero.values();
    for (Grupo *g : grupos) {
        emit g->cambioPestanas();
        emit g->cambioActual();
    }
    emit cambioPestanas();
    emit cambioActual();
    for (Grupo *g : grupos) {
        const Antes a = antes.value(g);
        const auto id = [&](const Antes &x) { return x.activa >= 0 && x.activa < x.pestanas.size() ? x.pestanas[x.activa] : std::pair<int, QString>{}; };
        const Antes b = foto(g);
        if (id(a) != id(b) || a.vista != b.vista)
            ponerLugar(g);
    }
    if (!m_entorno->raiz.isEmpty())
        m_apuntar.start();
}

void Sesion::avisarEstado(const QString &ruta)
{
    for (Grupo *g : std::as_const(m_porNumero))
        for (int i = 0; i < g->cuantas(); ++i)
            if (g->m_pestanas[i].aqui.ruta == ruta)
                emit g->dataChanged(g->index(i), g->index(i), {Grupo::SinGuardar, Grupo::Problema});
}

bool Sesion::existe(const QString &ruta) const
{
    if (esExterna(ruta)) // de una dirección de Android no se sabe hasta que se intenta
        return esDireccion(ruta) || red::existe(ruta, true); // si la red no contesta, no se da por perdida
    return m_existe && m_existe(ruta);
}

int Sesion::usos(const QString &ruta) const
{
    int n = 0;
    for (const Grupo *g : std::as_const(m_porNumero))
        for (const Pestana &p : g->m_pestanas)
            n += p.aqui.ruta == ruta;
    return n;
}

Editor *Sesion::asegurar(const QString &ruta)
{
    if (Editor *e = m_documentos.de(ruta))
        return e;
    auto *e = new Editor(m_entorno, this);
    connect(e, &Editor::cambioEstado, this, [this, e] { avisarEstado(e->ruta()); });
    connect(e, &Editor::guardada, this, &Sesion::guardada);
    connect(e, &Editor::cambiadaFuera, this, &Sesion::cambiadaFuera);
    connect(e, &Editor::creada, this, &Sesion::creada);
    connect(e, &Editor::cambioCuenta, this, [this, e] {
        if (e->externa() || e->sinGuardar())
            emit textoCambiado(e->ruta());
    });
    e->anunciar(ruta);
    m_documentos.m_lista.append(e);
    auto *v = new VistaNota(e, false, this);
    m_listaVistas.append(v);
    m_vistas.anadir(v); // la interfaz crea aquí su editor y llama a conectar()
    e->abrir(ruta);
    return e;
}

void Sesion::conectar(VistaNota *vista, QObject *textEdit, QObject *flickable)
{
    auto *texto = textEdit->property("textDocument").value<QQuickTextDocument *>();
    if (!vista || !texto)
        return;
    vista->m_texto = textEdit;
    vista->m_flickable = flickable;
    vista->m_doc = texto->textDocument();
    textEdit->installEventFilter(this);
    if (vista->m_espejo)
        vista->m_documento->anadirEspejo(texto->textDocument());
    // El documento es el dueño del resaltador y lo borra al cerrarse.
    if (const Editor *e = vista->m_documento; !e->externa() || esMarkdown(e->nombre()) || e->nombre().endsWith(QLatin1String(".txt"), Qt::CaseInsensitive))
        new Resaltador(texto->textDocument(), textEdit->property("font").value<QFont>().pixelSize());
    else
        ColoresDeCodigo::para(e->nombre(), texto->textDocument());
    if (!vista->m_espejo)
        vista->m_documento->conectar(textEdit, texto->textDocument());
}

bool Sesion::eventFilter(QObject *quien, QEvent *evento)
{
    // En las notas de solo lectura, Qt (al menos la 6.4) se queda con todos los atajos y no llegan al programa.
    if (evento->type() == QEvent::ShortcutOverride && quien->property("readOnly").toBool()) {
        evento->ignore();
        return true;
    }
    if (evento->type() == QEvent::KeyPress) {
        auto *t = static_cast<QKeyEvent *>(evento);
        const bool deshacer = t->matches(QKeySequence::Undo), rehacer = t->matches(QKeySequence::Redo);
        if (deshacer || rehacer)
            for (VistaNota *v : std::as_const(m_listaVistas))
                if (v->m_texto == quien && v->m_espejo) { // la historia de cambios es una sola: la lleva la vista principal
                    const int donde = v->m_documento->deshacer(rehacer);
                    if (donde >= 0)
                        v->m_texto->setProperty("cursorPosition", donde);
                    return true;
                }
    }
    return QObject::eventFilter(quien, evento);
}

void Sesion::quitarVista(VistaNota *v)
{
    if (v->m_espejo && v->m_doc)
        v->m_documento->quitarEspejo(v->m_doc);
    m_listaVistas.removeAll(v);
    m_vistas.quitar(v);
    v->deleteLater();
}

void Sesion::soltarSobrantes()
{
    bool alguna = false;
    const auto lista = m_documentos.lista();
    for (Editor *e : lista) {
        if (usos(e->ruta()))
            continue;
        soltar(e);
        alguna = true;
    }
    if (alguna)
        emit soltada();
}

VistaNota *Sesion::vistaDe(const Grupo *g) const
{
    for (VistaNota *v : m_listaVistas)
        if (v->m_grupo == g)
            return v;
    return nullptr;
}

// Cada panel, con una vista de su nota. La primera que hubo de cada nota es la principal, que guarda la historia de cambios:
// si solo hace falta una, es esa la que queda.
void Sesion::repartirVistas()
{
    const auto poner = [](VistaNota *v, Grupo *g) {
        if (v->m_grupo == g)
            return;
        v->m_grupo = g;
        emit v->cambioGrupo();
    };
    bool sobraba = false;
    const auto documentos = m_documentos.lista();
    for (Editor *e : documentos) {
        QList<Grupo *> faltan;
        for (Grupo *g : listaGrupos())
            if (g->m_activa >= 0 && g->rutaActiva() == e->ruta())
                faltan += g;
        const qsizetype cuantas = qMax<qsizetype>(1, faltan.size());
        QList<VistaNota *> suyas;
        for (VistaNota *v : std::as_const(m_listaVistas))
            if (v->m_documento == e)
                suyas += v; // la principal es la primera
        while (suyas.size() > cuantas) {
            // Sobra un espejo: mejor uno que no se vea.
            VistaNota *fuera = nullptr;
            for (VistaNota *v : std::as_const(suyas))
                if (v->m_espejo && (!fuera || !faltan.contains(v->m_grupo)))
                    fuera = v;
            suyas.removeAll(fuera);
            poner(fuera, nullptr);
            quitarVista(fuera);
            sobraba = true;
        }
        for (VistaNota *v : std::as_const(suyas)) {
            if (faltan.contains(v->m_grupo))
                faltan.removeAll(v->m_grupo); // sigue donde estaba
            else
                poner(v, nullptr);
        }
        for (Grupo *g : std::as_const(faltan)) {
            VistaNota *libre = nullptr;
            for (VistaNota *v : std::as_const(suyas))
                if (!v->m_grupo && !libre)
                    libre = v;
            if (!libre) {
                libre = new VistaNota(e, true, this);
                libre->m_grupo = g;
                suyas += libre;
                m_listaVistas.append(libre);
                m_vistas.anadir(libre);
            } else {
                poner(libre, g);
            }
        }
        if (!vistaVisible(e))
            m_desde.insert(e, m_desde.value(e, m_reloj.elapsed()));
        else
            m_desde.remove(e);
    }
    if (sobraba)
        emit soltada();
}

bool Sesion::vistaVisible(const Editor *e) const
{
    return std::any_of(m_listaVistas.cbegin(), m_listaVistas.cend(), [&](const VistaNota *v) { return v->m_documento == e && v->m_grupo; });
}

// Las notas guardadas que llevan un rato sin verse dejan la memoria. Su pestaña sigue: al volver a ella se leen otra vez.
void Sesion::soltarDormidas(qint64 rato)
{
    bool alguna = false;
    const auto lista = m_documentos.lista();
    for (Editor *e : lista) {
        if (!m_desde.contains(e) || m_reloj.elapsed() - m_desde.value(e) < rato || vistaVisible(e) || !e->sePuedeSoltar())
            continue;
        soltar(e);
        alguna = true;
    }
    if (alguna)
        emit soltada();
}

void Sesion::soltar(Editor *e)
{
    m_desde.remove(e);
    m_documentos.m_lista.removeAll(e);
    const auto vistas = m_listaVistas;
    for (VistaNota *v : vistas)
        if (v->m_documento == e)
            quitarVista(v);
    e->deleteLater();
}

void Sesion::recolocar()
{
    for (Grupo *g : listaGrupos()) {
        const QRectF z = m_reparto.zonaDe(g->numero());
        if (z != g->m_zona) {
            g->m_zona = z;
            emit g->cambioZona();
        }
    }
    emit cambioReparto();
}

void Sesion::leerLugares()
{
    for (Grupo *g : std::as_const(m_porNumero)) {
        const VistaNota *v = vistaDe(g);
        if (g->m_activa < 0 || !v || v->m_documento->ruta() != g->rutaActiva())
            continue;
        Lugar &l = g->m_pestanas[g->m_activa].aqui;
        if (v->m_texto)
            l.cursor = v->m_texto->property("cursorPosition").toInt();
        if (v->m_flickable)
            l.altura = v->m_flickable->property("contentY").toDouble();
    }
}

void Sesion::ponerLugar(Grupo *g)
{
    VistaNota *v = vistaDe(g);
    if (g->m_activa < 0 || !v)
        return;
    const Lugar l = g->m_pestanas[g->m_activa].aqui;
    if (v->m_texto)
        v->m_texto->setProperty("cursorPosition", qMin(l.cursor, v->m_texto->property("length").toInt()));
    if (!v->m_flickable)
        return;
    if (l.altura >= 0)
        v->m_flickable->setProperty("contentY", l.altura);
    // Recién creada, aún no sabe cuánto mide: se repite cuando ya está colocada, si entretanto no se ha ido a otro sitio.
    const int turno = ++v->m_turno;
    QTimer::singleShot(0, v, [v, l, turno] {
        if (v->m_turno != turno || !v->m_flickable)
            return;
        if (l.altura < 0) {
            emit v->verCursor();
            return;
        }
        const double tope = v->m_flickable->property("contentHeight").toDouble() - v->m_flickable->property("height").toDouble();
        v->m_flickable->setProperty("contentY", qBound(0.0, l.altura, qMax(0.0, tope)));
    });
}

bool Sesion::cursorVisible(const Grupo *g) const
{
    const VistaNota *v = vistaDe(g);
    if (!v || !v->m_texto || !v->m_flickable)
        return false;
    const double y = v->m_texto->property("y").toDouble() + v->m_texto->property("cursorRectangle").toRectF().y() - v->m_flickable->property("contentY").toDouble();
    return y >= 0 && y < v->m_flickable->property("height").toDouble();
}

// ---------- Pestañas ----------

void Sesion::abrir(const QString &ruta, bool nueva)
{
    if (!existe(ruta))
        return;
    if (!nueva) {
        // Si ya está abierta, se va a ella: antes en este panel, y si no, en otro.
        QList<Grupo *> orden = listaGrupos();
        orden.removeAll(m_foco);
        orden.prepend(m_foco);
        for (Grupo *g : std::as_const(orden))
            for (int i = 0; i < g->cuantas(); ++i)
                if (g->m_pestanas[i].aqui.ruta == ruta) {
                    enfocar(g);
                    activar(i);
                    return;
                }
    }
    Grupo *g = m_foco;
    const QString previa = g->rutaActiva();
    bool sustituir = !nueva && g->m_activa >= 0;
    if (sustituir && usos(previa) == 1) {
        Editor *e = m_documentos.de(previa);
        if (e && !e->dejar()) {
            // No se pierde su texto: sigue en su pestaña y esta se abre al lado.
            sustituir = false;
            emit aparte(e->titulo());
        }
    }
    cambiar([&] {
        if (sustituir) {
            Pestana &p = g->m_pestanas[g->m_activa];
            p.atras.append(p.aqui);
            if (p.atras.size() > 100)
                p.atras.removeFirst();
            p.adelante.clear();
            p.aqui = {ruta};
        } else {
            g->m_pestanas.insert(++g->m_activa, Pestana{{ruta}, {}, {}, m_sigId++});
        }
    });
}

void Sesion::activar(int i)
{
    if (i < 0 || i >= cuantas() || i == activa())
        return;
    cambiar([&] { m_foco->m_activa = i; });
}

void Sesion::siguiente(int paso)
{
    if (const int n = cuantas(); n > 1)
        activar((activa() + paso + n) % n);
}

void Sesion::navegar(int paso)
{
    Grupo *g = m_foco;
    if (g->m_activa < 0)
        return;
    leerLugares();
    Pestana &p = g->m_pestanas[g->m_activa];
    QList<Lugar> &pila = paso < 0 ? p.atras : p.adelante;
    while (!pila.isEmpty() && !existe(pila.last().ruta))
        pila.removeLast(); // la nota ya no existe
    if (pila.isEmpty()) {
        emit g->cambioPestanas();
        emit cambioPestanas();
        return;
    }
    if (Editor *e = m_documentos.de(p.aqui.ruta); e && usos(p.aqui.ruta) == 1 && !e->dejar()) {
        const Lugar l = pila.takeLast();
        emit aparte(e->titulo());
        cambiar([&] { g->m_pestanas.insert(++g->m_activa, Pestana{l, {}, {}, m_sigId++}); });
        return;
    }
    cambiar([&] {
        const Lugar l = pila.takeLast();
        (paso < 0 ? p.adelante : p.atras).append(p.aqui);
        p.aqui = l;
    });
}

void Sesion::duplicar()
{
    if (activa() < 0)
        return;
    leerLugares();
    cambiar([&] {
        Pestana copia = m_foco->m_pestanas[m_foco->m_activa];
        copia.id = m_sigId++;
        m_foco->m_pestanas.insert(++m_foco->m_activa, copia);
    });
}

void Sesion::mover(int desde, int hasta)
{
    Grupo *g = m_foco;
    if (desde < 0 || desde >= cuantas() || hasta < 0 || hasta >= cuantas() || desde == hasta)
        return;
    cambiar([&] {
        g->m_pestanas.move(desde, hasta);
        if (g->m_activa == desde)
            g->m_activa = hasta;
        else if (desde < g->m_activa && hasta >= g->m_activa)
            --g->m_activa;
        else if (desde > g->m_activa && hasta <= g->m_activa)
            ++g->m_activa;
    });
}

bool Sesion::sinGuardar(int i)
{
    if (i < 0 || i >= m_foco->cuantas())
        return false;
    const Editor *e = m_documentos.de(m_foco->m_pestanas[i].aqui.ruta);
    return e && (e->sinGuardar() || e->conflicto() || e->borradaFuera());
}
bool Sesion::cerrar(int i)
{
    Grupo *g = m_foco;
    if (i < 0 || i >= g->cuantas())
        return true;
    const QString ruta = g->m_pestanas[i].aqui.ruta;
    if (Editor *e = m_documentos.de(ruta); e && usos(ruta) == 1 && !e->dejar())
        return false;
    leerLugares();
    cambiar([&] {
        m_cerradas.append(g->m_pestanas.takeAt(i));
        if (m_cerradas.size() > 30)
            m_cerradas.removeFirst();
        if (i < g->m_activa || g->m_activa >= g->m_pestanas.size())
            --g->m_activa;
    });
    return true;
}

void Sesion::reabrir()
{
    while (!m_cerradas.isEmpty() && !existe(m_cerradas.last().aqui.ruta))
        m_cerradas.removeLast();
    if (m_cerradas.isEmpty()) {
        emit cambioPestanas();
        return;
    }
    cambiar([&] { m_foco->m_pestanas.insert(++m_foco->m_activa, m_cerradas.takeLast()); });
}

QStringList Sesion::rutasDe(const QList<int> &pestanas) const
{
    QHash<QString, int> veces;
    for (int i : pestanas)
        if (i >= 0 && i < cuantas())
            ++veces[m_foco->m_pestanas[i].aqui.ruta];
    QStringList r;
    for (auto it = veces.cbegin(); it != veces.cend(); ++it)
        if (it.value() == usos(it.key()))
            r += it.key();
    return r;
}

QString Sesion::atascada(const QStringList &rutas)
{
    const auto lista = m_documentos.lista();
    for (Editor *e : lista)
        if ((rutas.isEmpty() || rutas.contains(e->ruta())) && !e->dejar())
            return e->ruta();
    return {};
}

void Sesion::alSalir()
{
    const auto lista = m_documentos.lista();
    for (Editor *e : lista)
        e->alSalir();
    apuntar();
}

void Sesion::irA(const QString &ruta)
{
    for (Grupo *g : listaGrupos())
        for (int i = 0; i < g->cuantas(); ++i)
            if (g->m_pestanas[i].aqui.ruta == ruta) {
                enfocar(g);
                activar(i);
                return;
            }
}

void Sesion::renombradas(const QHash<QString, QString> &rutas)
{
    leerLugares();
    for (Editor *e : m_documentos.lista())
        if (rutas.contains(e->ruta()))
            e->renombrada(rutas.value(e->ruta()));
    const auto cambiarla = [&](Pestana &p) {
        const auto uno = [&](Lugar &l) { l.ruta = rutas.value(l.ruta, l.ruta); };
        uno(p.aqui);
        for (Lugar &l : p.atras)
            uno(l);
        for (Lugar &l : p.adelante)
            uno(l);
    };
    cambiar([&] {
        for (Pestana &p : m_cerradas)
            cambiarla(p);
        for (Grupo *g : std::as_const(m_porNumero))
            for (Pestana &p : g->m_pestanas)
                cambiarla(p);
    });
}

void Sesion::olvidar(const QStringList &rutas)
{
    cambiar([&] {
        for (Grupo *g : std::as_const(m_porNumero))
            for (int i = g->cuantas() - 1; i >= 0; --i)
                if (rutas.contains(g->m_pestanas[i].aqui.ruta)) {
                    g->m_pestanas.removeAt(i);
                    if (i < g->m_activa || g->m_activa >= g->m_pestanas.size())
                        --g->m_activa;
                }
    });
}

// ---------- Paneles ----------

void Sesion::enfocar(Grupo *g)
{
    if (!g || g == m_foco || m_porNumero.value(g->numero()) != g)
        return;
    m_foco = g;
    for (Grupo *x : std::as_const(m_porNumero))
        emit x->cambioFoco();
    emit cambioPestanas();
    emit cambioActual();
    m_apuntar.start();
}

void Sesion::enfocarSiguiente(int paso)
{
    const QList<Grupo *> l = listaGrupos();
    if (l.size() > 1)
        enfocar(l[(l.indexOf(m_foco) + paso + l.size()) % l.size()]);
}

void Sesion::dividir(Grupo *g, int lado, Grupo *de, int pestana)
{
    if (!g)
        g = m_foco;
    if (!de)
        de = g;
    const bool llevarla = pestana >= 0 && pestana < de->cuantas();
    if (g->cuantas() == 0 || lado < 0 || lado > 3 || (llevarla && de == g && g->cuantas() == 1))
        return; // no hay nada que repartir
    leerLugares();
    const bool aLaVista = cursorVisible(g);
    cambiar([&] {
        Grupo *nuevo = crearGrupo(de->m_modo);
        m_reparto.dividir(g->numero(), Reparto::Lado(lado), nuevo->numero());
        if (llevarla) {
            nuevo->m_pestanas = {de->m_pestanas.takeAt(pestana)};
            if (pestana < de->m_activa || de->m_activa >= de->m_pestanas.size())
                --de->m_activa;
        } else {
            Pestana copia = g->m_pestanas[g->m_activa];
            copia.id = m_sigId++;
            if (aLaVista && g->m_modo != 2)
                copia.aqui.altura = -1; // con otro ancho, la misma altura sería otro sitio
            nuevo->m_pestanas = {copia};
        }
        nuevo->m_activa = 0;
        m_foco = nuevo;
    });
}

void Sesion::llevar(Grupo *de, int pestana, Grupo *a, int hueco)
{
    if (!de || !a || pestana < 0 || pestana >= de->cuantas())
        return;
    if (de == a) {
        enfocar(a);
        mover(pestana, qBound(0, hueco > pestana ? hueco - 1 : hueco, a->cuantas() - 1));
        return;
    }
    leerLugares();
    cambiar([&] {
        const Pestana p = de->m_pestanas.takeAt(pestana);
        if (pestana < de->m_activa || de->m_activa >= de->m_pestanas.size())
            --de->m_activa;
        a->m_activa = qBound(0, hueco, a->cuantas());
        a->m_pestanas.insert(a->m_activa, p);
        m_foco = a;
    });
}

void Sesion::llevarAlSiguiente()
{
    const QList<Grupo *> l = listaGrupos();
    if (activa() < 0)
        return;
    if (l.size() < 2) {
        dividir(m_foco, Reparto::Derecha, m_foco, cuantas() > 1 ? activa() : -1);
        return;
    }
    Grupo *a = l[(l.indexOf(m_foco) + 1) % l.size()];
    llevar(m_foco, activa(), a, a->cuantas());
}

void Sesion::juntar()
{
    if (m_porNumero.size() < 2)
        return;
    leerLugares();
    cambiar([&] {
        for (Grupo *g : listaGrupos()) {
            if (g == m_foco)
                continue;
            for (const Pestana &p : std::as_const(g->m_pestanas)) {
                // La misma nota no hace falta dos veces.
                const bool ya = std::any_of(m_foco->m_pestanas.cbegin(), m_foco->m_pestanas.cend(),
                                            [&](const Pestana &x) { return x.aqui.ruta == p.aqui.ruta; });
                if (!ya)
                    m_foco->m_pestanas.append(p);
            }
            g->m_pestanas.clear();
            g->m_activa = -1;
        }
    });
}

QVariantList Sesion::separadores() const
{
    QVariantList l;
    for (const Reparto::Separador &s : m_reparto.separadores())
        l += QVariantMap{{QStringLiteral("zona"), s.zona}, {QStringLiteral("vertical"), s.vertical},
                         {QStringLiteral("minimo"), s.minimo}, {QStringLiteral("maximo"), s.maximo}};
    return l;
}

void Sesion::moverSeparador(int cual, double a)
{
    m_reparto.llevar(cual, a);
    recolocar();
    m_apuntar.start();
}

// ---------- De una vez para otra ----------

void Sesion::apuntar()
{
    m_apuntar.stop();
    if (m_entorno->raiz.isEmpty() || m_entorno->memoria)
        return;
    leerLugares();
    const QJsonObject o = m_reparto.guardar([this](int n) {
        const Grupo *g = m_porNumero.value(n);
        QJsonArray lista;
        for (const Pestana &p : g->m_pestanas)
            lista += aTexto(p.aqui);
        return QJsonObject{{QStringLiteral("pestanas"), lista}, {QStringLiteral("activa"), g->m_activa}, {QStringLiteral("foco"), g == m_foco}, {QStringLiteral("modo"), g->m_modo}};
    });
    QSettings a = ajustes();
    const QString clave = claveDe(m_entorno->raiz);
    a.setValue(clave + QStringLiteral("/paneles"), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
    a.remove(clave + QStringLiteral("/lista"));
    a.remove(clave + QStringLiteral("/activa"));
}

void Sesion::restaurar()
{
    if (m_entorno->memoria || !m_existe)
        return;
    const QSettings a = ajustes();
    const QString clave = claveDe(m_entorno->raiz);
    QJsonObject o = QJsonDocument::fromJson(a.value(clave + QStringLiteral("/paneles")).toString().toUtf8()).object();
    if (o.isEmpty()) // de la 0.2.1 o anterior
        o = {{QStringLiteral("pestanas"), QJsonArray::fromStringList(a.value(clave + QStringLiteral("/lista")).toStringList())},
             {QStringLiteral("activa"), a.value(clave + QStringLiteral("/activa"), 0).toInt()}};
    // Lo que ya estuviera abierto de fuera de la bóveda se queda, y a la vista.
    QList<Pestana> sueltas;
    for (Grupo *g : listaGrupos())
        sueltas += g->m_pestanas;
    // Solo se leen las notas que se ven; las demás, al pasar a ellas.
    cambiar([&] {
        Grupo *foco = nullptr;
        const Reparto r = Reparto::leer(o, [&](const QJsonObject &hoja) {
            QList<Pestana> lista;
            int cual = 0;
            const QJsonArray filas = hoja.value(QStringLiteral("pestanas")).toArray();
            for (int i = 0; i < filas.size(); ++i) {
                const Lugar l = deTexto(filas[i].toString());
                if (!existe(l.ruta) || esDireccion(l.ruta))
                    continue;
                if (i == hoja.value(QStringLiteral("activa")).toInt())
                    cual = int(lista.size());
                lista.append({l, {}, {}, m_sigId++});
            }
            if (lista.isEmpty())
                return -1;
            Grupo *g = crearGrupo(hoja.value(QStringLiteral("modo")).toInt());
            g->m_pestanas = lista;
            g->m_activa = cual;
            if (!foco || hoja.value(QStringLiteral("foco")).toBool())
                foco = g;
            return g->numero();
        });
        if (!foco)
            return;
        const auto antes = listaGrupos();
        m_reparto = r;
        m_foco = foco;
        for (const Pestana &p : std::as_const(sueltas)) {
            foco->m_pestanas.append(p);
            foco->m_activa = foco->cuantas() - 1;
        }
        for (Grupo *g : antes) {
            m_porNumero.remove(g->numero());
            m_grupos.quitar(g);
            g->deleteLater();
        }
    });
}
