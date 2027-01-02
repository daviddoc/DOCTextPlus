// Pruebas del formato común de anotaciones: los casos de DOCPDF (casos-notas.json), byte a byte, y los de importar de aquí.
#include "anotar.h"
#include "notasdoc.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <cstdio>

using namespace notasdoc;

static int fallos = 0, hechas = 0;
static QString donde;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::fprintf(stderr, "MAL linea %d  %s  [%s]\n", __LINE__, #x, qPrintable(donde)); } } while (0)

static void igual(const QString &sale, const QString &debe)
{
    VER(sale == debe);
    if (sale != debe)
        std::fprintf(stderr, "--- sale\n%s--- debe\n%s---\n", qPrintable(sale), qPrintable(debe));
}
static QString s(const QJsonObject &o, const char *k)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isDouble() ? (v.toDouble() ? QString::number(v.toInteger()) : QString()) : v.toString();
}
static Recuerdo recuerdo(const QJsonObject &o)
{
    Recuerdo r{o[QLatin1String("h")].toInt(), o[QLatin1String("cat")].toInt(), s(o, "titulo"), s(o, "nota"), s(o, "repaso"), s(o, "padre"), s(o, "m"), std::nullopt};
    if (o.contains(QLatin1String("cita")))
        r.cita = s(o, "cita");
    return r;
}
static Nota nota(const QJsonObject &o)
{
    Nota n;
    n.id = s(o, "id");
    n.ancla = s(o, "ancla");
    n.etiqueta = s(o, "etiqueta");
    n.titulo = s(o, "titulo");
    n.cita = s(o, "cita");
    n.nota = s(o, "nota");
    n.repaso = s(o, "repaso");
    n.o = s(o, "o");
    n.m = s(o, "m");
    n.padre = s(o, "padre");
    n.tras = s(o, "tras");
    n.cat = o[QLatin1String("cat")].toInt();
    n.sec = o[QLatin1String("sec")].toInt(n.sec);
    if (o.contains(QLatin1String("y")))
        n.y = o[QLatin1String("y")].toDouble();
    if (o.contains(QLatin1String("rec")))
        n.rec = recuerdo(o[QLatin1String("rec")].toObject());
    return n;
}
static Datos datos(const QJsonObject &o)
{
    Datos d;
    d.tipo = s(o, "tipo");
    d.titulo = s(o, "titulo");
    d.subtitulo = s(o, "subtitulo");
    d.duracion = s(o, "duracion");
    d.fuente = s(o, "fuente");
    d.app = s(o, "app");
    d.estructura = s(o, "estructura");
    d.abierto = o.value(QLatin1String("abierto")).toBool(true);
    d.ahora = QDateTime::fromString(s(o, "ahora"), Qt::ISODate);
    const QJsonObject quit = o[QLatin1String("quitadas")].toObject();
    for (auto it = quit.begin(); it != quit.end(); ++it)
        d.quitadas.insert(it.key(), it.value().toString());
    if (o.contains(QLatin1String("secciones"))) {
        QList<Seccion> l;
        for (const QJsonValue &v : o[QLatin1String("secciones")].toArray()) {
            const QJsonObject x = v.toObject();
            Seccion z;
            z.nivel = x[QLatin1String("nivel")].toInt();
            z.manual = x[QLatin1String("manual")].toBool();
            z.titulo = s(x, "titulo");
            z.ancla = s(x, "ancla");
            z.id = s(x, "id");
            z.o = s(x, "o");
            z.m = s(x, "m");
            if (x.contains(QLatin1String("y")))
                z.y = x[QLatin1String("y")].toDouble();
            l += z;
        }
        d.secciones = l;
    }
    for (const QJsonValue &v : o[QLatin1String("notas")].toArray())
        d.notas += nota(v.toObject());
    return d;
}

