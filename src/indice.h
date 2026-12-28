#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

// Índice de una bóveda: enlaces, etiquetas y encabezados de cada nota.
// No guarda el texto de las notas (se relee del disco al buscar): así ocupa muy poco.
// Sigue las mismas reglas que DOCText (web/src/core/indexer.js y vault.js).

struct Enlace {
    QString texto;    // destino tal como está escrito, con «#encabezado» si lo lleva
    int linea = 0;    // desde 0
    int destino = -1; // nota a la que lleva; -1 si no existe
};

struct Encabezado {
    QString texto;
    int linea = 0;
    int nivel = 1;
};

struct Entrante {
    int origen = 0;
    int linea = 0;
};

struct Nota {
    QString ruta; // relativa a la bóveda, con «/»
    QList<Enlace> enlaces;
    QList<Encabezado> encabezados;
    QList<int> etiquetas; // posiciones en Indice::etiquetas
    QList<Entrante> entrantes;
};

struct Etiqueta {
    QString texto; // como está escrita la primera vez
    QString clave; // en minúsculas
    int notas = 0; // contando las anidadas (#a/b cuenta en #a)
};

struct LineaEncontrada {
    int linea = 0;
    QString texto;             // fragmento de la línea
    QList<std::pair<int, int>> marcas; // inicio y largo dentro del fragmento
};

struct Resultado {
    int nota = 0;
    int veces = 0;
    bool enNombre = false;
    QList<LineaEncontrada> lineas;
};

class Indice
{
public:
    using Avance = std::function<void(int hechas, int total)>;

    // Lee la bóveda. Devuelve nullptr si se cancela o la carpeta no se puede leer.
    static std::shared_ptr<const Indice> construir(const QString &raiz, const std::atomic_bool &cancelar,
                                                   const Avance &avance = {});

    // Palabras (todas), "frase exacta", #etiqueta y ruta:carpeta. Sin tildes ni mayúsculas.
    // «cambiadas»: notas editadas en esta sesión, que no están en el disco.
    QList<Resultado> buscar(const QString &consulta, const QHash<int, QString> &cambiadas,
                            const std::atomic_bool &cancelar, int maxLineas = 4) const;

    int resolver(const QString &destino, int desde = -1) const;
    QString archivo(int nota) const { return raiz + QLatin1Char('/') + notas[nota].ruta; }

    // Etiquetas para el panel: también los padres de las anidadas, con su cuenta.
    QList<Etiqueta> resumenEtiquetas() const;

    QString raiz;
    QList<Nota> notas; // ordenadas por ruta
    QList<Etiqueta> etiquetas;
    int ilegibles = 0;

private:
    int resolverNota(const QString &destino, const QString &carpeta) const;
    void prepararNombres();

    QHash<QString, int> m_porRuta;
    QHash<QString, int> m_porNombre;
};
