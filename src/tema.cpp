#include "tema.h"

#include <QFile>
#include <QPainter>
#include <QPointer>
#include <QSettings>
#include <QSvgRenderer>

namespace {
QPointer<Tema> elTema;

QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}
} // namespace

Tema::Tema(QObject *padre)
    : QObject(padre)
    , m_letra(qBound(10, ajustes().value(QStringLiteral("letra"), letraNormal()).toInt(), 32))
    , m_claro(ajustes().value(QStringLiteral("temaClaro"), false).toBool())
{
    if (!elTema)
        elTema = this;
}

Tema *Tema::actual()
{
    static Tema oscuro;
    return elTema ? elTema.data() : &oscuro;
}

void Tema::ponerClaro(bool si)
{
    if (m_claro == si)
        return;
    m_claro = si;
    ajustes().setValue(QStringLiteral("temaClaro"), si);
    emit cambio();
}

void Tema::ponerLetra(int n)
{
    n = qBound(10, n, 32);
    if (n == m_letra)
        return;
    emit antesDeLetra();
    m_letra = n;
    ajustes().setValue(QStringLiteral("letra"), n);
    emit cambioLetra();
}

QColor Tema::mezcla(const QColor &a, const QColor &b, double n)
{
    return QColor::fromRgbF(float(a.redF() * (1 - n) + b.redF() * n), float(a.greenF() * (1 - n) + b.greenF() * n),
                            float(a.blueF() * (1 - n) + b.blueF() * n));
}

QPixmap Iconos::requestPixmap(const QString &id, QSize *tamano, const QSize &pedido)
{
    const QSize medida = pedido.isValid() && !pedido.isEmpty() ? pedido : QSize(22, 22);
    if (tamano)
        *tamano = medida;
    QPixmap dibujo(medida);
    dibujo.fill(Qt::transparent);
    QFile f(QStringLiteral(":/recursos/iconos/") + id.section(QLatin1Char('/'), 0, 0) + QStringLiteral(".svg"));
    if (!f.open(QIODevice::ReadOnly))
        return dibujo;
    // Los iconos de Breeze llevan el color del texto en una hoja de estilo: se cambia por el del tema.
    const QByteArray color = "#" + id.section(QLatin1Char('/'), 1, 1).toLatin1();
    QByteArray svg = f.readAll();
    svg.replace("currentColor", color).replace("#232629", color);
    QSvgRenderer pintor(svg);
    QPainter p(&dibujo);
    pintor.render(&p);
    return dibujo;
}
