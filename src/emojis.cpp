#include "emojis.h"
#include "texto.h"

#include <QFile>
#include <QSettings>

#include <algorithm>

namespace {
QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}
} // namespace

Emojis::Emojis(QObject *padre)
    : QAbstractListModel(padre)
    , m_recientes(ajustes().value(QStringLiteral("emojis")).toStringList())
{
    QFile f(QStringLiteral(":/recursos/textos/emojis.txt"));
    QString grupo;
    if (f.open(QIODevice::ReadOnly))
        for (const QString &l : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (l.startsWith(QLatin1String("## "))) {
                grupo = l.mid(3).trimmed();
            } else if (!l.startsWith(QLatin1String("# "))) {
                const QStringList p = l.split(QLatin1Char('\t'));
                m_todos.append({p[0], p.value(1), sinTildes(p.value(1) + QLatin1Char(' ') + p.value(2)), grupo});
            }
        }
    m_grupo = m_recientes.isEmpty() ? QStringLiteral("0") : QStringLiteral("recientes");
    mirar();
}

void Emojis::ponerGrupo(const QString &g)
{
    if (g == m_grupo && m_busca.isEmpty())
        return;
    m_grupo = g;
    m_busca.clear();
    mirar();
}

void Emojis::ponerBusca(const QString &s)
{
    if (s == m_busca)
        return;
    m_busca = s;
    mirar();
}

// Todas las palabras escritas; mejor si son el principio del nombre o de otra palabra. Si no hay nada, letras salteadas.
void Emojis::mirar()
{
    beginResetModel();
    m_vistos.clear();
    const QStringList palabras = sinTildes(m_busca).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (!palabras.isEmpty()) {
        QList<std::pair<double, int>> orden;
        for (int i = 0; i < m_todos.size(); ++i) {
            const Uno &u = m_todos[i];
            double puntos = 0;
            bool vale = true;
            for (const QString &p : palabras) {
                const auto en = u.claves.indexOf(p);
                if (en < 0) {
                    vale = false;
                    break;
                }
                puntos += en == 0 ? 3 : u.claves.contains(QLatin1Char(' ') + p) ? 2 : 1;
            }
            if (vale)
                orden.append({puntos - double(u.nombre.size()) / 100, i});
        }
        if (orden.isEmpty())
            for (int i = 0; i < m_todos.size(); ++i)
                if (const int n = parecido(palabras.join(QLatin1Char(' ')), sinTildes(m_todos[i].nombre)); n >= 0)
                    orden.append({n, i});
        std::stable_sort(orden.begin(), orden.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        for (const auto &[n, i] : orden.mid(0, 300))
            m_vistos += i;
    } else if (m_grupo == QLatin1String("recientes")) {
        for (const QString &s : std::as_const(m_recientes))
            for (int i = 0; i < m_todos.size(); ++i)
                if (m_todos[i].signo == s) {
                    m_vistos += i;
                    break;
                }
    } else {
        const bool simbolos = m_grupo == QLatin1String("simbolos");
        for (int i = 0; i < m_todos.size(); ++i)
            if (simbolos ? m_todos[i].grupo.startsWith(QLatin1String("s:")) : m_todos[i].grupo == m_grupo)
                m_vistos += i;
    }
    endResetModel();
    emit cambio();
}

void Emojis::usado(int i)
{
    const QString s = signo(i);
    if (s.isEmpty())
        return;
    m_recientes.removeAll(s);
    m_recientes.prepend(s);
    while (m_recientes.size() > 32)
        m_recientes.removeLast();
    ajustes().setValue(QStringLiteral("emojis"), m_recientes);
}

QVariant Emojis::data(const QModelIndex &i, int papel) const
{
    return !i.isValid() ? QVariant() : papel == Qt::UserRole + 1 ? QVariant(signo(i.row())) : papel == Qt::UserRole + 2 ? QVariant(nombre(i.row())) : QVariant();
}
