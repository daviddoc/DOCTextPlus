#pragma once

#include "lista.h"

// Compara dos versiones por líneas: tipo «mia» (solo aquí), «disco» (solo en el disco), «igual» o «salto».
QList<Fila> diferencias(const QString &mia, const QString &disco);

// En las líneas que han cambiado, qué palabras: lo deja en «detalle», con \uE001 (o \uE002) como color de lo que solo está en la mía (o en la otra).
void marcarPalabras(QList<Fila> &filas);
