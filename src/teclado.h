#pragma once

#include <QGuiApplication>
#include <QInputMethod>
#include <functional>

// El teclado de la pantalla escribe de otra manera: la palabra que se está escribiendo no es parte del texto hasta que
// se acaba, y lleva su propia cuenta de lo que hay alrededor.
namespace teclado {
inline std::function<void(bool)> dePrueba; // en las pruebas, un teclado de mentira

// La palabra a medias pasa al texto. Con «olvidar», el teclado además vuelve a mirar qué hay: hace falta antes de cambiar
// el texto por nuestra cuenta, porque si no pondría encima la palabra que recuerda.
inline void soltar(bool olvidar)
{
    if (dePrueba) {
        dePrueba(olvidar);
        return;
    }
    QGuiApplication::inputMethod()->commit();
#ifdef Q_OS_ANDROID
    if (olvidar)
        QGuiApplication::inputMethod()->reset();
#else
    Q_UNUSED(olvidar)
#endif
}
}
