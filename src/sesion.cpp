#include "sesion.h"
#include "resaltador.h"
#include "texto.h"

#include <QCryptographicHash>
#include <QEvent>
#include <QFont>
#include <QQuickTextDocument>
#include <QSettings>
#include <QTextDocument>

// ---------- Documentos ----------

QVariant Documentos::data(const QModelIndex &i, int) const
{
    return i.isValid() && i.row() < m_lista.size() ? QVariant::fromValue(m_lista[i.row()]) : QVariant();
}

Editor *Documentos::de(const QString &ruta) const
{
    for (Editor *e : m_lista)
        if (e->ruta() == ruta)
            return e;
    return nullptr;
}

void Documentos::anadir(Editor *e)
{
    beginInsertRows({}, int(m_lista.size()), int(m_lista.size()));
    m_lista.append(e);
    endInsertRows();
}

void Documentos::quitar(Editor *e)
{
    const int i = int(m_lista.indexOf(e));
    if (i < 0)
        return;
    beginRemoveRows({}, i, i);
    m_lista.removeAt(i);
    endRemoveRows();
}

// ---------- Sesión ----------

namespace {

QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}

QString claveDe(const QString &raiz)
{
    return QStringLiteral("pestanas/") + QString::fromLatin1(QCryptographicHash::hash(raiz.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

} // namespace

Sesion::Sesion(QObject *padre)
    : QAbstractListModel(padre)
    , m_entorno(std::make_shared<Entorno>())
    , m_vacio(std::make_unique<Editor>(m_entorno))
{
    m_entorno->automatico = ajustes().value(QStringLiteral("guardadoAutomatico"), true).toBool();
    m_apuntar.setSingleShot(true);
    m_apuntar.setInterval(2000);
    connect(&m_apuntar, &QTimer::timeout, this, &Sesion::apuntar);
}

Sesion::~Sesion()
{
    const auto lista = m_documentos.lista();
    for (Editor *e : lista) {
        m_documentos.quitar(e);
        delete e;
    }
}

QVariant Sesion::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_pestanas.size())
        return {};
    const QString &ruta = m_pestanas[i.row()].aqui.ruta;
    const Editor *e = m_documentos.de(ruta);
    switch (papel) {
    case Titulo: return nombreDeNota(ruta);
    case Ruta: return ruta;
    case SinGuardar: return e && e->sinGuardar();
    case Problema: return e && (e->conflicto() || e->borradaFuera() || !e->error().isEmpty());
    case Activa: return i.row() == m_activa;
    }
    return {};
}

QHash<int, QByteArray> Sesion::roleNames() const
{
    return {{Titulo, "titulo"}, {Ruta, "ruta"}, {SinGuardar, "sinGuardar"}, {Problema, "problema"}, {Activa, "activa"}};
}

Editor *Sesion::actual() const
{
    Editor *e = m_activa >= 0 ? m_documentos.de(m_pestanas[m_activa].aqui.ruta) : nullptr;
    return e ? e : m_vacio.get();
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
    rehacer([&] {
        m_activa = -1;
        m_pestanas.clear();
        m_cerradas.clear();
    });
    const auto lista = m_documentos.lista();
    for (Editor *e : lista) {
        m_documentos.quitar(e);
        m_vistas.remove(e);
        e->deleteLater();
    }
    emit cambioActual();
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
    leerLugar();
    for (Editor *e : m_documentos.lista())
        e->recargarPermiso();
    ponerLugar();
}

// Todo cambio en la lista de pestañas pasa por aquí.
void Sesion::rehacer(const std::function<void()> &cambio)
{
    beginResetModel();
    cambio();
    endResetModel();
    emit cambioPestanas();
    if (!m_entorno->raiz.isEmpty())
        m_apuntar.start();
}

