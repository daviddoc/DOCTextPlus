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

QString claveDeEncabezado(const QString &texto); // para comparar con el de un enlace
QString tipoDeAdjunto(const QString &nombre);    // imagen, audio, video o pdf; vacío si no es ninguno
bool esTextoPlano(const QString &nombre);        // csv, json, html…: se edita, pero no es Markdown

// Un destino con el sitio al que lleva: «Mi doc.pdf#page=2», «voz.mp3#t=252», «libro.epub#xp=…», «apuntes.txt#L42».
// Una «#» que no sea de un ancla es del nombre (o de un encabezado).
struct Destino {
    QString archivo, ancla;
};
Destino partirAncla(const QString &destino);
// La cita “…” de la línea que enlaza a ese destino: la más cercana a «linea». Vacía si no lleva.
QString citaDeEnlace(const QString &texto, const QString &destino, int linea);
// La línea (desde 0) a la que lleva «L42» o «L42-L44»: si la cita ya no está ahí, la aparición más cercana.
// «hallada»: falso si hay cita y no aparece.
int lineaDeAncla(const QString &texto, const QString &ancla, const QString &cita, bool *hallada = nullptr);

// En una tabla, el alias de un enlace se escribe «[[nota\|alias]]»: esa barra no es del nombre.
inline QString sinBarra(const QString &destino) { return destino.endsWith(QLatin1Char('\\')) ? destino.chopped(1) : destino; }
