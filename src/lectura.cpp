#include "lectura.h"
#include "red.h"
#include "tema.h"

#include <QClipboard>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImageReader>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <algorithm>
#include <memory>

Lectura::Lectura(QObject *padre) : QAbstractListModel(padre)
{
    m_espera.setSingleShot(true);
    m_espera.setInterval(150);
    connect(&m_espera, &QTimer::timeout, this, &Lectura::actualizar);
    connect(Tema::actual(), &Tema::cambio, this, &Lectura::luego);
}

void Lectura::luego()
{
    if (m_doc && m_boveda)
        m_espera.start();
}

void Lectura::ponerBoveda(Boveda *b)
{
    if (m_boveda == b)
        return;
    if (m_boveda)
        disconnect(m_boveda, nullptr, this, nullptr);
    m_boveda = b;
    if (b)
        connect(b, &Boveda::cambioIndice, this, [this] {
            m_incrustadas.clear();
            m_tamanos.clear();
            luego();
        });
    emit cambioFuente();
    actualizar();
}

void Lectura::ponerDocumento(Editor *e)
{
    if (m_nota == e)
        return;
    if (m_doc)
        disconnect(m_doc, nullptr, this, nullptr);
    m_nota = e;
    m_doc = e ? e->documento() : nullptr;
    if (m_doc)
        connect(m_doc, &QTextDocument::contentsChange, this, [this](int, int quitado, int puesto) {
            if (quitado || puesto)
                luego();
        });
    emit cambioFuente();
    actualizar();
}

void Lectura::ponerAncho(double a)
{
    if (qAbs(a - m_ancho) < 1 || a < 50)
        return;
    m_ancho = a;
    repartirTablas();
    if (!m_filas.isEmpty())
        emit dataChanged(index(0), index(cuantas() - 1), {Anchos});
    emit cambioAncho();
}

void Lectura::ponerLetra(int l)
{
    if (l == m_letra || l < 6)
        return;
    m_letra = l;
    emit cambioAncho();
    actualizar();
}

void Lectura::repartirTablas()
{
    const Tabla *ultima = nullptr;
    for (const Bloque &b : std::as_const(m_todas)) {
        if (!b.tabla || b.tabla.get() == ultima)
            continue;
        ultima = b.tabla.get();
        double dentro = m_ancho;
        for (const Capa &c : b.capas)
            dentro -= c.ancho;
        repartir(*b.tabla, dentro - 1);
    }
}

void Lectura::actualizar()
{
    m_espera.stop();
    if (!m_doc || !m_boveda)
        return;
    const Tema &t = *Tema::actual();
    Leyente l = m_boveda->leyente();
    l.colores = {t.texto(), t.tenue(), t.acento(), t.enlace(), t.positivo(), t.neutro(), t.negativo(), t.cabecera(), t.claro() ? QColor(255, 236, 140) : QColor(110, 92, 20)};
    QFont f = QGuiApplication::font();
    f.setPixelSize(m_letra - 1);
    const QFontMetricsF medida(f);
    l.medir = [&](const QString &s) { return medida.horizontalAdvance(s); };
    const auto leer = l.texto;
    l.texto = [&](const QString &ruta) {
        auto it = m_incrustadas.constFind(ruta);
        if (it == m_incrustadas.cend())
            it = m_incrustadas.insert(ruta, leer(ruta));
        return *it;
    };
    m_todas = partirEnBloques(m_nota->texto(), m_nota->ruta(), l);
    repartirTablas();
    poner(visibles());
}

// Una llamada se reconoce por su título y por cuántas iguales hay antes.
QString Lectura::claveDe(int bloque) const
{
    int n = 0;
    for (int i = 0; i < bloque; ++i)
        n += m_todas[i].pliegue >= 0 && m_todas[i].html == m_todas[bloque].html;
    return QString::number(n) + m_todas[bloque].html;
}

QList<Bloque> Lectura::visibles() const
{
    QList<Bloque> r;
    r.reserve(m_todas.size());
    int cerrada = -1;
    for (int i = 0; i < m_todas.size(); ++i) {
        const Bloque &b = m_todas[i];
        if (cerrada >= 0) {
            if (std::any_of(b.capas.begin(), b.capas.end(), [&](const Capa &c) { return c.id == cerrada; }))
                continue;
            cerrada = -1;
        }
        r += b;
        if (b.pliegue >= 0) {
            r.last().cerrada = m_plegadas.value(claveDe(i), b.cerrada);
            if (r.last().cerrada)
                cerrada = b.pliegue;
        }
    }
    return r;
}

