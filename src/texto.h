#pragma once

#include <QString>
#include <QStringList>

// Texto sin tildes ni mayúsculas, para comparar y buscar (igual que DOCText).
QString sinTildes(const QString &texto);

// Nombre de una nota a partir de su ruta: «Carpeta/Nota.md» → «Nota».
QString nombreDeNota(const QString &ruta);
QString carpetaDe(const QString &ruta);
bool esMarkdown(const QString &ruta);

// Lee un archivo de texto, SIEMPRE en modo de solo lectura. Los saltos quedan en «\n».
QString leerTexto(const QString &archivo, bool *bien = nullptr);

// Coincidencia aproximada: las letras de cada palabra, en orden. -1 si no coincide.
// Los dos textos llegan ya pasados por sinTildes().
int parecido(const QString &consulta, const QString &texto);

// Mayúsculas y minúsculas: «mayusculas», «minusculas», «oracion» o «camel».
QString cambiarLetras(const QString &texto, const QString &como);
