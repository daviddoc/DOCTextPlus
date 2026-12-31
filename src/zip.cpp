#include "zip.h"

#include <QDateTime>
#include <QtEndian>

namespace {

quint32 crcDe(const QByteArray &d)
{
    static const auto tabla = [] {
        QList<quint32> t(256);
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    quint32 c = 0xFFFFFFFFu;
    for (const char x : d)
        c = tabla[(c ^ quint8(x)) & 0xFF] ^ (c >> 8);
    return ~c;
}

template<typename T> void mas(QByteArray &a, T v)
{
    v = qToLittleEndian(v);
    a.append(reinterpret_cast<const char *>(&v), sizeof v);
}

} // namespace

void Zip::escribir(const QByteArray &d)
{
    m_bien = m_bien && m_s->write(d) == d.size();
    m_van += quint32(d.size());
}

// Lo que va igual en la cabecera de cada archivo y en el índice del final.
static QByteArray comun(quint16 modo, quint32 crc, quint32 dentro, quint32 fuera, qsizetype nombre)
{
    static const QDateTime t = QDateTime::currentDateTime();
    QByteArray a;
    mas<quint16>(a, 20);
    mas<quint16>(a, 0x0800); // los nombres, en UTF-8
    mas<quint16>(a, modo);
    mas<quint16>(a, quint16(t.time().hour() << 11 | t.time().minute() << 5 | t.time().second() / 2));
    mas<quint16>(a, quint16((t.date().year() - 1980) << 9 | t.date().month() << 5 | t.date().day()));
    mas<quint32>(a, crc);
    mas<quint32>(a, dentro);
    mas<quint32>(a, fuera);
    mas<quint16>(a, quint16(nombre));
    mas<quint16>(a, 0);
    return a;
}

void Zip::poner(const QByteArray &nombre, const QByteArray &datos, bool apretar)
{
    QByteArray d = datos;
    quint16 modo = 0;
    if (apretar && !datos.isEmpty()) {
        // Qt pone delante el tamaño (4) y la cabecera de zlib (2), y detrás su comprobación (4).
        const QByteArray z = qCompress(datos, 6);
        if (z.size() - 10 < datos.size()) {
            d = z.mid(6, z.size() - 10);
            modo = 8;
        }
    }
    const Entrada e{nombre, crcDe(datos), quint32(d.size()), quint32(datos.size()), m_van, modo};
    escribir(QByteArray("PK\x03\x04", 4) + comun(modo, e.crc, e.dentro, e.fuera, nombre.size()) + nombre);
    escribir(d);
    m_entradas += e;
}

bool Zip::cerrar()
{
    const quint32 aqui = m_van;
    for (const Entrada &e : std::as_const(m_entradas)) {
        QByteArray a("PK\x01\x02", 4);
        mas<quint16>(a, 20);
        a += comun(e.modo, e.crc, e.dentro, e.fuera, e.nombre.size());
        mas<quint16>(a, 0);
        mas<quint16>(a, 0);
        mas<quint16>(a, 0);
        mas<quint32>(a, 0);
        mas<quint32>(a, e.sitio);
        escribir(a + e.nombre);
    }
    QByteArray f("PK\x05\x06", 4);
    const quint32 largo = m_van - aqui;
    mas<quint16>(f, 0);
    mas<quint16>(f, 0);
    mas<quint16>(f, quint16(m_entradas.size()));
    mas<quint16>(f, quint16(m_entradas.size()));
    mas<quint32>(f, largo);
    mas<quint32>(f, aqui);
    mas<quint16>(f, 0);
    escribir(f);
    return m_bien;
}
