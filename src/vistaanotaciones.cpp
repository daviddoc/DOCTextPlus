#include "vistaanotaciones.h"

#include "anotar.h"
#include "boveda.h"
#include "datos.h"
#include "texto.h"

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
    if (m_suelta)
        seguir(d ? d->documento() : nullptr);
    emit cambioEditor();
    mirar();
}

void VistaAnotaciones::seguir(QTextDocument *texto)
{
    if (m_texto)
        m_texto->disconnect(this);
    m_texto = texto;
    if (m_texto)
        connect(m_texto, &QTextDocument::contentsChanged, this, [this] {
            m_sucio = true;
            if (!m_es || !m_activa || m_texto->isEmpty())
                QMetaObject::invokeMethod(this, &VistaAnotaciones::mirar, Qt::QueuedConnection);
            else
                m_espera.start();
        });
}

void VistaAnotaciones::ponerEditor(QObject *e)
{
    if (e == m_editor)
        return;
    m_editor = e;
    auto *d = e ? e->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    seguir(d ? d->textDocument() : nullptr);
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
    if (es && m_boveda) {
        const QStringList n = m_boveda->nombresDeCategorias(), normales = anotar::nombres({});
        for (int k = 0; k < 9; ++k)
            if (n[k] != normales[k])
                m_nombres.insert(k, n[k]);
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
    if (m_nombres.contains(cat))
        return m_nombres.value(cat);
    const QString n = m_doc.cab.categorias.value(QString::number(cat));
    return n.isEmpty() ? anotar::nombres({}).value(qBound(0, cat, 8)) : n;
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
                                       {QStringLiteral("repaso"), n.repaso}, {QStringLiteral("nivel"), nivel.value(n.id)}, {QStringLiteral("linea"), n.linea}, {QStringLiteral("id"), n.id}};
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
    int oculto = 0; // «oculto»: el nivel de la sección plegada que se está saltando
    for (int k = 0; k < S; ++k) {
        const notasdoc::Seccion &x = m_doc.secciones[k];
        if (oculto && x.nivel > oculto)
            continue;
        oculto = 0;
        if (filtra && !cuantas[k])
            continue;
        const bool plegada = !filtra && m_plegadas.contains(x.ancla + u'|' + x.titulo); // lo que se busca se ve siempre
        m_filas += QVariantMap{{QStringLiteral("clase"), QStringLiteral("seccion")}, {QStringLiteral("titulo"), x.titulo}, {QStringLiteral("nivel"), x.nivel - 1}, {QStringLiteral("seccion"), k},
                               {QStringLiteral("plegada"), plegada}, {QStringLiteral("cuantas"), cuantas[k]}, {QStringLiteral("ancla"), x.ancla}, {QStringLiteral("linea"), x.linea}};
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

// ---------- Cambiar ----------

namespace {

int sangradoDe(const QString &l)
{
    int n = 0;
    while (n < l.size() && l[n] == u' ')
        ++n;
    return n;
}

bool vacia(const QString &l) { return l.trimmed().isEmpty(); }

// Sin dos renglones en blanco seguidos donde se ha quitado algo.
void juntar(QStringList &l, int en)
{
    while (en > 0 && en < l.size() && vacia(l[en - 1]) && vacia(l[en]))
        l.removeAt(en);
}

QString horaDespues(const QString &m) { return notasdoc::despues(QDateTime::currentDateTimeUtc(), {m}); }

} // namespace

int VistaAnotaciones::de(const QString &id) const
{
    for (int i = 0; i < m_doc.notas.size(); ++i)
        if (m_doc.notas[i].id == id)
            return i;
    return -1;
}

int VistaAnotaciones::nivelDe(int i) const
{
    int n = 0;
    while (i >= 0 && !m_doc.notas[i].padre.isEmpty() && n < 8) {
        i = de(m_doc.notas[i].padre);
        ++n;
    }
    return n;
}

int VistaAnotaciones::finDe(int i) const
{
    const int desde = m_doc.notas[i].linea, sangrado = sangradoDe(m_lineas[desde]);
    int fin = desde + 1;
    for (int k = desde + 1; k < m_lineas.size(); ++k) {
        if (vacia(m_lineas[k]))
            continue;
        if (sangradoDe(m_lineas[k]) < sangrado + 4)
            break;
        fin = k + 1;
    }
    return fin;
}

QString VistaAnotaciones::impedimento()
{
    if (!m_documento || !m_es)
        return tr("Las anotaciones no están abiertas.");
    if (m_documento->soloLectura())
        return tr("Está abierto en solo lectura.");
    if (m_documento->conflicto())
        return tr("El archivo tiene cambios de fuera: resuélvelos antes.");
    if (m_documento->texto() != m_lineas.join(u'\n')) {
        m_sucio = true;
        mirar();
    }
    return m_es ? QString() : tr("El archivo ha cambiado y ya no son anotaciones.");
}

// «cuantas»: las anotaciones que tiene que haber después. Si lo escrito se leyera como otra cosa, no se cambia.
QString VistaAnotaciones::aplicar(const QStringList &lineas, int cuantas)
{
    const QString nuevo = lineas.join(u'\n');
    notasdoc::Documento d;
    if (notasdoc::leer(nuevo, d) != notasdoc::Bien || d.notas.size() != cuantas)
        return tr("Así se leería como otra anotación: no se ha cambiado nada.");
    m_documento->cambiarTexto(nuevo);
    m_sucio = true;
    mirar();
    return {};
}

QString VistaAnotaciones::retocada(int i, int cat, const QString &repaso) const
{
    const notasdoc::Nota &n = m_doc.notas[i];
    return notasdoc::retocar(m_lineas[n.linea], n.id, cat, repaso, horaDespues(n.m));
}

QVariantMap VistaAnotaciones::anotacion(const QString &id) const
{
    const int i = de(id);
    if (i < 0)
        return {};
    const notasdoc::Nota &n = m_doc.notas[i];
    int cima = i; // la sección la dice la de arriba
    for (int g = 0; g < 8 && !m_doc.notas[cima].padre.isEmpty() && de(m_doc.notas[cima].padre) >= 0; ++g)
        cima = de(m_doc.notas[cima].padre);
    const notasdoc::Nota &suya = m_doc.notas[cima];
    QVariantList hijas;
    for (const notasdoc::Nota &h : m_doc.notas)
        if (h.padre == id)
            hijas += QVariantMap{{QStringLiteral("titulo"), h.titulo}, {QStringLiteral("cita"), h.cita}, {QStringLiteral("nota"), h.nota}};
    return {{QStringLiteral("titulo"), n.titulo}, {QStringLiteral("cita"), n.cita}, {QStringLiteral("nota"), n.nota}, {QStringLiteral("cat"), n.cat}, {QStringLiteral("categoria"), nombreDe(n.cat)},
            {QStringLiteral("etiqueta"), n.etiqueta}, {QStringLiteral("repaso"), n.repaso}, {QStringLiteral("nivel"), nivelDe(i)}, {QStringLiteral("ancla"), n.ancla},
            {QStringLiteral("seccion"), suya.sec >= 0 ? m_doc.secciones[suya.sec].titulo : QString()}, {QStringLiteral("hijas"), hijas}};
}

QVariantList VistaAnotaciones::todasLasCategorias() const
{
    QVariantList salida;
    for (int i = 0; i < 9; ++i)
        salida += QVariantMap{{QStringLiteral("n"), i}, {QStringLiteral("nombre"), nombreDe(i)}};
    return salida;
}

QString VistaAnotaciones::ponerCategoria(const QString &id, int cat)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0 || cat < 0 || cat > 8 || m_doc.notas[i].cat == cat)
        return {};
    QStringList l = m_lineas;
    l[m_doc.notas[i].linea] = retocada(i, cat, m_doc.notas[i].repaso);
    return aplicar(l, total());
}

