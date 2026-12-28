#pragma once

#include "lista.h"

// Compara dos versiones por líneas: tipo «mia» (solo aquí), «disco» (solo en el disco), «igual» o «salto».
QList<Fila> diferencias(const QString &mia, const QString &disco);
