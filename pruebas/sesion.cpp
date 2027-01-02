// Pruebas de una sesión entera con un editor de verdad: guardar, cambios desde fuera, conflictos y operaciones.
#include "red.h"
#include "boveda.h"
#include "externos.h"
#include "notasdoc.h"
#include "panelanotaciones.h"
#include "vistaanotaciones.h"
#include "texto.h"

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QMap>
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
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

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <cstdlib>
#include <functional>

static int fallos = 0, hechas = 0;
static volatile int por = 0; // si se rompe, por dónde iba
static void roto(int) { std::fprintf(stderr, "ROTO tras la linea %d\n", int(por)); std::_Exit(3); }
static void vigilar() // si se queda parado, que diga dónde
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(240)); std::fprintf(stderr, "PARADO tras la linea %d\n", int(por)); std::_Exit(4); }).detach();
}
#define VER(x) do { por = __LINE__; ++hechas; if (!(x)) { ++fallos; std::printf("MAL linea %d  %s\n", __LINE__, #x); } } while (0)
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
        model: raiz.sesion.vistas
        Flickable {
            id: zona
            required property var vista
            width: 400; height: 300
            contentHeight: texto.height
            TextEdit { id: texto; width: 400; textFormat: TextEdit.PlainText; font.pixelSize: 17; wrapMode: TextEdit.Wrap }
            Component.onCompleted: raiz.sesion.conectar(vista, texto, zona)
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
    int etiquetas() // las de la bóveda: la cuenta de la última sección
    {
        boveda.verFicha(Boveda::Etiquetas, {});
        const Lista *l = boveda.ficha();
        int n = -1;
        for (int i = 0; i < l->cuantas(); ++i)
            if (l->data(l->index(i), Lista::Tipo) == "seccion")
                n = l->data(l->index(i), Lista::Detalle).toInt();
        return n;
    }
    QStringList deLaNota() // «#etiqueta veces» de la primera sección, y su cuenta delante
    {
        boveda.verFicha(Boveda::Etiquetas, {});
        const Lista *l = boveda.ficha();
        QStringList r;
        for (int i = 0, secciones = 0; i < l->cuantas(); ++i) {
            const QString tipo = l->data(l->index(i), Lista::Tipo).toString(), detalle = l->data(l->index(i), Lista::Detalle).toString();
            if (tipo == "seccion" && ++secciones > 1)
                break;
            r += tipo == "seccion" ? detalle : tipo == "etiqueta" ? l->data(l->index(i), Lista::Titulo).toString() + ' ' + detalle : QString();
        }
        r.removeAll(QString());
        return r;
    }
    QString enLaBoveda(const QString &etiqueta) // en cuántas notas
    {
        boveda.verFicha(Boveda::Etiquetas, {});
        const Lista *l = boveda.ficha();
        for (int i = l->cuantas() - 1; i >= 0; --i)
            if (l->data(l->index(i), Lista::Titulo).toString() == etiqueta)
                return l->data(l->index(i), Lista::Detalle).toString();
        return {};
    }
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
    vigilar();
    std::signal(SIGSEGV, roto);
    std::signal(SIGABRT, roto);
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
        VER(s.ed().guardar() && s.etiquetas() == 2);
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
        s.boveda.filtrarRapida({});
        VER(s.boveda.rapida()->cuantas() == 2 && s.ed().texto() == "unoXY");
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
        VER(s.sesion.atascada() == "d.md" && !s.boveda.mudar("d.md", "z").isEmpty() && QFile::exists(t.filePath("d.md")));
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
    { // «Mover a…»: las carpetas se buscan; si no existe, se crea al mover.
        QTemporaryDir t;
        poner(t.filePath("A/uno.md"), "[[dos]]");
        poner(t.filePath("A/B/dos.md"), "x");
        poner(t.filePath("Cosas/tres.md"), "y");
        Caso s(t.path());
        const auto donde = [&](const QString &texto, const QString &ruta) {
            s.boveda.filtrarMover(texto, ruta);
            QStringList r;
            for (int i = 0; i < s.boveda.carpetasMover()->cuantas(); ++i)
                r += s.boveda.carpetaMover(i);
            return r;
        };
        VER(donde("", "A/uno.md") == QStringList({"", "A/B", "Cosas"})); // ni la suya
        VER(donde("", "A") == QStringList({"Cosas"}));                   // ni ella, ni lo de dentro, ni donde ya está
        VER(donde("cos", "A/uno.md") == QStringList({"Cosas", "cos"}));  // la hallada, y crear «cos»
        VER(donde("cosas/", "A/uno.md") == QStringList({"Cosas"}));
        VER(donde("Nueva/Honda", "A/uno.md") == QStringList({"Nueva/Honda"}));
        VER(donde("A/Dentro", "A").isEmpty());
        VER(s.boveda.prepararMudanza("A/uno.md", "Nueva/Honda/uno.md").isEmpty() && s.boveda.mudar("A/uno.md", "Nueva/Honda/uno.md").isEmpty());
        VER(QFile::exists(t.filePath("Nueva/Honda/uno.md")) && !QFile::exists(t.filePath("A/uno.md")));
    }
    { // En el móvil: una bóveda con solo «.doctext», y la agenda abierta desde fuera.
        QTemporaryDir t, fuera;
        poner(t.filePath(".doctext/etiquetas.md"), "- #-CENTRO\n");
        poner(t.filePath(".doctext/personas.md"), "| Nombre | Centro |\n| --- | --- |\n| Ana Prueba | Uno |\n");
        poner(fuera.filePath("agenda.md"), "# Agenda\n");
        Caso s(t.path());
        VER(s.boveda.abrirExterna(fuera.filePath("agenda.md")).isEmpty());
        QTextDocument doc;
        const auto hay = [&](const QString &antes, const QString &cual) {
            Contexto c;
            c.antes = antes;
            for (const Sugerencia &x : s.boveda.sugerencias(c, {}, &doc).lista)
                if (x.texto.contains(cual))
                    return true;
            return false;
        };
        VER(hay("x #CEN", "#-CENTRO"));
        VER(hay("x @Ana", "Ana Prueba"));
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
        for (const QString &r : {QString(), QString("../"), QString(".."), QString("."), QString("./"), QString("Z/.."), QString("Z/../.."), QString("../x"), QString("/tmp"), t.path()})
            for (bool siempre : {false, true}) {
                const QString e = s.boveda.borrar(r, siempre);
                VER(!e.isEmpty() && e != "sin papelera" && QFile::exists(t.filePath("fuera.md")));
            }
        VER( QFile::exists(t.filePath("fuera.md")));
        VER(ver(t.filePath(".doctext/x.md")) == "oculta");
    }
    { // Mover: a carpetas de nombre raro (sin crear otra), y deshacer dejando todo igual.
        QTemporaryDir t;
#ifdef Q_OS_WIN // aquí no valen ni «|» ni «:» ni acabar en punto
        const QString r1 = "│█│ 06 RECURSOS - VIBE CODING", r2 = "│█│ 07  AUTO uno", rara = "! ≡ 01  a-b";
#else
        const QString r1 = "│█│ 06 RECURSOS | VIBE CODING", r2 = "│█│ 07  AUTO: uno.", rara = "! ≡ 01  a|b";
#endif
        poner(t.filePath(rara + ".md"), "[[dos]] [x](R/dos.md)");
        poner(t.filePath("R/dos.md"), ("[[" + rara + "]] ![](img.png)").toUtf8());
        poner(t.filePath("R/img.png"), "png");
        poner(t.filePath("tres.md"), "[a](R/dos.md) y [[R/dos]]\r\nfin\r\n");
        poner(t.filePath(r1 + "/x.md"), "x");
        poner(t.filePath(r2 + "/B/y.md"), "y");
        const auto foto = [&] {
            QMap<QString, QByteArray> f;
            QDirIterator it(t.path(), QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString a = it.next();
                f.insert(a.mid(t.path().size() + 1), it.fileInfo().isDir() ? QByteArray("<dir>") : ver(a));
            }
            return f;
        };
        const auto antes = foto();
        QStringList vistas, mudadas;
        Caso s(t.path());
        QObject::connect(&s.boveda, &Boveda::aparecida, [&](const QString &r) { vistas += r; });
        QObject::connect(&s.boveda, &Boveda::mudada, [&](const QString &, const QString &r, const QString &) { mudadas += r; });
        VER(!s.boveda.puedeDeshacer() && !s.boveda.deshacerMudanza().isEmpty());
        const std::pair<QString, QString> viajes[] = {
            {rara + ".md", r1 + "/" + rara + ".md"}, {rara + ".md", r2 + "/B/" + rara + ".md"}, {"R/dos.md", r2 + "/dos.md"},
            {"R", r1 + "/R"}, {r2, "R/" + r2}, {"tres.md", "Nueva/Otra/tres.md"}, {r1, "Limpio"}};
        for (const auto &[desde, hasta] : viajes) {
            const QString e = s.boveda.mudar(desde, hasta);
            VER(e.isEmpty() && !mudadas.isEmpty() && mudadas.last() == hasta && !QFileInfo::exists(t.filePath(desde)) && QFileInfo::exists(t.filePath(hasta)));
            if (hasta != "Nueva/Otra/tres.md")
                VER(foto().size() == antes.size()); // ni carpetas ni archivos de más
            ESPERAR(vistas.contains(hasta));
            VER(s.boveda.arbol()->mostrar(hasta) >= 0);
            VER(s.boveda.puedeDeshacer() && s.boveda.deshacerMudanza().isEmpty() && !s.boveda.puedeDeshacer());
            VER(foto() == antes);
            ESPERAR(!vistas.isEmpty() && vistas.last() == desde);
        }
        // Lo que se ha tocado después de mover no se pisa al deshacer.
        VER(s.boveda.mudar("R/dos.md", "dos.md").isEmpty());
        poner(t.filePath("tres.md"), "otra cosa [[dos]]");
        VER(s.boveda.deshacerMudanza().isEmpty() && ver(t.filePath("tres.md")).startsWith("otra cosa"));
        ESPERAR(s.boveda.notaDe("R/dos.md") >= 0);
        // Crear dentro: la carpeta se respeta, el nombre nuevo se limpia y las mayúsculas no crean otra.
        VER(s.boveda.crear(r1 + "/nue|va").isEmpty() && QFile::exists(t.filePath(r1 + "/nue va.md")));
        ESPERAR(!vistas.isEmpty() && vistas.last() == r1 + "/nue va.md");
        VER(s.boveda.crear("r/cuatro").isEmpty() && QFile::exists(t.filePath("R/cuatro.md")) && !QDir(t.path()).entryList().contains("r"));
        ESPERAR(s.boveda.notaDe("R/cuatro.md") >= 0);
        VER(s.boveda.crearCarpeta(r2 + "/Sub").isEmpty() && QFileInfo(t.filePath(r2 + "/Sub")).isDir());
        ESPERAR(!vistas.isEmpty() && vistas.last() == r2 + "/Sub");
        VER(s.boveda.crear("../fuera").isEmpty() && QFile::exists(t.filePath("fuera.md")));
        ESPERAR(s.boveda.notaDe("fuera.md") >= 0);
    }
    { // Paneles: la misma nota en dos, deshacer desde cualquiera, llevar pestañas, y todo igual al volver a abrir.
        QTemporaryDir t;
        for (const char *n : {"a", "b", "c", "d"})
            poner(t.filePath(QString(n) + ".md"), QByteArray(n) + " uno\ndos\n" + QByteArray(3000, 'x') + "\n");
        const auto grupos = [](Caso &s) { return s.sesion.listaGrupos(); };
        const auto texto = [](Caso &s, int i) { // el que enseña ese panel
            for (int k = 0; k < s.sesion.vistas()->cuantos(); ++k)
                if (auto *v = s.sesion.vistas()->data(s.sesion.vistas()->index(k), 0).value<QObject *>(); qobject_cast<VistaNota *>(v)->grupo() == s.sesion.listaGrupos()[i])
                    return v;
            return static_cast<QObject *>(nullptr);
        };
        {
            Caso s(t.path());
            QHash<QObject *, QQuickItem *> textos;
            const auto buscar = [&] {
                textos.clear();
                std::function<void(QQuickItem *)> ir = [&](QQuickItem *i) {
                    if (i->property("vista").isValid())
                        for (QQuickItem *h : i->findChildren<QQuickItem *>())
                            if (h->property("textDocument").isValid())
                                textos.insert(i->property("vista").value<QObject *>(), h);
                    for (QQuickItem *h : i->childItems())
                        ir(h);
                };
                ir(qobject_cast<QQuickItem *>(s.interfaz.get()));
            };
            const auto doc = [&](int i) { buscar(); return textos.value(texto(s, i))->property("textDocument").value<QQuickTextDocument *>()->textDocument(); };
            s.abrir("a.md");
            s.sesion.dividir(nullptr, 1);
            VER(grupos(s).size() == 2 && s.sesion.grupo() == grupos(s)[1] && s.sesion.vistas()->cuantos() == 2 && s.sesion.documentos()->rowCount() == 1);
            VER(doc(0) != doc(1) && doc(0)->toRawText() == doc(1)->toRawText());
            QTextCursor(doc(1)).insertText("Z");
            QTextCursor(doc(1)).insertText("Y\n");
            VER(s.ed().sinGuardar() && s.ed().texto().startsWith("Y\nZa uno") && doc(0)->toRawText() == doc(1)->toRawText());
            // Al azar en los dos: siempre iguales.
            std::srand(7);
            for (int k = 0; k < 400; ++k) {
                QTextCursor c(doc(k % 2));
                const int n = doc(0)->characterCount() - 1, p = std::rand() % (n + 1);
                c.setPosition(p);
                if (std::rand() % 3 == 0)
                    c.setPosition(qMin(n, p + std::rand() % 40), QTextCursor::KeepAnchor);
                c.insertText(std::rand() % 4 ? QStringLiteral("ñ😀\nk") : QString());
                if (doc(0)->toRawText() != doc(1)->toRawText()) { VER(!"distintos"); break; }
            }
            VER(s.ed().texto().size() == doc(1)->characterCount() - 1);
            while (s.ed().deshacer() >= 0) {}
            VER(s.ed().texto() == ver(t.filePath("a.md")) && doc(0)->toRawText() == doc(1)->toRawText());
            VER(s.ed().deshacer(true) >= 0 && s.ed().texto() != ver(t.filePath("a.md")));
            s.ed().deshacer();
            // Recargar del disco llega a los dos.
            VER(s.ed().guardar());
            poner(t.filePath("a.md"), "de fuera");
            ESPERAR(doc(0)->toRawText() == "de fuera" && doc(1)->toRawText() == "de fuera");
            // Cerrar el panel de la vista principal: la otra sigue, con su historia.
            QTextCursor(doc(1)).insertText("mas ");
            s.sesion.enfocar(grupos(s)[0]);
            VER(s.sesion.cerrar(0) && grupos(s).size() == 1 && s.sesion.vistas()->cuantos() == 1 && s.ed().texto() == "mas de fuera");
            VER(s.ed().deshacer() >= 0 && s.ed().texto() == "de fuera");
            // Dividir llevándose una pestaña, abajo; y otra vez a la derecha.
            s.abrir("b.md", true);
            s.abrir("c.md", true);
            s.sesion.dividir(s.sesion.grupo(), 3, s.sesion.grupo(), 1);
            VER(grupos(s).size() == 2 && s.ed().ruta() == "b.md" && s.sesion.cuantas() == 1 && grupos(s)[0]->cuantas() == 2);
            VER(s.sesion.grupo()->zona() == QRectF(0, .5, 1, .5));
            s.sesion.dividir(nullptr, 1);
            VER(grupos(s).size() == 3 && s.sesion.grupo()->zona() == QRectF(.5, .5, .5, .5) && s.sesion.separadores().size() == 2);
            s.sesion.moverSeparador(1, 0.25);
            VER(s.sesion.grupo()->zona() == QRectF(.25, .5, .75, .5));
            s.sesion.moverSeparador(0, -3);
            VER(s.sesion.grupo()->zona().y() > 0.1);
            // Abrir una que está en otro panel lleva a él.
            s.abrir("c.md");
            VER(s.sesion.grupo() == grupos(s)[0] && s.ed().ruta() == "c.md");
            s.abrir("d.md", true);
            s.sesion.llevar(grupos(s)[0], 0, grupos(s)[2], 0); // «a»
            VER(s.ed().ruta() == "a.md" && s.sesion.cuantas() == 2 && s.sesion.activa() == 0 && grupos(s)[0]->cuantas() == 2);
            VER(s.sesion.rutasDe({1}).isEmpty() && s.sesion.rutasDe({0}) == QStringList("a.md")); // «b» sigue en otro panel
            s.sesion.enfocarSiguiente(1);
            VER(s.sesion.grupo() == grupos(s)[0]);
            s.sesion.apuntar();
        }
        {
            Caso s(t.path());
            VER(grupos(s).size() == 3 && s.sesion.grupo() == grupos(s)[0] && grupos(s)[2]->cuantas() == 2 && grupos(s)[2]->actual()->ruta() == "a.md");
            VER(qAbs(grupos(s)[2]->zona().x() - .25) < 1e-6 && s.sesion.documentos()->rowCount() == 3); // solo las que se ven
            // Borrar la nota de un panel lo cierra; juntar deja uno sin repetidas.
            s.boveda.borrar("a.md", true);
            VER(grupos(s).size() == 3 && s.sesion.documentos()->rowCount() == 2);
            s.sesion.juntar();
            VER(grupos(s).size() == 1 && s.sesion.cuantas() == 3 && s.sesion.grupo()->zona() == QRectF(0, 0, 1, 1) && s.sesion.vistas()->cuantos() == s.sesion.documentos()->rowCount());
            s.sesion.llevarAlSiguiente();
            VER(grupos(s).size() == 2 && s.sesion.cuantas() == 1);
            s.boveda.mudar("b.md", "X/be");
            VER(s.boveda.notaDe("X/be.md") >= 0);
            while (s.sesion.cuantas()) s.sesion.cerrar(0);
            VER(grupos(s).size() == 1 && s.sesion.vistas()->cuantos() == 0 && s.sesion.documentos()->rowCount() == 0);
        }
    }
    { // Mover con otras notas sin guardar: solo se para la que lo está.
        QTemporaryDir t;
        poner(t.filePath("Sin.md"), "[[Destino]] y ya");
        poner(t.filePath("Destino.md"), "d");
        poner(t.filePath("Otra.md"), "ver [[Destino]]");
        poner(t.filePath("Car/x.md"), "x");
        Caso s(t.path());
        s.sesion.ponerAutomatico(false);
        s.abrir("Sin.md");
        s.escribir(" cambio");
        s.abrir("Otra.md", true);
        VER(!s.boveda.mudar("Sin.md", "Car/Sin").isEmpty() && QFile::exists(t.filePath("Sin.md")));
        VER(s.boveda.mudar("Destino.md", "Car/Meta").isEmpty() && ver(t.filePath("Otra.md")) == "ver [[Meta]]");
        Editor *sin = s.sesion.documentos()->de("Sin.md");
        VER(sin->texto() == "[[Meta]] y ya cambio" && sin->sinGuardar() && !sin->conflicto() && ver(t.filePath("Sin.md")) == "[[Destino]] y ya");
        VER(s.boveda.deshacerMudanza().isEmpty() && sin->texto() == "[[Destino]] y ya cambio" && ver(t.filePath("Otra.md")) == "ver [[Destino]]");
        VER(s.boveda.mudar("Destino.md", "Car/Meta").isEmpty());
        // Una nota que se ha empezado a escribir después no se pisa al deshacer.
        Editor *otra = s.sesion.documentos()->de("Otra.md");
        s.sesion.irA("Otra.md");
        s.escribir(" y sigo");
        VER(s.boveda.deshacerMudanza().isEmpty() && otra->texto() == "ver [[Destino]] y sigo" && otra->sinGuardar() && !otra->conflicto());
        VER(otra->guardar() && ver(t.filePath("Otra.md")) == "ver [[Destino]] y sigo");
        VER(sin->guardar() && ver(t.filePath("Sin.md")) == "[[Destino]] y ya cambio");
        s.sesion.irA("Sin.md");
        s.escribir("!");
        VER(s.boveda.mudar("Sin.md", "Car/Sin").contains("sin guardar") && s.boveda.mudar("Car", "Coche").isEmpty());
        s.sesion.ponerAutomatico(true);
    }
    { // Archivos de fuera, con otra app de Android de mentira.
        QTemporaryDir t, u;
        poner(t.filePath("Meta.md"), "m");
        const QString b = QFileInfo(t.path()).absoluteFilePath();
        QHash<QString, QByteArray> nube;
        int escrituras = 0;
        bool lee = true, escribe = true, corta = false;
        Externos externos;
        Externos::puente = {[&](const QString &r, QByteArray *d) { if (!lee || !nube.contains(r)) return false; *d = nube.value(r); return true; },
                            [&](const QString &r, const QByteArray &d, QString *e) {
                                ++escrituras;
                                if (!escribe) { *e = "no"; return false; }
                                nube[r] = corta ? d.left(3) : d;
                                return true; }};
        const QString uno = "content://otra.app/1", dos = "content://otra.app/2", tres = "content://otra.app/3";
        nube = {{uno, "# Uno\r\n[[Meta]] #t\r\n"}, {dos, "a;b\n"}, {tres, QByteArray("PK\0\1", 4)}};
        Externos::apuntar(uno, "Uno.md", true);
        Externos::apuntar(dos, "dos.csv", true);
        Externos::apuntar(tres, "cosa.zip", true);
        {
            Caso s(b);
            VER(s.boveda.abrirExterna(uno).isEmpty() && s.ed().externa() && s.ed().titulo() == "Uno" && !s.ed().soloLectura());
            VER(s.boveda.abrirExterna(tres).contains("no es un archivo de texto") && !s.boveda.abrirExterna("content://otra.app/9").isEmpty() && s.sesion.cuantas() == 1);
            ESPERAR(s.boveda.seccionesDe(uno, 1).size() == 1);
            s.escribir("mas");
            VER(s.ed().estado() == "Se guardará al salir");
            QTest::qWait(1300);
            VER(escrituras == 0 && s.ed().sinGuardar()); // escribir no sube nada
            s.sesion.alSalir();
            VER(escrituras == 1 && nube[uno] == "# Uno\r\n[[Meta]] #t\r\nmas" && !s.ed().sinGuardar());
            s.sesion.alSalir();
            VER(escrituras == 1);
            // Otra pestaña; volver a abrirla no la repite.
            VER(s.boveda.abrirExterna(dos).isEmpty() && s.sesion.cuantas() == 2 && s.ed().titulo() == "dos.csv");
            VER(s.boveda.abrirExterna(uno).isEmpty() && s.sesion.cuantas() == 2 && s.ed().ruta() == uno);
            // Cambió por otro lado: no se pisa.
            s.escribir("X");
            nube[uno] = "otra cosa";
            s.sesion.alSalir();
            VER(nube[uno] == "otra cosa" && s.ed().conflicto());
            VER(s.ed().quedarseLaMia() && nube[uno].endsWith("masX"));
            // No deja escribir: el texto queda a salvo, y al poder, se escribe.
            escribe = false;
            s.escribir("Y");
            VER(!s.ed().guardar() && !s.ed().error().isEmpty() && s.ed().sinGuardar());
            escribe = true;
            corta = true; // dice que sí, pero guarda a medias
            VER(!s.ed().guardar() && s.ed().sinGuardar() && !s.ed().conflicto());
            corta = false;
            VER(s.ed().guardar() && nube[uno].endsWith("masXY"));
            // Cambiar de bóveda no cierra lo de fuera.
            poner(u.filePath("Meta.md"), "otra");
            s.boveda.abrir(u.path());
            ESPERAR(s.boveda.ruta() == QFileInfo(u.path()).absoluteFilePath() && s.boveda.estado() == "lista");
            VER(s.sesion.cuantas() == 2 && s.ed().ruta() == uno && s.ed().texto().endsWith("masXY"));
            // Se cierra de golpe con algo sin guardar, y ya no se puede leer.
            s.escribir("Z");
            lee = false;
            s.sesion.alSalir();
        }
        {
            Sesion sesion;
            Boveda boveda(&sesion);
            boveda.abrirSinBoveda();
            VER(boveda.suelta() && boveda.estado() == "lista" && boveda.pendientes() == QStringList(uno) && externos.titulo(uno) == "Uno");
        }
        {
            Caso s(b);
            VER(s.boveda.pendientes().contains(uno));
            s.abrir(uno);
            VER(s.ed().texto().endsWith("masXYZ") && s.ed().borradaFuera() && !s.ed().guardar() && !s.boveda.pendientes().contains(uno));
            s.ed().descartar();
            VER(s.sesion.cerrar(0));
        }
        lee = true;
        { // Una nube lenta: ni abrir ni guardar paran el programa, y cerrar la pestaña no pierde nada.
            const QString lenta = "content://otra.app/lenta", quieta = "content://otra.app/quieta";
            QMutex m;
            QHash<QString, QByteArray> lejos{{lenta, "uno"}, {quieta, "q"}};
            std::atomic_int espera{600}, subidas{0};
            std::atomic_bool falla{false};
            const auto antes = Externos::puente;
            Externos::puente = {[&](const QString &r, QByteArray *d) { QThread::msleep(espera); QMutexLocker l(&m); if (!lejos.contains(r)) return false; *d = lejos.value(r); return true; },
                                [&](const QString &r, const QByteArray &d, QString *e) { QThread::msleep(espera); if (falla) { *e = "no"; return false; } QMutexLocker l(&m); lejos[r] = d; ++subidas; return true; },
                                [&](const QString &r) { return r == lenta; }};
            const auto hay = [&](const QString &r) { QMutexLocker l(&m); return lejos.value(r); };
            const auto pon = [&](const QString &r, const QByteArray &d) { QMutexLocker l(&m); lejos[r] = d; };
            Caso s(b);
            QString llegada, mal = "?";
            QObject::connect(&s.boveda, &Boveda::externaTraida, &s.boveda, [&](const QString &r, const QString &e) { llegada = r; mal = e; });
            QElapsedTimer t;
            t.start();
            VER(s.boveda.abrirExterna(lenta).isEmpty() && s.boveda.trayendo() && t.elapsed() < 500 && s.sesion.cuantas() == 0);
            ESPERAR(llegada == lenta);
            VER(mal.isEmpty() && s.sesion.cuantas() == 1 && s.ed().texto() == "uno");
            VER(!s.ed().soloLectura()); // nadie ha dicho que se pueda escribir: se le ha preguntado a Android
            s.escribir(" dos");
            t.start();
            VER(s.ed().guardar() && t.elapsed() < 500 && s.ed().estado() == "Guardando…" && s.ed().sinGuardar());
            s.escribir(" tres"); // sigue escribiendo mientras sube
            ESPERAR(subidas == 1 && s.ed().estado() == "Se guardará al salir");
            VER(hay(lenta) == "uno dos" && s.ed().texto() == "uno dos tres" && s.ed().sinGuardar() && !s.ed().conflicto());
            VER(s.ed().guardar()); // y dos seguidas: la segunda no toma a la primera por un cambio de fuera
            s.escribir(" cuatro");
            VER(s.ed().guardar());
            ESPERAR(!s.ed().sinGuardar());
            VER(hay(lenta) == "uno dos tres cuatro" && !s.ed().conflicto() && s.ed().estado() == "Guardado" && !s.sesion.entorno()->historialExternas->pendientes().contains(lenta));
            // Cambió por otro lado mientras tanto.
            s.escribir(" mio");
            pon(lenta, "de otro");
            VER(s.ed().guardar());
            ESPERAR(s.ed().conflicto());
            s.ed().prepararConflicto();
            VER(s.ed().diferencias()->rowCount() > 0 && hay(lenta) == "de otro");
            VER(s.ed().quedarseLaMia());
            ESPERAR(!s.ed().sinGuardar());
            VER(hay(lenta).endsWith("cuatro mio") && !s.ed().conflicto());
            s.escribir("!");
            pon(lenta, "otra vez");
            VER(s.ed().guardar());
            ESPERAR(s.ed().conflicto());
            s.ed().quedarseLaDelDisco();
            ESPERAR(s.ed().texto() == "otra vez" && s.ed().estado() == "Guardado");
            // Se cierra la pestaña con la subida en camino.
            s.escribir(" y fin");
            VER(s.sesion.cerrar(0) && s.sesion.cuantas() == 0 && s.sesion.entorno()->historialExternas->pendientes().contains(lenta));
            ESPERAR(hay(lenta) == "otra vez y fin" && !s.sesion.entorno()->historialExternas->pendientes().contains(lenta));
            VER(!s.boveda.pendientes().contains(lenta));
            // Lo mismo, y esta vez falla: queda apuntado y al abrirla sale lo escrito.
            llegada.clear();
            VER(s.boveda.abrirExterna(lenta).isEmpty());
            ESPERAR(llegada == lenta);
            s.escribir(" MAS");
            falla = true;
            VER(s.sesion.cerrar(0));
            ESPERAR(s.boveda.pendientes().contains(lenta));
            falla = false;
            s.sesion.abrir(lenta);
            VER(s.ed().estado() == "Abriendo…" && s.ed().soloLectura());
            ESPERAR(s.ed().conflicto());
            VER(s.ed().texto() == "otra vez y fin MAS" && s.ed().quedarseLaMia());
            ESPERAR(hay(lenta) == "otra vez y fin MAS" && !s.ed().sinGuardar());
            // Sin permiso para escribir y con algo pendiente, que se vea.
            VER(s.sesion.entorno()->historialExternas->ponerRecuperacion(quieta, "q mia"));
            s.sesion.abrir(quieta);
            ESPERAR(s.ed().texto() == "q mia" && s.ed().conflicto());
            s.ed().quedarseLaDelDisco();
            ESPERAR(s.ed().texto() == "q" && s.ed().soloLectura());
            // Los adjuntos de una nube se traen antes, sin parar.
            Externos::apuntar(quieta, "foto.png", false);
            QStringList traidos;
            QObject::connect(&externos, &Externos::adjuntos, &s.boveda, [&](const QStringList &r) { traidos = r; });
            t.start();
            externos.traerAdjuntos({quieta});
            VER(t.elapsed() < 500 && traidos.isEmpty());
            ESPERAR(traidos == QStringList(quieta));
            t.start();
            QString error;
            QTemporaryDir f;
            VER(Externos::copiar(quieta, f.filePath("a/foto.png"), &error) && t.elapsed() < 300 && ver(f.filePath("a/foto.png")) == "q");
            VER(terminarEncargos(5000));
            Externos::puente = antes;
        }
        { // Una línea enorme se sabe; muchas normales, no.
            QTemporaryDir f;
            poner(f.filePath("a.txt"), "corta\n" + QByteArray(600000, 'x'));
            poner(f.filePath("b.txt"), QByteArray("doce letras\n").repeated(60000));
            Caso s(b);
            VER(s.boveda.abrirExterna(f.filePath("a.txt")).isEmpty() && s.ed().lineaEnorme());
            VER(s.boveda.abrirExterna(f.filePath("b.txt")).isEmpty() && !s.ed().lineaEnorme());
        }
        { // Una unidad de red que se desconecta: nada se para más de un momento, y al volver se guarda solo.
            QTemporaryDir f;
            const QString raiz = f.filePath("red");
            QDir().mkpath(raiz + "/Dentro");
            poner(raiz + "/uno.md", "uno");
            poner(raiz + "/dos.md", "dos [[uno]]");
            poner(raiz + "/tres.md", "tres");
            std::atomic_bool parada{false};
            red::prueba.lejos = [&](const QString &r) { return r.startsWith(f.path()); };
            red::prueba.atasco = [&] { while (parada) QThread::msleep(10); };
            {
                Caso s(raiz);
                QObject::connect(&s.boveda, &Boveda::cambioEstado, [] {});
                s.sesion.abrir("uno.md");
                VER(s.ed().texto() == "uno" && !s.ed().soloLectura());
                s.escribir(" a");
                VER(s.ed().guardar() && ver(raiz + "/uno.md") == "uno a");
                QTest::qWait(1200); // lo que quede de mirar la carpeta
                parada = true;
                s.escribir(" b");
                QElapsedTimer t;
                t.start();
                VER(!s.ed().guardar() && t.elapsed() < 2000 && s.ed().sinGuardar() && !s.ed().conflicto() && !s.ed().borradaFuera() && !s.ed().error().isEmpty());
                // Desde aquí ya se sabe que está caída: todo contesta al momento.
                t.start();
                VER(!s.ed().guardar());
                VER(!s.boveda.crear("nueva").isEmpty() && !s.boveda.crearCarpeta("c").isEmpty() && !s.boveda.borrar("tres.md", true).isEmpty() && !s.boveda.mudar("tres.md", "Dentro/tres").isEmpty());
                s.boveda.refrescar();
                s.boveda.buscar("uno");
                s.ed().comprobarDisco();
                VER(!s.ed().borradaFuera());
                VER(!s.boveda.abrirExterna(f.filePath("x.txt")).isEmpty());
                s.sesion.abrir("dos.md", true);
                VER(s.ed().ruta() == "dos.md" && s.ed().soloLectura() && s.ed().texto().isEmpty() && !s.ed().borradaFuera());
                VER(t.elapsed() < 400);
                QTest::qWait(50);
                VER(s.boveda.aviso().contains("no responde"));
                bool hay = false;
                VER(s.sesion.entorno()->historial->recuperacion("uno.md", &hay) == "uno a b" && hay);
                VER(ver(raiz + "/uno.md") == "uno a" && !QFileInfo::exists(raiz + "/nueva.md") && QFileInfo::exists(raiz + "/tres.md"));
                parada = false; // vuelve
                ESPERAR(s.ed().texto() == "dos [[uno]]");
                VER(!s.ed().soloLectura());
                ESPERAR(ver(raiz + "/uno.md") == "uno a b");
                ESPERAR(!s.boveda.aviso().contains("no responde"));
                s.sesion.abrir("uno.md");
                VER(s.ed().texto() == "uno a b" && !s.ed().sinGuardar() && !s.ed().conflicto());
                VER(QDir(raiz).entryList(QDir::Files).size() == 3); // sin restos
                // Mientras no contestaba, otro la ha cambiado: no se pisa.
                parada = true;
                s.escribir(" c");
                VER(!s.ed().guardar());
                poner(raiz + "/uno.md", "de otro");
                parada = false;
                ESPERAR(s.ed().conflicto());
                VER(ver(raiz + "/uno.md") == "de otro");
                s.ed().quedarseLaDelDisco();
                VER(s.ed().texto() == "de otro");
                // Una unidad lenta, pero viva: acaba abriendo y guardando.
                red::prueba.atasco = [] { QThread::msleep(1700); };
                s.sesion.abrir("tres.md");
                ESPERAR(s.ed().ruta() == "tres.md" && s.ed().texto() == "tres" && !s.ed().soloLectura());
                s.escribir(" x");
                for (int i = 0; i < 6 && s.ed().sinGuardar(); ++i) {
                    s.ed().guardar();
                    QTest::qWait(1500);
                }
                VER(ver(raiz + "/tres.md") == "tres x" && !s.ed().conflicto());
                red::prueba.atasco = {};
                ESPERAR(!red::algunaCaida());
            }
            red::prueba = {};
        }
        { // Escribir sin parar: se guarda igual, como mucho cada diez segundos.
            QTemporaryDir f;
            poner(f.filePath("x.txt"), "");
            Caso s(b);
            VER(s.boveda.abrirExterna(f.filePath("x.txt")).isEmpty());
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < 12500 && ver(f.filePath("x.txt")).isEmpty()) {
                s.escribir("a");
                QTest::qWait(300);
            }
            VER(t.elapsed() > 8000 && t.elapsed() < 12500);
            s.ed().guardar();
        }
        {
            // Un archivo del disco: se guarda solo, y si es de la bóveda se abre como nota suya.
            QTemporaryDir f;
            poner(f.filePath("x.txt"), "x");
            Caso s(b);
            VER(s.boveda.abrirExterna(f.filePath("x.txt")).isEmpty() && s.ed().titulo() == "x.txt");
            s.escribir("1");
            ESPERAR(ver(f.filePath("x.txt")) == "x1");
            VER(s.boveda.abrirExterna(b + "/Meta.md").isEmpty() && s.ed().ruta() == "Meta.md" && !s.ed().externa());
            VER(s.boveda.guardarEnBoveda("x.txt", "copia").isEmpty() && ver(b + "/x.md") == "copia" && s.boveda.guardarEnBoveda("Meta.md", "2").isEmpty() && ver(b + "/Meta 2.md") == "2");
            s.sesion.irA(f.filePath("x.txt"));
            QFile::remove(f.filePath("x.txt"));
            s.boveda.refrescar();
            VER(s.ed().borradaFuera());
            s.ed().descartar();
        }
        VER(Externos::rutaReal("content://es.doc.docfilesplus.work/storage/emulated/0/Notas/a%20b.md") == "/storage/emulated/0/Notas/a b.md");
        VER(Externos::rutaReal("content://com.android.externalstorage.documents/document/primary%3ANotas%2Fa.md") == "/storage/emulated/0/Notas/a.md");
        VER(Externos::rutaReal(uno).isEmpty() && esExterna("/a/b.md") && esExterna("C:/a.md") && !esExterna("a/b.md") && !esExterna("a:b.md"));
        Externos::puente = {};
    }
    { // Teclado en el árbol: vecina al borrar y búsqueda por palabras.
        Arbol a;
        a.poner({"│█│ 01 INBOX/n.md", "#-ABIERT---cur---PARAGUAS.md", "z.md"}, {"│█│ 01 INBOX", "│█│ 02 ÁREAS"});
        a.alternar("│█│ 01 INBOX");
        VER(a.rowCount() == 5 && a.vecina("│█│ 01 INBOX") == "│█│ 02 ÁREAS" && a.vecina("│█│ 01 INBOX/n.md") == "│█│ 02 ÁREAS");
        VER(a.vecina(a.rutaEn(4)) == a.rutaEn(3) && a.vecina("no").isEmpty());
        VER(a.rutaEn(a.buscar("par", 0)).endsWith("PARAGUAS.md") && a.buscar("are", 0) == 2 && a.buscar("raguas", 0) == -1 && a.buscar("inb", 3) == 0);
    }
    { // Lo que enseñan el panel derecho y la ruta de arriba.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "# Uno\ntexto [[b]] [[no]]\n## Dos\n### Tres\nx\n## Cuatro\n#eti dos palabras, y-más");
        poner(t.filePath("b.md"), "[[a]]");
        Caso s(t.path());
        s.abrir("a.md");
        ESPERAR(s.boveda.notaActual() >= 0);
        const auto textos = [&] { QStringList l; for (const QVariant &v : s.boveda.seccionesDe("a.md", 4)) l += v.toMap()["texto"].toString(); return l; };
        VER(textos() == QStringList({"Uno", "Dos", "Tres"}) && s.boveda.seccionesDe("a.md", 5).size() == 2);
        s.boveda.verFicha(Boveda::Enlaces, {});
        VER(s.boveda.ficha()->cuantas() == 6); // dos secciones, b y su línea, y dos salientes
        s.boveda.verFicha(Boveda::Enlaces, "zzz");
        VER(s.boveda.ficha()->cuantas() == 4);
        s.boveda.verFicha(Boveda::Esquema, "cua");
        VER(s.boveda.ficha()->cuantas() == 1);
        ESPERAR(s.ed().palabras() == 12 && s.ed().caracteres() == s.ed().texto().size());
        s.escribir(" otra");
        ESPERAR(s.ed().palabras() == 13);
    }
    { // Buscar y reemplazar en toda la bóveda: se ve antes, se quita lo que no, y se deshace entero.
        QTemporaryDir t;
        const QByteArray tabla("| a    | b   |\r\n| ---- | --- |\r\n| hola | 1   |\r\n");
        poner(t.filePath("a.md"), "hola Hola\nhola\n");
        poner(t.filePath("c/b.md"), tabla);
        poner(t.filePath("mezcla.md"), "hola\r\nhola\n");
        poner(t.filePath("latina.md"), "hola a\xf1o\n");
        poner(t.filePath("nada.md"), "adiós");
        Caso s(t.path());
        s.abrir("a.md");
        Reemplazos *r = s.boveda.reemplazos();
        QString dicho;
        bool sePuede = false, mal = false;
        QObject::connect(&s.boveda, &Boveda::cambiosHechos, &s.boveda, [&](const QString &x, bool d, bool f) { dicho = x; sePuede = d; mal = f; });
        const auto buscar = [&](const QString &q, const QString &p, bool caso = false, bool palabra = false, bool regex = false, const QString &carpeta = {}) {
            s.boveda.buscarCambios(q, p, caso, palabra, regex, carpeta);
            ESPERAR(!r->buscando());
        };
        buscar("hola", "buenas tardes");
        VER(r->total() == 4 && r->cuantasNotas() == 4 && r->notas() == 2 && r->marcados() == 4);
        VER(r->data(r->index(0), Reemplazos::Titulo) == "a" && r->data(r->index(1), Reemplazos::Titulo).toString().contains("buenas tardes"));
        buscar("hola", "x", true);
        VER(r->total() == 3);
        buscar("hola", "x", false, false, false, "C");
        VER(r->total() == 1);
        buscar("hol", "x", false, true);
        VER(r->total() == 0);
        buscar("(", "x", false, false, true);
        VER(r->total() == 0 && !r->error().isEmpty());
        VER(s.boveda.aplicarCambios().isEmpty()); // nada: no pasa nada
        ESPERAR(!s.boveda.cambiando());
        VER(!s.boveda.puedeDeshacerCambios());
        buscar("hola", "buenas tardes");
        r->marcar(2); // el segundo de la nota «a»
        VER(r->marcados() == 3 && r->data(r->index(0), Reemplazos::Marca) == 2);
        r->marcar(0);
        VER(r->marcados() == 4);
        r->marcar(0);
        VER(r->marcados() == 1 && r->notas() == 1 && r->data(r->index(0), Reemplazos::Marca) == 0);
        r->marcar(0);
        r->marcar(2);
        VER(s.boveda.aplicarCambios().isEmpty() && s.boveda.cambiando());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("a.md")) == "buenas tardes Hola\nbuenas tardes\n" && s.ed().texto() == "buenas tardes Hola\nbuenas tardes\n" && !s.ed().sinGuardar());
        // La tabla estaba alineada y lo sigue estando, con sus saltos de Windows.
        VER(ver(t.filePath("c/b.md")) == "| a             | b   |\r\n| ------------- | --- |\r\n| buenas tardes | 1   |\r\n");
        VER(ver(t.filePath("mezcla.md")) == "hola\r\nhola\n" && ver(t.filePath("latina.md")) == "hola a\xf1o\n");
        VER(sePuede && mal && dicho.startsWith("3 cambios en 2 notas") && dicho.contains("mezcla") && dicho.contains("latina"));
        VER(s.boveda.puedeDeshacerCambios() && s.boveda.deshacerCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("a.md")) == "hola Hola\nhola\n" && ver(t.filePath("c/b.md")) == tabla && s.ed().texto() == "hola Hola\nhola\n");
        VER(!s.boveda.puedeDeshacerCambios() && !mal);
        // Lo que cambia entre que se ve y se aplica no se toca, y al deshacer tampoco.
        buscar("hola", "x");
        poner(t.filePath("a.md"), "hola, desde fuera\n");
        VER(s.boveda.aplicarCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("a.md")) == "hola, desde fuera\n" && ver(t.filePath("c/b.md")).contains("| x   | 1   |") && dicho.endsWith(", a") && mal);
        poner(t.filePath("c/b.md"), "otra cosa");
        VER(s.boveda.deshacerCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("c/b.md")) == "otra cosa" && mal);
        // Una nota renombrada por medio se deshace en su sitio nuevo.
        poner(t.filePath("c/b.md"), "hola b");
        s.boveda.refrescar();
        ESPERAR(s.ed().texto() == "hola, desde fuera\n");
        buscar("hola", "x");
        VER(s.boveda.aplicarCambios().isEmpty());
        VER(s.boveda.mudar("c/b.md", "c/z").isEmpty() && !s.boveda.cambiando()); // termina antes
        VER(ver(t.filePath("c/z.md")) == "x b");
        VER(s.boveda.deshacerCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("c/z.md")) == "hola b" && ver(t.filePath("a.md")) == "hola, desde fuera\n");
        // Sin guardado automático, la nota a medias se cambia en su pestaña y sigue sin guardar.
        s.sesion.ponerAutomatico(false);
        s.escribir("hola ");
        const QString aMedias = s.ed().texto();
        buscar("hola", "x");
        VER(r->data(r->index(0), Reemplazos::Tipo) == "nota" && r->total() == 3);
        VER(s.boveda.aplicarCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(s.ed().sinGuardar() && !s.ed().texto().contains("hola") && ver(t.filePath("a.md")) == "hola, desde fuera\n" && ver(t.filePath("c/z.md")) == "x b" && dicho.contains("pestaña"));
        VER(s.boveda.deshacerCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(s.ed().sinGuardar() && s.ed().texto() == aMedias && ver(t.filePath("c/z.md")) == "hola b");
        VER(s.ed().guardar());
        s.sesion.ponerAutomatico(true);
        s.boveda.permitirEscribir(false);
        buscar("hola", "x");
        VER(!s.boveda.aplicarCambios().isEmpty() && !s.boveda.deshacerCambios().isEmpty());
    }
    { // El recuento de etiquetas: cada una, una vez, con sus veces; guardar no lo cambia.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "hola #uno\n");
        poner(t.filePath("b.md"), "#Uno #uno y #uno/dos\n");
        poner(t.filePath("c.md"), "nada\n");
        Caso s(t.path());
        s.abrir("b.md");
        VER(s.deLaNota() == QStringList({"2", "#Uno 2", "#uno/dos 1"}));
        VER(s.enLaBoveda("#uno") == "2" || s.enLaBoveda("#Uno") == "2"); // en dos notas, no cuatro veces
        s.abrir("c.md");
        VER(s.deLaNota() == QStringList({"0"}));
        s.escribir("#nueva ");
        QTest::qWait(600);
        for (int i = 0; i < 2; ++i) {
            VER(s.deLaNota() == QStringList({"1", "#nueva 1"}));
            VER(s.ed().guardar());
        }
        VER(s.enLaBoveda("#nueva") == "1");
        s.escribir("#otra #nueva ");
        QTest::qWait(600);
        VER(s.deLaNota().value(0) == "2" && s.deLaNota().contains("#nueva 2") && s.deLaNota().contains("#otra 1"));
        VER(s.ed().guardar() && s.deLaNota().value(0) == "2" && s.enLaBoveda("#nueva") == "1" && s.enLaBoveda("#otra") == "1");
    }
    { // Renombrar una etiqueta.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "---\ntags: [obra, otra]\n---\n#obra y #Obra/uno, no #obras ni `#obra`\n");
        poner(t.filePath("b.md"), "#nueva");
        poner(t.filePath("lista.md"), "---\r\ntitle: x\r\ntags:\r\n  - obra\r\n  - \"#obra/tres\"\r\n---\r\nnada\r\n");
        poner(t.filePath(".doctext/etiquetas.md"), "# Etiquetas\n\n- #obra\n- obra/dos\n- la obra no\n- #otra\n");
        Caso s(t.path());
        s.abrir("a.md");
        Reemplazos *r = s.boveda.renombres();
        VER(s.boveda.hayEtiqueta("#Nueva") && !s.boveda.hayEtiqueta("nuev") && s.boveda.etiquetaEnBase("obra"));
        VER(!s.boveda.buscarEtiqueta("obra", "a b").isEmpty() && !s.boveda.buscarEtiqueta("obra", "123").isEmpty() && s.boveda.buscarEtiqueta("obra", "").isEmpty());
        VER(s.boveda.buscarEtiqueta("obra", "#nueva").isEmpty());
        ESPERAR(!r->buscando());
        VER(r->total() == 5 && r->notas() == 2);
        VER(s.boveda.renombrarEtiqueta("obra", "nueva").isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("a.md")) == "---\ntags: [nueva, otra]\n---\n#nueva y #nueva/uno, no #obras ni `#obra`\n");
        VER(ver(t.filePath(".doctext/etiquetas.md")) == "# Etiquetas\n\n- #nueva\n- nueva/dos\n- la obra no\n- #otra\n");
        VER(ver(t.filePath("lista.md")) == "---\r\ntitle: x\r\ntags:\r\n  - nueva\r\n  - \"#nueva/tres\"\r\n---\r\nnada\r\n");
        VER(!s.boveda.hayEtiqueta("obra") && s.boveda.hayEtiqueta("nueva/uno"));
        VER(s.boveda.deshacerCambios().isEmpty());
        ESPERAR(!s.boveda.cambiando());
        VER(ver(t.filePath("a.md")).contains("#Obra/uno") && ver(t.filePath(".doctext/etiquetas.md")).contains("- obra/dos") && s.boveda.hayEtiqueta("obra"));
    }
    { // Varias bóvedas: cada una con sus pestañas y su permiso.
        QTemporaryDir t, u;
        poner(t.filePath("uno.md"), "1");
        poner(u.filePath("dos.md"), "2");
        Caso s(t.path());
        s.abrir("uno.md");
        s.boveda.abrir(u.path());
        ESPERAR(s.boveda.ruta() == u.path());
        VER(!s.boveda.escribible() && s.sesion.cuantas() == 0);
        VER(s.boveda.bovedas().mid(0, 2) == QStringList({u.path(), t.path()}));
        s.abrir("dos.md");
        QString porque;
        QObject::connect(&s.boveda, &Boveda::sinAbrir, &s.boveda, [&](const QString &x) { porque = x; });
        s.boveda.abrir(t.path() + "/no-existe");
        ESPERAR(!porque.isEmpty());
        VER(s.boveda.ruta() == u.path() && s.boveda.estado() == "lista" && s.ed().ruta() == "dos.md");
        s.boveda.abrir(t.path());
        ESPERAR(s.boveda.ruta() == t.path());
        VER(s.boveda.escribible() && s.ed().ruta() == "uno.md");
        s.boveda.olvidarBoveda(t.path()); // la abierta, no
        s.boveda.olvidarBoveda(u.path());
        VER(s.boveda.bovedas().contains(t.path()) && !s.boveda.bovedas().contains(u.path()));
    }
    { // Enviar un texto a otras notas, y comparar dos.
        QTemporaryDir t;
        poner(t.filePath("de.md"), "x");
        poner(t.filePath("a.md"), "---\nk: v\n---\n\nhola\r\n");
        poner(t.filePath("b.md"), "---\r\nk: v\r\n---\r\nhola\r\n\r\n");
        poner(t.filePath("c.md"), "abierta");
        poner(t.filePath("d.md"), "lat\xedn");
        Caso s(t.path());
        s.abrir("c.md");
        s.abrir("de.md", true);
        QVariantMap r = s.boveda.enviar("\nnuevo\n1\n", {"b.md", "c.md"}, {"Sub/n"}, true);
        VER(r["hechos"].toInt() == 3 && r["fallos"].toStringList().isEmpty());
        VER(ver(t.filePath("b.md")) == "---\r\nk: v\r\n---\r\nhola\r\n\r\nnuevo\r\n1\r\n" && ver(t.filePath("c.md")) == "abierta\n\nnuevo\n1\n" && ver(t.filePath("Sub/n.md")) == "nuevo\n1\n");
        VER(s.boveda.notaDe("Sub/n.md") >= 0);
        r = s.boveda.enviar("p", {"b.md", "d.md", "a.md"}, {"Sub/n"}, false);
        VER(r["hechos"].toInt() == 1 && r["fallos"].toStringList().size() == 3); // latina, saltos mezclados y una que ya existe
        VER(ver(t.filePath("b.md")).startsWith("---\r\nk: v\r\n---\r\np\r\n\r\nhola") && ver(t.filePath("d.md")) == "lat\xedn" && ver(t.filePath("Sub/n.md")) == "nuevo\n1\n");
        s.sesion.ponerAutomatico(false);
        r = s.boveda.enviar("q", {"c.md"}, {}, true);
        VER(r["hechos"].toInt() == 0 && r["fallos"].toStringList().size() == 1 && !ver(t.filePath("c.md")).contains("q"));
        s.sesion.ponerAutomatico(true);
        s.boveda.filtrarDestinos("de", "de.md", true);
        VER(s.boveda.destinos()->cuantas() == 0);
        s.boveda.filtrarDestinos("otra", "de.md", true);
        VER(s.boveda.destinos()->cuantas() == 1 && s.boveda.destinos()->filas().first().tipo == "nueva");
        VER(s.boveda.comparar("a\nb", "a\nb") == 0 && s.boveda.comparacion()->cuantas() == 0);
        VER(s.boveda.comparar("igual\nel perro <come> pan", "igual\nel gato <come> pan\nmás") == 3);
        const auto f = s.boveda.comparacion()->filas();
        VER(f[1].tipo == "mia" && f[1].detalle.contains("<b>perro</b>") && f[1].detalle.contains("&lt;come&gt;") && f[2].detalle.contains("<b>gato</b>") && f[3].detalle.isEmpty());
        s.boveda.permitirEscribir(false);
        VER(s.boveda.enviar("p", {"b.md"}, {"z"}, true)["fallos"].toStringList().size() == 2);
    }
    { // Adjuntos y archivos de texto: en el árbol, moverlos con sus enlaces, borrarlos y adjuntar.
        QTemporaryDir t, fuera;
        poner(t.filePath("Uno/n.md"), "![[foto.png|300]] y ![x](../fotos/foto.png) ![[fotos/foto.png]] [[datos.csv]]\n`![[foto.png]]`\n");
        poner(t.filePath("raiz.md"), "![[foto.png]] [c](Uno/datos.csv)");
        poner(t.filePath("fotos/foto.png"), "PNG");
        poner(t.filePath("fotos/raro.xyz"), "?");
        poner(t.filePath("Uno/datos.csv"), "a;b\n1;2\n");
        Caso s(t.path());
        Arbol *a = s.boveda.arbol();
        a->desplegar("Uno");
        a->desplegar("fotos");
        VER(a->filaDe("Uno/datos.csv") == 3 && a->filaDe("Uno/n.md") == 4 && a->filaDe("fotos/foto.png") == 1 && a->filaDe("fotos/raro.xyz") < 0);
        a->ponerVerAdjuntos(false);
        VER(a->filaDe("fotos/foto.png") < 0 && a->filaDe("Uno/datos.csv") == 2);
        a->ponerVerAdjuntos(true);
        VER(s.boveda.claseDe("x/a.CSV") == "texto" && s.boveda.claseDe("a.svg") == "imagen" && s.boveda.claseDe("a.md") == "nota" && s.boveda.claseDe("a.docx") == "otro");
        VER(s.boveda.enlaceA("fotos/foto.png") == "![[foto.png]]" && s.boveda.enlaceA("Uno/n.md") == "[[n]]" && s.boveda.enlaceA("Uno/datos.csv") == "[[Uno/datos.csv]]");
        { // Otro equipo de la red («//equipo/…»): solo si se toca el enlace, no al dibujar la nota.
            const QString red = "/" + t.filePath("Uno/datos.csv");
            VER(s.boveda.leyente().adjunto(red, "raiz.md").isEmpty() && s.boveda.leyente().adjunto(t.filePath("Uno/datos.csv"), "raiz.md") == t.filePath("Uno/datos.csv"));
#ifndef Q_OS_WIN // allí «/C:/…» no es una ruta
            VER(!s.boveda.destinoDe(red, "raiz.md").isEmpty());
#endif
        }
        { // Las versiones viejas de los archivos de fuera también se quitan.
            Historial h(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), "externas");
            const QDateTime hoy = QDateTime::currentDateTime();
            for (int i = 0; i < 40; ++i)
                h.anotar("content://otra.app/vieja", QString::number(i), true, hoy.addDays(-10).addSecs(i));
            VER(h.versiones("content://otra.app/vieja").size() == 40);
            Sesion sesion;
            Boveda boveda(&sesion);
            boveda.abrirSinBoveda();
            ESPERAR(h.versiones("content://otra.app/vieja").size() <= 2);
        }
        VER(s.boveda.destinoDe("Uno/datos.csv", "raiz.md")["archivo"].toString() == t.filePath("Uno/datos.csv") && s.boveda.destinoDe("nada.csv", "raiz.md").isEmpty());
        // Renombrar: con o sin escribir la extensión.
        VER(s.boveda.resumenDe("fotos/foto.png")["enlazan"].toInt() == 2);
        VER(s.boveda.prepararMudanza("fotos/foto.png", "fotos/playa").isEmpty() && s.boveda.afectadas()->cuantas() == 2);
        VER(s.boveda.mudar("fotos/foto.png", "fotos/playa.png").isEmpty() && QFile::exists(t.filePath("fotos/playa.png")) && !QFile::exists(t.filePath("fotos/foto.png")));
        VER(ver(t.filePath("Uno/n.md")) == "![[playa.png|300]] y ![x](../fotos/playa.png) ![[fotos/playa.png]] [[datos.csv]]\n`![[foto.png]]`\n" && ver(t.filePath("raiz.md")) == "![[playa.png]] [c](Uno/datos.csv)");
        VER(s.boveda.deshacerMudanza().isEmpty() && ver(t.filePath("raiz.md")).contains("![[foto.png]]") && QFile::exists(t.filePath("fotos/foto.png")));
        // Moverla sin cambiarle el nombre: los enlaces cortos siguen valiendo.
        VER(s.boveda.mudar("fotos/foto.png", "Uno/foto.png").isEmpty());
        VER(ver(t.filePath("Uno/n.md")).startsWith("![[foto.png|300]] y ![x](foto.png) ![[Uno/foto.png]]") && ver(t.filePath("raiz.md")).startsWith("![[foto.png]]"));
        // Un archivo de texto abierto: sigue abierto con su ruta nueva, también si se mueve su carpeta.
        VER(s.boveda.abrirExterna(t.filePath("Uno/datos.csv")).isEmpty() && s.ed().ruta() == t.filePath("Uno/datos.csv") && !s.ed().soloLectura());
        VER(s.boveda.mudar("Uno/datos.csv", "Uno/tabla").isEmpty() && s.ed().ruta() == t.filePath("Uno/tabla.csv") && ver(t.filePath("raiz.md")).contains("(Uno/tabla.csv)"));
        VER(s.boveda.mudar("Uno", "Dos").isEmpty() && s.ed().ruta() == t.filePath("Dos/tabla.csv"));
        s.escribir("a,b");
        VER(s.ed().guardar() && ver(t.filePath("Dos/tabla.csv")).contains("a,b"));
        s.boveda.permitirEscribir(false);
        VER(s.ed().soloLectura() && !s.boveda.escribirEn(t.filePath("x.md"), "x").isEmpty());
        s.boveda.permitirEscribir(true);
        VER(!s.ed().soloLectura());
        VER(s.boveda.borrar("Dos/tabla.csv", true).isEmpty() && !QFile::exists(t.filePath("Dos/tabla.csv")) && !s.sesion.abierta(t.filePath("Dos/tabla.csv")));
        // Adjuntar: a «adjuntos», junto a la nota, sin pisar nada.
        poner(fuera.filePath("foto.png"), "OTRA");
        poner(fuera.filePath("a # (1).docx"), "DOC");
        QVariantMap r = s.boveda.adjuntar({fuera.filePath("foto.png"), fuera.filePath("a # (1).docx"), t.filePath("Dos/foto.png"), fuera.filePath("no.png")}, "Dos/n.md");
        VER(r["cuantos"].toInt() == 3 && !r["error"].toString().isEmpty());
        VER(r["texto"].toString() == "![[Dos/adjuntos/foto.png]]\n[a (1).docx](adjuntos/a%20%281%29.docx)\n![[Dos/foto.png]]");
        VER(ver(t.filePath("Dos/adjuntos/foto.png")) == "OTRA" && ver(t.filePath("Dos/foto.png")) == "PNG" && ver(t.filePath("Dos/adjuntos/a (1).docx")) == "DOC");
        VER(s.boveda.destinoDe("adjuntos/a (1).docx", "Dos/n.md")["archivo"].toString() == t.filePath("Dos/adjuntos/a (1).docx"));
        r = s.boveda.adjuntar({fuera.filePath("foto.png")}, "Dos/n.md");
        VER(r["texto"].toString() == "![[foto 2.png]]" && r["error"].toString().isEmpty() && QFile::exists(t.filePath("Dos/adjuntos/foto 2.png")));
        QImage im(3, 2, QImage::Format_RGB32);
        im.fill(Qt::red);
        QGuiApplication::clipboard()->setImage(im);
        r = s.boveda.adjuntarImagen("raiz.md");
        VER(r["texto"].toString().startsWith("![[Imagen pegada ") && QImage(t.filePath("adjuntos/" + r["texto"].toString().mid(3).chopped(2))).size() == QSize(3, 2));
        VER(!s.boveda.adjuntar({fuera.filePath("foto.png")}, "/otra.md")["error"].toString().isEmpty());
        s.boveda.permitirEscribir(false);
        VER(s.boveda.adjuntar({fuera.filePath("foto.png")}, "raiz.md")["cuantos"].toInt() == 0);
    }
    { // Notas sueltas y «Guardar como».
        QTemporaryDir t, fuera;
        poner(t.filePath("a.md"), "a");
        Caso s(t.path());
        VER(s.boveda.nuevaSuelta()["error"].toString().isEmpty() && s.boveda.nuevaSuelta()["ruta"].toString().isEmpty());
        VER(QFile::exists(t.filePath("Borradores/Sin título.md")) && QFile::exists(t.filePath("Borradores/Sin título 2.md")));
        QTest::qWait(5);
        s.boveda.permitirEscribir(false); // sin permiso, las guarda el programa
        const QString una = s.boveda.nuevaSuelta()["ruta"].toString();
        VER(s.boveda.esSuelta(una) && s.boveda.abrirExterna(una).isEmpty() && s.ed().ruta() == una && !s.ed().soloLectura());
        VER(s.boveda.sueltas().size() == 1);
        s.escribir("# Hola: qué/tal\n\ntexto");
        VER(s.boveda.sueltas().first().toMap()["titulo"].toString() == "Hola quétal");
        VER(s.boveda.escribirEn(fuera.filePath("sub/x.md"), s.ed().texto()).isEmpty() == QFile::exists(fuera.filePath("sub/x.md")));
        VER(s.boveda.escribirEn(fuera.filePath("x.md"), s.ed().texto()).isEmpty() && ver(fuera.filePath("x.md")).startsWith("# Hola"));
        s.boveda.quitarSuelta(una);
        VER(!QFile::exists(una) && !s.sesion.abierta(una) && s.boveda.sueltas().isEmpty());
        const QString vacia = s.boveda.nuevaSuelta()["ruta"].toString();
        VER(QFile::exists(vacia) && s.boveda.sueltas().isEmpty() && !QFile::exists(vacia));
        VER(Boveda::nombreSugerido("---\n\n- [x](y) a?\n") == "x(y) a" && Boveda::nombreSugerido(" \n![[foto.png]]\n").isEmpty() && Boveda::nombreSugerido("Acta ![[a b.pdf]]") == "Acta");
        s.boveda.permitirEscribir(true);
        s.sesion.ponerAutomatico(false);
        s.abrir("a.md");
        s.escribir("b");
        VER(!s.boveda.escribirEn(t.filePath("a.md"), "otro").isEmpty() && ver(t.filePath("a.md")) == "a");
        s.sesion.ponerAutomatico(true); // se recuerda de una vez para otra
    }
    { // Anotaciones: enlaces con ancla y espacios; las notas acompañan a su documento.
        const auto partido = [](const char *d) { const Destino x = partirAncla(QString::fromUtf8(d)); return x.archivo + "|" + x.ancla; };
        VER(partido("Mi doc.pdf#page=2&rect=1,2,3,4") == "Mi doc.pdf|page=2&rect=1,2,3,4" && partido("a.mp3#t=252,264") == "a.mp3|t=252,264" && partido("x.txt#L42-L44") == "x.txt|L42-L44");
        VER(partido("Informe #1.pdf#page=3") == "Informe #1.pdf|page=3" && partido("b.epub#xp=/body/p[2]/text().0,/body/p[2]/text().9") == "b.epub|xp=/body/p[2]/text().0,/body/p[2]/text().9" && partido("Nota#Lunes") == "Nota#Lunes|");
        const QString arch = QStringLiteral("- [p. 1](<Mi doc.pdf#page=1>) 🟡 “uno\\_dos” <!-- id:aa -->\n- [p. 1](<Mi doc.pdf#page=1>) 🟡 “otra” <!-- id:bb -->\n");
        VER(citaDeEnlace(arch, "Mi doc.pdf#page=1", 0) == "uno_dos" && citaDeEnlace(arch, "Mi doc.pdf#page=1", 1) == "otra" && citaDeEnlace(arch, "Mi doc.pdf#page=9", 0).isEmpty());
        bool hallada = false;
        const QString texto = "a\nel mismo  texto\nb\nc\nd\nel mismo\ntexto\n";
        VER(lineaDeAncla(texto, "L2", "el mismo texto", &hallada) == 1 && hallada && lineaDeAncla(texto, "L5", "El mismo texto", &hallada) == 5);
        VER(lineaDeAncla(texto, "L4", "no está", &hallada) == 3 && !hallada && lineaDeAncla(texto, "L900", "", &hallada) == 7 && hallada);

        QTemporaryDir t;
        const QByteArray notas = "---\ndocnotas: 1\ntipo: pdf\nfuente: \"Mi doc.pdf\"\n---\n\n# Mi doc\n\n- [p. 2](<Mi doc.pdf#page=2>) \xF0\x9F\x9F\xA1 \xE2\x80\x9C" "cita\xE2\x80\x9D <!-- id:aa -->\n    ver [otro](<Otra cosa.md#L2>)\n";
        poner(t.filePath("A/Mi doc.pdf"), "%PDF");
        poner(t.filePath("A/Mi doc.pdf.notas.md"), notas);
        poner(t.filePath("A/Otra cosa.md"), "uno\ndos\ntres\n");
        poner(t.filePath("resumen.md"), "[p](<A/Mi doc.pdf#page=2> \"t\") [n](<A/Otra cosa.md>) [e](A/Mi%20doc.pdf#page=3)\n");
        poner(t.filePath("A/Ya.pdf.notas.md"), "x");
        Caso s(t.path());
        const QString desde = "A/Mi doc.pdf.notas.md";
        const QVariantMap d = s.boveda.destinoDe("Mi doc.pdf#page=2", desde);
        VER(d["archivo"].toString() == t.filePath("A/Mi doc.pdf") && d["ancla"].toString() == "page=2");
        const QVariantMap l = s.boveda.destinoDe("Otra cosa.md#L2", desde);
        VER(l["nota"].toInt() >= 0 && l["ancla"].toString() == "L2");
        const QString linea = "x [p. 2](<Mi doc.pdf#page=2>) y";
        VER(s.boveda.enlaceEscrito(linea, int(linea.indexOf("p. 2"))) == "nota:Mi doc.pdf#page=2");
        VER(s.boveda.enlaceEscrito("[a\\] b](<x y (1).pdf#page=1>)", 2) == "nota:x y (1).pdf#page=1");
        // Una nota enlazada entre «<» y «>» y con espacios cuenta como enlace.
        VER(s.boveda.resumenDe("A/Otra cosa.md")["enlazan"].toInt() == 2);

        VER(s.boveda.mudar("A/Mi doc.pdf", "A/Nuevo (final) #2.pdf").isEmpty());
        const QByteArray n = ver(t.filePath("A/Nuevo (final) #2.pdf.notas.md"));
        VER(!QFile::exists(t.filePath("A/Mi doc.pdf.notas.md")) && n.contains("fuente: \"Nuevo (final) #2.pdf\"") && n.contains("(<Nuevo (final) %232.pdf#page=2>)"));
        VER(ver(t.filePath("resumen.md")) == "[p](<A/Nuevo (final) %232.pdf#page=2> \"t\") [n](<A/Otra cosa.md>) [e](A/Nuevo%20(final)%20%232.pdf#page=3)\n");
        VER(s.boveda.destinoDe("Nuevo (final) #2.pdf#page=2", "A/Nuevo (final) #2.pdf.notas.md")["archivo"].toString() == t.filePath("A/Nuevo (final) #2.pdf"));
        VER(s.boveda.deshacerMudanza().isEmpty() && ver(t.filePath("A/Mi doc.pdf.notas.md")) == notas && QFile::exists(t.filePath("A/Mi doc.pdf")));

        // A otra carpeta: van las dos cosas, y los enlaces de las notas siguen llegando.
        VER(s.boveda.mudar("A/Mi doc.pdf", "B/Mi doc.pdf").isEmpty());
        const QByteArray m = ver(t.filePath("B/Mi doc.pdf.notas.md"));
        VER(m.contains("(<Mi doc.pdf#page=2>)") && m.contains("fuente: \"Mi doc.pdf\"") && m.contains("(<../A/Otra cosa.md#L2>)"));
        VER(s.boveda.deshacerMudanza().isEmpty() && ver(t.filePath("A/Mi doc.pdf.notas.md")) == notas);
        // Si ya hay otras anotaciones con ese nombre, no se mueve nada.
        VER(!s.boveda.mudar("A/Mi doc.pdf", "A/Ya.pdf").isEmpty() && QFile::exists(t.filePath("A/Mi doc.pdf")) && ver(t.filePath("A/Mi doc.pdf.notas.md")) == notas);
    }
    { // El panel de anotaciones: sin pestaña, con ella, y cambios desde fuera.
        QTemporaryDir t;
        const QString ruta = t.filePath("A/Doc.pdf.notas.md");
        const QByteArray notas = "---\ndocnotas: 1\ntipo: pdf\nfuente: \"Doc.pdf\"\n---\n\n# Doc\n\n- [p. 2](<Doc.pdf#page=2>) \xF0\x9F\x9F\xA1 **Uno** <!-- id:aa -->\n- [p. 3](<Doc.pdf#page=3>) \xE2\x9A\xAA **Dos** <!-- id:bb repaso:repetir -->\n";
        poner(t.filePath("A/Doc.pdf"), "%PDF");
        poner(ruta, notas);
        poner(t.filePath("nota.md"), "hola\n");
        Caso s(t.path());
        PanelAnotaciones p;
        VistaAnotaciones v;
        v.setProperty("suelta", true);
        v.setProperty("boveda", QVariant::fromValue(&s.boveda));
        v.ponerActiva(true);
        QObject::connect(&p, &PanelAnotaciones::cambio, &v, [&] { v.ponerDocumento(p.documento()); });
        p.ponerBoveda(&s.boveda);
        p.ponerArchivo(t.filePath("nota.md"));
        VER(!p.documento() && !v.es());
        p.ponerArchivo(t.filePath("A/Doc.pdf"));
        VER(p.documento() && v.es() && v.total() == 2 && !s.sesion.abierta("A/Doc.pdf.notas.md"));
        // Sin pestaña se escribe enseguida, y deshacer lo deja igual.
        VER(v.ponerNota("aa", "Otro", "texto").isEmpty());
        ESPERAR(ver(ruta).contains("**Otro**") && ver(ruta).contains("\n    texto\n"));
        v.deshacer();
        ESPERAR(ver(ruta) == notas);
        // Al abrirla en una pestaña, los dos son el mismo texto.
        const Editor *suyo = p.documento();
        s.sesion.abrir("A/Doc.pdf.notas.md", true);
        QTest::qWait(50);
        VER(p.documento() == s.sesion.actual() && p.documento() != suyo && v.es() && v.total() == 2);
        VER(v.ponerCategoria("bb", 3).isEmpty() && s.sesion.actual()->texto().contains("\xF0\x9F\x94\xB4"));
        VER(s.sesion.cerrar(s.sesion.activa()));
        QTest::qWait(50);
        VER(p.documento() && !s.sesion.abierta("A/Doc.pdf.notas.md") && v.total() == 2 && p.documento()->texto().contains("\xF0\x9F\x94\xB4"));
        // Cambiado por otro programa: se ve. Y si los dos a la vez, no se pisa lo de fuera.
        QByteArray otra = ver(ruta);
        otra.replace("**Dos**", "**Tres**");
        poner(ruta, otra);
        ESPERAR(p.documento() && p.documento()->texto().contains("**Tres**"));
        QTest::qWait(300);
        QString aviso;
        QObject::connect(&p, &PanelAnotaciones::fallo, [&](const QString &x) { aviso = x; });
        otra.replace("**Tres**", "**Cuatro**");
        poner(ruta, otra);
        VER(v.ponerNota("aa", "Pisa", "").isEmpty());
        ESPERAR(!aviso.isEmpty());
        VER(ver(ruta) == otra && p.documento() && p.documento()->texto().contains("**Cuatro**") && !p.documento()->texto().contains("Pisa"));
        p.listar();
        ESPERAR(p.lista().size() == 1);
        const QVariantMap l = p.lista().value(0).toMap();
        VER(l["archivo"].toString() == t.filePath("A/Doc.pdf") && l["cuantas"].toInt() == 2 && l["repetir"].toInt() == 1 && l["carpeta"].toString() == "A");
    }
    { // Anotar un texto: la cita sin marcas, su apartado, el orden aunque se muevan las líneas.
        const QString md = QString::fromUtf8("# Uno\n\nCon **negrita** y [un enlace](https://x.es) y mi_archivo_v2.\n\n## Dos\n\n- primero\n- segundo *dos*\n\n## Tres\n\nfinal\n");
        VER(citaDeMarkdown("Con **negrita** y [un enlace](https://x.es) y mi_archivo_v2.") == "Con negrita y un enlace y mi_archivo_v2.");
        VER(citaDeMarkdown("- primero\n- segundo *dos*") == "primero segundo dos" && citaDeMarkdown("## Dos") == "Dos" && citaDeMarkdown("un [enl") == "un enl" && citaDeMarkdown("3 * 4 * 5") == "3 * 4 * 5");
        const Localizador l(md);
        const auto a = l.tramo("L1", "Con negrita y un enlace y mi_archivo_v2.");
        VER(a.first >= 0 && l.lineaDe(a.first) == 2 && md.mid(a.first, a.second - a.first).startsWith("Con **") && md.mid(a.first, a.second - a.first).endsWith("v2."));
        VER(l.lineaDe(l.tramo("L1", "primero segundo dos").first) == 6 && l.tramo("L1", "no esta esto").first < 0);
        QTemporaryDir t;
        poner(t.filePath("Nota.md"), md.toUtf8());
        Caso s(t.path());
        const QString archivo = t.filePath("Nota.md"), notas = archivo + ".notas.md";
        const auto anotar = [&](const QString &texto, const QString &trozo, int cat) {
            const int d = int(texto.indexOf(trozo));
            return s.boveda.anotarTexto(archivo, {{"contenido", texto}, {"desde", d}, {"hasta", d + trozo.size()}}, {}, {}, cat);
        };
        VER(anotar(md, "segundo *dos*", 2)["ok"].toBool());
        VER(anotar(md, "**negrita**", 1)["ok"].toBool());
        notasdoc::Documento d;
        VER(notasdoc::leer(QString::fromUtf8(ver(notas)), d) == notasdoc::Bien && d.cab.tipo == "texto" && d.secciones.size() == 2 && d.notas.size() == 2);
        VER(d.notas[0].cita == "negrita" && d.notas[0].ancla == "L3" && d.notas[0].sec == 0 && d.notas[1].cita == "segundo dos" && d.notas[1].ancla == "L8" && d.notas[1].sec == 1 && d.secciones[1].nivel == 2);
        VER(!anotar(md, "**negrita**", 1)["ok"].toBool());
        // Con diez líneas más arriba, una nueva entre las dos sigue quedando en orden.
        const QString movido = QString("x\n").repeated(10) + md;
        VER(anotar(movido, "primero", 3)["ok"].toBool());
        VER(s.boveda.anotarTexto(archivo, {{"contenido", movido}, {"linea", 21}, {"cita", "final"}}, "T", "nota", 0)["ok"].toBool());
        VER(notasdoc::leer(QString::fromUtf8(ver(notas)), d) == notasdoc::Bien && d.notas.size() == 4 && d.secciones.size() == 3);
        VER(d.notas[1].cita == "primero" && d.notas[1].ancla == "L17" && d.notas[1].sec == 1 && d.notas[2].cita == "segundo dos" && d.notas[3].titulo == "T" && d.notas[3].sec == 2 && d.notas[3].ancla == "L22");
        VER(notasdoc::escribir(d) == QString::fromUtf8(ver(notas)) && ver(archivo) == md.toUtf8());
        // Sin nada elegido, la línea; y un texto sin formato, sin apartados.
        VER(s.boveda.anotarTexto(t.filePath("plano.txt"), {{"contenido", "uno\ndos **x**\n"}, {"desde", 4}, {"hasta", 4}}, "De la linea", {}, 5)["ok"].toBool());
        VER(s.boveda.anotarTexto(t.filePath("plano.txt"), {{"contenido", "uno\ndos **x**\n"}, {"desde", 4}, {"hasta", 13}}, {}, {}, 5)["ok"].toBool());
        VER(notasdoc::leer(QString::fromUtf8(ver(t.filePath("plano.txt.notas.md"))), d) == notasdoc::Bien && d.secciones.isEmpty() && d.notas.size() == 2 && d.notas[0].cita.isEmpty() && d.notas[0].ancla == "L2" && d.notas[1].cita == "dos **x**");
    }
    { // Importar notas de otro archivo, y repasarlas.
        QTemporaryDir t, fuera;
        poner(t.filePath("nota.md"), "hola\n");
        poner(t.filePath("cap 3.mp3"), "ID3");
        const QByteArray listen = QByteArrayLiteral("# El libro\n\n- **Programa / Capítulo:** Cap 3\n- **Archivo de audio:** `capitulo_3.mp3`\n\n## Notas de estudio (2)\n\n- **[04:12]** **La posada**\n  Buen ritmo.\n- **[18:45]** **Cita clave**\n  Otra vez.\n\n## Transcripción (1 segmentos)\n\n- **[00:01]** _N:_ no.\n");
        poner(fuera.filePath("listen.md"), listen);
        poner(fuera.filePath("listen.vtt"), "WEBVTT\nNOTE El libro\n\n1\n00:04:12.000 --> 00:04:24.000\n<v Nota>[NOTA] La posada\nBuen ritmo.\n");
        poner(fuera.filePath("otra.md"), "# Una nota\n\n- cualquiera\n");
        poner(fuera.filePath("pdf.notas.md"), "---\ndocnotas: 1\ntipo: pdf\nfuente: \"x.pdf\"\n---\n\n- [p. 2](<x.pdf#page=2>) \xF0\x9F\x9F\xA1 **Uno** <!-- id:aa -->\n");
        poner(fuera.filePath("nueva.notas.md"), "---\ndocnotas: 99\ntipo: audio\n---\n");
        Caso s(t.path());
        const QString audio = t.filePath("cap 3.mp3"), notas = audio + ".notas.md", de = fuera.filePath("listen.md");
        QVariantMap r = s.boveda.mirarImportar(audio, de);
        VER(r["ok"].toBool() && r["traen"].toInt() == 2 && r["nuevas"].toInt() == 2 && r["habia"].toInt() == 0 && r["duda"].toString() == "capitulo_3.mp3" && !QFile::exists(notas));
        for (const char *malo : {"otra.md", "pdf.notas.md", "nueva.notas.md", "no está.md"})
            VER(!s.boveda.mirarImportar(audio, fuera.filePath(malo))["ok"].toBool() && !s.boveda.importarNotas(t.filePath("nada.mp3"), fuera.filePath("otra.md"), false)["ok"].toBool());
        r = s.boveda.importarNotas(audio, de, false);
        VER(r["ok"].toBool() && !r["deshacer"].toBool());
        notasdoc::Documento d;
        VER(notasdoc::leer(QString::fromUtf8(ver(notas)), d) == notasdoc::Bien && d.notas.size() == 2 && d.cab.fuente == "cap 3.mp3" && ver(notas).contains("(<cap 3.mp3#t=252>)") && !ver(notas).contains("capitulo_3"));
        VER(!s.boveda.mirarImportar(audio, notas)["ok"].toBool());
        r = s.boveda.mirarImportar(audio, fuera.filePath("listen.vtt")); // ya estaba
        VER(r["ok"].toBool() && r["nuevas"].toInt() == 0 && r["cambian"].toInt() == 0 && r["sobran"].toInt() == 1 && r["duda"].toString().isEmpty());

        // Lo que edito aquí no lo pisa importar otra vez; lo nuevo sí entra.
        PanelAnotaciones p;
        VistaAnotaciones v;
        v.setProperty("suelta", true);
        v.setProperty("boveda", QVariant::fromValue(&s.boveda));
        v.ponerActiva(true);
        QObject::connect(&p, &PanelAnotaciones::cambio, &v, [&] { v.ponerDocumento(p.documento()); });
        p.ponerBoveda(&s.boveda);
        p.ponerArchivo(audio);
        VER(v.total() == 2 && v.paraRepasar(false).isEmpty() && v.paraRepasar(true).size() == 2);
        const QString id = d.notas[0].id, id2 = d.notas[1].id;
        VER(v.ponerNota(id, "Mi título", "mi texto").isEmpty());
        ESPERAR(ver(notas).contains("Mi título"));
        QByteArray mas = listen;
        mas.replace("\n## Transcripción", "- **[20:00]** **Nueva**\n  Recién hecha.\n\n## Transcripción");
        poner(de, mas);
        r = s.boveda.mirarImportar(audio, de);
        VER(r["nuevas"].toInt() == 1 && r["cambian"].toInt() == 0 && r["habia"].toInt() == 2 && r["quitan"].toInt() == 0 && r["sobran"].toInt() == 0);
        const QByteArray antes = ver(notas);
        r = s.boveda.importarNotas(audio, de, false);
        VER(r["ok"].toBool() && r["deshacer"].toBool());
        VER(ver(notas).contains("Mi título") && ver(notas).contains("mi texto") && ver(notas).contains("Nueva") && !ver(notas).contains("La posada") && !ver(notas).contains("Buen ritmo"));
        p.mirar();
        ESPERAR(v.total() == 3);
        VER(s.boveda.deshacerImportar()["ok"].toBool() && ver(notas) == antes && !s.boveda.deshacerImportar()["ok"].toBool());
        p.mirar();
        // Sustituir deja solo lo del archivo.
        VER(s.boveda.importarNotas(audio, fuera.filePath("listen.vtt"), true)["ok"].toBool());
        VER(notasdoc::leer(QString::fromUtf8(ver(notas)), d) == notasdoc::Bien && d.notas.size() == 1 && d.notas[0].titulo == "La posada" && d.cab.fuente == "cap 3.mp3");
        poner(notas, ver(notas) + "\nalgo mío\n");
        VER(!s.boveda.deshacerImportar()["ok"].toBool() && ver(notas).contains("algo mío"));
        // Con las notas abiertas en su pestaña, entra por ella.
        poner(notas, antes);
        p.mirar();
        s.sesion.abrir("cap 3.mp3.notas.md");
        VER(s.boveda.importarNotas(audio, de, false)["ok"].toBool() && s.sesion.actual()->texto().contains("Nueva"));
        ESPERAR(ver(notas).contains("Nueva"));
        p.mirar();
        ESPERAR(v.total() == 3);

        // Repaso
        VER(v.ponerRepaso(id2, "repetir").isEmpty() && v.paraRepasar(false) == QStringList{id2} && v.repetir() == 1);
        VER(v.ponerRepaso(id2, "aprendida").isEmpty() && v.paraRepasar(false).isEmpty() && v.paraRepasar(true).size() == 2);
        ESPERAR(s.sesion.actual()->texto().contains("repaso:aprendida"));
        VER(v.anotacion(id2)["repaso"].toString() == "aprendida" && v.anotacion(id2)["ancla"].toString() == "t=1125");
        VER(v.ponerRepaso(id2, "").isEmpty() && !s.sesion.actual()->texto().contains("repaso:") && !v.ponerRepaso("zz", "repetir").isEmpty());
    }
    { // De otra aplicación: al lado si es del dispositivo; si no, aparte, y se sabe de dónde es.
        QTemporaryDir t;
        poner(t.filePath("nota.md"), "hola\n");
        Caso s(t.path());
        const QString nube = "content://es.doc.docfilesplus.work/work/12345";
        Externos::apuntar(nube, "Tema 1.md", false);
        const QString notas = s.boveda.rutaDeNotas(nube);
        QFile::remove(notas);
        VER(notas.endsWith("/anotaciones/Tema 1.md.notas.md") && s.boveda.notasAparte(nube) && !s.boveda.notasAparte(t.filePath("nota.md")));
        VER(s.boveda.anotarTexto(nube, {{"contenido", "hola mundo\n"}, {"desde", 0}, {"hasta", 4}}, {}, {}, 1)["ok"].toBool() && ver(notas).contains("fuente: \"Tema 1.md\""));
        VER(s.boveda.originalDe(notas) == nube && s.boveda.originalDe(t.filePath("a.pdf.notas.md")) == t.filePath("a.pdf") && s.boveda.originalDe(t.filePath("a.pdf")) == t.filePath("a.pdf"));
        PanelAnotaciones p;
        p.ponerBoveda(&s.boveda);
        p.ponerArchivo(nube);
        VER(p.documento() && p.documento()->texto().contains("hola"));
        p.listar();
        ESPERAR(!p.lista().isEmpty());
        VER(p.lista().value(0).toMap()["archivo"].toString() == nube && p.lista().value(0).toMap()["carpeta"].toString() == "De otra aplicación");
        // Una copia traída de la nube también las guarda aparte.
        const QString de = t.filePath("nota.md");
        Externos e;
        QString abierta;
        QObject::connect(&e, &Externos::abierta, [&](const QString &r) { abierta = r; });
        Externos::apuntar(de, {}, true);
        e.traer(de);
        ESPERAR(!abierta.isEmpty());
        VER(Externos::esCopia(abierta) && ver(abierta) == "hola\n" && s.boveda.rutaDeNotas(abierta).contains("/anotaciones/nota.md"));
        QFile::remove(notas);
    }
    std::printf("%d comprobaciones, %d fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