QString VistaAnotaciones::alternarRepetir(const QString &id)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0)
        return {};
    QStringList l = m_lineas;
    l[m_doc.notas[i].linea] = retocada(i, m_doc.notas[i].cat, m_doc.notas[i].repaso == QLatin1String("repetir") ? QString() : QStringLiteral("repetir"));
    return aplicar(l, total());
}

QString VistaAnotaciones::ponerRepaso(const QString &id, const QString &repaso)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0)
        return tr("Esa anotación ya no está.");
    if (m_doc.notas[i].repaso == repaso)
        return {};
    QStringList l = m_lineas;
    l[m_doc.notas[i].linea] = retocada(i, m_doc.notas[i].cat, repaso);
    return aplicar(l, total());
}

QStringList VistaAnotaciones::paraRepasar(bool todas) const
{
    QStringList r;
    for (const notasdoc::Nota &n : m_doc.notas)
        if (todas ? n.repaso != QLatin1String("aprendida") : n.repaso == QLatin1String("repetir"))
            r += n.id;
    return r;
}

QString VistaAnotaciones::ponerNota(const QString &id, const QString &titulo, const QString &texto)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0)
        return tr("Esa anotación ya no está.");
    QStringList nueva = QString(texto).replace(QChar(0x2028), u'\n').replace(QChar(0x2029), u'\n').replace(QLatin1Char('\t'), QLatin1String("    ")).split(u'\n');
    while (!nueva.isEmpty() && vacia(nueva.first()))
        nueva.removeFirst();
    while (!nueva.isEmpty() && vacia(nueva.last()))
        nueva.removeLast();
    for (QString &x : nueva)
        while (!x.isEmpty() && x.back().isSpace())
            x.chop(1);
    const QString t = titulo.simplified();
    if (nueva.join(u'\n') == m_doc.notas[i].nota && t == m_doc.notas[i].titulo)
        return {};
    const int cabeza = m_doc.notas[i].linea, fin = finDe(i);
    const QString margen(sangradoDe(m_lineas[cabeza]) + 4, u' ');
    // Lo suyo es lo que no es de las que cuelgan; lo nuevo va antes que ellas.
    QStringList colgadas;
    for (int k = cabeza + 1; k < fin;) {
        int hija = -1;
        for (int j = 0; j < m_doc.notas.size() && hija < 0; ++j)
            if (m_doc.notas[j].linea == k && m_doc.notas[j].padre == id)
                hija = j;
        if (hija < 0) {
            ++k;
            continue;
        }
        const int hasta = finDe(hija);
        colgadas += m_lineas.mid(k, hasta - k);
        k = hasta;
    }
    QStringList l = m_lineas.mid(0, cabeza);
    l += notasdoc::retitular(retocada(i, m_doc.notas[i].cat, m_doc.notas[i].repaso), t);
    for (const QString &x : std::as_const(nueva))
        l += x.isEmpty() ? QString() : margen + x;
    if (!colgadas.isEmpty() && !nueva.isEmpty())
        l += QString();
    l += colgadas;
    l += m_lineas.mid(fin);
    return aplicar(l, total());
}

