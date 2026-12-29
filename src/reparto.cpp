#include "reparto.h"

#include <QJsonArray>

namespace {
constexpr double Minimo = 0.12; // de su fila o columna
}

Reparto::Reparto(int panel)
    : m_raiz(std::make_shared<Nodo>())
{
    m_raiz->panel = panel;
}

bool Reparto::hallar(const N &n, int panel, N *padre, int *cual)
{
    for (int i = 0; i < n->hijos.size(); ++i) {
        if (n->hijos[i]->panel == panel) {
            *padre = n;
            *cual = i;
            return true;
        }
        if (hallar(n->hijos[i], panel, padre, cual))
            return true;
    }
    return false;
}

void Reparto::dividir(int panel, Lado lado, int nuevo)
{
    const bool enFila = lado == Izquierda || lado == Derecha, delante = lado == Izquierda || lado == Arriba;
    auto hoja = std::make_shared<Nodo>();
    hoja->panel = nuevo;
    N padre;
    int i = 0;
    if (hallar(m_raiz, panel, &padre, &i) && padre->enFila == enFila) {
        // En la misma dirección: se parte su sitio en dos.
        const double mitad = padre->pesos[i] / 2;
        padre->pesos[i] = mitad;
        padre->hijos.insert(delante ? i : i + 1, hoja);
        padre->pesos.insert(delante ? i : i + 1, mitad);
        return;
    }
    if (!padre && m_raiz->panel != panel)
        return;
    N &sitio = padre ? padre->hijos[i] : m_raiz;
    auto nodo = std::make_shared<Nodo>();
    nodo->enFila = enFila;
    nodo->hijos = delante ? QList<N>{hoja, sitio} : QList<N>{sitio, hoja};
    nodo->pesos = {0.5, 0.5};
    sitio = nodo;
}

void Reparto::quitar(int panel)
{
    N padre;
    int i = 0;
    if (!hallar(m_raiz, panel, &padre, &i))
        return;
    const double libre = padre->pesos.takeAt(i);
    padre->hijos.removeAt(i);
    if (!padre->pesos.isEmpty())
        padre->pesos[qMax(0, i - 1)] += libre; // se lo queda el de al lado
    recoger(m_raiz);
}

void Reparto::solo(int panel)
{
    m_raiz = std::make_shared<Nodo>();
    m_raiz->panel = panel;
}

void Reparto::recoger(N &n)
{
    if (n->panel >= 0)
        return;
    for (N &h : n->hijos)
        recoger(h);
    for (int i = 0; i < n->hijos.size(); ++i) {
        const N h = n->hijos[i];
        if (h->panel >= 0 || h->enFila != n->enFila)
            continue;
        const double p = n->pesos[i]; // una fila dentro de otra fila: se juntan
        n->hijos.removeAt(i);
        n->pesos.removeAt(i);
        for (int k = 0; k < h->hijos.size(); ++k) {
            n->hijos.insert(i + k, h->hijos[k]);
            n->pesos.insert(i + k, p * h->pesos[k]);
        }
        i += int(h->hijos.size()) - 1;
    }
    if (n->hijos.size() == 1)
        n = N(n->hijos.first());
}

void Reparto::recorrer(const N &n, const QRectF &r, const std::function<void(const N &, const QRectF &)> &ver)
{
    ver(n, r);
    double en = 0;
    for (int i = 0; i < n->hijos.size(); ++i) {
        const double p = n->pesos[i];
        recorrer(n->hijos[i], n->enFila ? QRectF(r.x() + en * r.width(), r.y(), p * r.width(), r.height())
                                        : QRectF(r.x(), r.y() + en * r.height(), r.width(), p * r.height()), ver);
        en += p;
    }
}

QList<int> Reparto::paneles() const
{
    QList<int> l;
    recorrer(m_raiz, {0, 0, 1, 1}, [&](const N &n, const QRectF &) {
        if (n->panel >= 0)
            l += n->panel;
    });
    return l;
}

