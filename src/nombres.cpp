#include "nombres.h"
#include "texto.h"

namespace {

QString sinExtension(const QString &ruta)
{
    const auto barra = ruta.lastIndexOf(QLatin1Char('/'));
    return sinTildes(ruta.left(barra + 1) + nombreDeNota(ruta));
}

} // namespace

Nombres::Nombres(const QStringList &rutas)
{
    for (int i = 0; i < rutas.size(); ++i) {
        const QString &ruta = rutas[i];
        m_porRuta.insert(sinExtension(ruta), i);
        const QString nombre = sinTildes(nombreDeNota(ruta));
        ++m_cuantas[nombre];
        const auto ya = m_porNombre.constFind(nombre);
        // Si hay varias con el mismo nombre, gana la menos anidada (como Obsidian).
        if (ya == m_porNombre.cend() || ruta.count(QLatin1Char('/')) < rutas[*ya].count(QLatin1Char('/')))
            m_porNombre.insert(nombre, i);
    }
}

bool Nombres::unico(const QString &nombre) const
{
    return m_cuantas.value(sinTildes(nombre)) == 1;
}

int Nombres::una(const QString &destino, const QString &carpeta) const
{
    const QString limpio = destino.trimmed();
    const QString clave = sinExtension(limpio);
    if (clave.isEmpty())
        return -1;
    if (const auto it = m_porRuta.constFind(clave); it != m_porRuta.cend())
        return *it;
    if (!carpeta.isEmpty()) {
        const auto it = m_porRuta.constFind(sinExtension(carpeta + QLatin1Char('/') + limpio));
        if (it != m_porRuta.cend())
            return *it;
    }
    return m_porNombre.value(clave.mid(clave.lastIndexOf(QLatin1Char('/')) + 1), -1);
}

Nombres::Destino Nombres::buscar(const QString &destino, const QString &carpeta) const
{
    const QString d = destino.trimmed();
    // El nombre de una nota puede llevar «#» («#-ABIERTO·cur.md»): gana el más largo que exista.
    if (const int n = una(d, carpeta); n >= 0)
        return {n, int(d.size())};
    for (auto i = d.lastIndexOf(QLatin1Char('#')); i > 0; i = d.lastIndexOf(QLatin1Char('#'), i - 1)) {
        const QString parte = d.left(i);
        if (const int n = una(parte, carpeta); n >= 0)
            return {n, int(parte.trimmed().size())};
    }
    return {};
}
