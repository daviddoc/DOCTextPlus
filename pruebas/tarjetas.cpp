// Pruebas de las tarjetas: leer los mazos, cambiar solo lo que toca, el repaso y dónde se guarda el progreso.
#include "disco.h"
#include "mazo.h"
#include "progreso.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>

static int fallos = 0, hechas = 0;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::fprintf(stderr, "MAL linea %d  %s\n", __LINE__, #x); } } while (0)

static QJsonObject ver(const QString &a)
{
    QFile f(a);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
static void escribir(const QString &a, const QByteArray &d)
{
    QDir().mkpath(QFileInfo(a).absolutePath());
    QFile f(a);
    if (f.open(QIODevice::WriteOnly))
        f.write(d);
}

static int comparar(const char *archivo) // lo que entiende DOCText de los mismos textos
{
    const QJsonObject casos = ver(QString::fromLocal8Bit(archivo));
    const QJsonArray mazos = casos.value(QLatin1String("mazos")).toArray(), notas = casos.value(QLatin1String("notas")).toArray();
    for (const QJsonValue &x : mazos) {
        const mazo::Mazo m = mazo::leer(x[QLatin1String("texto")].toString());
        const QJsonArray suyas = x[QLatin1String("tarjetas")].toArray();
        VER(m.es == !x[QLatin1String("tarjetas")].isNull());
        QList<mazo::Carta> mias;
        for (const mazo::Carta &c : m.cartas)
            if (!c.pregunta.isEmpty())
                mias += c;
        VER(mias.size() == suyas.size());
        for (int i = 0; i < qMin(mias.size(), suyas.size()); ++i) {
            const mazo::Carta &c = mias[i];
            const QJsonObject o = suyas[i].toObject();
            const bool bien = c.id == o[QLatin1String("id")].toString() && c.pregunta == o[QLatin1String("pregunta")].toString() && c.correcta == o[QLatin1String("correcta")].toString() && c.indice == o[QLatin1String("indice")].toInt()
                && c.explicacion == o[QLatin1String("explicacion")].toString() && c.pista == o[QLatin1String("pista")].toString() && c.opciones == o[QLatin1String("opciones")].toVariant().toStringList() && c.tambien == o[QLatin1String("tambien")].toVariant().toStringList();
            VER(bien);
            if (!bien)
                std::fprintf(stderr, "  %s | %s | %s | %d\n  %s\n", qPrintable(c.id), qPrintable(c.pregunta), qPrintable(c.correcta), c.indice, QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
        }
    }
    for (const QJsonValue &x : notas) {
        const QJsonObject r = mazo::calificar(x[QLatin1String("antes")].toObject(), x[QLatin1String("nota")].toInt(), qint64(x[QLatin1String("ahora")].toDouble())), o = x[QLatin1String("despues")].toObject();
        bool bien = true;
        bien = std::abs(r[QLatin1String("d")].toDouble() - o[QLatin1String("d")].toDouble()) <= 3600000; // al cambiar la hora, DOCText se va una; aquí, siempre a las doce
        for (const char *k : {"e", "i", "r", "l", "v"})
            bien = bien && std::abs(r[QLatin1String(k)].toDouble() - o[QLatin1String(k)].toDouble()) < 1e-9;
        VER(bien);
    }
    return 0;
}

int main(int argc, char *argv[])
{
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    using namespace mazo;
    if (argc > 1)
        comparar(argv[1]);

    const QString csv = QStringLiteral("Question,Options,Correct answer,Rationale,Hint,Extra\n\"¿Capital, de Francia?\",\"1. París\n2. Roma\",París,Es así.,Torre,x\n¿2+2?,,4,,,\n\n\"Con \"\"comillas\"\"\",,sí,,,\"  y \"\n");
    { // Leer
        const Mazo m = leer(csv);
        VER(m.es && !m.anki && m.cartas.size() == 3 && m.cartas[0].pregunta == QStringLiteral("¿Capital, de Francia?") && m.cartas[0].opciones == QStringList({QStringLiteral("París"), QStringLiteral("Roma")}) && m.cartas[0].indice == 0);
        VER(m.cartas[1].opciones.isEmpty() && acierta(m.cartas[1], QStringLiteral(" 4. ")) && !acierta(m.cartas[1], QString()) && acierta(m.cartas[0], QStringLiteral("paris")));
        VER(!leer(QStringLiteral("a,b\n1,2\n")).es && !leer(QString()).es && !leer(QStringLiteral("Pregunta\nuna\n")).es);
        VER(leer(QStringLiteral("Pregunta;Respuesta\na;b\n")).cartas.value(0).correcta == QLatin1String("b") && leer(QStringLiteral("Anverso\tReverso\na\tb")).cartas.size() == 1);
        const Mazo d = leer(QStringLiteral("Pregunta,Respuesta\na,1\na,2\n"));
        VER(d.cartas[0].id == d.cartas[1].id && d.cartas[0].clave != d.cartas[1].clave && d.de(d.cartas[1].clave) == 1);
        VER(puedeSerlo(QStringLiteral("x.CSV"), {}) && !puedeSerlo(QStringLiteral("x.md"), {}) && puedeSerlo(QStringLiteral("x.txt"), QStringLiteral("#separator:tab")));
    }
    { // Cambiar: lo demás se queda letra por letra
        const Mazo m = leer(csv);
        VER(cambiar(csv, m, 0, 3, QStringLiteral("Porque, sí")) == QString(csv).replace(QStringLiteral("Es así."), QStringLiteral("\"Porque, sí\"")));
        VER(cambiar(csv, m, 0, 2, QStringLiteral("París")) == csv);
        const QString o = cambiarOpciones(csv, m, 0, {QStringLiteral("Paris"), QStringLiteral("Roma"), QStringLiteral("Lima")});
        VER(o.contains(QStringLiteral("\"1. Paris\n2. Roma\n3. Lima\"")));
        const QString dos = cambiarOpciones(csv, m, 0, {QStringLiteral("París (Francia)"), QStringLiteral("Roma")}); // era la buena: la respuesta va con ella
        VER(leer(dos).cartas[0].indice == 0 && leer(dos).cartas[0].correcta == QStringLiteral("París (Francia)"));
        VER(leer(anadir(csv, m)).cartas.size() == 4 && leer(anadir(csv.chopped(1), m)).cartas.size() == 4);
        VER(leer(duplicar(csv, m, 0)).cartas[1].pregunta == m.cartas[0].pregunta && borrar(csv, m, 1) == QString(csv).remove(QStringLiteral("¿2+2?,,4,,,\n")));
        const QString corto = QStringLiteral("Pregunta,Respuesta,Pista\na,b\n");
        VER(cambiar(corto, leer(corto), 0, 2, QStringLiteral("p")) == QStringLiteral("Pregunta,Respuesta,Pista\na,b,p\n"));
        const QString letras = QStringLiteral("Pregunta,Opciones,Respuesta\nx,\"a) uno\nb) dos\",b\n");
        VER(leer(letras).cartas[0].indice == 1 && cambiarOpciones(letras, leer(letras), 0, {QStringLiteral("uno"), QStringLiteral("dos"), QStringLiteral("tres")}).contains(QStringLiteral("a) uno\nb) dos\nc) tres")));
    }
    { // Lo de Anki: las líneas «#» y las tarjetas que no se tocan, igual
        const QString a = QStringLiteral("#separator:Comma\n#html:true\n#deck:Uno\n\"¿Qué?<br><ol type=\"\"A\"\"><li>Sol</li><li>Luna &amp; mar</li></ol><details><summary>Hint</summary>brilla</details>\",\"<b>B. Luna &amp; mar</b><br><br>De noche\"\nOtra,<i>respuesta</i>\n");
        const Mazo m = leer(a);
        VER(m.anki && m.cartas.size() == 2 && m.cartas[0].indice == 1 && m.cartas[0].pista == QLatin1String("brilla") && m.cartas[0].explicacion == QLatin1String("De noche") && m.cartas[1].correcta == QLatin1String("respuesta"));
        const QString b = cambiar(a, m, 0, Explicacion, QStringLiteral("Por <la> noche"));
        VER(b.startsWith(a.section(QLatin1Char('\n'), 0, 2)) && b.endsWith(QStringLiteral("Otra,<i>respuesta</i>\n")) && leer(b).cartas[0].explicacion == QStringLiteral("Por <la> noche") && leer(b).cartas[0].indice == 1);
        VER(leer(cambiarOpciones(a, m, 0, {QStringLiteral("Sol"), QStringLiteral("Luna")})).cartas[0].indice == 1);
        VER(leer(anadir(a, m)).cartas.size() == 3 && leer(cambiar(a, m, 1, Pregunta, QStringLiteral("Nueva, sí"))).cartas[1].pregunta == QStringLiteral("Nueva, sí"));
    }
    { // El progreso: trae el de DOCText sin tocarlo, se une al de otro equipo y sigue al archivo
        QTemporaryDir t;
        const QString suyo = t.filePath(QStringLiteral(".doctext/plugins/tarjetas/data.json")), mio = t.filePath(QStringLiteral(".doctext/tarjetas-plus.json"));
        const QByteArray d = "{\"v\":1,\"mazos\":{\"C/a.csv\":{\"tarjetas\":{\"x1\":{\"e\":2.5,\"i\":3,\"r\":2,\"l\":0,\"d\":5,\"v\":1000}}}},\"ajustes\":{\"nuevasDia\":7}}";
        escribir(suyo, d);
        Progreso p;
        p.ponerBoveda(t.path(), true);
        const QString a = QStringLiteral("C/a.csv");
        VER(p.estado(a, QStringLiteral("x1"))[QLatin1String("i")].toInt() == 3 && p.traido() && p.ajuste(QStringLiteral("nuevasDia"), 20).toInt() == 7);
        VER(!QFile::exists(mio));
        p.poner(a, QStringLiteral("x2"), QJsonObject{{QStringLiteral("r"), 1}, {QStringLiteral("v"), 2000}});
        p.sumarNueva(a, 1);
        p.ya();
        QFile f(suyo);
        VER(f.open(QIODevice::ReadOnly) && f.readAll() == d && QFile::exists(mio) && p.nuevasHoy(a) == 1);
        // Otro equipo ha repasado x1 después, y algo más
        escribir(mio, "{\"v\":1,\"mazos\":{\"C/a.csv\":{\"tarjetas\":{\"x1\":{\"i\":9,\"r\":3,\"v\":9000},\"x2\":{\"r\":0,\"v\":1500},\"x3\":{\"r\":1,\"v\":1}}}}}");
        p.poner(a, QStringLiteral("x4"), QJsonObject{{QStringLiteral("r"), 1}, {QStringLiteral("v"), 3000}});
        p.ya();
        const QJsonObject l = ver(mio)[QLatin1String("mazos")][a][QLatin1String("tarjetas")].toObject();
        VER(l.size() == 4 && l[QLatin1String("x1")][QLatin1String("i")].toInt() == 9 && l[QLatin1String("x2")][QLatin1String("r")].toInt() == 1);
        p.cambiarId(a, QStringLiteral("x1"), QStringLiteral("z"));
        VER(p.estado(a, QStringLiteral("z"))[QLatin1String("i")].toInt() == 9);
        p.mudar(QStringLiteral("C"), QStringLiteral("D/E"));
        VER(!p.estado(QStringLiteral("D/E/a.csv"), QStringLiteral("x4")).isEmpty() && p.estado(a, QStringLiteral("x4")).isEmpty());
        p.reiniciar(QStringLiteral("D/E/a.csv"));
        p.ya();
        VER(p.estado(QStringLiteral("D/E/a.csv"), QStringLiteral("x4")).isEmpty() && p.nuevasHoy(QStringLiteral("D/E/a.csv")) == 0);
    }
    { // El móvil abre el mazo desde fuera: es el mismo si por el nombre no hay duda
        QTemporaryDir t;
        const auto v = [](int cuando) { return QJsonObject{{QStringLiteral("r"), 1}, {QStringLiteral("v"), cuando}}; };
        Progreso p;
        p.ponerBoveda(t.path(), true);
        const QString pc = QStringLiteral("Mazos/P.csv"), movil = QStringLiteral("ext:P.csv");
        VER(p.mazoDe(movil) == movil && p.mazoDe(pc) == pc);
        p.poner(pc, QStringLiteral("a"), v(1));
        VER(p.mazoDe(movil) == pc);
        p.poner(QStringLiteral("Otra/P.csv"), QStringLiteral("a"), v(1));
        VER(p.mazoDe(movil) == movil); // dos que se llaman igual: no se adivina
        // Al revés: primero en el móvil y luego en el ordenador
        p.poner(QStringLiteral("ext:Q.csv"), QStringLiteral("b"), v(5));
        VER(p.estado(p.mazoDe(QStringLiteral("M/Q.csv")), QStringLiteral("b"))[QLatin1String("v")].toInt() == 5);
    }
    { // Una sin poder escribir en ella: en los datos del programa
        QTemporaryDir t;
        Progreso p;
        p.ponerBoveda(t.path(), false);
        p.poner(QStringLiteral("a.csv"), QStringLiteral("x"), QJsonObject{{QStringLiteral("r"), 1}, {QStringLiteral("v"), 1}});
        p.ya();
        VER(QDir(t.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }
    {
        const qint64 t = QDateTime::currentMSecsSinceEpoch();
        const QJsonObject n = calificar({}, 3, t);
        VER(intervalo({}, 3, t) == QStringLiteral("1 día") && intervalo({}, 4, t) == QStringLiteral("4 días") && situacion({}, t) == Nueva && situacion(n, t) == Aprendida && situacion(calificar(n, 1, t), t) == Aprendiendo && situacion(n, t + 86400000LL) == Repasar);
    }
    std::printf("Tarjetas, Qt %s: %d comprobaciones, %d fallos\n", qVersion(), hechas, fallos);
    return fallos ? 1 : 0;
}
