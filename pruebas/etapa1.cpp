// Pruebas de lo que puede estropear una nota: leer, guardar, historial y enlaces al renombrar.
#include "disco.h"
#include "enlaces.h"
#include "historial.h"
#include "indice.h"
#include "texto.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>

#include <cstdio>

static int fallos = 0, hechas = 0;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::printf("MAL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

static void poner(const QString &a, const QByteArray &d)
{
    QDir().mkpath(QFileInfo(a).absolutePath());
    QFile f(a);
    if (f.open(QIODevice::WriteOnly))
        f.write(d);
}
static QByteArray ver(const QString &a)
{
    QFile f(a);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<no>");
}

static void disco()
{
    QTemporaryDir t;
    const QString a = t.filePath("Año·ñ.md");
    // Ida y vuelta exacta de los bytes.
    for (const QByteArray &d : {QByteArray(""), QByteArray("hola"), QByteArray("a\nb\n"), QByteArray("a\r\nb\r\n"),
                                QByteArray("\xEF\xBB\xBFtít\r\nulo"), QByteArray("\xEF\xBB\xBF"), QByteArray("espacio\xC2\xA0""duro\n"),
                                QByteArray("emoji \xF0\x9F\x98\x80\n\n\n"), QByteArray("solo\rretorno")}) {
        poner(a, d);
        const Contenido c = leerNota(a);
        VER(c.existe && c.legible && c.utf8);
        VER(codificar(c.texto, c.formato) == d);
        VER(c.huella == huellaDe(d));
    }
    poner(a, "latin1 \xF1 no es utf8");
    VER(leerNota(a).legible && !leerNota(a).utf8);
    VER(!leerNota(t.filePath("nada.md")).existe);

    QString error;
    poner(a, "uno");
    VER(escribirSeguro(a, "dos", &error) && ver(a) == "dos");
    VER(QDir(t.path()).entryList(QDir::Files | QDir::Hidden).size() == 1); // sin restos
    QFile::setPermissions(a, QFile::ReadOwner);
    if (!QFileInfo(a).isWritable())
        VER(!escribirSeguro(a, "tres", &error) && ver(a) == "dos" && !error.isEmpty());
    QFile::setPermissions(a, QFile::ReadOwner | QFile::WriteOwner);
    VER(!crearArchivo(a, "pisa", &error) && ver(a) == "dos");
    VER(crearArchivo(t.filePath("x/y/z.md"), "nuevo", &error) && ver(t.filePath("x/y/z.md")) == "nuevo");

    VER(!aLaPapelera(t.filePath("no existe")));
    VER(limpiarRuta("Carpeta/Mi nota") == "Carpeta/Mi nota");
    VER(limpiarRuta("../../etc/passwd") == "etc/passwd");
    VER(limpiarRuta("a:b*c?") == "a b c");
    VER(limpiarRuta(" #-ABIERT·cur ") == "#-ABIERT·cur");
    VER(limpiarRuta("CON") == "CON_" && limpiarRuta(".oculta.") == "oculta" && limpiarRuta(" / ").isEmpty());
}

static void historial()
{
    QTemporaryDir t;
    Historial h(t.path(), "/b");
    const QDateTime hoy = QDateTime::currentDateTime();
    VER(h.anotar("n.md", "uno", false, hoy.addSecs(-3000)));
    VER(h.anotar("n.md", "dos", false, hoy.addSecs(-2900))); // demasiado pronto: no se anota
    VER(h.versiones("n.md").size() == 1);
    VER(h.anotar("n.md", "dos", true, hoy.addSecs(-2800)) && h.versiones("n.md").size() == 2);
    VER(h.anotar("n.md", "dos", true, hoy) && h.versiones("n.md").size() == 2); // repetida
    VER(Historial::leer(h.versiones("n.md").first().archivo) == "dos");
    VER(h.anotar("n.md", "", true, hoy) && Historial::leer(h.versiones("n.md").first().archivo).isEmpty());
    bool hay = true;
    h.recuperacion("n.md", &hay);
    VER(!hay);
    VER(h.ponerRecuperacion("n.md", "a medias ñ") && h.recuperacion("n.md", &hay) == "a medias ñ" && hay);
    VER(h.pendientes() == QStringList{"n.md"});
    VER(h.ponerRecuperacion("vacia.md", "") && h.recuperacion("vacia.md", &hay).isEmpty() && hay);
    h.quitarRecuperacion("vacia.md");
    h.mover("n.md", "c/m.md");
    VER(h.versiones("n.md").isEmpty() && h.versiones("c/m.md").size() == 3 && h.pendientes() == QStringList{"c/m.md"});
    h.quitarRecuperacion("c/m.md");
    VER(h.pendientes().isEmpty());
    for (int i = 0; i < 400; ++i)
        h.anotar("v.md", QString::number(i), true, hoy.addSecs(-3600LL * 12 * i));
    h.podar(hoy);
    const auto n = h.versiones("v.md").size();
    VER(n > 45 && n < 60); // 2 de hoy + unas 29 diarias + unas 22 semanales
    VER(Historial::leer(h.versiones("v.md").first().archivo) == "0");
    h.podar(hoy, 1);
    VER(h.versiones("v.md").size() == 1);
}

static QString mover(const QStringList &rutas, int nota, const QString &nueva, int en, const QString &texto, const QString &raiz = {})
{
    const Mudanza m(rutas, rutas[nota], nueva, raiz);
    return aplicar(texto, cambiosDeEnlaces(texto, en, m));
}

static void enlaces()
{
    const QStringList r{"Nota.md", "A/Otra.md", "A/B/Honda.md", "#-ABIERT·cur.md", "C/Rep.md", "D/E/Rep.md"};
    VER(mover(r, 0, "Nueva.md", 1, "[[Nota]] [[nota|alias]] ![[Nota#Tít]] [[Otra]]") == "[[Nueva]] [[Nueva|alias]] ![[Nueva#Tít]] [[Otra]]");
    VER(mover(r, 0, "Nueva.md", 1, "`[[Nota]]`\n```\n[[Nota]]\n```\n[[ Nota ]]") == "`[[Nota]]`\n```\n[[Nota]]\n```\n[[ Nueva ]]");
    VER(mover(r, 1, "Z/Otra.md", 0, "[[Otra]] [[A/Otra]] [[A/Otra.md#x]]") == "[[Otra]] [[Z/Otra]] [[Z/Otra.md#x]]");
    VER(mover(r, 3, "#-CERRAD·cur.md", 0, "[[#-ABIERT·cur]] [[#-ABIERT·cur#Paso 1|x]] [[#Otro]]") == "[[#-CERRAD·cur]] [[#-CERRAD·cur#Paso 1|x]] [[#Otro]]");
    // Relativos de Markdown
    VER(mover(r, 1, "A/B/Otra.md", 2, "[x](../Otra.md)") == "[x](Otra.md)");
    VER(mover(r, 0, "Mi nota.md", 1, "[x](../Nota.md#a) [y](https://a.es/Nota.md)") == "[x](../Mi%20nota.md#a) [y](https://a.es/Nota.md)");
    // La propia nota, al cambiar de carpeta
    VER(mover(r, 2, "Honda.md", 2, "[x](../Otra.md)") == "[x](A/Otra.md)");
    QTemporaryDir t;
    poner(t.filePath("A/B/img/f 1.png"), "x");
    VER(mover(r, 2, "Honda.md", 2, "![](img/f%201.png) ![](img/no.png)", t.path()) == "![](A/B/img/f%201.png) ![](img/no.png)");
    // Una carpeta entera, con sus notas y sus adjuntos.
    poner(t.filePath("A/f.png"), "x");
    const auto carpeta = [&](int en, const QString &texto) {
        return aplicar(texto, cambiosDeEnlaces(texto, en, Mudanza(r, "A", "Z/Y", t.path())));
    };
    VER(carpeta(0, "[[Otra]] [[A/Otra|x]] [[A/B/Honda#t]] [m](A/Otra.md)") == "[[Otra]] [[Z/Y/Otra|x]] [[Z/Y/B/Honda#t]] [m](Z/Y/Otra.md)");
    VER(carpeta(0, "![](A/f.png) ![[A/f.png]] ![[f.png]] ![[A/no.png]]") == "![](Z/Y/f.png) ![[Z/Y/f.png]] ![[f.png]] ![[A/no.png]]");
    VER(carpeta(1, "[m](B/Honda.md) ![](f.png) ![](B/img/f%201.png)") == "[m](B/Honda.md) ![](f.png) ![](B/img/f%201.png)"); // lo de dentro sigue igual
    VER(carpeta(1, "[m](../Nota.md)") == "[m](../../Nota.md)");
    VER(carpeta(4, "[m](../A/Otra.md)") == "[m](../Z/Y/Otra.md)");
    // Si el nombre nuevo tapa a otra nota, los enlaces a la otra pasan a llevar la ruta.
    VER(mover(r, 0, "Honda.md", 1, "[[Honda]]") == "[[A/B/Honda]]");
    VER(mover(r, 0, "Rep.md", 1, "[[Nota]] [[Rep]]") == "[[Rep]] [[C/Rep]]");
    VER(mover(r, 0, "Nueva.md", 1, "nada que [[cambiar]]") == "nada que [[cambiar]]");
}

// Al azar: tras mudar una nota y arreglar los enlaces, cada enlace lleva a la misma nota que antes.
static void enlacesAlAzar()
{
    QRandomGenerator azar(5);
    const QStringList carpetas{"", "A/", "A/B/", "C/", "C/D/E/"};
    const QStringList nombres{"Uno", "Dos", "#-ABIERT·x", "Árbol", "Acta 1", "C#"};
    int comprobados = 0;
    for (int v = 0; v < 600; ++v) {
        QStringList rutas;
        for (const QString &c : carpetas)
            for (const QString &n : nombres)
                if (azar.bounded(3) == 0)
                    rutas += c + n + ".md";
        if (rutas.size() < 3)
            continue;
        const int mov = azar.bounded(int(rutas.size()));
        const QString nueva = carpetas[azar.bounded(5)] + (azar.bounded(2) ? nombres[azar.bounded(6)] : QString("Nuevo %1").arg(v)) + ".md";
        if (rutas.contains(nueva))
            continue;
        const int en = azar.bounded(3) ? azar.bounded(int(rutas.size())) : mov;
        QStringList lineas;
        for (int k = 0; k < 8; ++k) {
            const QString &d = rutas[azar.bounded(int(rutas.size()))];
            const QString s = d.chopped(3);
            switch (azar.bounded(4)) {
            case 0: lineas += "[[" + nombreDeNota(d) + "]]"; break;
            case 1: lineas += "[[" + s + "|al ias]]"; break;
            case 2: lineas += "[[" + s + "#Paso]]"; break;
            default: lineas += "[[" + sinTildes(nombreDeNota(d)) + "]]";
            }
        }
        const Mudanza m(rutas, rutas[mov], nueva, {});
        const QString antes = lineas.join('\n');
        const QStringList despues = aplicar(antes, cambiosDeEnlaces(antes, en, m)).split('\n');
        for (int k = 0; k < 8; ++k) {
            const auto dentro = [](const QString &l) { return l.mid(2, l.size() - 4).section('|', 0, 0); };
            const int a = m.nombresAntes.buscar(dentro(lineas[k]), carpetaDe(rutas[en])).nota;
            const int b = m.nombresDespues.buscar(dentro(despues[k]), carpetaDe(m.despues[en])).nota;
            ++comprobados;
            if (a != b) {
                ++fallos;
                if (fallos < 8)
                    std::printf("MAL %s -> %s: %s => %s (en %s)\n", qPrintable(rutas[mov]), qPrintable(nueva), qPrintable(lineas[k]), qPrintable(despues[k]), qPrintable(rutas[en]));
            }
        }
    }
    std::printf("enlaces al azar: %d\n", comprobados);
    hechas += comprobados;
}

static void indice()
{
    QTemporaryDir t;
    poner(t.filePath("a.md"), "[[b]] #uno");
    poner(t.filePath("s/b.md"), "# B\n#dos/tres");
    const std::atomic_bool no{false};
    auto i = Indice::construir(t.path(), no);
    VER(i->notas.size() == 2 && i->carpetas.size() == 2 && i->notas[i->numeroDe("s/b.md")].entrantes.size() == 1);
    poner(t.filePath("s/b.md"), "sin nada");
    poner(t.filePath("c.md"), "[[b]] #uno #nueva");
    auto j = Indice::construir(t.path(), no, {}, i);
    VER(j->notas.size() == 3 && j->notas[j->numeroDe("s/b.md")].entrantes.size() == 2 && j->notas[j->numeroDe("s/b.md")].etiquetas.isEmpty());
    VER(j->etiquetas.size() == 2);
    poner(t.filePath("a.md"), "ya no enlaza");
    auto k = Indice::releer(j, {"a.md"});
    VER(k->notas.size() == 3 && k->notas[k->numeroDe("s/b.md")].entrantes.size() == 1);
    VER(i->ilegibles.isEmpty());
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // etapa1 escribir <archivo>: guarda sin parar, para cortarlo a mitad desde fuera.
    if (app.arguments().value(1) == "escribir") {
        for (int i = 0;; ++i)
            escribirSeguro(app.arguments().value(2), QByteArray(3000000, char('A' + i % 26)), nullptr);
    }
    // etapa1 lleno <archivo>: intenta guardar algo que no cabe.
    if (app.arguments().value(1) == "lleno") {
        QString error;
        const bool bien = escribirSeguro(app.arguments().value(2), QByteArray(3000000, 'Z'), &error);
        std::printf("%s %s\n", bien ? "GUARDADO" : "RECHAZADO", qPrintable(error));
        return 0;
    }
    // etapa1 papelera <archivo>
    if (app.arguments().value(1) == "papelera") {
        std::printf("%s\n", aLaPapelera(app.arguments().value(2)) ? "BIEN" : "MAL");
        return 0;
    }
    disco();
    historial();
    enlaces();
    enlacesAlAzar();
    indice();
    std::printf("%d comprobaciones, %d fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