// Lo que se le pide cambiar a la aplicación, sin distinguir entre vacío y sin poner.
static QJsonObject limpio(const QJsonObject &o)
{
    QJsonObject r;
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (it.value().isString() && it.value().toString().isEmpty() && it.key() != QLatin1String("cita"))
            continue;
        r.insert(it.key(), it.value().isObject() ? QJsonValue(limpio(it.value().toObject())) : it.value());
    }
    return r;
}
static QJsonObject ficha(const Nota &n)
{
    return {{"id", n.id}, {"h", n.h}, {"cat", n.cat}, {"titulo", n.titulo}, {"nota", n.nota}, {"repaso", n.repaso}, {"padre", n.padre}, {"cita", n.cita}, {"ancla", n.ancla}, {"etiqueta", n.etiqueta}, {"m", n.m}, {"o", n.o}};
}
static QJsonObject ficha(const Recuerdo &r)
{
    QJsonObject o{{"h", r.h}, {"cat", r.cat}, {"titulo", r.titulo}, {"nota", r.nota}, {"repaso", r.repaso}, {"padre", r.padre}, {"m", r.m}};
    if (r.cita)
        o.insert(QStringLiteral("cita"), *r.cita);
    return o;
}
static QJsonObject ficha(const Cambios &c)
{
    QJsonArray notas, nuevas;
    for (const Cambiada &x : c.notas) {
        QJsonObject o = ficha(x.nota);
        o.insert(QStringLiteral("antes"), x.antes);
        o.insert(QStringLiteral("rec"), ficha(x.rec));
        if (x.arch)
            o.insert(QStringLiteral("arch"), ficha(*x.arch));
        notas += limpio(o);
    }
    for (const Nota &n : c.nuevas)
        nuevas += limpio(ficha(n));
    return {{"quitar", QJsonArray::fromStringList(c.quitar)}, {"antiguas", c.antiguas}, {"notas", notas}, {"nuevas", nuevas}};
}
static QJsonObject esperados(QJsonObject c)
{
    for (const char *k : {"notas", "nuevas"}) {
        QJsonArray a;
        for (const QJsonValue &v : c[QLatin1String(k)].toArray())
            a += limpio(v.toObject());
        c.insert(QLatin1String(k), a);
    }
    return c;
}

static Documento leido(const QString &t)
{
    Documento d;
    VER(leer(t, d) == Bien);
    return d;
}

