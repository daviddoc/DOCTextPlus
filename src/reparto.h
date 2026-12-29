#pragma once

#include <QJsonObject>
#include <QList>
#include <QRectF>

#include <functional>
#include <memory>

// Cómo se reparte el sitio entre los paneles: un árbol de filas y columnas.
// Los paneles son números; los rectángulos van de 0 a 1.
class Reparto
{
public:
    enum Lado { Izquierda, Derecha, Arriba, Abajo };
    struct Separador {
        QRectF zona;    // sin grosor
        bool vertical;  // entre paneles que están uno al lado del otro
        double minimo, maximo; // hasta dónde se puede llevar
    };

    explicit Reparto(int panel = 0);

    void dividir(int panel, Lado lado, int nuevo);
    void quitar(int panel); // el último no se quita
    void solo(int panel);   // todos fuera menos ese
    QList<int> paneles() const; // en orden: de izquierda a derecha y de arriba abajo
    QRectF zonaDe(int panel) const;
    QList<Separador> separadores() const;
    void llevar(int separador, double a); // en la misma medida que las zonas

    QJsonObject guardar(const std::function<QJsonObject(int)> &hoja) const;
    // «hoja» crea el panel y devuelve su número, o -1 si no hay nada que poner.
    static Reparto leer(const QJsonObject &o, const std::function<int(const QJsonObject &)> &hoja);

private:
    struct Nodo {
        int panel = -1; // -1: tiene hijos
        bool enFila = true;
        QList<std::shared_ptr<Nodo>> hijos;
        QList<double> pesos; // suman 1
    };
    using N = std::shared_ptr<Nodo>;
    static bool hallar(const N &n, int panel, N *padre, int *cual);
    static void recoger(N &n); // un nodo con un solo hijo sobra
    static void recorrer(const N &n, const QRectF &r, const std::function<void(const N &, const QRectF &)> &ver);
    N m_raiz;
};