void Lectura::poner(const QList<Bloque> &nuevas)
{
    int antes = 0, despues = 0;
    const int a = int(m_filas.size()), b = int(nuevas.size()), menor = qMin(a, b);
    while (antes < menor && m_filas[antes].igual(nuevas[antes]))
        ++antes;
    while (despues < menor - antes && m_filas[a - 1 - despues].igual(nuevas[b - 1 - despues]))
        ++despues;
    const int quitar = a - antes - despues, meter = b - antes - despues;
    // Lo que sigue siendo del mismo tipo no se vuelve a crear.
    int iguales = 0;
    while (iguales < qMin(quitar, meter) && m_filas[antes + iguales].tipo == nuevas[antes + iguales].tipo)
        ++iguales;
    if (quitar > iguales) {
        beginRemoveRows({}, antes + iguales, antes + quitar - 1);
        m_filas.remove(antes + iguales, quitar - iguales);
        endRemoveRows();
    }
    if (meter > iguales) {
        beginInsertRows({}, antes + iguales, antes + meter - 1);
        m_filas = m_filas.mid(0, antes + iguales) + nuevas.mid(antes + iguales, meter - iguales) + m_filas.mid(antes + iguales);
        endInsertRows();
    }
    m_filas = nuevas;
    if (iguales)
        emit dataChanged(index(antes), index(antes + iguales - 1));
    if (b)
        // El reparto de una tabla depende de todas sus filas, y los bordes de una capa, de las de al lado.
        emit dataChanged(index(0), index(b - 1), {Anchos, Capas, Ultima});
    emit cambioFilas();
}

bool Lectura::sigue(int fila, int capa) const
{
    const auto &c = m_filas[fila].capas;
    return fila > 0 && capa < m_filas[fila - 1].capas.size() && m_filas[fila - 1].capas[capa].id == c[capa].id;
}

QVariant Lectura::data(const QModelIndex &i, int papel) const
{
    if (!i.isValid() || i.row() >= m_filas.size())
        return {};
    const Bloque &b = m_filas[i.row()];
    switch (papel) {
    case Tipo: return int(b.tipo);
    case Html: return b.html;
    case Plano: return b.plano;
    case Nivel: return b.nivel;
    case Arriba: return i.row() ? b.arriba : 0;
    case Capas: {
        QVariantList l;
        int x = 0;
        for (int k = 0; k < b.capas.size(); ++k) {
            const Capa &c = b.capas[k];
            const bool acaba = i.row() + 1 >= m_filas.size() || k >= m_filas[i.row() + 1].capas.size() || m_filas[i.row() + 1].capas[k].id != c.id;
            if (c.color.isValid())
                l += QVariantMap{{QStringLiteral("x"), x}, {QStringLiteral("tinta"), c.color}, {QStringLiteral("fondo"), c.fondo}, {QStringLiteral("empieza"), !sigue(i.row(), k)}, {QStringLiteral("acaba"), acaba}};
            x += c.ancho;
        }
        return QVariantMap{{QStringLiteral("ancho"), x}, {QStringLiteral("rayas"), l}};
    }
    case Marca: return b.marca;
    case Cuenta: return b.cuenta;
    case Apuro: return b.apuro;
    case Casilla: return b.casilla;
    case Otra: return b.deOtra;
    case Pliegue: return b.pliegue >= 0;
    case Cerrada: return b.cerrada;
    case Celdas: return b.celdas;
    case Anchos: return b.tabla ? QVariant::fromValue(QVariantList(b.tabla->anchos.begin(), b.tabla->anchos.end())) : QVariant(QVariantList{});
    case Lados: return b.tabla ? b.tabla->lados : QStringList();
    case Tabla_: return b.tipo == Bloque::Fila ? i.row() - b.nivel : -1; // en qué fila empieza su tabla
    case Ultima: return b.tabla && b.nivel == b.tabla->filas - 1;
    case Tamano: {
        if (b.tipo != Bloque::Imagen)
            return QSize();
        auto it = m_tamanos.constFind(b.html);
        if (it == m_tamanos.cend()) {
            const auto t = std::make_shared<QSize>();
            if (!red::hacer(b.html, [t, archivo = b.html](const std::atomic_bool &) { *t = QImageReader(archivo).size(); }))
                return QSize();
            it = m_tamanos.insert(b.html, *t);
        }
        return *it;
    }
    default: return {};
    }
}