static void casos(const QString &archivo)
{
    QFile f(archivo);
    donde = archivo;
    VER(f.open(QIODevice::ReadOnly));
    const QJsonObject todo = QJsonDocument::fromJson(f.readAll()).object();
    VER(todo[QLatin1String("revision")].toInt() == 3);

    int i = 0;
    for (const QJsonValue &v : todo[QLatin1String("leer")].toArray()) {
        donde = QStringLiteral("leer %1").arg(i++);
        const Documento d = leido(v[QLatin1String("texto")].toString());
        const QJsonObject e = v[QLatin1String("esperado")].toObject(), cab = e[QLatin1String("cab")].toObject();
        VER(d.cab.docnotas == s(cab, "docnotas") && d.cab.tipo == s(cab, "tipo") && d.cab.titulo == s(cab, "titulo") && d.cab.fuente == s(cab, "fuente") && d.cab.app == s(cab, "app") && d.cab.actualizado == s(cab, "actualizado"));
        VER(d.titulo == s(e, "titulo") && d.libre == s(e, "libre"));
        const QJsonArray secs = e[QLatin1String("secciones")].toArray(), notas = e[QLatin1String("notas")].toArray();
        VER(d.secciones.size() == secs.size() && d.notas.size() == notas.size());
        for (int k = 0; k < qMin(d.secciones.size(), secs.size()); ++k) {
            const Seccion &x = d.secciones[k];
            const QJsonObject o = secs[k].toObject();
            VER(x.nivel == o[QLatin1String("nivel")].toInt() && x.titulo == s(o, "titulo") && x.ancla == s(o, "ancla") && x.manual == o[QLatin1String("manual")].toBool() && x.id == s(o, "id") && x.libre == s(o, "libre"));
        }
        for (int k = 0; k < qMin(d.notas.size(), notas.size()); ++k) {
            const Nota &n = d.notas[k];
            const QJsonObject o = notas[k].toObject();
            VER(n.id == s(o, "id") && n.padre == s(o, "padre") && n.sec == o[QLatin1String("seccion")].toInt() && n.ancla == s(o, "ancla") && n.etiqueta == s(o, "etiqueta"));
            VER(n.cat == o[QLatin1String("cat")].toInt() && n.titulo == s(o, "titulo") && n.cita == s(o, "cita") && n.nota == s(o, "nota") && n.repaso == s(o, "repaso") && n.o == s(o, "o") && n.m == s(o, "m"));
        }
        igual(escribir(d), v[QLatin1String("escrito")].toString());
    }
    for (const QJsonValue &v : todo[QLatin1String("errores")].toArray()) {
        donde = QStringLiteral("error ") + v[QLatin1String("codigo")].toString();
        Documento d;
        const Error e = leer(v[QLatin1String("texto")].toString(), d);
        VER(e == (v[QLatin1String("codigo")].toString() == QLatin1String("VERSION") ? Version : Formato));
    }
    for (const QJsonValue &v : todo[QLatin1String("ids")].toArray()) {
        donde = QStringLiteral("id ") + v[QLatin1String("id")].toString();
        const QString clase = v[QLatin1String("clase")].toString();
        Nota n;
        n.ancla = v[QLatin1String("ancla")].toString();
        if (clase == QLatin1String("cita"))
            n.cita = v[QLatin1String("texto")].toString();
        else
            n.titulo = v[QLatin1String("texto")].toString();
        n.h = clase == QLatin1String("h") ? 1 : 0;
        igual(idDe(n), v[QLatin1String("id")].toString());
    }
    for (const QJsonValue &v : todo[QLatin1String("combinar")].toArray()) {
        donde = v[QLatin1String("nombre")].toString();
        const bool hay = v[QLatin1String("previo")].isString();
        const Documento p = hay ? leido(v[QLatin1String("previo")].toString()) : Documento();
        const Resultado r = combinar(hay ? &p : nullptr, datos(v[QLatin1String("datos")].toObject()));
        igual(escribir(r.doc), v[QLatin1String("esperado")].toString());
        const QJsonObject sale = ficha(r.cambios), debe = esperados(v[QLatin1String("cambios")].toObject());
        VER(sale == debe);
        if (sale != debe)
            std::fprintf(stderr, "sale %s\ndebe %s\n", QJsonDocument(sale).toJson().constData(), QJsonDocument(debe).toJson().constData());
    }
    VER(!todo[QLatin1String("juntar")].toArray().isEmpty());
    for (const QJsonValue &v : todo[QLatin1String("juntar")].toArray()) {
        donde = v[QLatin1String("nombre")].toString();
        const Documento propio = leido(v[QLatin1String("propio")].toString()), otro = leido(v[QLatin1String("otro")].toString());
        const QString app = v[QLatin1String("app")].toString(), debe = v[QLatin1String("esperado")].toString();
        const QDateTime ahora = QDateTime::fromString(v[QLatin1String("ahora")].toString(), Qt::ISODate);
        Datos d = comoDatos(otro, app);
        d.ahora = ahora;
        igual(escribir(combinar(&propio, d).doc), debe);
        igual(escribir(importar(&propio, otro, app, ahora).doc), debe);
    }
    for (const QJsonValue &v : todo[QLatin1String("importar")].toArray()) {
        donde = v[QLatin1String("archivo")].toString();
        Datos d = deDocListen(v[QLatin1String("texto")].toString(), v[QLatin1String("audio")].toString());
        const QJsonArray notas = v[QLatin1String("notas")].toArray();
        VER(d.notas.size() == notas.size());
        for (int k = 0; k < qMin(d.notas.size(), notas.size()); ++k)
            VER(d.notas[k].id == s(notas[k].toObject(), "id") && d.notas[k].nota == s(notas[k].toObject(), "nota"));
        d.app = QStringLiteral("DOCTextPlus");
        d.ahora = QDateTime::fromString(QStringLiteral("2027-01-02T00:00:00Z"), Qt::ISODate);
        igual(escribir(combinar(nullptr, d).doc), v[QLatin1String("esperado")].toString());
    }
    for (const QJsonValue &v : todo[QLatin1String("categorias")].toArray()) {
        donde = QStringLiteral("por categoría");
        igual(porCategoria(leido(v[QLatin1String("texto")].toString())), v[QLatin1String("esperado")].toString());
    }
}

