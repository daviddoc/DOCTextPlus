#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QList>

// Un .zip sencillo, que es lo que son por dentro los .docx y los .epub.
class Zip
{
public:
    explicit Zip(QIODevice *salida) : m_s(salida) {}
    // «apretar»: no, para lo que ya viene comprimido (fotos) y para lo que tiene que ir tal cual.
    void poner(const QByteArray &nombre, const QByteArray &datos, bool apretar = true);
    bool cerrar(); // falso si algo no se ha podido escribir

private:
    struct Entrada {
        QByteArray nombre;
        quint32 crc, dentro, fuera, sitio;
        quint16 modo;
    };
    void escribir(const QByteArray &d);
    QIODevice *m_s;
    quint32 m_van = 0;
    bool m_bien = true;
    QList<Entrada> m_entradas;
};
