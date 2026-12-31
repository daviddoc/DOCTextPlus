#include "teclas.h"

#include <QKeySequence>
#include <QSettings>

namespace {
QSettings ajustes()
{
    return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus"));
}
} // namespace

Teclas::Teclas(QObject *padre)
    : QObject(padre)
    , m_cambiados(ajustes().value(QStringLiteral("atajos")).toMap())
{
}

void Teclas::releer()
{
    m_cambiados = ajustes().value(QStringLiteral("atajos")).toMap();
    emit cambio();
}

void Teclas::guardar()
{
    ajustes().setValue(QStringLiteral("atajos"), m_cambiados);
    emit cambio();
}

void Teclas::poner(const QString &orden, const QString &atajo)
{
    if (orden.isEmpty())
        return;
    m_cambiados.insert(orden, atajo);
    guardar();
}

void Teclas::restablecer(const QString &orden)
{
    m_cambiados.remove(orden);
    guardar();
}

void Teclas::restablecerTodo()
{
    m_cambiados.clear();
    guardar();
}

QString Teclas::deTecla(int tecla, int modificadores) const
{
    switch (tecla) {
    case 0: case Qt::Key_unknown: case Qt::Key_Control: case Qt::Key_Shift: case Qt::Key_Alt: case Qt::Key_AltGr:
    case Qt::Key_Meta: case Qt::Key_Super_L: case Qt::Key_Super_R: case Qt::Key_CapsLock: case Qt::Key_NumLock:
        return {};
    }
    if (tecla == Qt::Key_Backtab)
        tecla = Qt::Key_Tab;
    const int m = modificadores & int(Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool funcion = tecla >= Qt::Key_F1 && tecla <= Qt::Key_F35;
    // Una letra sola (o con Mayús) es para escribir, no para un atajo.
    if (!funcion && !(m & int(Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return {};
    return QKeySequence(m | tecla).toString(QKeySequence::PortableText);
}

QString Teclas::bonito(const QString &atajo) const
{
    QString s = atajo;
    s.replace(QLatin1String("Shift+"), QStringLiteral("Mayús+"));
    for (const auto &[a, b] : {std::pair{"Left", "←"}, {"Right", "→"}, {"Up", "↑"}, {"Down", "↓"}, {"Return", "Intro"},
                               {"PgUp", "RePág"}, {"PgDown", "AvPág"}, {"Del", "Supr"}, {"Space", "Espacio"}})
        if (s.endsWith(QLatin1Char('+') + QLatin1String(a)))
            s = s.left(s.size() - qsizetype(qstrlen(a))) + QString::fromUtf8(b);
    return s;
}
