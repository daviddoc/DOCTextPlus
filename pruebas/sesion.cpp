// Pruebas de una sesión entera con un editor de verdad: guardar, cambios desde fuera, conflictos y operaciones.
#include "boveda.h"
#include "texto.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>

#include <cstdio>

static int fallos = 0, hechas = 0;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::printf("MAL linea %d  %s\n", __LINE__, #x); } } while (0)
#define ESPERAR(x) VER(QTest::qWaitFor([&] { return bool(x); }, 6000))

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

struct Caso {
    Sesion sesion;
    Boveda boveda{&sesion};
    QQmlEngine motor;
    std::unique_ptr<QObject> interfaz;

    explicit Caso(const QString &carpeta, bool permitir = true)
    {
        QQmlComponent c(&motor);
        c.setData(R"(
import QtQuick
Item {
    id: raiz
    required property var sesion
    width: 400; height: 300
    Repeater {
        model: raiz.sesion.documentos
        Flickable {
            id: zona
            required property var documento
            width: 400; height: 300
            contentHeight: texto.height
            TextEdit { id: texto; width: 400; textFormat: TextEdit.PlainText; font.pixelSize: 17; wrapMode: TextEdit.Wrap }
            Component.onCompleted: raiz.sesion.conectar(documento, texto, zona)
        }
    }
})", QUrl());
        interfaz.reset(c.createWithInitialProperties({{"sesion", QVariant::fromValue(&sesion)}}));
        VER(interfaz != nullptr);
        boveda.abrir(carpeta);
        ESPERAR(boveda.estado() == "lista");
        boveda.permitirEscribir(permitir);
    }
    ~Caso() { QTest::qWait(0); }
    Editor &ed() { return *sesion.actual(); }
    QObject *vista() { return buscar(qobject_cast<QQuickItem *>(interfaz.get())); }
    QObject *buscar(QQuickItem *i)
    {
        if (auto *d = i->property("textDocument").value<QQuickTextDocument *>(); d && d->textDocument() == doc())
            return i;
        for (QQuickItem *h : i->childItems())
            if (QObject *o = buscar(h))
                return o;
        return nullptr;
    }
    QTextDocument *doc() { return ed().documento(); }
    void abrir(const QString &ruta, bool nueva = false) { sesion.abrir(ruta, nueva); }
    void escribir(const QString &s, int en = -1)
    {
        QTextCursor c(doc());
        c.setPosition(en < 0 ? doc()->characterCount() - 1 : en);
        c.insertText(s);
    }
};

int main(int argc, char *argv[])
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir ajustes;
    qputenv("XDG_CONFIG_HOME", ajustes.path().toUtf8());
    qputenv("XDG_DATA_HOME", (ajustes.path() + "/datos").toUtf8());
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("DOCTextPlus");
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).removeRecursively();

    { // Solo lectura: no se escribe nada, aunque se intente.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "uno");
        Caso s(t.path(), false);
        s.abrir("a.md");
        VER(s.ed().soloLectura() && !s.boveda.escribible());
        s.escribir("X");
        s.ed().guardar();
        QTest::qWait(1300);
        VER(ver(t.filePath("a.md")) == "uno");
        VER(!s.boveda.crear("b").isEmpty() && !s.boveda.mudar("a.md", "c").isEmpty() && !s.boveda.borrar("a.md").isEmpty() && !s.boveda.crearCarpeta("x").isEmpty());
        VER(QDir(t.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot) == QStringList{"a.md"});
    }
    { // Guardado automático, bytes intactos y sin tocar lo que no cambia.
        QTemporaryDir t;
        const QByteArray raro = "\xEF\xBB\xBFtít\xC2\xA0ulo\r\ncon  dos espacios  \r\n\r\n";
        poner(t.filePath("a.md"), raro);
        poner(t.filePath("b.md"), "[[a]] #x");
        Caso s(t.path());
        s.abrir("a.md");
        const auto fecha = QFileInfo(t.filePath("a.md")).lastModified();
        QTest::qWait(1300);
        VER(QFileInfo(t.filePath("a.md")).lastModified() == fecha && !s.ed().sinGuardar());
        s.escribir("fin");
        VER(s.ed().sinGuardar());
        ESPERAR(!s.ed().sinGuardar());
        VER(ver(t.filePath("a.md")) == raro + "fin");
        s.escribir(QString(QChar::LineSeparator) + "x"); // Mayús+Intro
        VER(s.ed().guardar() && ver(t.filePath("a.md")) == raro + "fin\r\nx");
        // Escribir y deshacer: el archivo no se vuelve a escribir.
        const auto f2 = QFileInfo(t.filePath("a.md")).lastModified();
        s.escribir("zz");
        s.doc()->undo();
        VER(s.ed().guardar() && QFileInfo(t.filePath("a.md")).lastModified() == f2);
        // Cambiar de nota guarda.
        s.escribir("!");
        VER(s.ed().dejar());
        s.abrir("b.md");
        VER(ver(t.filePath("a.md")).endsWith("x!") && s.ed().texto() == "[[a]] #x");
        // El índice se entera de lo guardado.
        s.escribir(" #nueva");
        VER(s.ed().guardar() && s.boveda.etiquetas()->cuantas() == 2);
        VER(QDir(t.path()).entryList(QDir::Files | QDir::Hidden).size() == 2);
        s.abrir("a.md");
        s.ed().cargarVersiones();
        VER(s.ed().versiones()->cuantas() == 1 && s.ed().textoDeVersion(0).endsWith("espacios  \n\n"));
        s.ed().restaurarVersion(0);
        VER(s.ed().guardar() && ver(t.filePath("a.md")) == raro);
        s.doc()->undo();
        VER(s.ed().texto().endsWith("x!")); // y se puede deshacer
    }
    { // Archivos que no se podrían devolver iguales: solo lectura.
        QTemporaryDir t;
        poner(t.filePath("latin.md"), "a\xF1o");
        poner(t.filePath("mezcla.md"), "a\nb\r\nc\r\n");
        Caso s(t.path());
        for (const char *n : {"latin.md", "mezcla.md"}) {
            const QByteArray antes = ver(t.filePath(n));
            s.abrir(n);
            VER(s.ed().soloLectura());
            s.escribir("X");
            s.ed().guardar();
            VER(ver(t.filePath(n)) == antes);
        }
    }
    { // Cambia fuera sin cambios aquí: se recarga, y el cursor no salta.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "uno\ndos\ntres");
        Caso s(t.path());
        s.abrir("a.md");
        s.vista()->setProperty("cursorPosition", 5);
        poner(t.filePath("a.md"), "uno\ndos\ntres\ncuatro");
        ESPERAR(s.ed().texto() == "uno\ndos\ntres\ncuatro");
        VER(s.vista()->property("cursorPosition").toInt() == 5 && !s.ed().sinGuardar() && !s.ed().conflicto());
        // Dos veces seguidas, y sustituyendo el archivo, como hace OneDrive.
        poner(t.filePath("tmp"), "sustituida");
        QFile::remove(t.filePath("a.md"));
        QFile::rename(t.filePath("tmp"), t.filePath("a.md"));
        ESPERAR(s.ed().texto() == "sustituida");
        poner(t.filePath("a.md"), "otra vez");
        ESPERAR(s.ed().texto() == "otra vez");
        // Aparece una nota nueva y desaparece otra.
        poner(t.filePath("sub/n.md"), "[[a]]");
        ESPERAR(s.boveda.notaDe("sub/n.md") >= 0);
        poner(t.filePath("sub/m.md"), "x");
        ESPERAR(s.boveda.notaDe("sub/m.md") >= 0);
        QFile::remove(t.filePath("sub/n.md"));
        ESPERAR(s.boveda.notaDe("sub/n.md") < 0);
        VER(s.boveda.rutaDe(s.boveda.notaActual()) == "a.md");
    }
    // Conflicto: cambian los dos. Nada se escribe hasta elegir; la versión descartada queda en el historial.
    for (int caso = 0; caso < 4; ++caso) {
        QTemporaryDir t;
        poner(t.filePath("a.md"), "base\n");
        Caso s(t.path());
        s.abrir("a.md");
        s.escribir("mio");
        poner(t.filePath("a.md"), "base\nsuyo");
        VER(!s.ed().guardar() && s.ed().conflicto());
        QTest::qWait(1500);
        VER(ver(t.filePath("a.md")) == "base\nsuyo" && s.ed().texto() == "base\nmio" && !s.ed().dejar());
        s.ed().prepararConflicto();
        VER(s.ed().diferencias()->cuantas() == 3);
        const auto enHistorial = [&](const QString &x) {
            s.ed().cargarVersiones();
            for (int i = 0; i < s.ed().versiones()->cuantas(); ++i)
                if (s.ed().textoDeVersion(i) == x)
                    return true;
            return false;
        };
        if (caso == 0) {
            VER(s.ed().quedarseLaMia() && ver(t.filePath("a.md")) == "base\nmio" && enHistorial("base\nsuyo"));
        } else if (caso == 1) {
            s.ed().quedarseLaDelDisco();
            VER(s.ed().texto() == "base\nsuyo" && ver(t.filePath("a.md")) == "base\nsuyo" && enHistorial("base\nmio"));
        } else if (caso == 2) {
            const QString otra = s.ed().guardarAparte();
            VER(!otra.isEmpty() && ver(t.filePath(otra)) == "base\nmio" && ver(t.filePath("a.md")) == "base\nsuyo");
        } else { // el otro programa vuelve atrás: se guarda lo de aquí
            poner(t.filePath("a.md"), "base\n");
            ESPERAR(!s.ed().sinGuardar());
            VER(ver(t.filePath("a.md")) == "base\nmio");
        }
        VER(!s.ed().conflicto() && !s.ed().sinGuardar());
        s.escribir("+");
        VER(s.ed().guardar());
    }
    { // El programa se cierra a lo bruto en pleno conflicto: el texto vuelve al abrir la nota.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "base");
        {
            Caso s(t.path());
            s.abrir("a.md");
            s.escribir(" mio");
            poner(t.filePath("a.md"), "base suyo");
            VER(!s.ed().guardar());
        }
        Caso s(t.path());
        VER(s.boveda.pendientes() == QStringList{"a.md"});
        s.abrir("a.md");
        VER(s.ed().conflicto() && s.ed().texto() == "base mio" && !s.ed().guardar());
        QTest::qWait(1300);
        VER(ver(t.filePath("a.md")) == "base suyo");
        VER(s.ed().quedarseLaMia() && ver(t.filePath("a.md")) == "base mio" && s.boveda.pendientes().isEmpty());
        VER(!s.ed().conflicto());
    }
    { // Borrada desde fuera y bóveda desconectada.
        QTemporaryDir t;
        const QString b = t.filePath("boveda");
        poner(b + "/a.md", "uno");
        poner(b + "/z.md", "zeta");
        Caso s(b);
        s.abrir("a.md");
        s.escribir("X");
        QFile::remove(b + "/a.md");
        VER(!s.ed().guardar() && s.ed().borradaFuera() && !QFile::exists(b + "/a.md"));
        VER(s.ed().quedarseLaMia() && ver(b + "/a.md") == "unoX");
        ESPERAR(s.boveda.notaActual() >= 0);
        s.escribir("Y");
        QDir().rename(b, b + "-fuera");
        VER(!s.ed().guardar() && !s.ed().borradaFuera() && !QFile::exists(b));
        s.boveda.refrescar();
        ESPERAR(!s.boveda.aviso().isEmpty());
        VER(s.boveda.notas()->cuantas() == 2 && s.ed().texto() == "unoXY");
        QDir().rename(b + "-fuera", b);
        VER(s.ed().guardar() && ver(b + "/a.md") == "unoXY");
        s.boveda.refrescar();
        ESPERAR(s.boveda.aviso().isEmpty());
    }
    { // Carpeta protegida: avisa, no pierde el texto y se recupera al quitar la protección.
        QTemporaryDir t;
        poner(t.filePath("p/a.md"), "uno");
        poner(t.filePath("q/b.md"), "dos");
        Caso s(t.path());
        s.abrir("p/a.md");
        QFile::setPermissions(t.filePath("p"), QFile::ReadOwner | QFile::ExeOwner);
        if (!QFileInfo(t.filePath("p")).isWritable()) {
            s.escribir("X");
            VER(!s.ed().guardar() && !s.ed().error().isEmpty() && ver(t.filePath("p/a.md")) == "uno");
            VER(s.ed().aparcar() && s.ed().dejar() && s.sesion.cerrar(0) && s.sesion.cuantas() == 0);
            QFile::setPermissions(t.filePath("p"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            s.abrir("p/a.md");
            VER(s.ed().texto() == "unoX" && s.ed().quedarseLaMia() && ver(t.filePath("p/a.md")) == "unoX");
            QFile::setPermissions(t.filePath("q"), QFile::Permissions{});
            s.boveda.refrescar();
            ESPERAR(s.boveda.aviso().contains("q/"));
            QFile::setPermissions(t.filePath("q"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        } else {
            std::printf("(sin probar permisos: se ejecuta como administrador)\n");
        }
    }
    { // Sin guardado automático.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "uno");
        Caso s(t.path());
        s.sesion.ponerAutomatico(false);
        s.abrir("a.md");
        s.escribir("X");
        QTest::qWait(1500);
        VER(ver(t.filePath("a.md")) == "uno" && s.ed().sinGuardar() && !s.ed().dejar() && !s.ed().conflicto());
        VER(s.ed().guardar() && ver(t.filePath("a.md")) == "unoX" && s.ed().dejar());
        s.escribir("Y");
        s.ed().descartar();
        VER(ver(t.filePath("a.md")) == "unoX" && s.ed().dejar());
        s.sesion.ponerAutomatico(true);
    }
    { // Crear, renombrar con enlaces, mover y borrar.
        QTemporaryDir t;
        poner(t.filePath("Nota.md"), "yo misma: [[Nota]]");
        poner(t.filePath("b.md"), "[[Nota]] y [[nota#x|z]]\r\n");
        poner(t.filePath("C/c.md"), "[t](../Nota.md)");
        poner(t.filePath("d.md"), "nada");
        Caso s(t.path());
        QString creada;
        QObject::connect(&s.boveda, &Boveda::notaCreada, [&](const QString &r) { creada = r; });
        VER(!s.boveda.crear("nota").isEmpty() && !s.boveda.crear("  ").isEmpty()); // choca con «Nota»
        VER(s.boveda.crear("X/Nueva: una").isEmpty());
        ESPERAR(creada == "X/Nueva una.md" && s.boveda.notaDe(creada) >= 0);
        s.abrir("Nota.md");
        s.escribir(" editada");
        const auto fecha = QFileInfo(t.filePath("d.md")).lastModified();
        VER(!s.boveda.mudar("Nota.md", "D").isEmpty() && !s.boveda.mudar("Nota.md", "Nota").isEmpty());
        VER(s.boveda.prepararMudanza("Nota.md", "Arch/Otra").isEmpty() && s.boveda.afectadas()->cuantas() == 3);
        VER(ver(t.filePath("b.md")).startsWith("[[Nota]]")); // de momento, nada
        VER(s.boveda.mudar("Nota.md", "Arch/Otra").isEmpty());
        VER(!QFile::exists(t.filePath("Nota.md")) && ver(t.filePath("Arch/Otra.md")) == "yo misma: [[Otra]] editada");
        VER(ver(t.filePath("b.md")) == "[[Otra]] y [[Otra#x|z]]\r\n" && ver(t.filePath("C/c.md")) == "[t](../Arch/Otra.md)");
        VER(QFileInfo(t.filePath("d.md")).lastModified() == fecha);
        ESPERAR(s.ed().texto().startsWith("yo misma: [[Otra]]"));
        VER(s.ed().ruta() == "Arch/Otra.md" && s.ed().texto() == "yo misma: [[Otra]] editada" && !s.ed().sinGuardar());
        ESPERAR(s.boveda.notaActual() >= 0 && s.boveda.resumenDe("Arch/Otra.md").value("enlazan").toInt() == 2);
        VER(s.boveda.mudar("Arch/Otra.md", "Arch/otra").isEmpty() && QFile::exists(t.filePath("Arch/otra.md"))); // solo mayúsculas
        ESPERAR(s.boveda.notaActual() >= 0);
        const QString e = s.boveda.borrar("Arch/otra.md");
        if (e == "sin papelera") {
            VER(QFile::exists(t.filePath("Arch/otra.md")));
            VER(s.boveda.borrar("Arch/otra.md", true).isEmpty());
        } else {
            VER(e.isEmpty());
        }
        VER(!QFile::exists(t.filePath("Arch/otra.md")) && !s.ed().abierta());
        ESPERAR(s.boveda.notaDe("Arch/otra.md") < 0);
        // Recreada con el mismo nombre, su historial sigue ahí.
        poner(t.filePath("Arch/otra.md"), "");
        ESPERAR(s.boveda.notaDe("Arch/otra.md") >= 0);
        s.abrir("Arch/otra.md");
        s.ed().cargarVersiones();
        VER(s.ed().textoDeVersion(0).endsWith("editada"));
    }
    { // Pestañas: sustituir, abrir aparte, atrás y adelante, duplicar, cerrar, reabrir y restaurar.
        QTemporaryDir t;
        for (const char *n : {"a", "b", "c", "d"})
            poner(t.filePath(QString("%1.md").arg(n)), QByteArray(n) + "\n" + QByteArray("linea\n").repeated(200));
        {
            Caso s(t.path());
            s.abrir("a.md");
            s.vista()->setProperty("cursorPosition", 50);
            s.abrir("b.md");
            VER(s.sesion.cuantas() == 1 && s.sesion.puedeAtras() && s.sesion.documentos()->rowCount() == 1);
            s.sesion.navegar(-1);
            VER(s.ed().ruta() == "a.md" && s.vista()->property("cursorPosition").toInt() == 50 && s.sesion.puedeAdelante());
            s.sesion.navegar(1);
            VER(s.ed().ruta() == "b.md");
            s.abrir("c.md", true);
            VER(s.sesion.cuantas() == 2 && s.sesion.activa() == 1 && s.sesion.documentos()->rowCount() == 2);
            s.abrir("b.md"); // ya está abierta: va a su pestaña
            VER(s.sesion.cuantas() == 2 && s.sesion.activa() == 0);
            // La misma nota en dos pestañas: un solo texto, cada una con su cursor.
            s.vista()->setProperty("cursorPosition", 10);
            s.sesion.duplicar();
            s.vista()->setProperty("cursorPosition", 90);
            s.escribir("compartido");
            VER(s.sesion.cuantas() == 3 && s.sesion.documentos()->rowCount() == 2);
            s.sesion.activar(0);
            VER(s.ed().texto().endsWith("compartido") && s.vista()->property("cursorPosition").toInt() == 10);
            s.sesion.activar(1);
            VER(s.vista()->property("cursorPosition").toInt() == 90);
            VER(s.sesion.cerrar(1) && s.sesion.documentos()->rowCount() == 2 && s.sesion.documentos()->de("b.md")->sinGuardar());
            VER(s.sesion.cerrar(0) && s.sesion.documentos()->rowCount() == 1); // la última: guarda y se va
            VER(ver(t.filePath("b.md")).endsWith("compartido"));
            s.sesion.reabrir();
            VER(s.ed().ruta() == "b.md" && s.sesion.cuantas() == 2);
            s.abrir("d.md", true);
            s.sesion.mover(2, 0);
            VER(s.sesion.activa() == 0 && s.ed().ruta() == "d.md");
            s.sesion.siguiente(-1);
            VER(s.sesion.activa() == 2);
            s.sesion.siguiente(1);
            VER(s.sesion.activa() == 0);
            s.vista()->setProperty("cursorPosition", 33);
            s.sesion.apuntar();
        }
        QFile::remove(t.filePath("c.md"));
        Caso s(t.path());
        VER(s.sesion.cuantas() == 2 && s.ed().ruta() == "d.md" && s.vista()->property("cursorPosition").toInt() == 33);
        VER(s.sesion.documentos()->rowCount() == 1); // la otra no se lee hasta ir a ella
        // Una nota en conflicto no se sustituye ni se cierra: la nueva se abre aparte.
        s.escribir("mio");
        poner(t.filePath("d.md"), "suyo");
        const int n = s.sesion.cuantas();
        s.abrir("a.md");
        VER(s.sesion.cuantas() == n + 1 && s.ed().ruta() == "a.md");
        VER(s.sesion.atascada() == "d.md" && !s.boveda.mudar("a.md", "z").isEmpty() && QFile::exists(t.filePath("a.md")));
        s.sesion.irA("d.md");
        VER(s.ed().conflicto() && s.ed().texto().endsWith("mio") && !s.sesion.cerrar(s.sesion.activa()) && ver(t.filePath("d.md")) == "suyo");
        s.ed().descartar();
        VER(s.ed().texto() == "suyo" && s.sesion.cerrar(s.sesion.activa()));
    }
    { // Varias notas abiertas a la vez: cada una se guarda en su archivo y se vigila la que no se ve.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "a");
        poner(t.filePath("b.md"), "b");
        Caso s(t.path());
        s.abrir("a.md");
        s.escribir("1");
        s.abrir("b.md", true);
        s.escribir("2");
        ESPERAR(ver(t.filePath("a.md")) == "a1" && ver(t.filePath("b.md")) == "b2");
        poner(t.filePath("a.md"), "cambio fuera");
        ESPERAR(s.sesion.documentos()->de("a.md")->texto() == "cambio fuera");
        VER(s.ed().texto() == "b2" && !s.ed().sinGuardar());
    }
    { // Carpetas: árbol, crear, mover con lo que llevan dentro, borrar y recuperar.
        QTemporaryDir t;
        poner(t.filePath("A/uno.md"), "[[dos]] ![](img/f.png)");
        poner(t.filePath("A/B/dos.md"), "[u](../uno.md)");
        poner(t.filePath("A/img/f.png"), "png");
        poner(t.filePath("fuera.md"), "[[A/uno]] ![[A/img/f.png]]");
        poner(t.filePath(".doctext/x.md"), "oculta");
        Caso s(t.path());
        Arbol *arbol = s.boveda.arbol();
        VER(arbol->rowCount() == 2); // A y fuera
        arbol->alternar("A");
        VER(arbol->rowCount() == 5 && arbol->mostrar("A/B/dos.md") == 2);
        VER(!s.boveda.crearCarpeta("a").isEmpty() && s.boveda.crearCarpeta("Vacía/Honda").isEmpty());
        ESPERAR(arbol->mostrar("Vacía/Honda") >= 0);
        s.abrir("A/uno.md");
        s.escribir(" editada");
        VER(!s.boveda.mudar("A", "A/B/A").isEmpty() && !s.boveda.mudar("A", "vacía").isEmpty());
        VER(s.boveda.prepararMudanza("A", "Z/Nueva").isEmpty() && s.boveda.afectadas()->cuantas() == 1);
        VER(s.boveda.mudar("A", "Z/Nueva").isEmpty());
        VER(ver(t.filePath("Z/Nueva/uno.md")) == "[[dos]] ![](img/f.png) editada" && ver(t.filePath("Z/Nueva/img/f.png")) == "png");
        VER(ver(t.filePath("fuera.md")) == "[[Z/Nueva/uno]] ![[Z/Nueva/img/f.png]]" && ver(t.filePath("Z/Nueva/B/dos.md")) == "[u](../uno.md)");
        VER(!QFileInfo::exists(t.filePath("A")) && s.ed().ruta() == "Z/Nueva/uno.md");
        ESPERAR(s.boveda.notaActual() >= 0);
        s.escribir("!");
        VER(s.ed().guardar() && ver(t.filePath("Z/Nueva/uno.md")).endsWith("editada!"));
        const auto r = s.boveda.resumenDe("Z");
        VER(r["notas"].toInt() == 2 && r["otros"].toInt() == 1 && r["enlazan"].toInt() == 1 && r["carpeta"].toBool());
        if (s.boveda.borrar("Z") == "sin papelera") {
            VER(QFile::exists(t.filePath("Z/Nueva/img/f.png")));
            VER(s.boveda.borrar("Z", true).isEmpty());
        }
        VER(!QFileInfo::exists(t.filePath("Z")) && s.sesion.cuantas() == 0);
        ESPERAR(s.boveda.notaDe("Z/Nueva/uno.md") < 0);
        s.boveda.cargarBorradas();
        VER(s.boveda.borradas()->cuantas() == 2);
        int cual = s.boveda.textoDeBorrada(0).endsWith("editada!") ? 0 : 1;
        VER(s.boveda.recuperarBorrada(cual).isEmpty() && ver(t.filePath("Z/Nueva/uno.md")).endsWith("editada!"));
        ESPERAR(s.boveda.notaDe("Z/Nueva/uno.md") >= 0);
        VER(!s.boveda.borrar("").isEmpty() && !s.boveda.borrar("../").isEmpty() && QFile::exists(t.filePath("fuera.md")));
        VER(ver(t.filePath(".doctext/x.md")) == "oculta");
    }
    std::printf("%d comprobaciones, %d fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