// Importar un archivo sobre otro sin perder nada.
static void importando()
{
    const QDateTime ahora = QDateTime::fromString(QStringLiteral("2027-01-03T00:00:00Z"), Qt::ISODate);
    const auto archivo = [](const QString &cuerpo, const QString &mas = QString()) {
        return QStringLiteral("---\ndocnotas: 1\ntipo: pdf\ntitulo: \"Doc\"\nfuente: \"Doc.pdf\"\n%1app: \"DOCStudy\"\nactualizado: 2027-01-01T10:00:00Z\n---\n\n# Doc\n\n%2\n").arg(mas, cuerpo);
    };
    const auto una = [](const QString &id, const QString &m, const QString &nota) {
        return QStringLiteral("- [p. 1](<Doc.pdf#page=1>) 🟡 “idea %1” <!-- id:%1 m:%2 -->\n    %3").arg(id, m, nota);
    };
    const auto junta = [&](const QString &mio, const QString &otro) {
        const Documento a = leido(mio), b = leido(otro);
        return importar(&a, b, QStringLiteral("DOCTextPlus"), ahora).doc;
    };
    const QString borrada = QStringLiteral("borradas: {aa: 20270101T120000Z}\n");
    donde = QStringLiteral("borrado antiguo");
    Documento r = junta(archivo(una(QStringLiteral("aa"), QStringLiteral("20270102T100000Z"), QStringLiteral("después"))), archivo({}, borrada));
    VER(r.notas.size() == 1 && r.notas[0].nota == QStringLiteral("después") && r.cab.borradas.isEmpty());
    donde = QStringLiteral("borrado posterior");
    r = junta(archivo(una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("antes"))), archivo({}, borrada));
    VER(r.notas.isEmpty() && r.cab.borradas.contains(QStringLiteral("aa")));
    donde = QStringLiteral("borrada aquí y editada después en el otro");
    r = junta(archivo({}, borrada), archivo(una(QStringLiteral("aa"), QStringLiteral("20270102T100000Z"), QStringLiteral("vuelve"))));
    VER(r.notas.size() == 1 && r.cab.borradas.isEmpty());

    donde = QStringLiteral("texto suelto, categorías y claves");
    const QString cats = QStringLiteral("categorias: {1: \"Lo gordo\", 7: \"Para el claustro\"}\nsuya: 1\n");
    r = junta(archivo(QStringLiteral("Mi entrada.\n\n") + una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("x")) + QStringLiteral("\n\nTras la mía.")),
              archivo(QStringLiteral("Su entrada.\n\n") + una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("x")) + QStringLiteral("\n\nTras la suya.\n\n## [Uno](<Doc.pdf#page=1>)\n\nEn la sección.\n\n") + una(QStringLiteral("bb"), QStringLiteral("20270101T100000Z"), QStringLiteral("y")), cats));
    const QString t = escribir(r);
    for (const char *x : {"Mi entrada.", "Tras la mía.", "Su entrada.", "Tras la suya.", "En la sección.", "1: \"Lo gordo\"", "7: \"Para el claustro\"", "suya: 1", "idea bb"}) {
        donde = QString::fromUtf8(x);
        VER(t.count(QString::fromUtf8(x)) == 1);
    }
    donde = QStringLiteral("repetir no cambia nada");
    const Documento otraVez = junta(t, t);
    VER(iguales(escribir(otraVez), t));
    donde = QStringLiteral("el nombre propio manda");
    r = junta(archivo({}, QStringLiteral("categorias: {7: \"Mío\"}\n")), archivo({}, cats));
    VER(r.cab.categorias.value(QStringLiteral("7")) == QStringLiteral("Mío"));

    donde = QStringLiteral("el texto que sigue a una anotación borrada");
    r = junta(archivo(una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("x")) + QStringLiteral("\n\nSe queda.")), archivo({}, borrada));
    VER(r.notas.isEmpty() && escribir(r).count(QStringLiteral("Se queda.")) == 1);
    donde = QStringLiteral("el texto que sigue a una que pasa a derivada");
    const QString bb = una(QStringLiteral("bb"), QStringLiteral("20270101T100000Z"), QStringLiteral("y"));
    r = junta(archivo(bb + QStringLiteral("\n\n") + una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("x")) + QStringLiteral("\n\nSe queda.")),
              archivo(una(QStringLiteral("bb"), QStringLiteral("20270101T100000Z"), QStringLiteral("y")) + QStringLiteral("\n    ")
                      + una(QStringLiteral("aa"), QStringLiteral("20270102T100000Z"), QStringLiteral("x")).replace(QStringLiteral("\n    "), QStringLiteral("\n        "))));
    VER(r.notas.size() == 2 && !r.notas[1].padre.isEmpty() && escribir(r).count(QStringLiteral("Se queda.")) == 1);

    donde = QStringLiteral("sin archivo previo");
    const Documento b = leido(archivo(QStringLiteral("Su entrada.\n\n") + una(QStringLiteral("aa"), QStringLiteral("20270101T100000Z"), QStringLiteral("x")), cats));
    const Resultado n = importar(nullptr, b, QStringLiteral("DOCTextPlus"), ahora);
    VER(n.doc.libre == QStringLiteral("Su entrada.") && n.doc.notas.size() == 1 && n.doc.cab.categorias.value(QStringLiteral("7")) == QStringLiteral("Para el claustro"));

    donde = QStringLiteral("hora siempre posterior");
    igual(despues(ahora, {QStringLiteral("20270105T000000Z"), QString()}), QStringLiteral("20270105T000001Z"));
    igual(despues(ahora, {}), QStringLiteral("20270103T000000Z"));
}

