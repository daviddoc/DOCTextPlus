#pragma once

#include <QHash>
#include <QStringList>

// A qué nota lleva un enlace, con las reglas de DOCText (y Obsidian).
class Nombres
{
public:
    struct Destino {
        int nota = -1;
        int largo = 0; // cuánto del enlace es el nombre de la nota; el resto es «#encabezado»
    };

    Nombres() = default;
    explicit Nombres(const QStringList &rutas);

    Destino buscar(const QString &destino, const QString &carpeta) const;
    bool unico(const QString &nombre) const; // ¿solo una nota se llama así?

private:
    int una(const QString &destino, const QString &carpeta) const;

    QHash<QString, int> m_porRuta;
    QHash<QString, int> m_porNombre;
    QHash<QString, int> m_cuantas;
};
