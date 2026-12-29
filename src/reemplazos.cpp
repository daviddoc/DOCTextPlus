#include "reemplazos.h"
#include "texto.h"

namespace {

QString enUnaLinea(QString s, int tope)
{
    if (s.size() > tope)
        s = s.left(s[tope - 1].isHighSurrogate() ? tope - 1 : tope) + QStringLiteral("…");
    s.replace(QLatin1Char('\n'), QStringLiteral("↵"));
    return s.toHtmlEscaped();
}

} // namespace

QList<Reemplazos::Caso> Reemplazos::casosDe(const QString &texto, const QList<Cambio> &cambios)
{
    constexpr qsizetype Antes = 28, Despues = 60;
    QList<Caso> r;
    r.reserve(cambios.size());
    int linea = 0;
    qsizetype inicio = 0;
    for (const Cambio &c : cambios) {
        for (qsizetype salto; (salto = texto.indexOf(QLatin1Char('\n'), inicio)) >= 0 && salto < c.desde; inicio = salto + 1)
            ++linea;
        qsizetype fin = texto.indexOf(QLatin1Char('\n'), c.hasta);
        if (fin < 0)
            fin = texto.size();
        qsizetype a = qMax(inicio, c.desde - Antes), b = qMin(fin, c.hasta + Despues);
        if (a > inicio && texto[a].isLowSurrogate())
            ++a;
        if (b < fin && texto[b].isLowSurrogate())
            ++b;
        QString v = (a > inicio ? QStringLiteral("…") : QString()) + texto.mid(a, c.desde - a).toHtmlEscaped();
        if (c.hasta > c.desde)
            v += QStringLiteral("<font color=\"\uE001\"><s>") + enUnaLinea(texto.mid(c.desde, c.hasta - c.desde), 120) + QStringLiteral("</s></font>");
        if (!c.nuevo.isEmpty())
            v += QStringLiteral("<font color=\"\uE002\"><b>") + enUnaLinea(c.nuevo, 120) + QStringLiteral("</b></font>");
        v += texto.mid(c.hasta, b - c.hasta).toHtmlEscaped() + (b < fin ? QStringLiteral("…") : QString());
        r.append({c, linea, v.trimmed(), true});
    }
    return r;
}

void Reemplazos::poner(QList<Grupo> grupos, const QString &error, bool demasiados)
{
    beginResetModel();
    m_grupos = std::move(grupos);
    m_error = error;
    m_demasiados = demasiados;
    m_buscando = false;
    m_filas.clear();
    m_total = 0;
    for (int g = 0; g < m_grupos.size(); ++g) {
        m_filas.append({g, -1});
        m_total += int(m_grupos[g].casos.size());
        for (int c = 0; c < m_grupos[g].casos.size(); ++c)
            m_filas.append({g, c});
    }
    m_filas.squeeze();
    endResetModel();
    contar();
}

void Reemplazos::ponerBuscando(bool si)
{
    if (m_buscando == si)
        return;
    m_buscando = si;
    emit cambio();
}

int Reemplazos::marcaDe(const Grupo &g) const
{
    qsizetype n = 0;
    for (const Caso &c : g.casos)
        n += c.si;
    return n == 0 ? 0 : n == g.casos.size() ? 1 : 2;
}

void Reemplazos::contar()
{
    m_marcados = m_notas = 0;
    for (const Grupo &g : std::as_const(m_grupos)) {
        int n = 0;
        for (const Caso &c : g.casos)
            n += c.si;
        m_marcados += n;
        m_notas += n > 0;
    }
    emit cambio();
}

QVariant Reemplazos::data(const QModelIndex &indice, int papel) const
{
    if (!indice.isValid() || indice.row() >= m_filas.size())
        return {};
    const auto [g, c] = m_filas[indice.row()];
    const Grupo &grupo = m_grupos[g];
    const bool nota = c < 0;
    switch (papel) {
    case Titulo: return nota ? nombreDeNota(grupo.ruta) : grupo.casos[c].vista;
    case Detalle: return !nota ? QString() : !grupo.aviso.isEmpty() ? grupo.aviso : QString::number(grupo.casos.size());
    case Tipo: return !nota ? QStringLiteral("caso") : grupo.aviso.isEmpty() ? QStringLiteral("nota") : QStringLiteral("aviso");
    case Marca: return nota ? marcaDe(grupo) : int(grupo.casos[c].si);
    case Ruta: return grupo.ruta;
    case Linea: return nota ? (grupo.casos.isEmpty() ? -1 : grupo.casos.first().linea) : grupo.casos[c].linea;
    }
    return {};
}

QHash<int, QByteArray> Reemplazos::roleNames() const
{
    return {{Titulo, "titulo"}, {Detalle, "detalle"}, {Tipo, "tipo"}, {Marca, "marca"}, {Ruta, "ruta"}, {Linea, "linea"}};
}

void Reemplazos::marcar(int fila)
{
    if (!elegible(fila))
        return;
    const auto [g, c] = m_filas[fila];
    Grupo &grupo = m_grupos[g];
    const int cabeza = fila - c - 1;
    if (c < 0) {
        const bool si = marcaDe(grupo) != 1;
        for (Caso &x : grupo.casos)
            x.si = si;
    } else {
        grupo.casos[c].si = !grupo.casos[c].si;
    }
    emit dataChanged(index(cabeza), index(cabeza + int(grupo.casos.size())), {Marca});
    contar();
}