// Lo que usa la vista para cambiar una anotación sin tocar lo demás.
static void retoques()
{
    const QString donde = QStringLiteral("retoques");
    const QString t = QStringLiteral("---\ndocnotas: 1\ntipo: pdf\n---\n\n# D\n\n## [Uno](<a.pdf#page=1>)\n\n- [p. 2](<a.pdf#page=2>) 🟡 **T** “c” <!-- id:aa o:docpdf x:1 -->\n    nota\n\n    - [p. 3](<b (2).pdf#page=3>) 🔴 “d”\n");
    notasdoc::Documento d;
    VER(notasdoc::leer(t, d) == notasdoc::Bien);
    const QStringList l = t.split(u'\n');
    VER(d.secciones.size() == 1 && l[d.secciones[0].linea].startsWith(QLatin1String("## [Uno]")));
    VER(d.notas.size() == 2 && l[d.notas[0].linea].contains(QLatin1String("id:aa")) && l[d.notas[1].linea].startsWith(QLatin1String("    - [p. 3]")));
    VER(notasdoc::retocar(l[d.notas[0].linea], "aa", 5, "repetir", "20270101T000000Z")
        == QStringLiteral("- [p. 2](<a.pdf#page=2>) 🟠 **T** “c” <!-- id:aa repaso:repetir o:docpdf m:20270101T000000Z x:1 -->"));
    // Sin datos todavía, el enlace a otro archivo se respeta y gana su identificador.
    VER(notasdoc::retocar(l[d.notas[1].linea], "bb", 0, "", "20270101T000000Z")
        == QStringLiteral("    - [p. 3](<b (2).pdf#page=3>) ⚪ “d” <!-- id:bb m:20270101T000000Z -->"));
}

