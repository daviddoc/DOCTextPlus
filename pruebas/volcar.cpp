// Escribe en JSON lo que el índice entiende de una bóveda, para compararlo con DOCText.
//   volcar <carpeta> [consulta…]
#include "indice.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = QCoreApplication::arguments();
    const std::atomic_bool no{false};
    QElapsedTimer reloj;
    reloj.start();
    const auto indice = Indice::construir(args.value(1), no);
    if (!indice)
        return 1;
    std::fprintf(stderr, "indice: %lld ms, %lld notas\n", (long long)reloj.elapsed(), (long long)indice->notas.size());

    QJsonObject notas;
    for (const Nota &n : indice->notas) {
        QJsonArray enlaces, encabezados, etiquetas, entrantes;
        for (const Enlace &e : n.enlaces)
            enlaces.append(QJsonArray{e.texto, e.linea, e.destino < 0 ? QJsonValue() : QJsonValue(indice->notas[e.destino].ruta)});
        for (const Encabezado &e : n.encabezados)
            encabezados.append(QJsonArray{e.nivel, e.texto, e.linea});
        for (int e : n.etiquetas)
            etiquetas.append(indice->etiquetas[e].clave);
        for (const Entrante &e : n.entrantes)
            entrantes.append(QJsonArray{indice->notas[e.origen].ruta, e.linea});
        notas.insert(n.ruta, QJsonObject{{"enlaces", enlaces}, {"encabezados", encabezados},
                                         {"etiquetas", etiquetas}, {"entrantes", entrantes}});
    }
    QJsonObject cuentas;
    for (const Etiqueta &e : indice->resumenEtiquetas())
        cuentas.insert(e.clave, e.notas);
    QJsonObject busquedas;
    for (const QString &q : args.mid(2)) {
        reloj.restart();
        const auto r = indice->buscar(q, {}, no);
        std::fprintf(stderr, "buscar: %lld ms\n", (long long)reloj.elapsed());
        QJsonObject o;
        for (const Resultado &x : r)
            o.insert(indice->notas[x.nota].ruta, x.veces);
        busquedas.insert(q, o);
    }
    const QJsonObject todo{{"notas", notas}, {"cuentas", cuentas}, {"busquedas", busquedas}};
    const QByteArray json = QJsonDocument(todo).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, size_t(json.size()), stdout);
    return 0;
}