QString VistaAnotaciones::borrar(const QString &id)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0)
        return {};
    const int cabeza = m_doc.notas[i].linea, fin = finDe(i);
    QStringList quedan; // las que colgaban suben un nivel
    for (int k = cabeza + 1; k < fin;) {
        int hija = -1;
        for (int j = 0; j < m_doc.notas.size() && hija < 0; ++j)
            if (m_doc.notas[j].linea == k && m_doc.notas[j].padre == id)
                hija = j;
        if (hija < 0) {
            ++k;
            continue;
        }
        const int hasta = finDe(hija);
        for (; k < hasta; ++k)
            quedan += m_lineas[k].mid(qMin(4, sangradoDe(m_lineas[k])));
    }
    QStringList l = m_lineas.mid(0, cabeza) + quedan + m_lineas.mid(fin);
    juntar(l, cabeza + int(quedan.size()));
    juntar(l, cabeza);
    // Se apunta en la cabecera, para que ningún otro programa la vuelva a traer.
    notasdoc::Documento d = m_doc;
    d.cab.borradas.insert(id, horaDespues(m_doc.notas[i].m));
    int cierre = 1;
    while (cierre < l.size() && l[cierre] != QLatin1String("---"))
        ++cierre;
    if (cierre >= l.size())
        return tr("No se encuentra la cabecera del archivo.");
    // De la cabecera solo cambia ese renglón.
    QString apunte;
    for (const QString &x : notasdoc::soloCabecera(d).split(u'\n'))
        if (x.startsWith(QLatin1String("borradas:")))
            apunte = x;
    int donde = -1, antes = cierre;
    for (int k = 1; k < cierre; ++k) {
        if (l[k].startsWith(QLatin1String("borradas:")))
            donde = k;
        else if (antes == cierre && (l[k].startsWith(QLatin1String("app:")) || l[k].startsWith(QLatin1String("actualizado:"))))
            antes = k;
    }
    if (donde >= 0)
        l[donde] = apunte;
    else
        l.insert(antes, apunte);
    return aplicar(l, total() - 1);
}

