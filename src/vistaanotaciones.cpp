#include "vistaanotaciones.h"

#include "boveda.h"
#include "datos.h"
#include "texto.h"

#include <QFile>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QTextBlock>

namespace {

// Difuso, pero dentro de una palabra: en una cita larga, las letras sueltas de cualquier cosa aparecen en orden.
bool coincide(const QStringList &consulta, const QString &texto, const QStringList &palabras)
{
    for (const QString &q : consulta) {
        if (texto.contains(q))
            continue;
        bool alguna = false;
        for (const QString &p : palabras) {
            if (q.size() < 3 || p.isEmpty() || p[0] != q[0] || p.size() > q.size() * 2)
                continue;
            if (parecido(q, p) >= 0) {
                alguna = true;
                break;
            }
        }
        if (!alguna)
            return false;
    }
    return true;
}

} // namespace

VistaAnotaciones::VistaAnotaciones(QObject *padre) : QObject(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(250);
    connect(&m_espera, &QTimer::timeout, this, &VistaAnotaciones::mirar);
}

void VistaAnotaciones::ponerDocumento(Editor *d)
{
    if (d == m_documento)
        return;
    m_documento = d;
    m_sucio = true;
    m_plegadas.clear();
    emit cambioEditor();
    mirar();
}

void VistaAnotaciones::ponerEditor(QObject *e)
{
    if (e == m_editor)
        return;
    if (m_texto)
        m_texto->disconnect(this);
    m_editor = e;
    auto *d = e ? e->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_texto = d ? d->textDocument() : nullptr;
    if (m_texto)
        connect(m_texto, &QTextDocument::contentsChanged, this, [this] {
            m_sucio = true;
            if (!m_es || !m_activa || m_texto->isEmpty())
                QMetaObject::invokeMethod(this, &VistaAnotaciones::mirar, Qt::QueuedConnection);
            else
                m_espera.start();
        });
    m_sucio = true;
    emit cambioEditor();
    mirar();
}

void VistaAnotaciones::ponerActiva(bool si)
{
    if (si == m_activa)
        return;
    m_activa = si;
    emit cambioActiva();
    mirar();
}

void VistaAnotaciones::mirar()
{
    if (!m_sucio)
        return;
    m_espera.stop();
    // Sin cabecera no puede serlo: no hace falta leer la nota entera.
    const bool puede = m_texto && m_documento && m_texto->firstBlock().text().remove(QChar(0xFEFF)).trimmed() == QLatin1String("---");
    if (puede && m_es && !m_activa)
        return; // cuando se vea
    const QString t = puede ? m_documento->texto() : QString();
    notasdoc::Documento d;
    const bool es = puede && notasdoc::leer(t, d) == notasdoc::Bien;
    m_sucio = false;
    m_doc = es ? d : notasdoc::Documento();
    m_lineas = es ? t.split(u'\n') : QStringList();
    m_nombres.clear();
    if (es && m_boveda && !m_boveda->datos()->carpeta().isEmpty()) {
        QFile f(m_boveda->datos()->carpeta() + QStringLiteral("/categorias.md"));
        if (f.open(QIODevice::ReadOnly)) {
            static const QRegularExpression re(QStringLiteral("^\\s*\\|\\s*([0-8])\\s*\\|\\s*([^|]*?)\\s*\\|"));
            for (const QString &l : QString::fromUtf8(f.readAll()).split(u'\n'))
                if (const auto m = re.match(l); m.hasMatch() && !m.captured(2).isEmpty())
                    m_nombres.insert(m.captured(1).toInt(), m.captured(2));
        }
    }
    if (es != m_es) {
        m_es = es;
        emit cambioEs();
    }
    rellenar();
}

QString VistaAnotaciones::titulo() const { return m_doc.titulo.isEmpty() ? m_doc.cab.titulo : m_doc.titulo; }

QString VistaAnotaciones::nombreDe(int cat) const
{
    static const char *const porDefecto[] = {"Sin categoría", "Idea clave", "Definición", "Duda", "Ejemplo", "Acción", "Cita", "Libre 7", "Libre 8"};
    if (m_nombres.contains(cat))
        return m_nombres.value(cat);
    const QString n = m_doc.cab.categorias.value(QString::number(cat));
    return n.isEmpty() ? QString::fromUtf8(porDefecto[qBound(0, cat, 8)]) : n;
}

QVariantList VistaAnotaciones::categorias() const
{
    int n[9] = {};
    for (const notasdoc::Nota &a : m_doc.notas)
        ++n[qBound(0, a.cat, 8)];
    QVariantList salida;
    for (int i = 0; i < 9; ++i)
        if (n[i])
            salida += QVariantMap{{QStringLiteral("n"), i}, {QStringLiteral("nombre"), nombreDe(i)}, {QStringLiteral("cuantas"), n[i]}};
    return salida;
}

int VistaAnotaciones::repetir() const
{
    return int(std::count_if(m_doc.notas.cbegin(), m_doc.notas.cend(), [](const notasdoc::Nota &a) { return a.repaso == QLatin1String("repetir"); }));
}

void VistaAnotaciones::filtrar(const QString &texto, const QVariantList &cats, bool soloRepetir)
{
    m_consulta = sinTildes(texto).simplified();
    m_cats.clear();
    for (const QVariant &c : cats)
        m_cats.insert(c.toInt());
    m_soloRepetir = soloRepetir;
    rellenar();
}

void VistaAnotaciones::plegar(int seccion)
{
    if (seccion < 0 || seccion >= m_doc.secciones.size())
        return;
    const QString clave = m_doc.secciones[seccion].ancla + u'|' + m_doc.secciones[seccion].titulo;
    if (!m_plegadas.remove(clave))
        m_plegadas.insert(clave);
    rellenar();
}

