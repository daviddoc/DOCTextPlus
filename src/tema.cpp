#include "tema.h"

#include <QFile>
#include <QFontDatabase>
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
{
    leer();
    bool vale = false;
    if (const double e = qEnvironmentVariable("DOCTEXT_ESCALA").toDouble(&vale); vale && e > 0.3)
        m_escala = e;
    if (!elTema)
        elTema = this;
}

void Tema::leer()
{
    const QSettings s = ajustes();
    m_claro = s.value(QStringLiteral("temaClaro"), false).toBool();
    m_fuente = s.value(QStringLiteral("fuente"), fuenteNormal()).toString();
    if (m_fuente.isEmpty() || (m_fuente != fuenteNormal() && !QFontDatabase::hasFamily(m_fuente))) // en este equipo puede no estar
        m_fuente = fuenteNormal();
    m_cursorForma = qBound(0, s.value(QStringLiteral("cursorForma"), 0).toInt(), 2);
    m_cursorColor = s.value(QStringLiteral("cursorColor")).toString();
    if (!QColor::fromString(m_cursorColor).isValid())
        m_cursorColor.clear();
    m_cursorParpadeo = s.value(QStringLiteral("cursorParpadeo"), true).toBool();
    m_anchoTexto = qBound(0, s.value(QStringLiteral("anchoTexto"), 0).toInt(), 2);
}
void Tema::releer()
{
    emit antesDeLetra();
    leer();
    emit cambio();
    emit cambioLetra();
    emit cambioCursor();
    emit cambioAncho();
}
int Tema::escalaPuesta() { return qBound(80, ajustes().value(QStringLiteral("interfaz/escala"), 100).toInt(), 160); }

void Tema::ponerFuente(const QString &f)
{
    if (f == m_fuente || f.isEmpty())
        return;
    emit antesDeLetra();
    m_fuente = f;
    ajustes().setValue(QStringLiteral("fuente"), f);
    emit cambioLetra();
}
bool Tema::anchoFijo(const QString &f) const { return f == fuenteNormal() || QFontDatabase::isFixedPitch(f); }
QStringList Tema::fuentes() const
{
    QStringList fijas, otras;
    for (const QString &f : QFontDatabase::families())
        if (!QFontDatabase::isPrivateFamily(f) && f != fuenteNormal() && QFontDatabase::isSmoothlyScalable(f))
            (QFontDatabase::isFixedPitch(f) ? fijas : otras) += f;
    return QStringList{fuenteNormal()} + fijas + otras;
}
void Tema::ponerCursorForma(int f)
{
    if (f == m_cursorForma)
        return;
    m_cursorForma = qBound(0, f, 2);
    ajustes().setValue(QStringLiteral("cursorForma"), m_cursorForma);
    emit cambioCursor();
}
void Tema::ponerCursorColor(const QString &c)
{
    if (c == m_cursorColor || (!c.isEmpty() && !QColor::fromString(c).isValid()))
        return;
    m_cursorColor = c;
    ajustes().setValue(QStringLiteral("cursorColor"), c);
    emit cambioCursor();
}
void Tema::ponerCursorParpadeo(bool si)
{
    if (si == m_cursorParpadeo)
        return;
    m_cursorParpadeo = si;
    ajustes().setValue(QStringLiteral("cursorParpadeo"), si);
    emit cambioCursor();
}
void Tema::ponerAnchoTexto(int a)
{
    if (a == m_anchoTexto)
        return;
    emit antesDeLetra();
    m_anchoTexto = qBound(0, a, 2);
    ajustes().setValue(QStringLiteral("anchoTexto"), m_anchoTexto);
    emit cambioAncho();
    emit cambioLetra(); // para seguir viendo lo mismo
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
