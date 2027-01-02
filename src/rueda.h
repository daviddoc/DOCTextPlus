#pragma once

#include "tema.h"

#include <QMetaMethod>
#include <QObject>
#include <QQuickItem>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QWheelEvent>

// La rueda con Mayús (de lado) y con Ctrl (tamaño de letra). Se mira en la ventana, antes que nada: los WheelHandler
// de QML no la ven si debajo hay algo que se desplaza o si el sistema dice que el ratón es otra cosa.
// Se la queda lo de más arriba, en ese punto, que tenga esa función y devuelva verdadero.
class Rueda : public QObject
{
public:
    explicit Rueda(QQuickWindow *ventana) : QObject(ventana), m_ventana(ventana) { ventana->installEventFilter(this); }

protected:
    bool eventFilter(QObject *quien, QEvent *e) override
    {
        // De paso, dónde se ha puesto el dedo: los menús que se abren con él salen ahí. QCursor no lo sabe.
        if (quien == m_ventana && e->type() == QEvent::TouchBegin) {
            if (const auto &p = static_cast<QTouchEvent *>(e)->points(); !p.isEmpty())
                Tema::ponerDedo(p.first().scenePosition());
        } else if (quien == m_ventana && e->type() == QEvent::MouseButtonPress) {
            const auto *b = static_cast<QMouseEvent *>(e);
            if (b->source() == Qt::MouseEventNotSynthesized && b->pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen)
                Tema::ponerDedo({-1, -1});
        }
        if (quien != m_ventana || e->type() != QEvent::Wheel)
            return false;
        auto *r = static_cast<QWheelEvent *>(e);
        const auto m = r->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        const char *f = m == Qt::ShiftModifier ? "rodarDeLado" : m == Qt::ControlModifier ? "rodarLetra" : !m ? "rodar" : nullptr;
        if (!f)
            return false;
        // Encima de un cuadro o un menú abierto (o de su sombra), lo de siempre. La capa en sí está siempre, aunque vacía.
        for (const QQuickItem *capa : m_ventana->contentItem()->childItems()) {
            if (!capa->isVisible() || !capa->inherits("QQuickOverlay"))
                continue;
            for (const QQuickItem *h : capa->childItems())
                if (h->isVisible() && h->contains(h->mapFromScene(r->position())))
                    return false;
        }
        QPoint d = r->angleDelta();
        if (d.isNull())
            d = r->pixelDelta();
        const double cuanto = d.y() ? d.y() : d.x();
        if (!cuanto || !probar(m_ventana->contentItem(), r->position(), f, cuanto))
            return false;
        r->accept();
        return true;
    }

private:
    static bool probar(QQuickItem *i, const QPointF &p, const char *f, double cuanto)
    {
        if (!i->isVisible() || (i->clip() && !i->contains(p)))
            return false;
        QList<QQuickItem *> hijos = i->childItems();
        std::stable_sort(hijos.begin(), hijos.end(), [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
        for (auto h = hijos.crbegin(); h != hijos.crend(); ++h)
            if (probar(*h, (*h)->mapFromItem(i, p), f, cuanto))
                return true;
        if (!i->contains(p))
            return false;
        const int n = i->metaObject()->indexOfMethod(QByteArray(f) + "(double)");
        bool vale = false;
        return n >= 0 && i->metaObject()->method(n).invoke(i, Qt::DirectConnection, Q_RETURN_ARG(bool, vale), Q_ARG(double, cuanto)) && vale;
    }
    QQuickWindow *m_ventana;
};