// El título de una anotación: ponerlo, cambiarlo y quitarlo.
static void titulos()
{
    const QString donde = QStringLiteral("titulos");
    const QString sin = QStringLiteral("    - [p. 3](<b.pdf#page=3>) 🔴 “**d**” <!-- id:bb -->"), con = QStringLiteral("    - [p. 3](<b.pdf#page=3>) 🔴 **Uno \\* dos** “**d**” <!-- id:bb -->");
    VER(notasdoc::retitular(sin, "Uno *  dos") == con);
    VER(notasdoc::retitular(con, "") == sin);
    VER(notasdoc::retitular(con, "Uno * dos") == con);
    VER(notasdoc::retitular(QStringLiteral("- [01:00](<a.mp3#t=60>) ⚪ <!-- id:cc -->"), "T") == QStringLiteral("- [01:00](<a.mp3#t=60>) ⚪ **T** <!-- id:cc -->"));
}

// Lo que se escribe al anotar un audio.
static void anotarUnAudio()
{
    const QString donde = QStringLiteral("anotar audio");
    const auto en = [](qint64 s, const char *texto, int cat) {
        anotar::Audio a;
        a.archivo = QStringLiteral("La clase (1).mp3");
        a.ms = s * 1000 + 700;
        a.duracion = 3600000;
        a.titulo = QStringLiteral("Un título");
        a.texto = QString::fromUtf8(texto);
        a.cat = cat;
        a.ahora = QDateTime::fromString(QStringLiteral("2027-01-02T01:00:00Z"), Qt::ISODate);
        return a;
    };
    QString error;
    const QString uno = anotar::audio({}, en(252, "Primera\nsegunda línea", 3), &error);
    notasdoc::Documento d;
    VER(notasdoc::leer(uno, d) == notasdoc::Bien && d.cab.tipo == QLatin1String("audio") && d.cab.duracion == QLatin1String("3600") && d.cab.fuente == QLatin1String("La clase (1).mp3"));
    VER(d.notas.size() == 1 && d.notas[0].ancla == QLatin1String("t=252") && d.notas[0].etiqueta == QLatin1String("04:12") && d.notas[0].cat == 3 && d.notas[0].titulo == QStringLiteral("Un título") && d.notas[0].nota == QStringLiteral("Primera\nsegunda línea"));
    VER(notasdoc::escribir(d) == uno);
    // Una antes, otra después y otra en el mismo segundo: en orden, sin tocar lo que había.
    const QString conSuelto = uno + QStringLiteral("\nEscrito a mano.\n");
    const QString dos = anotar::audio(conSuelto, en(60, "antes", 0), &error);
    const QString tres = anotar::audio(dos, en(900, "", 1), &error);
    const QString cuatro = anotar::audio(tres, en(252, "otra", 0), &error);
    VER(notasdoc::leer(cuatro, d) == notasdoc::Bien && d.notas.size() == 4);
    VER(d.notas[0].ancla == QLatin1String("t=60") && d.notas[1].ancla == QLatin1String("t=252") && d.notas[2].ancla == QLatin1String("t=252") && d.notas[3].ancla == QLatin1String("t=900"));
    VER(d.notas[1].id != d.notas[2].id && cuatro.contains(QStringLiteral("Escrito a mano.")));
    VER(anotar::audio(QStringLiteral("# Otra cosa\n"), en(1, "x", 0), &error).isEmpty() && !error.isEmpty());
}

