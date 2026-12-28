// Pruebas de una sesión entera con un editor de verdad: guardar, cambios desde fuera, conflictos y operaciones.
#include "boveda.h"
#include "texto.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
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

struct Sesion {
    QQmlEngine motor;
    std::unique_ptr<QObject> vista;
    Editor editor;
    Boveda boveda{&editor};
    QTextDocument *doc = nullptr;

    explicit Sesion(const QString &carpeta, bool permitir = true)
    {
        QQmlComponent c(&motor);
        c.setData("import QtQuick\nTextEdit { textFormat: TextEdit.PlainText }", QUrl());
        vista.reset(c.create());
        doc = vista->property("textDocument").value<QQuickTextDocument *>()->textDocument();
        editor.conectar(vista.get(), doc);
        boveda.abrir(carpeta);
        ESPERAR(boveda.estado() == "lista");
        boveda.permitirEscribir(permitir);
    }
    void abrir(const QString &ruta) { boveda.abrirNota(boveda.notaDe(ruta)); }
    void escribir(const QString &s, int en = -1)
    {
        QTextCursor c(doc);
        c.setPosition(en < 0 ? doc->characterCount() - 1 : en);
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
        Sesion s(t.path(), false);
        s.abrir("a.md");
        VER(s.editor.soloLectura() && !s.boveda.escribible());
        s.escribir("X");
        s.editor.guardar();
        QTest::qWait(1300);
        VER(ver(t.filePath("a.md")) == "uno");
        VER(!s.boveda.crear("b").isEmpty() && !s.boveda.renombrar("c").isEmpty() && !s.boveda.borrar().isEmpty());
        VER(QDir(t.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot) == QStringList{"a.md"});
    }
    { // Guardado automático, bytes intactos y sin tocar lo que no cambia.
        QTemporaryDir t;
        const QByteArray raro = "\xEF\xBB\xBFtít\xC2\xA0ulo\r\ncon  dos espacios  \r\n\r\n";
        poner(t.filePath("a.md"), raro);
        poner(t.filePath("b.md"), "[[a]] #x");
        Sesion s(t.path());
        s.abrir("a.md");
        const auto fecha = QFileInfo(t.filePath("a.md")).lastModified();
        QTest::qWait(1300);
        VER(QFileInfo(t.filePath("a.md")).lastModified() == fecha && !s.editor.sinGuardar());
        s.escribir("fin");
        VER(s.editor.sinGuardar());
        ESPERAR(!s.editor.sinGuardar());
        VER(ver(t.filePath("a.md")) == raro + "fin");
        s.escribir(QString(QChar::LineSeparator) + "x"); // Mayús+Intro
        VER(s.editor.guardar() && ver(t.filePath("a.md")) == raro + "fin\r\nx");
        // Escribir y deshacer: el archivo no se vuelve a escribir.
        const auto f2 = QFileInfo(t.filePath("a.md")).lastModified();
        s.escribir("zz");
        s.doc->undo();
        VER(s.editor.guardar() && QFileInfo(t.filePath("a.md")).lastModified() == f2);
        // Cambiar de nota guarda.
        s.escribir("!");
        VER(s.editor.dejar());
        s.abrir("b.md");
        VER(ver(t.filePath("a.md")).endsWith("x!") && s.editor.texto() == "[[a]] #x");
        // El índice se entera de lo guardado.
        s.escribir(" #nueva");
        VER(s.editor.guardar() && s.boveda.etiquetas()->cuantas() == 2);
        VER(QDir(t.path()).entryList(QDir::Files | QDir::Hidden).size() == 2);
        s.abrir("a.md");
        s.editor.cargarVersiones();
        VER(s.editor.versiones()->cuantas() == 1 && s.editor.textoDeVersion(0).endsWith("espacios  \n\n"));
        s.editor.restaurarVersion(0);
        VER(s.editor.guardar() && ver(t.filePath("a.md")) == raro);
        s.doc->undo();
        VER(s.editor.texto().endsWith("x!")); // y se puede deshacer
    }
    { // Archivos que no se podrían devolver iguales: solo lectura.
        QTemporaryDir t;
        poner(t.filePath("latin.md"), "a\xF1o");
        poner(t.filePath("mezcla.md"), "a\nb\r\nc\r\n");
        Sesion s(t.path());
        for (const char *n : {"latin.md", "mezcla.md"}) {
            const QByteArray antes = ver(t.filePath(n));
            s.abrir(n);
            VER(s.editor.soloLectura());
            s.escribir("X");
            s.editor.guardar();
            VER(ver(t.filePath(n)) == antes);
        }
    }
    { // Cambia fuera sin cambios aquí: se recarga, y el cursor no salta.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "uno\ndos\ntres");
        Sesion s(t.path());
        s.abrir("a.md");
        s.vista->setProperty("cursorPosition", 5);
        poner(t.filePath("a.md"), "uno\ndos\ntres\ncuatro");
        ESPERAR(s.editor.texto() == "uno\ndos\ntres\ncuatro");
        VER(s.vista->property("cursorPosition").toInt() == 5 && !s.editor.sinGuardar() && !s.editor.conflicto());
        // Dos veces seguidas, y sustituyendo el archivo, como hace OneDrive.
        poner(t.filePath("tmp"), "sustituida");
        QFile::remove(t.filePath("a.md"));
        QFile::rename(t.filePath("tmp"), t.filePath("a.md"));
        ESPERAR(s.editor.texto() == "sustituida");
        poner(t.filePath("a.md"), "otra vez");
        ESPERAR(s.editor.texto() == "otra vez");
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
        Sesion s(t.path());
        s.abrir("a.md");
        s.escribir("mio");
        poner(t.filePath("a.md"), "base\nsuyo");
        VER(!s.editor.guardar() && s.editor.conflicto());
        QTest::qWait(1500);
        VER(ver(t.filePath("a.md")) == "base\nsuyo" && s.editor.texto() == "base\nmio" && !s.editor.dejar());
        s.editor.prepararConflicto();
        VER(s.editor.diferencias()->cuantas() == 3);
        const auto enHistorial = [&](const QString &x) {
            s.editor.cargarVersiones();
            for (int i = 0; i < s.editor.versiones()->cuantas(); ++i)
                if (s.editor.textoDeVersion(i) == x)
                    return true;
            return false;
        };
        if (caso == 0) {
            VER(s.editor.quedarseLaMia() && ver(t.filePath("a.md")) == "base\nmio" && enHistorial("base\nsuyo"));
        } else if (caso == 1) {
            s.editor.quedarseLaDelDisco();
            VER(s.editor.texto() == "base\nsuyo" && ver(t.filePath("a.md")) == "base\nsuyo" && enHistorial("base\nmio"));
        } else if (caso == 2) {
            const QString otra = s.editor.guardarAparte();
            VER(!otra.isEmpty() && ver(t.filePath(otra)) == "base\nmio" && ver(t.filePath("a.md")) == "base\nsuyo");
        } else { // el otro programa vuelve atrás: se guarda lo de aquí
            poner(t.filePath("a.md"), "base\n");
            ESPERAR(!s.editor.sinGuardar());
            VER(ver(t.filePath("a.md")) == "base\nmio");
        }
        VER(!s.editor.conflicto() && !s.editor.sinGuardar());
        s.escribir("+");
        VER(s.editor.guardar());
    }
    { // El programa se cierra a lo bruto en pleno conflicto: el texto vuelve al abrir la nota.
        QTemporaryDir t;
        poner(t.filePath("a.md"), "base");
        {
            Sesion s(t.path());
            s.abrir("a.md");
            s.escribir(" mio");
            poner(t.filePath("a.md"), "base suyo");
            VER(!s.editor.guardar());
        }
        Sesion s(t.path());
        VER(s.boveda.pendientes() == QStringList{"a.md"});
        s.abrir("a.md");
        VER(s.editor.conflicto() && s.editor.texto() == "base mio" && !s.editor.guardar());
        QTest::qWait(1300);
        VER(ver(t.filePath("a.md")) == "base suyo");
        VER(s.editor.quedarseLaMia() && ver(t.filePath("a.md")) == "base mio" && s.boveda.pendientes().isEmpty());
        s.abrir("a.md");
        VER(!s.editor.conflicto());
    }
    { // Borrada desde fuera y bóveda desconectada.
        QTemporaryDir t;
        const QString b = t.filePath("boveda");
        poner(b + "/a.md", "uno");
        poner(b + "/z.md", "zeta");
        Sesion s(b);
        s.abrir("a.md");
        s.escribir("X");
        QFile::remove(b + "/a.md");
        VER(!s.editor.guardar() && s.editor.borradaFuera() && !QFile::exists(b + "/a.md"));
        VER(s.editor.quedarseLaMia() && ver(b + "/a.md") == "unoX");
        ESPERAR(s.boveda.notaActual() >= 0);
        s.escribir("Y");
        QDir().rename(b, b + "-fuera");
        VER(!s.editor.guardar() && !s.editor.borradaFuera() && !QFile::exists(b));
        s.boveda.refrescar();
        ESPERAR(!s.boveda.aviso().isEmpty());
        VER(s.boveda.notas()->cuantas() == 2 && s.editor.texto() == "unoXY");
        QDir().rename(b + "-fuera", b);
        VER(s.editor.guardar() && ver(b + "/a.md") == "unoXY");
        s.boveda.refrescar();
        ESPERAR(s.boveda.aviso().isEmpty());
    }
    { // Carpeta protegida: avisa, no pierde el texto y se recupera al quitar la protección.
        QTemporaryDir t;
        poner(t.filePath("p/a.md"), "uno");
        poner(t.filePath("q/b.md"), "dos");
        Sesion s(t.path());
        s.abrir("p/a.md");
        QFile::setPermissions(t.filePath("p"), QFile::ReadOwner | QFile::ExeOwner);
        if (!QFileInfo(t.filePath("p")).isWritable()) {
            s.escribir("X");
            VER(!s.editor.guardar() && !s.editor.error().isEmpty() && ver(t.filePath("p/a.md")) == "uno");
            VER(s.editor.aparcar());
            QFile::setPermissions(t.filePath("p"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            s.abrir("p/a.md");
            VER(s.editor.texto() == "unoX" && s.editor.quedarseLaMia() && ver(t.filePath("p/a.md")) == "unoX");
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
        Sesion s(t.path());
        s.editor.ponerAutomatico(false);
        s.abrir("a.md");
        s.escribir("X");
        QTest::qWait(1500);
        VER(ver(t.filePath("a.md")) == "uno" && s.editor.sinGuardar() && !s.editor.dejar() && !s.editor.conflicto());
        VER(s.editor.guardar() && ver(t.filePath("a.md")) == "unoX" && s.editor.dejar());
        s.escribir("Y");
        s.editor.descartar();
        VER(ver(t.filePath("a.md")) == "unoX" && s.editor.dejar());
        s.editor.ponerAutomatico(true);
    }
    { // Crear, renombrar con enlaces, mover y borrar.
        QTemporaryDir t;
        poner(t.filePath("Nota.md"), "yo misma: [[Nota]]");
        poner(t.filePath("b.md"), "[[Nota]] y [[nota#x|z]]\r\n");
        poner(t.filePath("C/c.md"), "[t](../Nota.md)");
        poner(t.filePath("d.md"), "nada");
        Sesion s(t.path());
        QString creada;
        QObject::connect(&s.boveda, &Boveda::notaCreada, [&](const QString &r) { creada = r; });
        VER(!s.boveda.crear("nota").isEmpty() && !s.boveda.crear("  ").isEmpty()); // choca con «Nota»
        VER(s.boveda.crear("X/Nueva: una").isEmpty());
        ESPERAR(creada == "X/Nueva una.md" && s.boveda.notaDe(creada) >= 0);
        s.abrir("Nota.md");
        s.escribir(" editada");
        const auto fecha = QFileInfo(t.filePath("d.md")).lastModified();
        VER(!s.boveda.renombrar("D").isEmpty() && !s.boveda.renombrar("Nota").isEmpty());
        VER(s.boveda.prepararRenombrar("Arch/Otra").isEmpty() && s.boveda.afectadas()->cuantas() == 3);
        VER(ver(t.filePath("b.md")).startsWith("[[Nota]]")); // de momento, nada
        VER(s.boveda.renombrar("Arch/Otra").isEmpty());
        VER(!QFile::exists(t.filePath("Nota.md")) && ver(t.filePath("Arch/Otra.md")) == "yo misma: [[Otra]] editada");
        VER(ver(t.filePath("b.md")) == "[[Otra]] y [[Otra#x|z]]\r\n" && ver(t.filePath("C/c.md")) == "[t](../Arch/Otra.md)");
        VER(QFileInfo(t.filePath("d.md")).lastModified() == fecha);
        VER(s.editor.ruta() == "Arch/Otra.md" && s.editor.texto() == "yo misma: [[Otra]] editada" && !s.editor.sinGuardar());
        ESPERAR(s.boveda.notaActual() >= 0 && s.boveda.cuantasEnlazan() == 2);
        VER(s.boveda.renombrar("Arch/otra").isEmpty() && QFile::exists(t.filePath("Arch/otra.md"))); // solo mayúsculas
        ESPERAR(s.boveda.notaActual() >= 0);
        const QString e = s.boveda.borrar();
        if (e == "sin papelera") {
            VER(QFile::exists(t.filePath("Arch/otra.md")));
            VER(s.boveda.borrar(true).isEmpty());
        } else {
            VER(e.isEmpty());
        }
        VER(!QFile::exists(t.filePath("Arch/otra.md")) && !s.editor.abierta());
        ESPERAR(s.boveda.notaDe("Arch/otra.md") < 0);
        // Recreada con el mismo nombre, su historial sigue ahí.
        poner(t.filePath("Arch/otra.md"), "");
        ESPERAR(s.boveda.notaDe("Arch/otra.md") >= 0);
        s.abrir("Arch/otra.md");
        s.editor.cargarVersiones();
        VER(s.editor.textoDeVersion(0).endsWith("editada"));
    }
    std::printf("%d comprobaciones, %d fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