QString VistaAnotaciones::colgar(const QString &id)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0)
        return {};
    const notasdoc::Nota &n = m_doc.notas[i];
    int previa = -1;
    for (int j = 0; j < i; ++j)
        if (m_doc.notas[j].padre == n.padre && m_doc.notas[j].sec == n.sec)
            previa = j;
    if (previa < 0)
        return tr("No tiene ninguna encima de la que colgar.");
    for (int k = finDe(previa); k < n.linea; ++k)
        if (!vacia(m_lineas[k]))
            return tr("Hay texto suelto en medio: no se puede colgar.");
    const int fin = finDe(i);
    for (int j = i; j < m_doc.notas.size() && m_doc.notas[j].linea < fin; ++j)
        if (nivelDe(j) + 1 > 2)
            return tr("Solo hay tres niveles.");
    QStringList l = m_lineas;
    l[n.linea] = retocada(i, n.cat, n.repaso);
    for (int k = n.linea; k < fin; ++k)
        if (!vacia(l[k]))
            l[k].prepend(QStringLiteral("    "));
    return aplicar(l, total());
}

QString VistaAnotaciones::soltar(const QString &id)
{
    if (const QString no = impedimento(); !no.isEmpty())
        return no;
    const int i = de(id);
    if (i < 0 || m_doc.notas[i].padre.isEmpty())
        return {};
    const int padre = de(m_doc.notas[i].padre), cabeza = m_doc.notas[i].linea, fin = finDe(i), finPadre = finDe(padre);
    QStringList suya = m_lineas.mid(cabeza, fin - cabeza);
    suya[0] = retocada(i, m_doc.notas[i].cat, m_doc.notas[i].repaso);
    for (QString &x : suya)
        x.remove(0, qMin(4, sangradoDe(x)));
    // Sale detrás de todo lo de la que la tenía.
    QStringList l = m_lineas.mid(0, cabeza) + m_lineas.mid(fin, finPadre - fin);
    while (!l.isEmpty() && vacia(l.last()))
        l.removeLast();
    if (sangradoDe(suya.first()) == 0)
        l += QString();
    l += suya;
    l += m_lineas.mid(finPadre);
    return aplicar(l, total());
}

void VistaAnotaciones::deshacer()
{
    if (!m_documento)
        return;
    m_documento->deshacer(false);
    m_sucio = true;
    mirar();
}

int VistaAnotaciones::filaDe(const QString &id) const
{
    for (int i = 0; i < m_filas.size(); ++i)
        if (m_filas[i].toMap().value(QStringLiteral("id")).toString() == id)
            return i;
    return -1;
}