QHash<int, QByteArray> Lectura::roleNames() const
{
    return {{Tipo, "tipo"}, {Html, "html"}, {Plano, "plano"}, {Nivel, "nivel"}, {Arriba, "arriba"}, {Capas, "capas"}, {Marca, "marca"}, {Casilla, "casilla"}, {Otra, "otra"},
            {Pliegue, "pliegue"}, {Cerrada, "cerrada"}, {Celdas, "celdas"}, {Anchos, "anchos"}, {Lados, "lados"}, {Tabla_, "tabla"}, {Ultima, "ultima"}, {Tamano, "tamano"}, {Cuenta, "cuenta"}, {Apuro, "apuro"}};
}

double Lectura::lineaDe(int fila, double parte) const
{
    if (fila < 0 || fila >= m_filas.size())
        return 0;
    const Bloque &b = m_filas[fila];
    return b.linea + (b.deOtra ? 0 : qBound(0.0, parte, 1.0) * (b.fin - b.linea + 1));
}

QPointF Lectura::filaDe(double linea) const
{
    // La última que empieza en esa línea o antes; si son varias de una nota incrustada, la primera.
    int r = 0;
    for (int i = 0; i < m_filas.size() && m_filas[i].linea <= linea; ++i)
        if (!m_filas[i].deOtra)
            r = i;
    if (m_filas.isEmpty())
        return {-1, 0};
    const Bloque &b = m_filas[r];
    return {double(r), b.deOtra ? 0 : qBound(0.0, (linea - b.linea) / (b.fin - b.linea + 1), 1.0)};
}

bool Lectura::marcar(int fila)
{
    if (fila < 0 || fila >= m_filas.size() || !m_nota || !m_doc || m_nota->soloLectura() || m_filas[fila].deOtra || m_filas[fila].casilla < 0)
        return false;
    if (m_espera.isActive()) // lo que se ve puede ir un poco por detrás
        actualizar();
    if (fila >= m_filas.size() || m_filas[fila].casilla < 0)
        return false;
    const QTextBlock b = m_doc->findBlockByNumber(m_filas[fila].linea);
    static const QRegularExpression re(QStringLiteral("^[ \\t>]*(?:[-*+]|\\d+[.)])[ \\t]+\\[([^\\]])\\]"));
    const auto m = re.match(b.text());
    if (!m.hasMatch())
        return false;
    QTextCursor c(m_doc);
    c.setPosition(b.position() + int(m.capturedStart(1)));
    c.setPosition(c.position() + 1, QTextCursor::KeepAnchor);
    c.insertText(m.captured(1) == QLatin1String(" ") ? QStringLiteral("x") : QStringLiteral(" "));
    actualizar();
    return true;
}

void Lectura::plegar(int fila)
{
    if (fila < 0 || fila >= m_filas.size() || m_filas[fila].pliegue < 0)
        return;
    for (int i = 0; i < m_todas.size(); ++i)
        if (m_todas[i].pliegue == m_filas[fila].pliegue) {
            m_plegadas.insert(claveDe(i), !m_filas[fila].cerrada);
            break;
        }
    poner(visibles());
}

void Lectura::desplegarHasta(int linea)
{
    bool alguna = false;
    for (const Bloque &b : std::as_const(m_todas)) {
        if (b.deOtra || b.linea > linea || b.fin < linea)
            continue;
        for (const Capa &c : b.capas)
            for (int i = 0; i < m_todas.size(); ++i)
                if (m_todas[i].pliegue >= 0 && m_todas[i].pliegue == c.id && b.pliegue != c.id) {
                    m_plegadas.insert(claveDe(i), false);
                    alguna = true;
                }
    }
    if (alguna)
        poner(visibles());
}

void Lectura::copiar(const QString &texto) const { QGuiApplication::clipboard()->setText(texto); }