void Sesion::avisarEstado(const QString &ruta)
{
    for (int i = 0; i < m_pestanas.size(); ++i)
        if (m_pestanas[i].aqui.ruta == ruta)
            emit dataChanged(index(i), index(i), {SinGuardar, Problema});
}

int Sesion::usos(const QString &ruta) const
{
    int n = 0;
    for (const Pestana &p : m_pestanas)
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
    m_documentos.anadir(e); // la interfaz crea aquí su vista y llama a conectar()
    e->abrir(ruta);
    return e;
}

void Sesion::conectar(Editor *documento, QObject *textEdit, QObject *flickable)
{
    auto *texto = textEdit->property("textDocument").value<QQuickTextDocument *>();
    if (!documento || !texto)
        return;
    // El documento es el dueño del resaltador y lo borra al cerrarse.
    new Resaltador(texto->textDocument(), textEdit->property("font").value<QFont>().pixelSize());
    textEdit->installEventFilter(this);
    m_vistas.insert(documento, {textEdit, flickable});
    documento->conectar(textEdit, texto->textDocument());
}

// En las notas de solo lectura, Qt (al menos la 6.4) se queda con todos los atajos y no llegan al programa.
bool Sesion::eventFilter(QObject *quien, QEvent *evento)
{
    if (evento->type() == QEvent::ShortcutOverride && quien->property("readOnly").toBool()) {
        evento->ignore();
        return true;
    }
    return QAbstractListModel::eventFilter(quien, evento);
}

void Sesion::soltar(const QString &ruta)
{
    Editor *e = m_documentos.de(ruta);
    if (!e || usos(ruta))
        return;
    m_documentos.quitar(e);
    m_vistas.remove(e);
    e->deleteLater();
}

void Sesion::leerLugar()
{
    if (m_activa < 0)
        return;
    Lugar &l = m_pestanas[m_activa].aqui;
    const Vista v = m_vistas.value(m_documentos.de(l.ruta));
    if (v.texto)
        l.cursor = v.texto->property("cursorPosition").toInt();
    if (v.flickable)
        l.altura = v.flickable->property("contentY").toDouble();
}

void Sesion::ponerLugar()
{
    if (m_activa < 0)
        return;
    const Lugar l = m_pestanas[m_activa].aqui;
    const Vista v = m_vistas.value(m_documentos.de(l.ruta));
    if (v.texto)
        v.texto->setProperty("cursorPosition", qMin(l.cursor, v.texto->property("length").toInt()));
    if (!v.flickable)
        return;
    v.flickable->setProperty("contentY", l.altura);
    // Recién creada, aún no sabe cuánto mide: se repite cuando ya está colocada.
    QTimer::singleShot(0, v.flickable, [f = v.flickable, l] {
        const double tope = f->property("contentHeight").toDouble() - f->property("height").toDouble();
        f->setProperty("contentY", qBound(0.0, l.altura, qMax(0.0, tope)));
    });
}

void Sesion::abrir(const QString &ruta, bool nueva)
{
    if (!m_existe || !m_existe(ruta))
        return;
    if (!nueva) {
        for (int i = 0; i < m_pestanas.size(); ++i)
            if (m_pestanas[i].aqui.ruta == ruta) {
                activar(i);
                return;
            }
    }
    leerLugar();
    const QString previa = m_activa >= 0 ? m_pestanas[m_activa].aqui.ruta : QString();
    bool sustituir = !nueva && m_activa >= 0;
    if (sustituir && usos(previa) == 1) {
        Editor *e = m_documentos.de(previa);
        if (e && !e->dejar()) {
            // No se pierde su texto: sigue en su pestaña y esta se abre al lado.
            sustituir = false;
            emit aparte(e->titulo());
        }
    }
    rehacer([&] {
        if (sustituir) {
            Pestana &p = m_pestanas[m_activa];
            p.atras.append(p.aqui);
            if (p.atras.size() > 100)
                p.atras.removeFirst();
            p.adelante.clear();
            p.aqui = {ruta};
        } else {
            m_pestanas.insert(++m_activa, Pestana{{ruta}, {}, {}});
        }
    });
    asegurar(ruta);
    if (!previa.isEmpty())
        soltar(previa);
    emit cambioActual();
    ponerLugar();
}

