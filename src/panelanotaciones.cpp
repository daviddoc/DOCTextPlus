#include "panelanotaciones.h"

#include "boveda.h"
#include "notasdoc.h"
#include "sesion.h"

#include <QDateTime>
#include <QFileInfo>

static const QLatin1String COLA(".notas.md");

PanelAnotaciones::PanelAnotaciones(QObject *padre) : QObject(padre)
{
    m_guardar.setSingleShot(true);
    m_guardar.setInterval(0);
    connect(&m_guardar, &QTimer::timeout, this, &PanelAnotaciones::guardar);
    m_otra.setSingleShot(true);
    m_otra.setInterval(0); // varias señales seguidas, una sola vez
    connect(&m_otra, &QTimer::timeout, this, &PanelAnotaciones::mirar);
}

PanelAnotaciones::~PanelAnotaciones()
{
    if (m_propio)
        m_propio->guardar();
}

void PanelAnotaciones::ponerBoveda(Boveda *b)
{
    if (b == m_boveda)
        return;
    if (m_boveda) {
        m_boveda->disconnect(this);
        m_boveda->sesion()->disconnect(this);
    }
    m_boveda = b;
    if (b) {
        Sesion *s = b->sesion();
        // Se ha abierto o cerrado alguna: puede ser la suya.
        connect(s, &Sesion::cambioPestanas, this, &PanelAnotaciones::mirar);
        connect(s, &Sesion::cambioActual, this, &PanelAnotaciones::mirar);
        connect(s, &Sesion::soltada, this, &PanelAnotaciones::mirar);
        connect(b, &Boveda::cambioIndice, &m_otra, qOverload<>(&QTimer::start));
        connect(b, &Boveda::abierta, this, [this] { // otra bóveda: el propio era de la anterior
            poner(nullptr);
            m_lista.clear();
            emit cambioLista();
            mirar();
        });
    }
    emit cambioBoveda();
    mirar();
}

void PanelAnotaciones::ponerArchivo(const QString &a)
{
    if (a == m_archivo)
        return;
    m_archivo = a;
    emit cambioArchivo();
    mirar();
}

void PanelAnotaciones::poner(Editor *e)
{
    if (e == m_actual && (!m_propio || e == m_propio.get()))
        return;
    if (m_propio && e != m_propio.get())
        m_propio->guardar();
    m_actual = e;
    emit cambio(); // antes de soltar el suyo, que lo estaba usando la vista
    if (m_propio && e != m_propio.get()) {
        m_guardar.stop();
        m_propio.reset();
        m_texto.reset();
    }
}

void PanelAnotaciones::mirar()
{
    if (!m_boveda || m_archivo.isEmpty()) {
        poner(nullptr);
        return;
    }
    const QString notas = m_boveda->rutaDeNotas(m_archivo), raiz = m_boveda->ruta();
    const QString ruta = !raiz.isEmpty() && notas.startsWith(raiz + u'/') ? notas.mid(raiz.size() + 1) : notas;
    Sesion *s = m_boveda->sesion();
    if (Editor *e = s->documentos()->de(ruta)) {
        if (e->documento()) {
            poner(e);
        } else { // se está abriendo ahora mismo
            poner(nullptr);
            m_otra.start();
        }
        return;
    }
    if (!QFileInfo(notas).isFile()) {
        poner(nullptr);
        return;
    }
    if (m_propio && m_propio->ruta() == ruta && m_actual == m_propio.get()) {
        m_propio->comprobarDisco();
        return;
    }
    poner(nullptr);
    m_texto = std::make_unique<QTextDocument>();
    m_propio = std::make_unique<Editor>(s->entorno());
    m_propio->conectar(nullptr, m_texto.get());
    m_propio->abrir(ruta);
    connect(m_propio.get(), &Editor::cambioEstado, this, [this] {
        if (m_propio && m_propio->sinGuardar())
            m_guardar.start();
    });
    connect(m_propio.get(), &Editor::guardada, s, &Sesion::guardada);
    poner(m_propio.get());
}

void PanelAnotaciones::guardar()
{
    if (!m_propio || !m_propio->sinGuardar() || m_propio->guardar())
        return;
    // Lo ha cambiado otro programa a la vez, o no se puede escribir: queda en el historial y se enseña lo del disco.
    const QString porque = m_propio->conflicto() ? tr("El archivo de notas ha cambiado fuera: se enseña lo que hay ahora. Repite el cambio.") : m_propio->error();
    m_propio->descartar();
    poner(nullptr);
    mirar();
    emit fallo(porque);
}

void PanelAnotaciones::listar()
{
    if (!m_boveda)
        return;
    if (m_encargo) {
        m_repetirLista = true;
        return;
    }
    const QString raiz = m_boveda->ruta();
    QList<std::pair<QString, QString>> rutas; // las notas y lo anotado
    for (const QString &r : m_boveda->archivosDeNotas())
        rutas.append({r, m_boveda->originalDe(r)});
    m_encargo = encargar([raiz, rutas, yo = QPointer<PanelAnotaciones>(this)]() -> std::function<void()> {
        QList<std::pair<qint64, QVariantMap>> todos;
        for (const auto &[entera, original] : rutas) {
            const Contenido c = leerCualquiera(entera);
            notasdoc::Documento d;
            if (!c.legible || notasdoc::leer(c.texto, d) != notasdoc::Bien || d.notas.isEmpty())
                continue;
            int repetir = 0;
            for (const notasdoc::Nota &n : std::as_const(d.notas))
                repetir += n.repaso == QLatin1String("repetir");
            const bool dentro = !raiz.isEmpty() && entera.startsWith(raiz + u'/');
            const QString suyo = dentro ? entera.mid(raiz.size() + 1).chopped(COLA.size()) : QFileInfo(entera).fileName().chopped(COLA.size());
            const qsizetype b = suyo.lastIndexOf(u'/');
            if (original.isEmpty())
                continue;
            todos.append({QFileInfo(entera).lastModified().toMSecsSinceEpoch(),
                          {{QStringLiteral("archivo"), original}, {QStringLiteral("nombre"), suyo.mid(b + 1)}, {QStringLiteral("carpeta"), !dentro ? QStringLiteral("De otra aplicación") : b < 0 ? QString() : suyo.left(b)},
                           {QStringLiteral("tipo"), d.cab.tipo}, {QStringLiteral("cuantas"), int(d.notas.size())}, {QStringLiteral("repetir"), repetir}}});
        }
        std::stable_sort(todos.begin(), todos.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        QVariantList lista;
        for (const auto &t : std::as_const(todos))
            lista += t.second;
        return [yo, lista, raiz] {
            if (!yo)
                return;
            yo->m_encargo.reset();
            if (yo->m_boveda && yo->m_boveda->ruta() == raiz)
                yo->m_lista = lista;
            emit yo->cambioLista();
            if (std::exchange(yo->m_repetirLista, false))
                yo->listar();
        };
    });
    emit cambioLista();
}