QRectF Reparto::zonaDe(int panel) const
{
    QRectF z(0, 0, 1, 1);
    recorrer(m_raiz, z, [&](const N &n, const QRectF &r) {
        if (n->panel == panel)
            z = r;
    });
    return z;
}

QList<Reparto::Separador> Reparto::separadores() const
{
    QList<Separador> l;
    recorrer(m_raiz, {0, 0, 1, 1}, [&](const N &n, const QRectF &r) {
        double en = 0;
        const double largo = n->enFila ? r.width() : r.height(), desde = n->enFila ? r.x() : r.y();
        for (int i = 0; i + 1 < n->hijos.size(); ++i) {
            const double antes = desde + en * largo;
            en += n->pesos[i];
            const double a = desde + en * largo, despues = a + n->pesos[i + 1] * largo;
            const double hueco = qMin(Minimo * largo, (despues - antes) / 2);
            l.append({n->enFila ? QRectF(a, r.y(), 0, r.height()) : QRectF(r.x(), a, r.width(), 0), n->enFila, antes + hueco, despues - hueco});
        }
    });
    return l;
}

void Reparto::llevar(int separador, double a)
{
    int cual = 0;
    recorrer(m_raiz, {0, 0, 1, 1}, [&](const N &n, const QRectF &r) {
        double en = 0;
        const double largo = n->enFila ? r.width() : r.height(), desde = n->enFila ? r.x() : r.y();
        for (int i = 0; i + 1 < n->hijos.size(); ++i, ++cual) {
            if (cual == separador) {
                const double dos = n->pesos[i] + n->pesos[i + 1], hueco = qMin(Minimo, dos / 2);
                n->pesos[i] = qBound(hueco, (a - desde) / largo - en, dos - hueco);
                n->pesos[i + 1] = dos - n->pesos[i];
                cual = -1000000; // hecho
                return;
            }
            en += n->pesos[i];
        }
    });
}

QJsonObject Reparto::guardar(const std::function<QJsonObject(int)> &hoja) const
{
    const std::function<QJsonObject(const N &)> uno = [&](const N &n) {
        if (n->panel >= 0)
            return hoja(n->panel);
        QJsonArray hijos, pesos;
        for (const N &h : n->hijos)
            hijos += uno(h);
        for (double p : n->pesos)
            pesos += p;
        return QJsonObject{{QStringLiteral("fila"), n->enFila}, {QStringLiteral("hijos"), hijos}, {QStringLiteral("pesos"), pesos}};
    };
    return uno(m_raiz);
}

Reparto Reparto::leer(const QJsonObject &o, const std::function<int(const QJsonObject &)> &hoja)
{
    const std::function<N(const QJsonObject &, int)> uno = [&](const QJsonObject &o, int hondo) -> N {
        auto n = std::make_shared<Nodo>();
        if (!o.contains(QStringLiteral("hijos"))) {
            n->panel = hoja(o);
            return n->panel < 0 ? nullptr : n;
        }
        if (hondo > 8)
            return nullptr;
        n->enFila = o.value(QStringLiteral("fila")).toBool(true);
        const QJsonArray hijos = o.value(QStringLiteral("hijos")).toArray(), pesos = o.value(QStringLiteral("pesos")).toArray();
        double suma = 0;
        for (int i = 0; i < hijos.size(); ++i)
            if (const N h = uno(hijos[i].toObject(), hondo + 1)) {
                n->hijos += h;
                n->pesos += qBound(0.02, pesos.at(i).toDouble(0.5), 1.0);
                suma += n->pesos.last();
            }
        for (double &p : n->pesos)
            p /= suma;
        return n->hijos.isEmpty() ? nullptr : n;
    };
    Reparto r;
    if (N n = uno(o, 0)) {
        recoger(n);
        r.m_raiz = n;
    } else {
        r.m_raiz->panel = -1;
    }
    return r;
}
