// Compara tablas y listas con lo que hace DOCText. Recibe un JSON con casos resueltos por él.
#include "datos.h"
#include "listas.h"
#include "sugerir.h"
#include "tablas.h"
#include "texto.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>

#include <algorithm>
#include <cstdio>

int main(int argc, char **argv)
{
    QFile f(QString::fromLocal8Bit(argc > 1 ? argv[1] : ""));
    if (!f.open(QIODevice::ReadOnly))
        return 1;
    const QJsonArray casos = QJsonDocument::fromJson(f.readAll()).array();
    QMap<QString, int> bien, mal;
    for (const QJsonValue &v : casos) {
        const QJsonObject c = v.toObject();
        const QString q = c["q"].toString(), t = c["t"].toString();
        const QStringList ls = t.split('\n');
        const auto linea = [&](int n) { return ls.value(n); };
        const int n = c["n"].toInt(), cuantas = int(ls.size());
        QJsonValue r = QJsonValue::Null;
        const auto unir = [&](const QList<listas::Cambio> &cs) {
            QStringList x = ls;
            for (const auto &k : cs)
                x[k.linea] = x[k.linea].left(k.desde) + k.texto + x[k.linea].mid(k.hasta);
            return x.join('\n');
        };
        if (q == "tabla") {
            const auto sitio = [&](int p) { const int l = int(t.left(p).count('\n')); return std::pair(l, p - int(ls.mid(0, l).join('\n').size()) - (l ? 1 : 0)); };
            const auto [l, ch] = sitio(c["b"].toInt());
            const auto la = sitio(c["a"].toInt()).first;
            const auto x = tablas::leer(linea, cuantas, l, ch);
            QList<int> sel;
            for (int i = qMin(l, la); i <= qMax(l, la); ++i)
                if (i > x.primera + 1 && i <= x.ultima)
                    sel += i - x.primera - 1;
            const QString o = c["o"].toString();
            const auto e = !x.vale() ? tablas::Escrita() : o == "tab" ? tablas::celdaSiguiente(x, 1) : o == "atras" ? tablas::celdaSiguiente(x, -1) : o == "intro" ? tablas::filaSiguiente(x) : tablas::operar(o, x, sel);
            if (e.vale) {
                const int desde = int(ls.mid(0, x.primera).join('\n').size()) + (x.primera ? 1 : 0), hasta = int(ls.mid(0, x.ultima + 1).join('\n').size());
                r = QJsonObject{{"t", t.left(desde) + e.texto + t.mid(hasta)}, {"s", QJsonArray{desde + e.ancla, desde + e.cursor}}};
            }
        } else if (q == "renum") {
            if (const auto z = listas::zona(linea, cuantas, n); z.vale()) {
                auto cs = listas::renumerar(linea, z);
                QJsonArray a;
                for (const auto &k : cs)
                    a += QJsonArray{k.linea, k.desde, k.hasta, k.texto};
                r = QJsonArray{z.primera, z.ultima, a};
            }
        } else if (q == "pliegue") {
            r = listas::finPlegable(linea, cuantas, n, [&](int i) { return listas::nivelTitulo(linea(i)); });
        } else if (q == "sangrar") {
            QList<listas::Cambio> cs;
            const QString u = c["u"].toString();
            if (listas::sangrar(linea, cuantas, n, n, c["d"].toBool(), u == "\t" ? 4 : int(u.size()), u == "\t", &cs) && !cs.isEmpty())
                r = unir(cs);
        } else if (q == "mover") {
            const auto e = listas::elemento(linea, cuantas, n);
            const auto h = e.vale() ? listas::hermano(linea, cuantas, e, c["s"].toInt()) : listas::Tramo();
            if (h.vale()) {
                const auto a = c["s"].toInt() < 0 ? h : e, z = c["s"].toInt() < 0 ? e : h;
                r = (ls.mid(0, a.primera) + ls.mid(z.primera, z.ultima - z.primera + 1) + ls.mid(a.primera, a.ultima - a.primera + 1) + ls.mid(z.ultima + 1)).join('\n');
            }
        } else if (q == "csv") {
            QJsonArray a;
            for (const auto &x : tablas::deCsv(t))
                a += QJsonArray::fromStringList(x);
            r = a;
        }
        const auto lista = [](const QStringList &x) { return QJsonArray::fromStringList(x); };
        if (q == "etiquetas") {
            r = lista(datos::leerEtiquetas(t));
        } else if (q == "snippets") {
            QJsonArray a;
            for (const auto &x : datos::leerSnippets(t))
                a += lista({x.nombre, x.texto});
            r = a;
        } else if (q == "personas" || q == "csvp") {
            const auto p = q == "csvp" ? datos::leerPersonasCsv(t) : datos::leerPersonas(t);
            QJsonArray f, g;
            for (const auto &x : p.filas)
                f += lista(x);
            for (const auto &x : datos::paraArroba(p))
                g += QJsonArray{x.nombre, x.insertar, x.detalle, x.fila};
            r = QJsonArray{lista(p.campos), f, g};
            // Escribir y volver a leer no cambia nada.
            const auto otra = q == "csvp" ? datos::leerPersonasCsv(datos::escribirPersonas(p)) : datos::leerPersonas(datos::escribirPersonas(p));
            if (otra.filas != p.filas || otra.campos != p.campos)
                r = "no vuelve igual";
        } else if (q == "fechas") {
            QJsonArray a;
            for (const auto &[n, d] : fechasPara(t, QDate::fromString(c["h"].toString(), Qt::ISODate)))
                a += QJsonArray{n, d.toString(Qt::ISODate)};
            r = a;
        } else if (q == "letras") {
            r = cambiarLetras(t, c["c"].toString());
        }
        const auto dic = [](const QJsonValue &x) { return QJsonDocument(QJsonArray{x}).toJson(QJsonDocument::Compact); };
        if (r == c["r"]) {
            ++bien[q];
        } else if (++mal[q] <= 4) {
            std::printf("--- %s %s\n  js  %s\n  c++ %s\n", QJsonDocument(c).toJson(QJsonDocument::Compact).left(400).constData(), "", dic(c["r"]).constData(), dic(r).constData());
        }
    }
    int total = 0;
    for (const QString &q : bien.keys() + mal.keys())
        if (total += mal.value(q); true)
            std::printf("%s: %d bien, %d mal\n", qPrintable(q), bien.value(q), mal.value(q));
    return total ? 1 : 0;
}
