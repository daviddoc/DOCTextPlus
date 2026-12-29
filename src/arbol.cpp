#include "arbol.h"
#include "texto.h"

#include <QCollator>
#include <QLocale>

#include <algorithm>

QVariant Arbol::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_filas.size())
        return {};
    const Fila &f = m_filas[i.row()];
    switch (papel) {
    case Nombre: return f.carpeta ? f.ruta.mid(f.ruta.lastIndexOf(QLatin1Char('/')) + 1) : nombreDeNota(f.ruta);
    case Ruta: return f.ruta;
    case EsCarpeta: return f.carpeta;
    case Nivel: return f.nivel;
    case Abierta: return f.abierta;
    case Otro: return f.otro;
    }
    return {};
}

QHash<int, QByteArray> Arbol::roleNames() const
{
    return {{Nombre, "nombre"}, {Ruta, "ruta"}, {EsCarpeta, "esCarpeta"}, {Nivel, "nivel"}, {Abierta, "abierta"}, {Otro, "otro"}};
}

void Arbol::poner(const QStringList &notas, const QStringList &carpetas, const QStringList &textos, const QStringList &adjuntos)
{
    m_carpetasEn.clear();
    m_notasEn.clear();
    m_adjuntosEn.clear();
    for (const QString &c : carpetas)
        if (!c.isEmpty())
            m_carpetasEn[carpetaDe(c)] += c;
    for (const QStringList *l : {&notas, &textos})
        for (const QString &n : *l)
            m_notasEn[carpetaDe(n)] += n;
    for (const QString &n : adjuntos)
        m_adjuntosEn[carpetaDe(n)] += n;
    QCollator orden{QLocale(QLocale::Spanish)};
    orden.setNumericMode(true);
    orden.setCaseSensitivity(Qt::CaseInsensitive);
    for (auto *mapa : {&m_carpetasEn, &m_notasEn, &m_adjuntosEn})
        for (QStringList &l : *mapa)
            std::sort(l.begin(), l.end(), [&](const QString &a, const QString &b) {
                const int c = orden.compare(a, b);
                return c ? c < 0 : a < b;
            });
    rehacer();
}

void Arbol::anadir(const QString &carpeta, int nivel, QList<Fila> &filas) const
{
    for (const QString &c : m_carpetasEn.value(carpeta)) {
        const bool abierta = m_abiertas.contains(c);
        filas.append({c, true, nivel, abierta, false});
        if (abierta)
            anadir(c, nivel + 1, filas);
    }
    for (const QString &n : m_notasEn.value(carpeta))
        filas.append({n, false, nivel, false, !esMarkdown(n)});
    if (m_verAdjuntos)
        for (const QString &n : m_adjuntosEn.value(carpeta))
            filas.append({n, false, nivel, false, true});
}

void Arbol::ponerVerAdjuntos(bool si)
{
    if (si == m_verAdjuntos)
        return;
    m_verAdjuntos = si;
    rehacer();
    emit cambioVerAdjuntos();
}

void Arbol::rehacer()
{
    QList<Fila> filas;
    anadir({}, 0, filas);
    if (filas == m_filas)
        return;
    emit antes();
    beginResetModel();
    m_filas = std::move(filas);
    endResetModel();
    emit cambio();
}

void Arbol::alternar(const QString &carpeta)
{
    if (!m_abiertas.remove(carpeta))
        m_abiertas.insert(carpeta);
    rehacer();
    emit cambioAbiertas();
}

void Arbol::desplegar(const QString &carpeta)
{
    if (!carpeta.isEmpty() && !m_abiertas.contains(carpeta))
        alternar(carpeta);
}

void Arbol::plegarTodo()
{
    m_abiertas.clear();
    rehacer();
    emit cambioAbiertas();
}

int Arbol::mostrar(const QString &ruta)
{
    bool nuevas = false;
    for (QString c = carpetaDe(ruta); !c.isEmpty(); c = carpetaDe(c))
        if (!m_abiertas.contains(c)) {
            m_abiertas.insert(c);
            nuevas = true;
        }
    if (nuevas) {
        rehacer();
        emit cambioAbiertas();
    }
    return filaDe(ruta);
}

int Arbol::filaDe(const QString &ruta) const
{
    for (int i = 0; i < m_filas.size(); ++i)
        if (m_filas[i].ruta == ruta)
            return i;
    return -1;
}

QString Arbol::vecina(const QString &ruta) const
{
    const int i = filaDe(ruta);
    if (i < 0)
        return {};
    int j = i + 1;
    while (j < m_filas.size() && m_filas[j].nivel > m_filas[i].nivel)
        ++j;
    return rutaEn(j < m_filas.size() ? j : i - 1);
}

int Arbol::buscar(const QString &texto, int desde) const
{
    const QString q = sinTildes(texto);
    const int n = int(m_filas.size());
    if (q.isEmpty())
        return -1;
    for (int k = 0; k < n; ++k) {
        const int i = (qMax(0, desde) + k) % n;
        const QString s = sinTildes(data(index(i), Nombre).toString());
        for (qsizetype p = s.indexOf(q); p >= 0; p = s.indexOf(q, p + 1))
            if (p == 0 || !s[p - 1].isLetterOrNumber())
                return i;
    }
    return -1;
}

void Arbol::renombrada(const QString &desde, const QString &hasta)
{
    QSet<QString> nuevas;
    for (const QString &c : std::as_const(m_abiertas))
        nuevas.insert(c == desde || c.startsWith(desde + QLatin1Char('/')) ? hasta + c.mid(desde.size()) : c);
    m_abiertas = nuevas;
}