// Un PDF: en orden, en su capítulo y sin tocar lo demás.
static void anotarUnPdf()
{
    const QString donde = QStringLiteral("anotar pdf");
    QString error;
    anotar::Sitio p;
    p.archivo = QStringLiteral("Guía #1.pdf");
    p.ahora = QDateTime::fromString(QStringLiteral("2027-01-02T01:00:00Z"), Qt::ISODate);
    p.pagina = 16;
    p.cita = QStringLiteral("La muestra es\nla parte");
    p.cat = 2;
    p.conIndice = true;
    p.capitulos = {{QStringLiteral("3. Metodología"), 1, 12}, {QStringLiteral("3.2 Muestra"), 2, 15}};
    const QString uno = anotar::documento({}, p, &error);
    notasdoc::Documento d;
    VER(notasdoc::leer(uno, d) == notasdoc::Bien && notasdoc::escribir(d) == uno);
    VER(d.cab.tipo == QLatin1String("pdf") && d.cab.estructura == QLatin1String("indice") && d.secciones.size() == 2 && d.secciones[1].nivel == 2 && d.secciones[1].ancla == QLatin1String("page=15"));
    VER(d.notas.size() == 1 && d.notas[0].sec == 1 && d.notas[0].ancla == QLatin1String("page=16") && d.notas[0].etiqueta == QLatin1String("p. 16") && d.notas[0].cita == QLatin1String("La muestra es la parte"));
    // El mismo texto, aunque lo corten de otra forma, no se repite.
    p.cita = QStringLiteral("La mues- tra es la parte");
    VER(anotar::documento(uno, p, &error).isEmpty() && !error.isEmpty());
    // Encima en la misma página; en el capítulo de fuera; y antes de todos los capítulos.
    p.cita = QStringLiteral("encima");
    p.debajo = {d.notas[0].id};
    const QString dos = anotar::documento(uno, p, &error);
    p.debajo.clear();
    p.cita.clear();
    p.titulo = QStringLiteral("De la página");
    p.pagina = 13;
    p.capitulos = {{QStringLiteral("3. Metodología"), 1, 12}};
    const QString tres = anotar::documento(dos, p, &error);
    p.pagina = 2;
    p.capitulos.clear();
    const QString cuatro = anotar::documento(tres, p, &error);
    // Un capítulo nuevo entre los que hay, y otro al final.
    p.pagina = 14;
    p.capitulos = {{QStringLiteral("3. Metodología"), 1, 12}, {QStringLiteral("3.1 Población"), 2, 14}};
    const QString cinco = anotar::documento(cuatro, p, &error);
    p.pagina = 30;
    p.capitulos = {{QStringLiteral("4. Resultados"), 1, 29}};
    const QString seis = anotar::documento(cinco, p, &error);
    VER(notasdoc::leer(seis, d) == notasdoc::Bien && notasdoc::escribir(d) == seis);
    QStringList orden;
    for (const notasdoc::Nota &n : std::as_const(d.notas))
        orden += n.ancla + u'/' + QString::number(n.sec);
    igual(orden.join(u' '), QStringLiteral("page=2/-1 page=13/0 page=14/1 page=16/2 page=16/2 page=30/3"));
    VER(d.notas[3].cita == QLatin1String("encima"));
    // Una sección que empieza más abajo en la misma página no es la suya.
    p.pagina = 29;
    p.capitulos = {{QStringLiteral("3. Metodología"), 1, 12}, {QStringLiteral("3.2 Muestra"), 2, 15}};
    p.seccionesDebajo = {QStringLiteral("4. Resultados")};
    VER(notasdoc::leer(anotar::documento(seis, p, &error), d) == notasdoc::Bien && d.notas[5].ancla == QLatin1String("page=29") && d.notas[5].sec == 2 && d.secciones.size() == 4);
    // Los ejemplos del paquete: lo que había sigue letra por letra.
    QStringList antes = seis.split(u'\n'), luego = anotar::documento(seis, p, &error).split(u'\n');
    for (const QString &x : std::as_const(antes))
        if (!x.startsWith(QLatin1String("actualizado:")))
            VER(luego.contains(x));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    casos(argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral(CASOS));
    importando();
    retoques();
    titulos();
    anotarUnAudio();
    anotarUnPdf();
    std::printf("%d comprobaciones, %d fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
