#pragma once

#include "nombres.h"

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
    qint64 fecha = 0; // del archivo cuando se leyó, para saber si ha cambiado
    qint64 tamano = 0;
    bool agenda = false;   // tareas y calendario (ver agenda.h)
    bool procesos = false; // las tablas de centros y actividades (ver procesos.h)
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

// Tapa el código y las propiedades con espacios, sin mover nada de sitio.
QString sinCodigo(const QString &texto);

// Las etiquetas de un texto y dónde están (sin el «#»): primero las de las propiedades y luego las demás.
struct EtiquetaEscrita {
    QString texto;
    qsizetype desde = 0;
};
QList<EtiquetaEscrita> etiquetasDe(const QString &texto);

// Enlaces, encabezados y etiquetas de un texto que no es de la bóveda.
void analizarNota(const QString &texto, Nota &nota, QStringList &etiquetas);

class Indice
{
public:
    using Avance = std::function<void(int hechas, int total)>;

    // Lee la bóveda. Con «anterior» solo relee lo que ha cambiado de fecha o tamaño. Devuelve nullptr si se cancela o la carpeta no se puede leer.
    static std::shared_ptr<const Indice> construir(const QString &raiz, const std::atomic_bool &cancelar,
                                                   const Avance &avance = {},
                                                   std::shared_ptr<const Indice> anterior = nullptr);

    // El mismo índice con unas notas vueltas a leer (tras guardarlas).
    static std::shared_ptr<const Indice> releer(const std::shared_ptr<const Indice> &anterior, const QStringList &rutas);

    // Palabras (todas), "frase exacta", #etiqueta y ruta:carpeta. Sin tildes ni mayúsculas.
    // «cambiadas»: notas editadas en esta sesión, que no están en el disco.
    QList<Resultado> buscar(const QString &consulta, const QHash<int, QString> &cambiadas,
                            const std::atomic_bool &cancelar, int maxLineas = 4) const;

    int resolver(const QString &destino, int desde = -1) const;
    // Lo mismo desde una nota cualquiera, y con el encabezado aparte.
    struct Lugar {
        int nota = -1;
        QString encabezado;
    };
    Lugar lugarDe(const QString &destino, const QString &desde) const;
    // El archivo; vacío si no está. «pedido»: lo ha tocado la persona; si no, no se busca en otros equipos de la red.
    QString adjunto(const QString &destino, const QString &carpeta, bool pedido = false) const;
    QString archivoDe(const QString &d, const QString &carpeta, bool pedido) const; // lo mismo, ya sin ancla
    QString archivo(int nota) const { return raiz + QLatin1Char('/') + notas[nota].ruta; }

    // Etiquetas para el panel: también los padres de las anidadas, con su cuenta.
    QList<Etiqueta> resumenEtiquetas() const;

    QString raiz;
    QList<Nota> notas; // ordenadas por ruta
    QList<Etiqueta> etiquetas;
    QStringList carpetas;  // todas, para vigilar los cambios
    QHash<QString, QString> adjuntos; // imágenes y demás: por su nombre, sin tildes ni mayúsculas
    QStringList otros; // lo que no son notas pero se enseña: adjuntos y archivos de texto
    QStringList ilegibles; // notas y carpetas que no se han podido leer

    QString textoAdjunto(const QString &ruta) const; // cómo se escribe un enlace a él: el nombre, o la ruta si hay otro igual
    int numeroDe(const QString &ruta) const { return m_numero.value(ruta, -1); }
    QStringList rutas() const;
    QString textoEnlace(int nota) const; // cómo se escribe un enlace a ella: el nombre, o la ruta si hay otra que se llama igual

private:
    void anadir(Nota nota, const QStringList &etiquetasEscritas);
    void leer(const QString &ruta, qint64 fecha, qint64 tamano);
    void terminar(); // nombres, destinos y entrantes

    Nombres m_nombres;
    QHash<QString, int> m_numero;
    QHash<QString, int> m_numeroEtiqueta;
};
