#include "lista.h"

QVariant Lista::data(const QModelIndex &indice, int papel) const
{
    if (!indice.isValid() || indice.row() >= m_filas.size())
        return {};
    const Fila &f = m_filas[indice.row()];
    switch (papel) {
    case Titulo: return f.titulo;
    case Detalle: return f.detalle;
    case Tipo: return f.tipo;
    case NumeroNota: return f.nota;
    case Linea: return f.linea;
    case Sangria: return f.sangria;
    }
    return {};
}

QHash<int, QByteArray> Lista::roleNames() const
{
    return {{Titulo, "titulo"}, {Detalle, "detalle"}, {Tipo, "tipo"},
            {NumeroNota, "nota"}, {Linea, "linea"}, {Sangria, "sangria"}};
}

void Lista::poner(QList<Fila> filas)
{
    if (filas == m_filas)
        return; // nada nuevo: la lista no salta
    emit antes();
    beginResetModel();
    m_filas = std::move(filas);
    m_filas.squeeze();
    endResetModel();
    emit cambio();
}