void VistaAnotaciones::plegarTodo()
{
    const bool habia = !m_plegadas.isEmpty();
    m_plegadas.clear();
    if (!habia)
        for (const notasdoc::Seccion &x : std::as_const(m_doc.secciones))
            if (x.nivel == 1 || m_doc.secciones.first().nivel > 1)
                m_plegadas.insert(x.ancla + u'|' + x.titulo);
    rellenar();
}

void VistaAnotaciones::rellenar()
{
    // En qué línea del texto está cada cosa: por su id, y las secciones del índice, por su destino.
    QHash<QString, int> porId;
    QList<int> cabeceras;
    static const QRegularExpression reId(QStringLiteral("<!--.*?\\bid:([^\\s>]+)")), reCab(QStringLiteral("^#{2,4} \\["));
    for (int i = 0; i < m_lineas.size(); ++i) {
        if (const auto m = reId.match(m_lineas[i]); m.hasMatch() && !porId.contains(m.captured(1)))
            porId.insert(m.captured(1), i);
        if (reCab.match(m_lineas[i]).hasMatch())
            cabeceras += i;
    }

    const bool filtra = filtrando();
    const QStringList consulta = m_consulta.split(u' ', Qt::SkipEmptyParts);
    static const QRegularExpression noPalabra(QStringLiteral("[^\\p{L}\\p{N}#@]+"));
    QHash<QString, int> nivel;
    QList<bool> pasa;
    for (const notasdoc::Nota &n : std::as_const(m_doc.notas)) {
        nivel.insert(n.id, n.padre.isEmpty() ? 0 : nivel.value(n.padre) + 1);
        bool si = (m_cats.isEmpty() || m_cats.contains(n.cat)) && (!m_soloRepetir || n.repaso == QLatin1String("repetir"));
        if (si && !consulta.isEmpty()) {
            const QString t = sinTildes(n.titulo + u' ' + n.cita + u' ' + n.nota + u' ' + (n.sec >= 0 ? m_doc.secciones[n.sec].titulo : QString()));
            si = coincide(consulta, t, t.split(noPalabra, Qt::SkipEmptyParts));
        }
        pasa += si;
    }

    m_filas.clear();
    const auto libre = [&](const QString &t) {
        if (!filtra && !t.isEmpty())
            m_filas += QVariantMap{{QStringLiteral("clase"), QStringLiteral("libre")}, {QStringLiteral("nota"), t}, {QStringLiteral("linea"), -1}, {QStringLiteral("nivel"), 0}};
    };
    const auto notas = [&](int sec) {
        for (int i = 0; i < m_doc.notas.size(); ++i) {
            const notasdoc::Nota &n = m_doc.notas[i];
            if (qMax(n.sec, -1) != sec)
                continue;
            if (pasa[i])
                m_filas += QVariantMap{{QStringLiteral("clase"), QStringLiteral("nota")}, {QStringLiteral("titulo"), n.titulo}, {QStringLiteral("cita"), n.cita}, {QStringLiteral("nota"), n.nota},
                                       {QStringLiteral("cat"), n.cat}, {QStringLiteral("categoria"), nombreDe(n.cat)}, {QStringLiteral("etiqueta"), n.etiqueta}, {QStringLiteral("ancla"), n.ancla},
                                       {QStringLiteral("repaso"), n.repaso}, {QStringLiteral("nivel"), nivel.value(n.id)}, {QStringLiteral("linea"), porId.value(n.id, -1)}};
            libre(n.libre);
        }
    };
    libre(m_doc.libre);
    notas(-1);

    // Las secciones van en orden de lectura; «contiene» hasta la siguiente de su nivel o de uno superior.
    const int S = int(m_doc.secciones.size());
    QList<int> cuantas(S, 0);
    for (int i = 0; i < m_doc.notas.size(); ++i)
        if (const int k = m_doc.notas[i].sec; k >= 0 && pasa[i]) {
            ++cuantas[k];
            int tope = m_doc.secciones[k].nivel;
            for (int j = k - 1; j >= 0 && tope > 1; --j)
                if (m_doc.secciones[j].nivel < tope) {
                    ++cuantas[j];
                    tope = m_doc.secciones[j].nivel;
                }
        }
    int oculto = 0, cab = 0; // «oculto»: el nivel de la sección plegada que se está saltando
    for (int k = 0; k < S; ++k) {
        const notasdoc::Seccion &x = m_doc.secciones[k];
        const int linea = cab < cabeceras.size() ? cabeceras[cab++] : -1;
        if (oculto && x.nivel > oculto)
            continue;
        oculto = 0;
        if (filtra && !cuantas[k])
            continue;
        const bool plegada = !filtra && m_plegadas.contains(x.ancla + u'|' + x.titulo); // lo que se busca se ve siempre
        m_filas += QVariantMap{{QStringLiteral("clase"), QStringLiteral("seccion")}, {QStringLiteral("titulo"), x.titulo}, {QStringLiteral("nivel"), x.nivel - 1}, {QStringLiteral("seccion"), k},
                               {QStringLiteral("plegada"), plegada}, {QStringLiteral("cuantas"), cuantas[k]}, {QStringLiteral("ancla"), x.ancla}, {QStringLiteral("linea"), linea}};
        if (plegada) {
            oculto = x.nivel;
            continue;
        }
        libre(x.libre);
        notas(k);
    }
    emit cambio();
}

int VistaAnotaciones::filaEn(int linea) const
{
    int mejor = -1, suya = -1;
    for (int i = 0; i < m_filas.size(); ++i) {
        const int l = m_filas[i].toMap().value(QStringLiteral("linea")).toInt();
        if (l >= 0 && l <= linea && l > suya) {
            mejor = i;
            suya = l;
        }
    }
    return mejor;
}
