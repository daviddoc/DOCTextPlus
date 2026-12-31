#pragma once

#include "exportar.h"

// Lo que comparten los formatos.
namespace exportar {

constexpr double Letra = 16; // se maqueta como si la letra tuviera 16 puntos de pantalla, igual que al leer, y luego se escala
constexpr double Corto = 210 * 72 / 25.4, Largo = 297 * 72 / 25.4; // A4, en puntos

QString ancla(const QString &titulo);
QString sinPropios(const QString &html, bool anclas); // «anclas»: los enlaces a títulos de la misma nota se quedan
inline bool cancelado(const Opciones &o) { return o.cancelar && *o.cancelar; }

struct Plan { // cómo entra una tabla
    bool tumbada = false;
    double escala = 1;
    QList<QList<int>> columnas; // varias partes, si no cabe de una
    QList<QList<double>> anchos;
};
Plan planDe(const Bloque &b, const Opciones &o);
double dentro(const Bloque &b); // lo que ocupa lo que lleva alrededor

} // namespace exportar
