#pragma once

#include <QEvent>
#include <QObject>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTimer>

#ifdef __GLIBC__
#include <malloc.h>
#endif

// Al parar un rato de usar el programa, devuelve al sistema la memoria que ya no hace falta.
class Descanso : public QObject
{
public:
    // Antes que nada: los textos grandes, cada uno en su trozo, que vuelve al sistema en cuanto se suelta.
    static void preparar()
    {
#ifdef __GLIBC__
        mallopt(M_MMAP_THRESHOLD, 256 * 1024);
        mallopt(M_TRIM_THRESHOLD, 512 * 1024);
        mallopt(M_ARENA_MAX, 2);
#endif
    }
    Descanso(QQmlEngine *motor, QObject *ventana) : QObject(ventana), m_motor(motor)
    {
        m_espera.setSingleShot(true);
        m_espera.setInterval(6000);
        connect(&m_espera, &QTimer::timeout, this, [this] {
            m_motor->collectGarbage();
            m_motor->trimComponentCache();
            static_cast<QQuickWindow *>(parent())->releaseResources();
#ifdef __GLIBC__
            malloc_trim(0);
#endif
        });
        ventana->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::KeyRelease: case QEvent::MouseButtonRelease: case QEvent::TouchEnd: case QEvent::Wheel: case QEvent::InputMethod: case QEvent::FocusOut:
            m_espera.start();
            break;
        default:
            break;
        }
        return false;
    }

private:
    QQmlEngine *m_motor;
    QTimer m_espera;
};