void Sesion::activar(int i)
{
    if (i < 0 || i >= m_pestanas.size() || i == m_activa)
        return;
    leerLugar();
    rehacer([&] { m_activa = i; });
    asegurar(m_pestanas[i].aqui.ruta);
    emit cambioActual();
    ponerLugar();
}

void Sesion::siguiente(int paso)
{
    if (const int n = cuantas(); n > 1)
        activar((m_activa + paso + n) % n);
}

void Sesion::navegar(int paso)
{
    if (m_activa < 0)
        return;
    leerLugar();
    Pestana &p = m_pestanas[m_activa];
    QList<Lugar> &pila = paso < 0 ? p.atras : p.adelante;
    while (!pila.isEmpty() && !m_existe(pila.last().ruta))
        pila.removeLast(); // la nota ya no existe
    if (pila.isEmpty()) {
        emit cambioPestanas();
        return;
    }
    const QString previa = p.aqui.ruta;
    if (Editor *e = m_documentos.de(previa); e && usos(previa) == 1 && !e->dejar()) {
        const Lugar l = pila.takeLast();
        emit aparte(e->titulo());
        rehacer([&] { m_pestanas.insert(++m_activa, Pestana{l, {}, {}}); });
        asegurar(l.ruta);
        emit cambioActual();
        ponerLugar();
        return;
    }
    rehacer([&] {
        const Lugar l = pila.takeLast();
        (paso < 0 ? p.adelante : p.atras).append(p.aqui);
        p.aqui = l;
    });
    asegurar(m_pestanas[m_activa].aqui.ruta);
    soltar(previa);
    emit cambioActual();
    ponerLugar();
}

void Sesion::duplicar()
{
    if (m_activa < 0)
        return;
    leerLugar();
    rehacer([&] {
        const Pestana copia = m_pestanas[m_activa];
        m_pestanas.insert(++m_activa, copia);
    });
    emit cambioActual();
}

void Sesion::mover(int desde, int hasta)
{
    if (desde < 0 || desde >= cuantas() || hasta < 0 || hasta >= cuantas() || desde == hasta)
        return;
    rehacer([&] {
        m_pestanas.move(desde, hasta);
        if (m_activa == desde)
            m_activa = hasta;
        else if (desde < m_activa && hasta >= m_activa)
            --m_activa;
        else if (desde > m_activa && hasta <= m_activa)
            ++m_activa;
    });
    emit cambioActual();
}

bool Sesion::cerrar(int i)
{
    if (i < 0 || i >= m_pestanas.size())
        return true;
    leerLugar();
    const QString ruta = m_pestanas[i].aqui.ruta;
    if (Editor *e = m_documentos.de(ruta); e && usos(ruta) == 1 && !e->dejar())
        return false;
    const bool eraActiva = i == m_activa;
    rehacer([&] {
        m_cerradas.append(m_pestanas.takeAt(i));
        if (m_cerradas.size() > 30)
            m_cerradas.removeFirst();
        if (i < m_activa || m_activa >= m_pestanas.size())
            --m_activa;
    });
    soltar(ruta);
    if (eraActiva && m_activa >= 0)
        asegurar(m_pestanas[m_activa].aqui.ruta);
    emit cambioActual();
    if (eraActiva)
        ponerLugar();
    return true;
}

void Sesion::reabrir()
{
    while (!m_cerradas.isEmpty() && !m_existe(m_cerradas.last().aqui.ruta))
        m_cerradas.removeLast();
    if (m_cerradas.isEmpty()) {
        emit cambioPestanas();
        return;
    }
    leerLugar();
    rehacer([&] { m_pestanas.insert(++m_activa, m_cerradas.takeLast()); });
    asegurar(m_pestanas[m_activa].aqui.ruta);
    emit cambioActual();
    ponerLugar();
}

QStringList Sesion::rutasDe(const QList<int> &pestanas) const
{
    QStringList r;
    for (int i : pestanas)
        if (i >= 0 && i < m_pestanas.size())
            r += m_pestanas[i].aqui.ruta;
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

void Sesion::irA(const QString &ruta)
{
    for (int i = 0; i < m_pestanas.size(); ++i)
        if (m_pestanas[i].aqui.ruta == ruta) {
            activar(i);
            return;
        }
}

void Sesion::renombradas(const QHash<QString, QString> &rutas)
{
    for (Editor *e : m_documentos.lista())
        if (rutas.contains(e->ruta()))
            e->renombrada(rutas.value(e->ruta()));
    rehacer([&] {
        const auto cambiar = [&](Lugar &l) { l.ruta = rutas.value(l.ruta, l.ruta); };
        for (QList<Pestana> *lista : {&m_pestanas, &m_cerradas})
            for (Pestana &p : *lista) {
                cambiar(p.aqui);
                for (Lugar &l : p.atras)
                    cambiar(l);
                for (Lugar &l : p.adelante)
                    cambiar(l);
            }
    });
    emit cambioActual();
}

void Sesion::olvidar(const QStringList &rutas)
{
    leerLugar();
    const QString era = m_activa >= 0 ? m_pestanas[m_activa].aqui.ruta : QString();
    rehacer([&] {
        for (int i = int(m_pestanas.size()) - 1; i >= 0; --i)
            if (rutas.contains(m_pestanas[i].aqui.ruta)) {
                m_pestanas.removeAt(i);
                if (i < m_activa || m_activa >= m_pestanas.size())
                    --m_activa;
            }
    });
    for (const QString &r : rutas)
        soltar(r);
    if (m_activa >= 0)
        asegurar(m_pestanas[m_activa].aqui.ruta);
    emit cambioActual();
    if (rutas.contains(era))
        ponerLugar();
}

void Sesion::apuntar()
{
    m_apuntar.stop();
    if (m_entorno->raiz.isEmpty() || m_entorno->memoria)
        return;
    leerLugar();
    QStringList filas;
    for (const Pestana &p : m_pestanas)
        filas += QStringLiteral("%1|%2|%3").arg(p.aqui.cursor).arg(int(p.aqui.altura)).arg(p.aqui.ruta);
    QSettings a = ajustes();
    const QString clave = claveDe(m_entorno->raiz);
    a.setValue(clave + QStringLiteral("/lista"), filas);
    a.setValue(clave + QStringLiteral("/activa"), m_activa);
}

void Sesion::restaurar()
{
    if (m_entorno->memoria || !m_existe)
        return;
    const QSettings a = ajustes();
    const QString clave = claveDe(m_entorno->raiz);
    const QStringList filas = a.value(clave + QStringLiteral("/lista")).toStringList();
    const int activa = a.value(clave + QStringLiteral("/activa"), 0).toInt();
    QList<Pestana> lista;
    int cual = 0;
    for (int i = 0; i < filas.size(); ++i) {
        const Lugar l{filas[i].section(QLatin1Char('|'), 2), filas[i].section(QLatin1Char('|'), 0, 0).toInt(),
                      filas[i].section(QLatin1Char('|'), 1, 1).toDouble()};
        if (!m_existe(l.ruta))
            continue;
        if (i == activa)
            cual = int(lista.size());
        lista.append({l, {}, {}});
    }
    if (lista.isEmpty())
        return;
    // Solo se lee la que se ve; las demás, al pasar a ellas.
    rehacer([&] {
        m_pestanas = lista;
        m_activa = cual;
    });
    asegurar(m_pestanas[m_activa].aqui.ruta);
    emit cambioActual();
    ponerLugar();
}
