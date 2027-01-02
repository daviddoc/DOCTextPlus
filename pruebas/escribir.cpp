// Lo que pasa al escribir, con la vista de verdad y pulsando teclas: tablas, listas, plegado y deshacer.
#include "ayudas.h"
#include "contador.h"
#include "viaje.h"
#include "preferencias.h"
#include "boveda.h"
#include "colores.h"
#include "externos.h"
#include "hallador.h"
#include "lectura.h"
#include "movil.h"
#include "numeros.h"
#include "rueda.h"
#include "sesion.h"
#include "tablas.h"
#include "tema.h"
#include "vistaagenda.h"
#include "vistaprocesos.h"
#include "marcasnotas.h"
#include "panelanotaciones.h"
#include "vistaanotaciones.h"
#include "vistatarjetas.h"
#include "progreso.h"
#include "visor.h"
#include "preferencias.h"

#include <functional>
#include <QClipboard>
#include <QDate>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <random>

static int fallos = 0, hechas = 0;
static volatile int por = 0; // si se rompe, por dónde iba
static void roto(int) { std::fprintf(stderr, "ROTO tras la linea %d\n", int(por)); std::_Exit(3); }
static void vigilar() // si se queda parado, que diga dónde
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(240)); std::fprintf(stderr, "PARADO tras la linea %d\n", int(por)); std::_Exit(4); }).detach();
}
static std::function<void()> ver;
#define VER(x) do { por = __LINE__; ++hechas; if (!(x)) { ++fallos; std::printf("MAL linea %d  %s\n", __LINE__, #x); if (ver) ver(); } } while (0)

static QQuickWindow *ventana;
static QTemporaryDir *carpeta;

struct Vistas {
    Sesion sesion;
    Boveda boveda{&sesion};
    QQmlEngine motor;
    std::unique_ptr<QQuickItem> raiz;
    int n = 0;

    Preferencias prefs;
    Progreso progreso;
    Visor visorPdf;
    Visor moduloAudio{Visor::Audio};
    explicit Vistas(Tema *tema)
    {
        motor.addImageProvider("icono", new Iconos);
        motor.rootContext()->setContextProperty("tema", tema);
        motor.rootContext()->setContextProperty("prefs", &prefs);
        motor.rootContext()->setContextProperty("visorPdf", &visorPdf);
        motor.rootContext()->setContextProperty("moduloAudio", &moduloAudio);
        QQmlComponent c(&motor);
        c.setData(R"(
import QtQuick
import ")" + QUrl::fromLocalFile(QML).toEncoded() + R"("
Item {
    id: raiz
    required property var sesion
    required property var boveda
    QtObject {
        id: lo
        objectName: "lo"
        property string texto: ""
        property string pone: ""
        property bool conPone: false
        property bool caso: false
        property bool palabra: false
        property bool regex: false
        function poner(c, v) { lo[c] = v }
    }
    property var opciones: ({ sangria: "2", nivel: "final", guias: true, listas: true, flechas: true })
    width: 700; height: 600
    Repeater { model: raiz.sesion.vistas
        Vista { modo: vista.grupo ? vista.grupo.modo : 0; width: raiz.width; height: raiz.height; sesion: raiz.sesion; boveda: raiz.boveda; busqueda: lo; opciones: raiz.opciones; visible: vista.grupo !== null; z: vista.grupo && vista.grupo.enfocado ? 1 : 0 }
    }
})", QUrl::fromLocalFile(QML "/prueba.qml"));
        if (c.isError())
            std::printf("%s\n", qPrintable(c.errorString()));
        raiz.reset(qobject_cast<QQuickItem *>(c.createWithInitialProperties({{"sesion", QVariant::fromValue(&sesion)}, {"boveda", QVariant::fromValue(&boveda)}})));
        if (!raiz) {
            std::printf("%s\n", qPrintable(c.errorString()));
            std::exit(1);
        }
        raiz->setParentItem(ventana->contentItem());
        boveda.abrir(carpeta->path());
        VER(QTest::qWaitFor([&] { return boveda.estado() == "lista"; }, 5000));
        boveda.permitirEscribir(true);
    }
    void nota(const QString &s, const char *tipo = ".md")
    {
        const QString r = QStringLiteral("n%1%2").arg(++n).arg(QLatin1String(tipo));
        QFile f(carpeta->filePath(r));
        if (f.open(QIODevice::WriteOnly))
            f.write(s.toUtf8());
        f.close();
        boveda.refrescar();
        if (r.endsWith(QLatin1String(".md")))
            (void)QTest::qWaitFor([&] { sesion.abrir(r, true); return sesion.actual()->ruta() == r; }, 5000);
        else
            boveda.abrirExterna(carpeta->filePath(r));
        QTest::qWait(1);
        ed()->forceActiveFocus();
    }
    QQuickItem *una(QQuickItem *i = nullptr) const
    {
        for (QQuickItem *h : (i ? i : raiz.get())->childItems())
            if (h->property("vista").isValid() && h->isVisible())
                if (auto *v = h->property("vista").value<VistaNota *>(); v->grupo() == sesion.grupo())
                    return h;
        return nullptr;
    }
    QQuickItem *ed() const { return una()->property("texto").value<QQuickItem *>(); }
    Ayudas *ay() const { return una()->property("ayudas").value<Ayudas *>(); }
    QTextDocument *doc() const { return sesion.actual()->documento(); }
    QString texto() const { return sesion.actual()->texto(); }
    int cursor() const { return ed()->property("cursorPosition").toInt(); }
    QString elegido() const { return ed()->property("selectedText").toString(); }
    void en(int p) { ed()->setProperty("cursorPosition", p); QCoreApplication::processEvents(); }
    void tras(const QString &s) { en(int(texto().indexOf(s) + s.size())); }
    // «|» marca dónde está el cursor.
    QString con() const { QString t = texto(); return t.insert(cursor(), QChar(0x2503)); }
    void t(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(ventana, k, m); QCoreApplication::processEvents(); }
    void e(const char *s) { for (; *s; ++s) { QTest::keyClick(ventana, *s); QCoreApplication::processEvents(); } }
    void deshacer() { t(Qt::Key_Z, Qt::ControlModifier); }
    void rehacer() { t(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); }
    double margen(int linea) const { return ed()->property("textDocument").value<QQuickTextDocument *>()->textDocument()->findBlockByNumber(linea).blockFormat().leftMargin(); }
};

// Con el dedo y con el teclado de la pantalla (DOCTEXT_TACTIL).
static void conElDedo(Vistas &s)
{
    QDir(carpeta->path()).mkpath(".doctext");
    const auto pon = [&](const QString &n, const char *t) { QFile f(carpeta->filePath(n)); if (f.open(QIODevice::WriteOnly)) f.write(t); };
    pon(".doctext/etiquetas.md", "- #Huerto·cur\n- #hoja\n");
    pon(".doctext/personas.md", "| Nombre | Centro |\n| --- | --- |\n| Ana Ruiz | CEIP Uno |\n| Óscar Gil | |\n");
    pon("Destino largo.md", "# Primero\n## Segundo\n");
    s.boveda.refrescar();
    VER(QTest::qWaitFor([&] { return s.boveda.notaDe("Destino largo.md") >= 0; }, 5000));
    const auto ofrece = [&] { return s.ay()->sugiriendo() ? s.ay()->sugerencias()->filas().value(s.ay()->marcada()).titulo : QString(); };
    Movil m;
    { // Lo que se ofrece se va filtrando con la palabra a medias.
        s.nota("");
        m.escribir("ver #");
        VER(s.ay()->sugiriendo());
        m.escribir("hue");
        VER(ofrece() == QString::fromUtf8("#Huerto·cur") && s.ay()->sugerencias()->cuantas() == 1);
        s.ay()->elegirSugerencia(0);
        m.reanudar();
        VER(s.texto() == QString::fromUtf8("ver #Huerto·cur"));
        s.nota("");
        m.escribir("/");
        const int todas = s.ay()->sugerencias()->cuantas();
        m.escribir("tab");
        VER(s.ay()->sugiriendo() && s.ay()->sugerencias()->cuantas() < todas && ofrece().contains("abla"));
        m.borrar();
        m.borrar();
        m.borrar();
        VER(s.ay()->sugerencias()->cuantas() == todas);
        m.escribir("tab");
        m.intro();
        VER(s.texto().startsWith("|"));
        s.nota("");
        m.escribir("@osc");
        VER(ofrece() == QString::fromUtf8("@Óscar Gil"));
        m.intro(); // con Intro, el marcado
        VER(s.texto().contains(QString::fromUtf8("Óscar Gil")) && !s.texto().contains('\n'));
        s.nota("");
        m.escribir("[[desti");
        VER(ofrece() == "Destino largo");
        m.escribir("#");
        VER(s.con() == QStringLiteral("[[Destino largo#\u2503") && s.ay()->sugiriendo() && s.ay()->sugerencias()->cuantas() == 2);
        m.escribir("seg");
        VER(s.ay()->sugerencias()->cuantas() == 1);
        s.ay()->elegirSugerencia(0);
        VER(s.con() == QStringLiteral("[[Destino largo#Segundo]]\u2503"));
        s.nota(""); // sin nada que ofrecer, una etiqueta sigue siendo lo escrito
        m.escribir("a #xyz b");
        m.acabar();
        VER(s.texto() == "a #xyz b");
    }
    { // Listas, citas y tablas con Intro.
        s.nota("");
        m.escribir("- uno");
        m.intro();
        VER(s.con() == QStringLiteral("- uno\n- \u2503"));
        m.escribir("dos tres");
        m.intro();
        m.intro();
        VER(s.con() == QStringLiteral("- uno\n- dos tres\n\u2503"));
        m.escribir("1. a");
        m.intro();
        m.escribir("b");
        m.intro();
        VER(s.con() == QStringLiteral("- uno\n- dos tres\n1. a\n2. b\n3. \u2503"));
        s.nota("- [ ] x");
        s.en(7);
        m.escribir("yz");
        m.intro();
        VER(s.con() == QStringLiteral("- [ ] xyz\n- [ ] \u2503"));
        s.nota("| A | B |\n| --- | --- |\n| 1 | 2 |\n");
        s.en(24);
        s.tras("| 1");
        m.escribir("hola");
        m.intro();
        VER(s.texto().contains("| 1hola | 2") && s.texto().count('\n') == 4 && s.cursor() > s.texto().indexOf("1hola") + 8);
        s.nota("```\nab\n```");
        s.tras("ab");
        m.intro();
        VER(s.texto() == "```\nab\n\n```");
    }
    { // Los botones de la barra, con una palabra a medias: el teclado no pone encima la que recuerda.
        s.nota("");
        m.escribir("hola");
        s.ay()->formato("vinetas");
        m.reanudar();
        VER(s.texto() == "- hola");
        s.ay()->formato("mayusculas");
        m.reanudar();
        VER(s.texto() == "- hola" || s.texto() == "- HOLA");
        s.nota("");
        m.escribir("casa");
        s.ay()->formato("titulo1");
        m.reanudar();
        VER(s.texto() == "# casa");
        m.escribir(" azul");
        VER(s.texto() + s.ed()->property("preeditText").toString() == "# casa azul");
        s.ay()->sangrar(true);
        m.acabar();
        VER(s.texto().contains("casa azul"));
        s.nota("uno dos");
        s.en(5);
        m.coger(4, 7, s.texto());
        s.ay()->formato("a-mayusculas");
        m.reanudar();
        VER(!s.texto().contains("dosdos") && s.texto().size() == 7);
    }
    { // Guardar con una palabra a medias: va entera.
        s.nota("uno dos tres");
        s.en(5);
        m.coger(4, 7, s.texto());
        VER(s.texto() == "uno  tres" && s.sesion.actual()->textoEntero() == "uno dos tres");
        s.sesion.actual()->alSalir();
        const auto enDisco = [&] { QFile f(carpeta->filePath(s.sesion.actual()->ruta())); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
        VER(enDisco() == "uno dos tres");
        m.acabar();
        m.escribir("x");
        s.sesion.actual()->guardar();
        VER(enDisco() == "uno dxos tres");
        m.acabar();
        VER(s.texto() == "uno dxos tres");
    }
    { // El teclado coge la palabra que se toca: con varios cursores no se duplica ni se borra.
        s.nota("hola uno\nhola dos\nhola tres\n");
        s.en(4);
        s.ay()->anadirCursor(1);
        s.ay()->anadirCursor(1);
        VER(s.cursor() == 22 && s.ed()->property("inputMethodHints").toInt() & Qt::ImhSensitiveData);
        m.coger(18, 22, s.texto());
        VER(s.texto() == "hola uno\nhola dos\nhola tres\n" && s.ay()->cursores() == 3);
        m.escribir("s");
        VER(s.texto() == "holas uno\nholas dos\nholas tres\n");
        m.escribir("ab");
        m.borrar();
        VER(s.texto() == "holasa uno\nholasa dos\nholasa tres\n" && s.ay()->cursores() == 3);
        m.escribir(" y");
        VER(s.texto() == "holasa y uno\nholasa y dos\nholasa y tres\n");
        m.acabar();
        VER(s.texto() == "holasa y uno\nholasa y dos\nholasa y tres\n");
        s.t(Qt::Key_Escape);
        VER(!(s.ed()->property("inputMethodHints").toInt() & Qt::ImhSensitiveData));
        // A mitad de palabra.
        s.nota("casa\ncasa\n");
        s.en(2);
        s.ay()->anadirCursor(1);
        m.coger(5, 9, s.texto());
        m.escribir("x");
        m.acabar();
        VER(s.texto() == "casax\ncasax\n");
        s.t(Qt::Key_Escape);
    }
    { // El cursor de bloque ocupa una letra, aunque el teclado tenga cogida la palabra.
        Tema::actual()->ponerCursorForma(1);
        s.nota("una casas aqui\n");
        s.en(6);
        const std::function<QQuickItem *(QQuickItem *)> busca = [&](QQuickItem *i) -> QQuickItem * {
            for (QQuickItem *h : i->childItems()) {
                if (h->property("comparte").isValid() && h->property("ancho").isValid())
                    return h;
                if (auto *r = busca(h))
                    return r;
            }
            return nullptr;
        };
        QQuickItem *bloque = busca(s.ed());
        const double normal = bloque ? bloque->property("ancho").toDouble() : 0;
        m.coger(4, 9, s.texto());
        VER(bloque && normal > 4 && bloque->property("ancho").toDouble() < normal * 1.5);
        m.acabar();
        Tema::actual()->ponerCursorForma(0);
    }
    { // Varios cursores.
        s.nota("ab\nab\n");
        s.en(2);
        s.ay()->anadirCursor(1);
        m.escribir("cd");
        VER(s.texto() == "abcd\nabcd\n" && s.ay()->cursores() == 2); // a la vez en los dos, sin esperar a acabar la palabra
        m.escribir(" ");
        VER(s.texto() == "abcd \nabcd \n" && s.ay()->cursores() == 2);
        m.borrar();
        m.borrar();
        VER(s.texto() == "abc\nabc\n");
        m.intro();
        VER(s.texto() == "abc\n\nabc\n\n");
        s.t(Qt::Key_Escape);
    }
    { // El dedo.
        auto *aparato = QTest::createTouchDevice();
        QString g;
        for (int i = 0; i < 200; ++i)
            g += QStringLiteral("línea %1 con palabras\n").arg(i);
        s.nota(g);
        auto *zona = s.ed()->parentItem()->parentItem();
        const auto encoge = [&](bool si) { s.una()->setHeight(si ? 300 : 600); }; // sale el teclado
        const auto punto = [&](int p) {
            QRectF r;
            QMetaObject::invokeMethod(s.ed(), "positionToRectangle", Q_RETURN_ARG(QRectF, r), Q_ARG(int, p));
            return s.ed()->mapToScene(r.center()).toPoint();
        };
        const auto sinFoco = [&] { s.ed()->setFocus(false); encoge(false); QTest::qWait(20); };
        QObject::connect(s.ed(), &QQuickItem::activeFocusChanged, s.ed(), [&] { if (s.ed()->hasActiveFocus()) encoge(true); });
        s.en(0);
        sinFoco();
        zona->setProperty("contentY", 1500);
        QTest::qWait(20);
        const int p = int(g.indexOf("línea 80 ")) + 12;
        QPoint a = punto(p);
        VER(a.y() > 0 && a.y() < 600);
        // Un toque: el cursor, donde se tocó, aunque salga el teclado entre medias. Y queda a la vista.
        QTest::touchEvent(ventana, aparato).press(0, a);
        QTest::qWait(30);
        VER(zona->property("contentY").toDouble() == 1500);
        QTest::touchEvent(ventana, aparato).release(0, a);
        QTest::qWait(50);
        VER(s.cursor() == p && s.ed()->hasActiveFocus() && !s.ay()->tocando());
        VER(punto(p).y() > 0 && punto(p).y() < 300);
        // Desplazar no abre el teclado ni mueve el cursor.
        sinFoco();
        const double antes = zona->property("contentY").toDouble();
        QTest::touchEvent(ventana, aparato).press(0, QPoint(300, 500));
        for (int y = 490; y > 200; y -= 20) {
            QTest::touchEvent(ventana, aparato).move(0, QPoint(300, y));
            QTest::qWait(8);
        }
        QTest::touchEvent(ventana, aparato).release(0, QPoint(300, 200));
        QTest::qWait(1200);
        VER(!s.ed()->hasActiveFocus() && s.cursor() == p && zona->property("contentY").toDouble() > antes + 100 && !s.ay()->tocando());
        // Con una palabra a medias, tocar en otro sitio la termina y va allí.
        s.nota("uno dos tres\n\nfin de todo");
        encoge(false);
        s.en(3);
        m.escribir("abc");
        a = punto(int(s.texto().indexOf("de todo")) + 1);
        QTest::touchEvent(ventana, aparato).press(0, a);
        QTest::qWait(10);
        QTest::touchEvent(ventana, aparato).release(0, a);
        QTest::qWait(30);
        VER(s.texto() == "unoabc dos tres\n\nfin de todo" && s.con().contains(QStringLiteral("d\u2503e todo")));
        // En la fila de guiones de una tabla no se escribe.
        s.nota("| A | B |\n| --- | --- |\n| 1 | 2 |\n");
        encoge(false);
        a = punto(14);
        QTest::touchEvent(ventana, aparato).press(0, a);
        QTest::qWait(10);
        QTest::touchEvent(ventana, aparato).release(0, a);
        QTest::qWait(30);
        VER(s.con().contains(QStringLiteral("| 1\u2503 | 2 |")));
    }
}

static const char *const Agenda = R"(---
tipos:
  VISITA: "#27AE60"
curso: 2026-09-01--2027-07-31
proyectos:
  - "#-UNO·cur·RADIO···"
---

## Tareas

- [ ] 2026-12-20 #-UNO·cur·RADIO··· @Ana Ruiz | Pedir micros
    - [ ] uno
- [ ] 2026-12-29 Sin barra
- [ ] Llamar

## Calendario

### Diciembre 2026-Enero 2027 · semana del 28 - 01

Martes
    - 2026-12-29 16:00-18:00 #-UNO·cur·RADIO··· | SESIÓN 1/3
Miércoles
    - 2026-12-30 09:00 | Ferretería
)";

// La agenda: lo que se hace en la lista y en la ficha, visto en el texto de la nota.
static void enLaAgenda(Vistas &s, bool dedo)
{
    VistaAgenda::ahoraFija = QDateTime(QDate(2026, 12, 29), QTime(12, 0));
    QDir(carpeta->path()).mkpath(".doctext");
    const auto pon = [&](const QString &n, const char *t) { QFile f(carpeta->filePath(n)); if (f.open(QIODevice::WriteOnly)) f.write(t); };
    pon(".doctext/etiquetas.md", "- #-UNO·cur·RADIO···\n- #hoja\n");
    pon(".doctext/personas.md", "| Nombre | Centro |\n| --- | --- |\n| Ana Ruiz | CEIP Uno |\n| Óscar Gil | |\n");
    const QString T = QString::fromUtf8(Agenda);
    s.nota(T);
    QTest::qWait(60);
    QQuickItem *a = s.una()->property("agendaVista").value<QQuickItem *>();
    VER(a && s.una()->property("enAgenda").toBool());
    if (!a)
        return;
    auto *modelo = a->property("modelo").value<VistaAgenda *>();
    modelo->setProperty("vista", "lista");
    QTest::qWait(20);
    auto *lista = a->findChild<QQuickItem *>("listaAgenda");
    QObject *ficha = nullptr;
    for (QObject *o : a->findChildren<QObject *>())
        if (o->property("borrador").isValid())
            ficha = o;
    VER(modelo && lista && ficha);
    const auto abierta = [&] { return ficha->property("opened").toBool(); };
    const auto espera = [] { QTest::qWait(260); };
    const auto asunto = [&] { return a->window()->contentItem()->parentItem() ? ventana->activeFocusItem() : ventana->activeFocusItem(); };
    const auto marcar = [&](int ln) { a->setProperty("marcada", ln); QMetaObject::invokeMethod(a, "enfocar"); };
    const auto linea = [&](const char *que) { return int(s.texto().left(s.texto().indexOf(QString::fromUtf8(que))).count('\n')); };
    VER(s.texto() == T);
    if (dedo) {
        auto *aparato = QTest::createTouchDevice();
        const auto fila = [&](int ln) {
            for (QQuickItem *h : lista->property("contentItem").value<QQuickItem *>()->childItems())
                if (h->property("ln").isValid() && h->property("ln").toInt() == ln && h->property("tipo").toString() == "elemento")
                    return h->mapToScene(QPointF(h->width() / 2, h->height() / 2)).toPoint();
            return QPoint();
        };
        const auto pasar = [&](QPoint p, int dx, int dy) {
            QTest::touchEvent(ventana, aparato).press(0, p);
            for (int i = 1; i <= 10; ++i) {
                QTest::qWait(8);
                QTest::touchEvent(ventana, aparato).move(0, p + QPoint(dx * i / 10, dy * i / 10));
            }
            QTest::touchEvent(ventana, aparato).release(0, p + QPoint(dx, dy));
            espera();
        };
        QPoint p = fila(linea("Sin barra"));
        VER(!p.isNull());
        pasar(p, 50, 0); // poco: no hace nada
        VER(s.texto() == T && !abierta());
        pasar(p, 160, 0);
        VER(modelo->filaDe(linea("Sin barra")) >= 0 && s.texto().contains("    - 2026-12-29") && !s.texto().contains("- [ ] 2026-12-29"));
        modelo->deshacer();
        espera();
        VER(s.texto() == T);
        pasar(fila(linea("Sin barra")), -160, 0);
        VER(!s.texto().contains("Sin barra"));
        modelo->deshacer();
        espera();
        VER(s.texto() == T);
        pasar(fila(linea("Sin barra")), 10, -160); // hacia arriba, desplaza
        VER(s.texto() == T && !abierta());
        lista->setProperty("contentY", lista->property("originY"));
        espera();
        { // Mantenerla pulsada y llevarla a otro día: en la lista y a la tira de arriba.
            const auto llevar = [&](QPoint de, QPoint a) {
                QTest::touchEvent(ventana, aparato).press(0, de);
                QTest::qWait(900);
                for (int i = 1; i <= 10; ++i) {
                    QTest::touchEvent(ventana, aparato).move(0, de + (a - de) * i / 10);
                    QTest::qWait(20);
                }
                QTest::touchEvent(ventana, aparato).release(0, a);
                espera();
            };
            llevar(fila(linea("Sin barra")), fila(linea("Ferreter")));
            VER(s.texto().contains("- [ ] 2026-12-30 | Sin barra") && !abierta());
            modelo->deshacer();
            espera();
            VER(s.texto() == T);
            // La tira: siete casillas; el jueves es la cuarta.
            const QPoint jueves = a->mapToScene(QPointF(6 + (a->width() - 12) / 7 * 3.5, 48 + 30)).toPoint();
            llevar(fila(linea("Sin barra")), jueves);
            VER(s.texto().contains("- [ ] 2026-12-31 | Sin barra"));
            modelo->deshacer();
            espera();
            VER(s.texto() == T);
            // Sin moverla: su menú.
            const QPoint aqui = fila(linea("Sin barra"));
            QTest::touchEvent(ventana, aparato).press(0, aqui);
            QTest::qWait(900);
            QTest::touchEvent(ventana, aparato).release(0, aqui);
            espera();
            QObject *menu = nullptr;
            for (QObject *o : a->findChildren<QObject *>())
                if (o->property("conCuenta").isValid() && o->property("opened").toBool())
                    menu = o;
            VER(menu && !abierta() && s.texto() == T);
            if (menu)
                QMetaObject::invokeMethod(menu, "close");
            espera();
        }
        // Tocar la abre; salir sin cambiar nada no toca el archivo.
        pasar(fila(linea("Sin barra")), 0, 0);
        VER(abierta());
        s.t(Qt::Key_Escape);
        espera();
        VER(!abierta() && s.texto() == T);
        // Escribir en la ficha con el teclado de la pantalla, que lleva la palabra a medias.
        QMetaObject::invokeMethod(a, "anadir", Q_ARG(QString, QString()));
        espera();
        VER(abierta() && ventana->activeFocusItem() && ventana->activeFocusItem()->objectName() == "asuntoAgenda");
        Movil m;
        for (const char *t : {"mañana", " ", "17:00", " ", "#rad"}) {
            m.escribir(QString::fromUtf8(t));
            QTest::qWait(20);
            m.reanudar();
        }
        VER(ficha->property("dia") == "2026-12-30" && ficha->property("hora") == "17:00" && ficha->property("clase") == "evento");
        m.acabar();
        s.t(Qt::Key_Return);
        QTest::qWait(20);
        VER(ficha->property("proyectos").toStringList() == QStringList(QString::fromUtf8("#-UNO·cur·RADIO···")));
        m.escribir("Probar");
        m.acabar();
        s.t(Qt::Key_Return);
        espera();
        VER(!abierta() && s.texto().contains(QString::fromUtf8("- 2026-12-30 17:00------ #-UNO·cur·RADIO··· | Probar\n")));
        return;
    }
    // Moverse, convertir, borrar y deshacer.
    QMetaObject::invokeMethod(a, "enfocar");
    s.t(Qt::Key_Home);
    VER(a->property("marcada").toInt() == linea("Pedir micros"));
    s.t(Qt::Key_Down);
    VER(a->property("marcada").toInt() == linea("Sin barra"));
    s.t(Qt::Key_End);
    VER(a->property("marcada").toInt() == linea("Llamar"));
    marcar(linea("Ferreter"));
    s.e("e");
    espera();
    VER(s.texto().contains(QString::fromUtf8("- [ ] 2026-12-30 09:00 | Ferretería")) && a->property("marcada").toInt() == linea("Ferreter"));
    s.e("e");
    espera();
    VER(s.texto().contains(QString::fromUtf8("    - 2026-12-30 09:00------ | Ferretería")));
    s.t(Qt::Key_Z, Qt::ControlModifier);
    s.t(Qt::Key_Z, Qt::ControlModifier);
    espera();
    VER(s.texto() == T);
    marcar(linea("Llamar"));
    s.t(Qt::Key_Delete);
    espera();
    VER(!s.texto().contains("Llamar") && a->property("marcada").toInt() >= 0);
    s.t(Qt::Key_Z, Qt::ControlModifier);
    espera();
    VER(s.texto() == T);
    // Añadir escribiendo seguido.
    QMetaObject::invokeMethod(a, "enfocar");
    s.e("n");
    espera();
    VER(abierta() && asunto() && asunto()->objectName() == "asuntoAgenda");
    s.e("jueves 10:00-11:30 @osc");
    QTest::qWait(20);
    VER(ficha->property("dia") == "2026-12-31" && ficha->property("horaFin") == "11:30");
    s.t(Qt::Key_Return);
    s.e("Revisar");
    s.t(Qt::Key_Return);
    espera();
    VER(!abierta() && s.texto().contains(QString::fromUtf8("Jueves\n    - 2026-12-31 10:00-11:30 @Óscar Gil | Revisar\n")));
    // Una etiqueta corriente se queda en el texto; la de una actividad, en su sitio.
    QMetaObject::invokeMethod(a, "enfocar");
    s.e("n");
    espera();
    s.e("#hoj");
    s.t(Qt::Key_Return);
    s.e("Regar #rad");
    s.t(Qt::Key_Return);
    s.t(Qt::Key_Return);
    espera();
    VER(s.texto().contains(QString::fromUtf8("- [ ] #-UNO·cur·RADIO··· | #hoja Regar\n")));
    // Editar: Intro guarda, Esc lo deja como estaba y tocar fuera guarda.
    s.nota(T);
    QTest::qWait(60);
    a = s.una()->property("agendaVista").value<QQuickItem *>();
    VER(a);
    if (!a)
        return;
    modelo = a->property("modelo").value<VistaAgenda *>();
    lista = a->findChild<QQuickItem *>("listaAgenda");
    for (QObject *o : a->findChildren<QObject *>())
        if (o->property("borrador").isValid())
            ficha = o;
    for (const Qt::Key k : {Qt::Key_Escape, Qt::Key_Return}) {
        marcar(linea("Pedir micros"));
        s.t(Qt::Key_Return);
        espera();
        VER(abierta());
        s.t(Qt::Key_End);
        s.e(" nuevos");
        s.t(k);
        espera();
        VER(!abierta() && s.texto() == (k == Qt::Key_Escape ? T : QString(T).replace("Pedir micros", "Pedir micros nuevos")));
    }
    marcar(linea("Pedir micros"));
    s.t(Qt::Key_Return);
    espera();
    s.t(Qt::Key_End);
    s.e(" ya");
    QTest::mouseClick(ventana, Qt::LeftButton, {}, QPoint(5, 590));
    espera();
    VER(!abierta() && s.texto().contains("Pedir micros nuevos ya\n    - [ ] uno"));
    // Filtrar y buscar.
    modelo->setProperty("filtro", "evento");
    VER(modelo->filaDe(linea("Pedir micros")) < 0 && modelo->filaDe(linea("Ferreter")) >= 0);
    modelo->setProperty("filtro", "todo");
    // Lo que se busca deja solo lo que coincide, y se puede ir de uno a otro.
    modelo->setProperty("busca", "@ana micrs");
    VER(modelo->filaDe(linea("Pedir micros")) >= 0 && modelo->filaDe(linea("Ferreter")) < 0 && modelo->hallados() == QVariantList{linea("Pedir micros")});
    VER(modelo->otroHallado(-1, modelo->property("hoy").toString(), 1) == linea("Pedir micros") && modelo->halladosEn("lista", modelo->property("hoy").toString()) == 1);
    espera();
    modelo->setProperty("busca", "zzz");
    VER(modelo->rowCount() == 0 && modelo->hallados().isEmpty() && modelo->otroHallado(-1, "2026-12-01", 1) == -1);
    modelo->setProperty("busca", "");
    VER(modelo->filaDe(linea("Ferreter")) >= 0);
    espera();
    // Cualquier día elegido se ve, aunque haya pasado o esté vacío.
    for (const char *d : {"2026-11-03", "2027-02-02"}) {
        QMetaObject::invokeMethod(a, "irADia", Q_ARG(QString, QString(d)));
        const int i = modelo->filaDeDia(d);
        VER(i >= 0 && modelo->data(modelo->index(i), Qt::UserRole + 4).toString() == d);
    }
    QMetaObject::invokeMethod(a, "irADia", Q_ARG(QString, modelo->property("hoy").toString()));
    VER(modelo->property("desde").toString().isEmpty() && modelo->filaDeDia("2027-02-02") < 0);
    { // Las otras vistas, con el teclado y arrastrando.
        const QString T2 = QString(T).replace("proyectos:", "categorias:\n  - Revisar\nproyectos:");
        s.raiz->setSize(QSizeF(1200, 600));
        ventana->resize(1200, 600);
        s.nota(T2);
        QTest::qWait(60);
        a = s.una()->property("agendaVista").value<QQuickItem *>();
        VER(a);
        if (!a)
            return;
        modelo = a->property("modelo").value<VistaAgenda *>();
        for (QObject *o : a->findChildren<QObject *>())
            if (o->property("borrador").isValid())
                ficha = o;
        const auto enfocar = [&] { QMetaObject::invokeMethod(a, "enfocar"); QCoreApplication::processEvents(); };
        // El centro de una tarjeta o de lo que tenga ese «destino».
        std::function<QQuickItem *(QQuickItem *, const std::function<bool(QQuickItem *)> &)> hallar = [&](QQuickItem *i, const std::function<bool(QQuickItem *)> &vale) -> QQuickItem * {
            if (!i->isVisible())
                return nullptr;
            if (vale(i))
                return i;
            for (QQuickItem *h : i->childItems())
                if (QQuickItem *x = hallar(h, vale))
                    return x;
            return nullptr;
        };
        const auto medio = [&](const std::function<bool(QQuickItem *)> &vale, double y = 0.5) {
            QQuickItem *i = hallar(a, vale);
            VER(i);
            return i ? i->mapToScene(QPointF(i->width() / 2, i->height() * y)).toPoint() : QPoint();
        };
        const auto tarjeta = [&](const char *que) { const int ln = linea(que); return medio([ln](QQuickItem *i) { return i->property("corrida").isValid() && i->property("f").toMap().value("ln", -1).toInt() == ln; }, 0.7); };
        const auto donde = [&](const char *destino) { return medio([destino](QQuickItem *i) { return i->property("destino").toString() == QString::fromUtf8(destino) && i->property("containsDrag").isValid(); }); };
        const auto llevar = [&](QPoint de, QPoint a) {
            QTest::mousePress(ventana, Qt::LeftButton, {}, de);
            for (int i = 1; i <= 10; ++i) {
                QTest::mouseMove(ventana, de + (a - de) * i / 10);
                QTest::qWait(20);
            }
            QTest::mouseRelease(ventana, Qt::LeftButton, {}, a);
            espera();
        };
        enfocar();
        s.e("2");
        QTest::qWait(60);
        VER(modelo->property("vista") == "semana" && a->property("ancha").toBool());
        llevar(tarjeta("Sin barra"), donde("dia:2026-12-31"));
        VER(s.texto().contains("- [ ] 2026-12-31 | Sin barra") && !abierta());
        s.t(Qt::Key_Z, Qt::ControlModifier);
        espera();
        VER(s.texto() == T2);
        llevar(tarjeta("Ferreter"), donde("dia:2027-01-02")); // el sábado, vacío y estrecho
        VER(s.texto().contains(QString::fromUtf8("Sábado\n    - 2027-01-02 09:00------ | Ferretería")));
        s.t(Qt::Key_Z, Qt::ControlModifier);
        espera();
        a->setProperty("marcada", -1);
        s.t(Qt::Key_Down); // la primera de hoy
        VER(a->property("marcada").toInt() == linea("Pedir micros"));
        s.t(Qt::Key_Right);
        VER(a->property("marcada").toInt() == linea("Ferreter"));
        s.t(Qt::Key_PageDown);
        VER(a->property("dia") == "2027-01-05");
        s.t(Qt::Key_Home);
        VER(a->property("dia") == "2026-12-29");
        s.e("3");
        QTest::qWait(60);
        VER(modelo->property("vista") == "mes");
        llevar(medio([&](QQuickItem *i) { return i->property("tinte").isValid() && i->property("modelData").toMap().value("ln", -1).toInt() == linea("Ferreter"); }), donde("dia:2026-12-10"));
        VER(s.texto().contains(QString::fromUtf8("2026-12-10 09:00------ | Ferretería")));
        s.t(Qt::Key_Z, Qt::ControlModifier);
        espera();
        VER(s.texto() == T2);
        s.t(Qt::Key_Down);
        VER(a->property("dia") == "2027-01-05");
        s.e("t4");
        QTest::qWait(60);
        VER(modelo->property("vista") == "ano" && modelo->ano("2026-12-29").size() == 12 && modelo->ano("2026-12-29")[0].toMap()["dia"] == "2026-09-01");
        s.e("5");
        QTest::qWait(60);
        VER(modelo->property("vista") == "tablero");
        llevar(tarjeta("Llamar"), donde("cat:Revisar"));
        VER(s.texto().contains("## Revisar\n\n- [ ] Llamar"));
        llevar(tarjeta("Llamar"), donde("evento"));
        VER(s.texto().contains("    - 2026-12-29 ----------- | Llamar"));
        s.t(Qt::Key_Z, Qt::ControlModifier);
        espera();
        // No se borra una categoría con tareas; renombrarla las conserva.
        VER(!modelo->categoria("borrar", "Revisar").value("ok").toBool() && modelo->categoria("renombrar", "Revisar", "Mirar").value("ok").toBool());
        VER(s.texto().contains("## Mirar\n\n- [ ] Llamar") && modelo->tareasDe("Mirar") == 1);
        // Editarla no la saca de su categoría.
        a->setProperty("marcada", linea("Llamar"));
        enfocar();
        s.t(Qt::Key_Return);
        espera();
        s.t(Qt::Key_End);
        s.e(" ya");
        s.t(Qt::Key_Return);
        espera();
        VER(s.texto().contains("## Mirar\n\n- [ ] Llamar ya"));
        // Subtareas: en una nueva y en una que ya está.
        enfocar();
        s.e("n");
        espera();
        s.e("Con partes");
        const auto nueva = [&] { QQuickItem *n = nullptr; for (QObject *o : ficha->property("contentItem").value<QQuickItem *>()->findChildren<QObject *>("subNueva")) n = qobject_cast<QQuickItem *>(o); return n; };
        VER(nueva());
        nueva()->forceActiveFocus();
        s.e("primera");
        s.t(Qt::Key_Return);
        s.e("segunda");
        s.t(Qt::Key_Return);
        VER(abierta());
        s.t(Qt::Key_Return);
        espera();
        VER(!abierta() && s.texto().contains("Con partes\n    - [ ] primera\n    - [ ] segunda\n"));
        a->setProperty("marcada", linea("Con partes"));
        s.t(Qt::Key_Return);
        espera();
        nueva()->forceActiveFocus();
        s.e("tercera");
        s.t(Qt::Key_Return);
        VER(s.texto().contains("    - [ ] segunda\n    - [ ] tercera\n"));
        s.t(Qt::Key_Return);
        espera();
        VER(!abierta());
        // Varias a la vez.
        for (const char *q : {"Llamar ya", "Ferreter"})
            QMetaObject::invokeMethod(a, "alternar", Q_ARG(int, linea(q)));
        VER(a->property("cuantas").toInt() == 2);
        QMetaObject::invokeMethod(a, "enVarias", Q_ARG(QString, QString("manana")), Q_ARG(QVariant, QVariant()));
        espera();
        VER(a->property("cuantas").toInt() == 0 && s.texto().contains("- [ ] 2026-12-30 | Llamar ya") && s.texto().contains(QString::fromUtf8("- 2026-12-30 09:00")));
        // Cuentas atrás: se ponen y se quitan, y la etiqueta no sale en el asunto.
        VER(modelo->ponerCuenta(linea("Ferreter"), true).value("ok").toBool() && s.texto().contains(QString::fromUtf8("Ferretería #countdown")));
        VER(modelo->cuentas().size() == 1 && modelo->cuentas()[0].toMap()["queda"].toInt() == 1 && modelo->datosDe(linea("Ferreter"))["texto"] == QString::fromUtf8("Ferretería"));
        VER(modelo->ponerCuenta(linea("Ferreter"), false).value("ok").toBool() && modelo->cuentas().isEmpty());
        s.e("1");
        s.raiz->setSize(QSizeF(700, 600));
        ventana->resize(700, 600);
        s.nota(T);
        s.una();
        QTest::qWait(60);
        VER(modelo->property("vista") == "lista");
    }
    s.nota(QString(T).replace("Pedir micros", "Pedir micros nuevos ya"));
    // El buscador de todo.
    const auto hallado = [&](const QString &q) {
        s.boveda.buscar(q);
        (void)QTest::qWaitFor([&] { return !s.boveda.buscando(); }, 5000);
        QStringList r;
        for (const Fila &f : s.boveda.resultados()->filas())
            r += f.tipo + ':' + f.titulo;
        return r;
    };
    VER(hallado("#radio ses").contains(QString::fromUtf8("agenda:SESIÓN 1/3")));
    VER(hallado("@an").contains("completa:Ana Ruiz") || hallado("@an").contains("completa:@Ana Ruiz"));
    VER(s.boveda.completar("micro @an", "@Ana Ruiz") == "micro @Ana_Ruiz ");
    VER(hallado("@Ana_Ruiz ").contains("agenda:Pedir micros nuevos ya"));
    // Ver el texto y volver.
    s.una()->setProperty("pedido", 0);
    QTest::qWait(30);
    VER(s.ed()->isVisible() && !s.una()->property("agendaVista").value<QQuickItem *>());
    s.una()->setProperty("pedido", 2);
    QTest::qWait(30);
    VER(!s.ed()->isVisible());
    VistaAgenda::ahoraFija = {};
}

static const char *const Procesos = R"(# ▒ CENTROS ▒▒▒

| ROBLE    | OLMO     | PINO     | ░░░ | CENTRO   |                    |
| -------- | -------- | -------- | --- | -------- | ------------------ |
|     7200 |     7201 |     7202 | ░░░ | NUM_PLAN |                    |
| ──────── | ──────── | ──────── | ░░░ | ──────── | ==CIERRE==         |
| FIN_COMU | FIN_COMU | FIN_COMU | ░░░ | FIN_COMU | Informe final      |
| ──────── | ──────── | ──────── | ░░░ | ──────── | ==SEGUIMIENTO==    |
| ████████ | SEG_COMU | SEG_COMU | ░░░ | SEG_COMU | Informe en COMÚN   |
| SEG_NOTA | SEG_NOTA | ▒▒▒▒▒▒▒▒ | ░░░ | SEG_NOTA | Informe en notas   |
| 'SEG_DOC | ████████ | 'SEG_DOC | ░░░ | 'SEG_DOC | Recibida la carta  |

# ▒ ACTIVIDADES ▒▒▒

| ROBLE    |          | OLMO     | ░░░ | CENTRO   |                    |
| -------- | -------- | -------- | --- | -------- | ------------------ |
| cur      |          | sem      | ░░░ | TIPO     |                    |
| RADIO··· |          | HUERTO·· | ░░░ | TÍTULO   |                    |
| ──────── |          | ──────── | ░░░ | ──────── | ==DESARROLLO==     |
| ████████ |          | H_FIRMAS | ░░░ | H_FIRMAS | Hojas de firmas    |
| CALENDAR |          | CALENDAR | ░░░ | CALENDAR | En el calendario   |
| ──────── | ──────── | ──────── | ░░░ | ──────── | ==PONENTES==       |
| Ana      | Ponente  | Óscar    | ░░░ | Ponente  | Nombre             |
| Ruiz     | Ponente  | Gil      | ░░░ | Ponente  | Primer apellido    |
|   8h 60€ |   8h 60€ |   300,00 | ░░░ |   8h 60€ | Importe enseñanzas |
)";

// Los procesos: marcar de una en una, por tandas y con el dedo; importes, plegado y buscador.
static void enLosProcesos(Vistas &s, bool dedo)
{
    QSettings("DOCTextPlus", "DOCTextPlus").remove("procesos");
    const QString T = QString::fromUtf8(Procesos);
    if (!dedo) {
        s.raiz->setSize(QSizeF(1200, 600));
        ventana->resize(1200, 600);
    }
    s.nota(T);
    QTest::qWait(60);
    QQuickItem *p = s.una()->property("procesosVista").value<QQuickItem *>();
    VER(p && s.una()->property("enProcesos").toBool() && s.texto() == T);
    if (!p)
        return;
    auto *modelo = p->property("modelo").value<VistaProcesos *>();
    const auto espera = [] { QTest::qWait(60); };
    const auto cambia = [&](const char *a, const char *b) { return QString(T).replace(QString::fromUtf8(a), QString::fromUtf8(b)); };
    std::function<QQuickItem *(QQuickItem *, const std::function<bool(QQuickItem *)> &)> hallar = [&](QQuickItem *i, const std::function<bool(QQuickItem *)> &vale) -> QQuickItem * {
        if (!i->isVisible())
            return nullptr;
        if (vale(i))
            return i;
        for (QQuickItem *h : i->childItems())
            if (QQuickItem *x = hallar(h, vale))
                return x;
        return nullptr;
    };
    // El centro de una casilla de la tabla.
    const auto casilla = [&](int fila, int col) {
        QQuickItem *r = hallar(p, [&](QQuickItem *i) { return i->property("clave").isValid() && i->property("celdas").isValid() && i->property("fila").toInt() == fila; });
        FilaDeCasillas *f = r ? r->findChild<FilaDeCasillas *>() : nullptr;
        if (!f && r)
            f = qobject_cast<FilaDeCasillas *>(hallar(r, [](QQuickItem *i) { return qobject_cast<FilaDeCasillas *>(i) != nullptr; }));
        VER(f);
        return f ? f->mapToScene(QPointF(f->xDe(col) + 35, f->height() / 2)).toPoint() : QPoint();
    };
    QObject *valor = nullptr, *deUnPaso = nullptr;
    for (QObject *o : p->findChildren<QObject *>()) {
        if (o->property("tarifa").isValid())
            valor = o;
        if (o->property("cuales").isValid() && o->property("valor").isValid())
            deUnPaso = o;
    }
    VER(valor && deUnPaso);
    const auto abierto = [](QObject *o) { return o->property("opened").toBool(); };
    // Solo se despliega lo que está a medias.
    VER(modelo->filaDe(6) >= 0 && modelo->filaDe(4) < 0);
    if (dedo) {
        auto *aparato = QTest::createTouchDevice();
        const auto tocar = [&](QPoint q, int cuanto = 20) {
            QTest::touchEvent(ventana, aparato).press(0, q);
            QTest::qWait(cuanto);
            QTest::touchEvent(ventana, aparato).release(0, q);
            espera();
        };
        // En estrecho, primero la lista; en la ficha, un toque marca.
        p->setProperty("vista", "lista");
        espera();
        p->setProperty("entidad", 1);
        espera();
        const auto paso = [&](const char *nombre) {
            QQuickItem *i = hallar(p, [&](QQuickItem *x) { return x->property("esSub").isValid() && x->property("que").toMap().value("nombre") == QString::fromUtf8(nombre); });
            VER(i);
            return i ? i->mapToScene(QPointF(120, i->height() / 2)).toPoint() : QPoint();
        };
        tocar(paso("Informe en COMÚN"));
        VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ████████ |"));
        tocar(paso("Informe en COMÚN"));
        VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ▒▒▒▒▒▒▒▒ |"));
        tocar(paso("Informe en COMÚN"));
        VER(s.texto() == T);
        // La tabla: mantener pulsada empieza a elegir; después, cada toque añade.
        p->setProperty("entidad", -1);
        p->setProperty("vista", "tabla");
        espera();
        tocar(casilla(6, 1), 900);
        VER(p->property("cuantas").toInt() == 1 && s.texto() == T);
        tocar(casilla(7, 0));
        VER(p->property("cuantas").toInt() == 2 && s.texto() == T);
        QMetaObject::invokeMethod(p, "aplicarElegidas", Q_ARG(QString, QString("d")));
        VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ████████ |").replace("| SEG_NOTA | SEG_NOTA |", QString::fromUtf8("| ████████ | SEG_NOTA |")) && p->property("cuantas").toInt() == 0);
        p->setProperty("vista", "");
        return;
    }
    // Con el teclado.
    QMetaObject::invokeMethod(p, "enfocar");
    s.t(Qt::Key_Down);
    VER(p->property("fila").toInt() == 6 && p->property("col").toInt() == 0);
    s.t(Qt::Key_Right);
    s.t(Qt::Key_Space);
    VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ████████ |"));
    s.t(Qt::Key_Space);
    VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ▒▒▒▒▒▒▒▒ |"));
    s.t(Qt::Key_Return);
    VER(s.texto() == T);
    s.e("n");
    VER(s.texto() == cambia("| ████████ | SEG_COMU |", "| ████████ | ▒▒▒▒▒▒▒▒ |"));
    s.t(Qt::Key_Z, Qt::ControlModifier);
    VER(s.texto() == T);
    s.t(Qt::Key_Down, Qt::ShiftModifier);
    s.t(Qt::Key_Right, Qt::ShiftModifier);
    VER(p->property("cuantas").toInt() == 4);
    // Varias: todas al que sigue al de la primera, y siguen elegidas para dar la vuelta.
    for (const char *q : {"████████", "▒▒▒▒▒▒▒▒", ""}) {
        s.t(Qt::Key_Space);
        const QString x = QString::fromUtf8(q), a = x.isEmpty() ? "SEG_COMU" : x, b = x.isEmpty() ? "SEG_NOTA" : x;
        VER(p->property("cuantas").toInt() == 4 && s.texto() == cambia("| ████████ | SEG_COMU | SEG_COMU |", "| ████████ | @a | @a |").replace("@a", a).replace(QString::fromUtf8("| SEG_NOTA | SEG_NOTA | ▒▒▒▒▒▒▒▒ |"), "| SEG_NOTA | " + b + " | " + b + " |"));
    }
    for (int i = 0; i < 3; ++i)
        s.t(Qt::Key_Z, Qt::ControlModifier);
    VER(s.texto() == T && p->property("cuantas").toInt() == 4);
    s.e("d");
    VER(p->property("cuantas").toInt() == 0 && s.texto() == cambia("| ████████ | SEG_COMU | SEG_COMU |", "| ████████ | ████████ | ████████ |").replace(QString::fromUtf8("| SEG_NOTA | SEG_NOTA | ▒▒▒▒▒▒▒▒ |"), QString::fromUtf8("| SEG_NOTA | ████████ | ████████ |")));
    s.t(Qt::Key_Z, Qt::ControlModifier);
    VER(s.texto() == T);
    // Con el ratón: un clic, y arrastrar para elegir.
    QTest::mouseClick(ventana, Qt::LeftButton, {}, casilla(8, 0));
    espera();
    VER(s.texto() == cambia("| 'SEG_DOC | ████████ |", "| ████████ | ████████ |"));
    s.t(Qt::Key_Z, Qt::ControlModifier);
    const QPoint a = casilla(6, 0), b = casilla(8, 2);
    QTest::mousePress(ventana, Qt::LeftButton, {}, a);
    for (int i = 1; i <= 8; ++i) {
        QTest::mouseMove(ventana, a + (b - a) * i / 8);
        QTest::qWait(10);
    }
    QTest::mouseRelease(ventana, Qt::LeftButton, {}, b);
    espera();
    VER(p->property("cuantas").toInt() == 9 && s.texto() == T);
    QTest::mouseClick(ventana, Qt::LeftButton, Qt::ControlModifier, casilla(7, 2));
    VER(p->property("cuantas").toInt() == 8);
    s.t(Qt::Key_Escape);
    VER(p->property("cuantas").toInt() == 0);
    // Un paso en todos.
    QMetaObject::invokeMethod(deUnPaso, "abrir", Q_ARG(int, 6));
    QTest::qWait(100);
    VER(abierto(deUnPaso) && modelo->paso(6).value("quedan").toInt() == 2);
    s.t(Qt::Key_Down);
    s.t(Qt::Key_Space);
    VER(modelo->paso(6).value("quedan").toInt() == 1);
    s.t(Qt::Key_Escape);
    QTest::qWait(100);
    modelo->deshacer();
    VER(s.texto() == T);
    // Plegar y ocultar; en los ajustes, para siempre.
    modelo->plegar("SEGUIMIENTO");
    VER(modelo->filaDe(6) < 0);
    modelo->ponerModo("cen", "CIERRE", "a");
    VER(modelo->filaDe(4) >= 0);
    modelo->ponerModo("cen", "CIERRE", "");
    modelo->plegar("SEGUIMIENTO");
    // Las actividades: sus ponentes y sus importes.
    QMetaObject::invokeMethod(p, "enfocar");
    s.e("2");
    espera();
    VER(modelo->hoja() == "act" && modelo->columnas() == "cxc" && modelo->entidades().size() == 2);
    VER(modelo->entidades()[0].toMap()["etapa"] == "Desarrollo · 1 de 2");
    QVariantMap f = modelo->ficha(1);
    VER(f["col"].toInt() == 0 && f["nombre"] == QString::fromUtf8("ROBLE·cur·RADIO"));
    QMetaObject::invokeMethod(valor, "abrir", Q_ARG(int, 10), Q_ARG(int, 0));
    QTest::qWait(100);
    VER(abierto(valor) && ventana->activeFocusItem() && ventana->activeFocusItem()->objectName() == "horasProcesos");
    s.t(Qt::Key_A, Qt::ControlModifier);
    s.e("2,5");
    VER(valor->property("cuenta").toMap()["importe"] == "150,00");
    s.t(Qt::Key_Return);
    QTest::qWait(100);
    VER(!abierto(valor) && s.texto() == cambia("|   8h 60€ |   8h 60€ |   300,00 |", "| 2,5h 60€ |   8h 60€ |   300,00 |"));
    modelo->deshacer();
    VER(s.texto() == T);
    // El buscador de todo.
    const auto hallado = [&](const QString &q) {
        s.boveda.buscar(q);
        (void)QTest::qWaitFor([&] { return !s.boveda.buscando(); }, 5000);
        QStringList r;
        for (const Fila &x : s.boveda.resultados()->filas())
            if (x.tipo == "proceso")
                r += x.titulo;
        return r;
    };
    VER(hallado("#roble") == QStringList({"ROBLE", QString::fromUtf8("ROBLE·cur·RADIO")}));
    VER(hallado("#radio @ana") == QStringList(QString::fromUtf8("ROBLE·cur·RADIO")) && hallado("#huerto @ana").isEmpty());
    VER(hallado("@Oscar_Gil") == QStringList(QString::fromUtf8("OLMO·sem·HUERTO")));
    VER(hallado("informe notas") == QStringList("Informe en notas"));
    // Y lleva a su sitio.
    int linea = -1;
    for (const Fila &x : s.boveda.resultados()->filas())
        if (x.tipo == "proceso")
            linea = x.linea;
    QMetaObject::invokeMethod(p, "irA", Q_ARG(int, linea));
    QTest::qWait(100);
    VER(modelo->hoja() == "cen" && !abierto(deUnPaso) && p->property("fila").toInt() == 7 && p->property("col").toInt() == 0 && modelo->filaDe(7) >= 0);
    // A la casilla en la que se cruzan un centro y un paso, aunque su bloque esté plegado; o al ponente.
    const auto lleva = [&](const QString &q, const QString &hoja, int fila, int col) {
        const QStringList r = hallado(q);
        int linea = -1;
        for (const Fila &x : s.boveda.resultados()->filas())
            if (x.tipo == "proceso" && linea < 0)
                linea = x.linea;
        modelo->plegarTodo(true);
        QMetaObject::invokeMethod(p, "irA", Q_ARG(int, linea));
        QTest::qWait(60);
        return modelo->hoja() == hoja && p->property("fila").toInt() == fila && p->property("col").toInt() == col && modelo->filaDe(fila) >= 0;
    };
    VER(lleva("olmo informe final", "cen", 4, 1));
    VER(lleva("#pino carta", "cen", 8, 2));
    VER(lleva("#huerto importe", "act", 10, 2));
    VER(lleva("@Oscar_Gil", "act", 8, 2));
    VER(lleva("#olmo-", "cen", 7, 1)); // solo el centro: el paso por el que va
    // Organizar.
    modelo->setProperty("hoja", "cen");
    VER(modelo->columnasOrden().size() == 4 && modelo->columnasOrden()[3].toMap()["fijo"].toBool() && modelo->filasOrden().size() == 6);
    VER(modelo->moverColumna(2, 0).value("ok").toBool() && s.texto().contains(QString::fromUtf8("| PINO     | ROBLE    | OLMO     | ░░░ |")) && s.texto().contains(QString::fromUtf8("|     7202 |     7200 |     7201 | ░░░ |")));
    modelo->deshacer();
    VER(s.texto() == T);
    QVariantMap nuevo = modelo->anadirEntidad(QString::fromUtf8("#-ENCINA-------------"), {"7203"}, -1);
    VER(nuevo["ok"].toBool() && nuevo["col"].toInt() == 3 && s.texto().contains(QString::fromUtf8("| PINO     | ENCINA   | ░░░ |")) && s.texto().contains(QString::fromUtf8("| 'SEG_DOC | 'SEG_DOC | ░░░ |")));
    VER(!modelo->anadirEntidad("#-ENCINA", {}, -1)["ok"].toBool() && !modelo->anadirEntidad(QString::fromUtf8("#-ENCINA·cur·X"), {}, -1)["ok"].toBool());
    modelo->deshacer();
    VER(s.texto() == T);
    VER(modelo->anadirFila(6, "paso", "=NOTA", "Una nota").value("ok").toBool() && modelo->celda(7, 0)["clase"] == "texto" && modelo->celda(7, 0)["estado"] == "p");
    modelo->deshacer();
    VER(modelo->moverFila(5, 3).value("ok").toBool() && s.texto().indexOf("SEGUIMIENTO") < s.texto().indexOf("CIERRE") && s.texto().indexOf("carta") < s.texto().indexOf("CIERRE"));
    modelo->deshacer();
    VER(modelo->grupos().size() == 2 && modelo->grupos()[1].toMap()["hechas"].toInt() == 2);
    VER(modelo->vaciar(modelo->grupos()[1].toMap()["filas"].toList()).value("ok").toBool() && s.texto() == cambia("| ████████ | SEG_COMU |", "| SEG_COMU | SEG_COMU |").replace(QString::fromUtf8("| 'SEG_DOC | ████████ |"), "| 'SEG_DOC | 'SEG_DOC |"));
    modelo->deshacer();
    modelo->setProperty("hoja", "act");
    VER(modelo->anadirPonente(0, "Marta Domínguez Ruiz").value("ok").toBool() && s.texto() == cambia("| Ana      | Ponente  |", "| Ana      | Marta    |").replace(QString::fromUtf8("| Ruiz     | Ponente  |"), QString::fromUtf8("| Ruiz     | Domíngue |")));
    modelo->deshacer();
    VER(modelo->anadirPonente(2, "").value("ok").toBool() && modelo->columnas() == "cxcx" && modelo->quitarColumna(3).value("ok").toBool() && s.texto() == T);
    modelo->deshacer();
    modelo->deshacer();
    VER(s.texto() == T);
    // La pantalla de organizar: con Alt y las flechas, y arrastrando.
    modelo->setProperty("hoja", "cen");
    QMetaObject::invokeMethod(p, "organizar", Q_ARG(QString, QString("col")), Q_ARG(int, 0));
    QTest::qWait(150);
    s.t(Qt::Key_Down, Qt::AltModifier);
    espera();
    VER(s.texto().contains(QString::fromUtf8("| OLMO     | ROBLE    | PINO     | ░░░ |")));
    s.t(Qt::Key_Z, Qt::ControlModifier);
    espera();
    VER(s.texto() == T);
    {
        QQuickItem *lista = nullptr;
        for (QObject *o : p->findChildren<QObject *>("ordenFilas"))
            lista = qobject_cast<QQuickItem *>(o);
        QQuickItem *v = lista ? lista->property("lista").value<QQuickItem *>() : nullptr;
        VER(v);
        if (v) {
            const QPoint a = v->mapToScene(QPointF(14, 38 * 1.5)).toPoint(), b = v->mapToScene(QPointF(14, 38 * 4 - 4)).toPoint(); // el informe final, al final del seguimiento
            QTest::mousePress(ventana, Qt::LeftButton, {}, a);
            for (int i = 1; i <= 8; ++i) {
                QTest::mouseMove(ventana, a + (b - a) * i / 8);
                QTest::qWait(10);
            }
            QTest::mouseRelease(ventana, Qt::LeftButton, {}, b);
            espera();
            VER(s.texto().indexOf("SEGUIMIENTO") < s.texto().indexOf("FIN_COMU") && s.texto().indexOf("FIN_COMU") < s.texto().indexOf(QString::fromUtf8("# ▒ ACTIV")));
            modelo->deshacer();
            VER(s.texto() == T);
        }
    }
    s.t(Qt::Key_Escape);
    QTest::qWait(150);
    // El texto, y volver.
    if (!dedo) { // El texto y los procesos a la par.
        s.una()->setProperty("pedido", 1);
        QTest::qWait(80);
        VER(s.una()->property("juntas").toBool() && !s.una()->property("enPropia").toBool() && !s.una()->property("partir").toBool());
        QQuickItem *q = s.una()->property("procesosVista").value<QQuickItem *>();
        QQuickItem *ed = s.una()->property("texto").value<QQuickItem *>();
        VER(q && q->width() < s.una()->width() * 0.6 && ed && ed->isVisible());
        // Cada celda, donde está en el texto, y al revés.
        int cuantas = 0;
        for (const QString hoja : {"cen", "act"}) {
            modelo->ponerHoja(hoja);
            const QString cols = modelo->columnas();
            for (int f = 0; f < 60; ++f)
                for (int c = 0; c < cols.size(); ++c) {
                    const QVariantMap z = modelo->zonaDe(f, c);
                    if (z["desde"].toInt() < 0 || cols[c] == 'g')
                        continue;
                    const QVariantMap e = modelo->celdaEn(z["desde"].toInt() + 1);
                    if (e["hoja"] != hoja || e["fila"].toInt() != f || e["col"].toInt() != c)
                        VER(!"celda cambiada de sitio");
                    ++cuantas;
                }
        }
        VER(cuantas > 40);
        modelo->ponerHoja("cen");
        // El cursor del texto lleva a su casilla.
        ed->forceActiveFocus();
        const QVariantMap z = modelo->zonaDe(modelo->data(modelo->index(modelo->rowCount() - 1), VistaProcesos::FilaT).toInt(), 0);
        ed->setProperty("cursorPosition", z["desde"].toInt() + 2);
        QTest::qWait(250);
        VER(q->property("fila").toInt() >= 0 && q->property("col").toInt() == 0 && !s.una()->property("sitioTexto").toString().isEmpty());
        VER(ed->hasActiveFocus());
        // Un cambio en los procesos se ve en el texto, y se deshace.
        QMetaObject::invokeMethod(q, "enfocar");
        const QString antes = s.texto();
        const int f = q->property("fila").toInt();
        modelo->marcarUna(f, 0, "n");
        VER(s.texto() != antes && s.texto().size() == antes.size());
        modelo->deshacer();
        VER(s.texto() == antes);
    }
    s.una()->setProperty("pedido", 0);
    QTest::qWait(30);
    VER(s.ed()->isVisible());
    s.una()->setProperty("pedido", 2);
    s.raiz->setSize(QSizeF(700, 600));
    ventana->resize(700, 600);
    QTest::qWait(30);
}

// Un mazo: estudiar, el test y editarlo, con el teclado o con el dedo, y a la par con el texto.
static void enLasTarjetas(Vistas &s, bool dedo)
{
    const QString T = QString::fromUtf8("Pregunta,Opciones,Respuesta,Explicación,Pista\n"
        "¿Órgano que bombea?,\"1. Hígado\n2. Corazón\n3. Pulmón\",Corazón,Late siempre,En el pecho\n"
        "¿Lados del hexágono?,\"1. Cinco\n2. Seis\",Seis,,\n"
        "¿Año de Colón?,,1492,,Acaba en 2\n");
    s.raiz->setSize(QSizeF(700, 600));
    ventana->resize(700, 600);
    s.nota(T, ".csv");
    QTest::qWait(60);
    QQuickItem *p = s.una()->property("tarjetasVista").value<QQuickItem *>();
    VER(p && s.una()->property("enTarjetas").toBool() && s.texto() == T);
    if (!p)
        return;
    auto *m = p->property("modelo").value<VistaTarjetas *>();
    m->reiniciar(); // lo de una vez anterior
    m->ponerAjuste("aleatorio", false);
    const auto de = [&](const char *c) { return p->property("s").toMap().value(QLatin1String(c)); };
    const auto toca = [&](QQuickItem *i) { VER(i && i->isVisible()); if (i) QTest::mouseClick(ventana, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint()); QTest::qWait(20); };
    std::function<QQuickItem *(QQuickItem *, const std::function<bool(QQuickItem *)> &)> hallar = [&](QQuickItem *i, const std::function<bool(QQuickItem *)> &vale) -> QQuickItem * {
        if (!i->isVisible())
            return nullptr;
        if (vale(i))
            return i;
        for (QQuickItem *h : i->childItems())
            if (QQuickItem *x = hallar(h, vale))
                return x;
        return nullptr;
    };
    const auto boton = [&](const QString &texto) { return hallar(p, [&](QQuickItem *i) { return i->metaObject()->indexOfSignal("clicked()") >= 0 && i->property("text").toString().startsWith(texto); }); };
    const auto claves = [&] { QStringList l; for (const QVariant &v : p->property("s").toMap().value("cola").toList()) l += v.toString(); return l; };
    QMetaObject::invokeMethod(p, "enfocar");
    // Estudiar.
    dedo ? toca(boton("Estudiar")) : s.t(Qt::Key_Return);
    VER(de("modo") == "estudiar" && claves().size() == 3);
    const QStringList todas = claves();
    if (dedo) {
        toca(boton("Ver la respuesta"));
        VER(de("vista").toBool());
        toca(boton("Bien"));
    } else {
        s.t(Qt::Key_3); // sin ver la respuesta no califica
        VER(de("hechas") == 0);
        s.t(Qt::Key_H);
        VER(de("pista").toBool() && !de("vista").toBool());
        s.t(Qt::Key_Space);
        VER(de("vista").toBool());
        s.t(Qt::Key_1);
        VER(claves() == QStringList({todas[1], todas[2], todas[0]}));
        s.t(Qt::Key_Z);
        VER(claves() == todas && de("vista").toBool() && m->resumen().value("nuevas") == 3);
        s.t(Qt::Key_3);
    }
    VER(claves() == todas.mid(1) && de("hechas") == 1 && m->resumen().value("nuevas") == 2);
    VER(s.texto() == T); // estudiar no toca el archivo
    dedo ? toca(boton("Inicio")) : s.t(Qt::Key_Escape);
    VER(de("modo") == "inicio");
    // El test, sin barajar: una bien, otra mal y la escrita sin tildes ni mayúsculas.
    m->ponerAjuste("testBarajarP", false);
    m->ponerAjuste("testBarajarO", false);
    dedo ? toca(boton("Test")) : s.t(Qt::Key_T);
    dedo ? toca(boton("Empezar")) : s.t(Qt::Key_Return);
    VER(de("fase") == "pregunta");
    const auto opcion = [&](int n) { return hallar(p, [&](QQuickItem *i) { return i->objectName() == "opcion" + QString::number(n); }); };
    dedo ? toca(opcion(1)) : s.t(Qt::Key_2);
    VER(de("aciertos") == 1 && de("resp").toMap().value("bien").toBool());
    dedo ? toca(boton("Siguiente")) : s.t(Qt::Key_Space);
    dedo ? toca(opcion(0)) : s.t(Qt::Key_A);
    VER(de("aciertos") == 1 && de("falladas").toList().size() == 1);
    dedo ? toca(boton("Siguiente")) : s.t(Qt::Key_Return);
    QTest::qWait(20);
    s.e("1492");
    dedo ? toca(boton("Comprobar")) : s.t(Qt::Key_Return);
    VER(de("aciertos") == 2);
    dedo ? toca(boton("Ver")) : s.t(Qt::Key_Return);
    VER(de("fase") == "fin" && m->resumen().value("test").toMap().value("aciertos") == 2);
    dedo ? toca(boton("Repetir")) : s.t(Qt::Key_Return);
    VER(de("fase") == "pregunta" && de("preguntas").toList().size() == 1);
    dedo ? toca(boton("Inicio")) : s.t(Qt::Key_Escape);
    // Editar: solo cambia ese trozo del archivo, y lo aprendido sigue con ella.
    dedo ? toca(boton("Editar")) : s.t(Qt::Key_E);
    QTest::qWait(30);
    VER(de("modo") == "editar" && de("clave").toString().isEmpty());
    if (!dedo) {
        s.e("bombea");
        s.t(Qt::Key_Return);
        QTest::qWait(30);
        VER(de("clave") == todas[0]);
        s.t(Qt::Key_End);
        s.e(" Di");
        s.t(Qt::Key_Escape);
        VER(s.texto() == QString(T).replace("bombea?", "bombea? Di"));
        VER(m->resumen().value("nuevas") == 2 && de("clave").toString().isEmpty());
        s.t(Qt::Key_Escape); // limpia lo buscado
        s.t(Qt::Key_Escape);
        VER(de("modo") == "inicio");
        VER(m->cuantas() == 3);
    } else {
        toca(boton("Nueva"));
        VER(m->cuantas() == 4 && !de("clave").toString().isEmpty());
        QMetaObject::invokeMethod(p, "borrar"); // el botón queda más abajo
        VER(m->cuantas() == 3 && s.texto() == T);
    }
}

int main(int argc, char *argv[])
{
    vigilar();
    std::signal(SIGSEGV, roto);
    std::signal(SIGABRT, roto);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir ajustes, caja;
    carpeta = &caja;
    qputenv("XDG_CONFIG_HOME", ajustes.path().toUtf8());
    qputenv("XDG_DATA_HOME", (ajustes.path() + "/datos").toUtf8());
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("DOCTextPlus");
    QFontDatabase::addApplicationFont(QML "/../recursos/fuentes/DejaVuSansMono.ttf");
    QFile(caja.filePath("z.md")).open(QIODevice::WriteOnly);
    qmlRegisterType<Ayudas>("DOCText", 1, 0, "Ayudas");
    qmlRegisterType<Contador>("DOCText", 1, 0, "Contador");
    qmlRegisterType<Hallador>("DOCText", 1, 0, "Hallador");
    qmlRegisterType<Lectura>("DOCText", 1, 0, "Lectura");
    qmlRegisterType<Numeros>("DOCText", 1, 0, "Numeros");
    qmlRegisterType<VistaAgenda>("DOCText", 1, 0, "VistaAgenda");
    qmlRegisterType<VistaProcesos>("DOCText", 1, 0, "VistaProcesos");
    qmlRegisterType<VistaAnotaciones>("DOCText", 1, 0, "VistaAnotaciones");
    qmlRegisterType<PanelAnotaciones>("DOCText", 1, 0, "FuenteDeAnotaciones");
    qmlRegisterType<MarcasNotas>("DOCText", 1, 0, "MarcasNotas");
    qmlRegisterType<VistaTarjetas>("DOCText", 1, 0, "VistaTarjetas");
    qmlRegisterType<FilaDeCasillas>("DOCText", 1, 0, "FilaDeCasillas");
    qmlRegisterType<DiasDelMes>("DOCText", 1, 0, "DiasDelMes");
    QSettings("DOCTextPlus", "DOCTextPlus").remove("letra"); // de una vez anterior que se cortara
    Tema tema;
    QQuickWindow v;
    ventana = &v;
    v.resize(700, 600);
    v.show();
    v.requestActivate();
    VER(QTest::qWaitForWindowActive(&v));
    Vistas s(&tema);
    ver = [&] { if (s.sesion.actual()->documento()) std::printf("%s\n", qPrintable(s.con())); };
    if (Tema::tactil()) {
        conElDedo(s);
        enLaAgenda(s, true);
        enLosProcesos(s, true);
        enLasTarjetas(s, true);
        std::printf("Con el dedo, Qt %s: %d comprobaciones, %d fallos\n", qVersion(), hechas, fallos);
        s.raiz->setParentItem(nullptr);
        return fallos ? 1 : 0;
    }
    const QString T = "| Nombre | Nota |\n| ------ | ---- |\n| Ana    | 5    |\n| Luis   | 7    |\n";

    { // Se alinea al salir de la celda, no mientras se escribe; y se deshace de una vez.
        s.nota("Hola\n\n" + T + "\nfin");
        VER(!s.sesion.actual()->sinGuardar());
        s.tras("Ana");
        s.e(" Belen Garcia");
        VER(s.texto().contains("| Ana Belen Garcia    | 5    |"));
        s.t(Qt::Key_Down);
        VER(s.texto().contains("| Ana Belen Garcia | 5    |\n| Luis             | 7    |") && s.texto().contains("| Nombre           | Nota |\n| ---------------- | ---- |"));
        VER(s.con().contains(QStringLiteral("| 7    |\u2503"))); // la fila era más corta
        s.deshacer();
        VER(s.texto() == "Hola\n\n" + T + "\nfin");
        s.rehacer();
        VER(s.texto().contains("| Luis             | 7    |"));
        s.t(Qt::Key_Home, Qt::ControlModifier);
        VER(s.texto().contains("| Luis             | 7    |"));
        s.deshacer();
        // Al irse fuera de la tabla, con el cursor donde se quería.
        s.tras("Luis");
        s.e("a Maria");
        s.en(int(s.texto().indexOf("fin")) + 1);
        VER(s.texto().contains("| Ana         | 5    |") && s.con().endsWith(QStringLiteral("f\u2503in")));
        // Moverse sin salir de la celda no alinea.
        s.tras("Luisa Maria");
        s.e("xx");
        s.t(Qt::Key_Left);
        VER(s.texto().contains("| Luisa Mariaxx | 7    |") && s.texto().contains("| Ana         | 5    |"));
        s.ay()->alinearYa();
        VER(s.texto().contains("| Ana           | 5    |") && s.con().contains(QStringLiteral("Mariax\u2503x")));
        s.sesion.actual()->guardar();
        VER(!s.sesion.actual()->sinGuardar());
    }
    { // Tab, Mayús+Tab e Intro.
        s.nota(T);
        s.tras("Nombre");
        s.t(Qt::Key_Tab);
        VER(s.elegido() == "Nota");
        s.t(Qt::Key_Tab);
        VER(s.elegido() == "Ana");
        s.t(Qt::Key_Backtab, Qt::ShiftModifier);
        VER(s.elegido() == "Nota");
        s.tras("| 7");
        s.t(Qt::Key_Tab);
        VER(s.texto() == T + "|        |      |\n" && s.elegido().isEmpty());
        s.e("Eva Lopez");
        s.t(Qt::Key_Tab);
        s.e("9");
        s.t(Qt::Key_Return);
        VER(s.texto().contains("| Eva Lopez | 9    |\n|           |      |\n"));
        s.t(Qt::Key_Return);
        VER(s.texto().endsWith("| Eva Lopez | 9    |\n\n") && s.cursor() == s.texto().size() - 1);
        for (int i = 0; i < 12; ++i)
            s.deshacer();
        VER(s.texto() == T);
    }
    { // Escribir una tabla a mano no estorba.
        s.nota("");
        s.e("| uno | dos |");
        s.t(Qt::Key_Return);
        s.e("|---|:-:|");
        VER(s.texto() == "| uno | dos |\n|---|:-:|");
        s.t(Qt::Key_Return);
        VER(s.texto() == "| uno | dos |\n| --- | :-: |\n|     |     |");
        s.e("larguisimo");
        VER(s.texto().endsWith("|     | larguisimo    |"));
        s.t(Qt::Key_Tab);
        VER(s.texto() == "| uno |    dos     |\n| --- | :--------: |\n|     | larguisimo |\n|     |            |");
    }
    { // Órdenes, con una selección de varias filas.
        s.nota(T);
        s.tras("Ana");
        VER(s.ay()->enTablaHacer("rowBelow") && s.texto().contains("| Ana    | 5    |\n|        |      |\n| Luis"));
        s.deshacer();
        VER(s.texto() == T);
        s.tras("Nota");
        s.ay()->enTablaHacer("sortDesc");
        VER(s.texto().indexOf("Luis") < s.texto().indexOf("Ana") && s.con().contains(QStringLiteral("Nota\u2503")));
        s.ay()->enTablaHacer("alignRight");
        VER(s.texto().contains("| Luis   |    7 |") && s.texto().contains("| ---: |"));
        const int a = int(s.texto().indexOf("Luis"));
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, a), Q_ARG(int, a + 25));
        s.ay()->enTablaHacer("deleteRow");
        VER(s.texto().startsWith("| Nombre | Nota |\n| ------ | ---: |\n|        |      |"));
        s.en(int(s.texto().size()));
        VER(!s.ay()->enTablaHacer("align"));
        s.ay()->insertarTabla();
        VER(s.elegido() == "Columna 1");
    }
    { // Pegar.
        const auto pega = [&](const QString &t, const QString &h = {}) {
            auto *m = new QMimeData;
            m->setText(t);
            if (!h.isEmpty())
                m->setHtml(h);
            QGuiApplication::clipboard()->setMimeData(m);
            s.t(Qt::Key_V, Qt::ControlModifier);
        };
        s.nota("Antes\n");
        s.en(6);
        pega("a\tb\nc\t1|2\n");
        VER(s.texto() == "Antes\n\n| a   | b    |\n| --- | ---- |\n| c   | 1\\|2 |\n");
        s.nota("");
        pega("x", "<html><body><table><tr><td colspan=2>Uno</td><td>Dos</td></tr><tr><td>1</td><td><b>2</b><br>y</td><td>3</td></tr></table><img src='http://x/y.png'></body></html>");
        VER(s.texto() == "| Uno |          | Dos |\n| --- | -------- | --- |\n| 1   | 2<br>y   | 3   |\n" || s.texto() == "| Uno |        | Dos |\n| --- | ------ | --- |\n| 1   | 2<br>y | 3   |\n");
        s.nota("");
        pega("a;b\n1;2");
        VER(s.texto() == "| a   | b   |\n| --- | --- |\n| 1   | 2   |\n");
        s.deshacer();
        VER(s.texto() == "a;b\n1;2");
        s.deshacer();
        VER(s.texto().isEmpty());
        s.nota(T);
        s.tras("Luis");
        pega("Eva\t1\tX\nLeo\t2\tY");
        VER(s.texto() == "| Nombre | Nota |     |\n| ------ | ---- | --- |\n| Ana    | 5    |     |\n| Eva    | 1    | X   |\n| Leo    | 2    | Y   |\n");
        VER(s.ay()->copiarTabla() && QGuiApplication::clipboard()->text() == "Nombre\tNota\t\nAna\t5\t\nEva\t1\tX\nLeo\t2\tY");
        s.nota("```\n\n```");
        s.en(4);
        pega("a\tb\nc\td");
        VER(s.texto() == "```\na\tb\nc\td\n```");
        s.nota("hola ");
        s.en(5);
        pega("mundo");
        VER(s.texto() == "hola mundo");
        s.nota("");
        QGuiApplication::clipboard()->setText("a;b\n1;2");
        s.ay()->pegar(true);
        VER(s.texto() == "a;b\n1;2");
    }
    { // Listas.
        s.nota("1. uno\n2. dos\n3. tres");
        VER(!s.sesion.actual()->sinGuardar() && s.margen(0) > 20 && !s.doc()->isUndoAvailable());
        s.tras("uno");
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("1. uno\n2. \u2503\n3. dos\n4. tres"));
        s.e("x");
        s.deshacer();
        s.deshacer();
        VER(s.texto() == "1. uno\n2. dos\n3. tres" || s.texto() == "1. uno\n2. \n3. dos\n4. tres");
        s.nota("- [x] hecha\n  - hija");
        s.tras("hecha");
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("- [x] hecha\n- [ ] \u2503\n  - hija"));
        s.nota("- a\n  - b");
        s.en(9);
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("- a\n  - b\n  - \u2503"));
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("- a\n  - b\n- \u2503"));
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("- a\n  - b\n\u2503"));
        s.e("- c");
        s.t(Qt::Key_Tab);
        VER(s.con() == QStringLiteral("- a\n  - b\n  - c\u2503"));
        s.t(Qt::Key_Return, Qt::ShiftModifier);
        VER(s.con() == QStringLiteral("- a\n  - b\n  - c\n    \u2503"));
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_Backtab, Qt::ShiftModifier);
        VER(s.con() == QStringLiteral("- a\n  - b\n- c\u2503"));
        s.ay()->moverLineas(-1);
        VER(s.con() == QStringLiteral("- c\u2503\n- a\n  - b"));
        s.deshacer();
        VER(s.texto() == "- a\n  - b\n- c");
        s.nota("1. a\n2. b\n3. c");
        s.en(1);
        s.t(Qt::Key_Backspace);
        s.e("5");
        VER(s.texto() == "5. a\n6. b\n7. c");
        s.en(12);
        s.ay()->moverLineas(-1);
        VER(s.con() == QStringLiteral("5. a\n6. c\n7. b").insert(int(7), QChar(0x2503)) || s.texto() == "5. a\n6. c\n7. b");
        s.nota("> cita");
        s.en(6);
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("> cita\n> \u2503"));
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("> cita\n\u2503"));
        s.t(Qt::Key_Tab);
        VER(s.con() == QStringLiteral("> cita\n  \u2503"));
        s.nota("uno\ndos\ntres");
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, 1), Q_ARG(int, 6));
        s.t(Qt::Key_Tab);
        VER(s.texto() == "  uno\n  dos\ntres" && s.elegido().startsWith("no"));
        s.t(Qt::Key_Backtab, Qt::ShiftModifier);
        VER(s.texto() == "uno\ndos\ntres");
        s.nota("```\n1. a\n1. b\n```\n");
        s.en(8);
        s.e("x");
        VER(s.texto() == "```\n1. ax\n1. b\n```\n" && s.margen(1) == 0);
        s.t(Qt::Key_Return);
        VER(s.texto() == "```\n1. ax\n\n1. b\n```\n");
    }
    { // La misma nota en dos paneles: se escribe en el segundo.
        s.nota(T + "\n1. a\n2. b");
        s.sesion.dividir(s.sesion.grupo(), 1);
        QTest::qWait(50);
        s.ed()->forceActiveFocus();
        VER(s.ed()->property("textDocument").value<QQuickTextDocument *>()->textDocument() != s.doc());
        s.tras("Ana");
        s.e("bella Ruiz");
        s.t(Qt::Key_Down);
        VER(s.texto().contains("| Luis          | 7    |") && s.con().contains(QStringLiteral("| 7\u2503")));
        s.deshacer();
        for (int i = 0; i < 3 && s.doc()->isUndoAvailable(); ++i) // aquí los espacios parten lo escrito
            s.deshacer();
        VER(s.texto() == T + "\n1. a\n2. b");
        s.tras("1. a");
        s.t(Qt::Key_Return);
        VER(s.con().endsWith(QStringLiteral("1. a\n2. \u2503\n3. b")) && s.margen(5) > 20);
        s.sesion.cerrar(s.sesion.activa());
        QTest::qWait(20);
    }
    { // Dar formato
        s.nota("uno dos\ntres");
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, 4), Q_ARG(int, 7));
        s.ay()->formato("negrita");
        VER(s.texto() == "uno **dos**\ntres" && s.elegido() == "dos");
        s.ay()->formato("negrita");
        VER(s.texto() == "uno dos\ntres" && s.elegido() == "dos");
        s.ay()->formato("mayusculas");
        VER(s.texto() == "uno DOS\ntres");
        s.en(2);
        s.ay()->formato("titulo2");
        VER(s.con() == QStringLiteral("## un\u2503o DOS\ntres"));
        s.ay()->formato("titulo2");
        s.ay()->formato("casilla");
        VER(s.con() == QStringLiteral("- [ ] un\u2503o DOS\ntres"));
        s.ay()->formato("casilla");
        VER(s.texto() == "- [x] uno DOS\ntres");
        s.ay()->formato("vinetas");
        VER(s.texto() == "- uno DOS\ntres");
        s.ay()->formato("numerada");
        VER(s.texto() == "1. uno DOS\ntres");
        s.ay()->formato("numerada");
        s.ay()->formato("cita");
        VER(s.con() == QStringLiteral("> un\u2503o DOS\ntres"));
        s.ay()->formato("duplicar-linea");
        VER(s.con() == QStringLiteral("> uno DOS\n> un\u2503o DOS\ntres"));
        s.ay()->formato("borrar-linea");
        s.ay()->formato("borrar-linea");
        VER(s.con() == QStringLiteral("> uno DOS\u2503"));
        for (int i = 0; i < 40; ++i)
            s.deshacer();
        VER(s.texto() == "uno dos\ntres");
    }
    { // Lo que se ofrece al escribir
        QDir(caja.path()).mkpath(".doctext");
        const auto pon = [&](const char *n, const char *t) { QFile f(caja.filePath(QString(".doctext/") + n)); if (f.open(QIODevice::WriteOnly)) f.write(t); };
        pon("etiquetas.md", "- #Huerto·cur\n- #hoja\n");
        pon("snippets.md", "# Snippets\n\nnota mía\n\n## Acta\n\n```\n# Acta {{date}}\n- {{cursor}}\nfin\n```\n\n## Firma\n\n```\nUn saludo\n```\n");
        pon("personas.md", "| Nombre | Centro |\n| --- | --- |\n| Ana Ruiz | CEIP Uno |\n| Ana Ruiz | IES Dos |\n| Óscar Gil | |\n");
        s.boveda.refrescar();
        VER(s.boveda.datos()->snippets().size() == 2 && s.boveda.datos()->escribible() && s.boveda.datos()->donde().contains(QString::fromUtf8("bóveda")));
        const auto ofrece = [&] { return s.ay()->sugiriendo() ? s.ay()->sugerencias()->filas().value(s.ay()->marcada()).titulo : QString(); };
        s.nota("ver ");
        s.en(4);
        s.e("#hue");
        VER(ofrece() == QString::fromUtf8("#Huerto·cur"));
        s.t(Qt::Key_Return);
        VER(s.texto() == QString::fromUtf8("ver #Huerto·cur") && !s.ay()->sugiriendo());
        s.deshacer();
        VER(s.texto().startsWith("ver"));
        s.nota("");
        s.e("con @ana");
        VER(ofrece() == "@Ana Ruiz" && s.ay()->sugerencias()->cuantas() == 2);
        s.t(Qt::Key_Down);
        s.t(Qt::Key_Down);
        s.t(Qt::Key_Tab);
        VER(s.texto() == "con @Ana Ruiz (IES Dos)");
        s.e(" y @oscg");
        VER(ofrece() == QString::fromUtf8("@Óscar Gil"));
        s.t(Qt::Key_Escape);
        VER(!s.ay()->sugiriendo());
        s.e("i");
        VER(!s.ay()->sugiriendo()); // con Esc no vuelve para lo mismo
        s.e(" @hoy");
        s.t(Qt::Key_Return);
        VER(s.texto().endsWith("@oscgi " + QDate::currentDate().toString(Qt::ISODate)));
        s.nota("");
        s.e("/ac");
        VER(ofrece() == "Acta");
        s.t(Qt::Key_Return);
        VER(s.con() == "# Acta " + QDate::currentDate().toString(Qt::ISODate) + QStringLiteral("\n- \u2503\nfin"));
        s.nota("");
        s.e("/enc");
        VER(ofrece() == "Encabezado 1");
        s.t(Qt::Key_Down);
        s.t(Qt::Key_Return);
        s.e("x");
        VER(s.texto() == "## x");
        s.nota("");
        s.e("/tabl");
        s.t(Qt::Key_Return);
        VER(s.texto().startsWith("| Columna 1") && s.elegido() == "Columna 1");
        s.deshacer();
        VER(!s.texto().contains("Columna"));
        s.nota("a /usr y 1/2 ");
        s.en(13);
        s.e("http://x/y");
        VER(!s.ay()->sugiriendo());
        s.nota("");
        s.e("@avi");
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("> [!warning] Aviso\n> \u2503"));
        s.nota("# Uno\n\n");
        s.en(7);
        s.e("[[n1");
        VER(ofrece() == "n1" || ofrece().startsWith("n1"));
        s.t(Qt::Key_Return);
        VER(s.texto().startsWith("# Uno\n\n[[n1") && s.texto().endsWith("]]") && s.cursor() == s.texto().size());
        s.e(" [[#u");
        VER(ofrece() == "Uno");
        s.t(Qt::Key_Return);
        VER(s.texto().endsWith("]] [[#Uno]]"));
        s.nota("```\n\n```");
        s.en(4);
        s.e("#hue");
        VER(!s.ay()->sugiriendo());
        s.nota("");
        s.ay()->formato("wikilink");
        VER(s.con() == QStringLiteral("[[\u2503]]") && s.ay()->sugiriendo());
        s.t(Qt::Key_Down);
        s.t(Qt::Key_Return);
        VER(s.texto().count("]]") == 1 && s.cursor() == s.texto().size());

        // Cambiar los datos sin tocar lo demás de sus archivos.
        const auto lee = [&](const char *n) { QFile f(caja.filePath(QString(".doctext/") + n)); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
        Datos *d = s.boveda.datos();
        VER(d->guardar(Datos::Snippets, 0, {"Acta nueva", "con ```\nbloque"}).isEmpty() && d->snippets().size() == 2 && d->snippets()[0].texto == "con ```\nbloque" && d->snippets()[1].nombre == "Firma");
        VER(lee("snippets.md").startsWith(QString::fromUtf8("# Snippets\n\nnota mía\n\n## Acta nueva\n\n````\ncon")));
        VER(d->guardar(Datos::Snippets, -1, {"Tres", "3"}).isEmpty() && d->snippets().size() == 3);
        VER(d->borrar(Datos::Snippets, 1).isEmpty() && d->snippets().size() == 2 && d->snippets()[1].texto == "3");
        VER(!d->guardar(Datos::Snippets, -1, {" ", "3"}).isEmpty());
        VER(d->guardar(Datos::Personas, 2, {QString::fromUtf8("Óscar Gil"), "A|B"}).isEmpty() && d->personas().filas[2][1] == "A|B");
        pon("personas.md", "| Nombre |\n| --- |\n| Otra |\n"); // cambia fuera entre medias
        VER(!d->guardar(Datos::Personas, -1, {"Nueva"}).isEmpty() && d->personas().filas.size() == 1 && lee("personas.md").contains("Otra"));
        VER(d->guardar(Datos::Personas, -1, {"Nueva"}).isEmpty() && d->personas().filas.size() == 2);
        if (const QString a = s.sesion.atascada(); !a.isEmpty())
            std::printf("sin guardar %s: %s\n", qPrintable(a), qPrintable(s.sesion.documentos()->de(a)->error()));
        s.boveda.permitirEscribir(false);
        VER(!d->escribible() && !d->guardar(Datos::Personas, -1, {"No"}).isEmpty());
        s.boveda.permitirEscribir(true);
        // Carpetas con «/»
        QDir(caja.path()).mkpath("Proyectos/Huerto escolar");
        QDir(caja.path()).mkpath("Actas");
        s.boveda.refrescar();
        VER(QTest::qWaitFor([&] { s.boveda.filtrarRapida("hues/"); return s.boveda.rapida()->cuantas() == 1; }, 3000));
        VER(s.boveda.carpetaRapida(0) == "Proyectos/Huerto escolar");
        s.boveda.filtrarRapida("/");
        VER(s.boveda.rapida()->cuantas() == 3);
        QFile::remove(caja.filePath(".doctext/etiquetas.md"));
    }
    if (Ayudas::puedePlegar()) {
        s.nota("# Uno\n\ntexto\n\n## Dos\n- a\n  - b\n  - c\n\n# Tres\n\n" + T);
        QTextDocument *d = s.doc();
        const auto vistas = [&] { QString r; for (QTextBlock b = d->begin(); b.isValid(); b = b.next()) r += b.isVisible() ? '1' : '0'; return r; };
        const double alto = s.ed()->height();
        VER(s.ay()->plegar(4) && vistas() == "1111100011111111");
        QTest::qWait(30);
        VER(s.ay()->marcas().size() == 4 && s.ed()->property("contentHeight").toDouble() < alto + 1);
        VER(s.ay()->plegar(0) && vistas() == "1000000011111111");
        VER(s.ay()->plegar(0) && vistas() == "1111100011111111"); // lo de dentro sigue plegado
        s.en(int(s.texto().indexOf("- b")));                       // ir allí lo abre
        VER(vistas() == "1111111111111111");
        VER(s.ay()->plegar() && vistas() == "1111110011111111"); // el padre del cursor
        VER(s.con().contains(QStringLiteral("- a\u2503\n")));
        s.t(Qt::Key_Down);
        VER(d->findBlock(s.cursor()).blockNumber() == 8);
        s.ay()->plegarTodo(true);
        VER(vistas() == "1000000011000001" && !s.sesion.actual()->sinGuardar() && !d->isUndoAvailable());
        QTest::qWait(30);
        s.ay()->plegarTodo(false);
        VER(vistas() == "1111111111111111");
        // Escribir por encima no despliega; escribir en el título tampoco.
        s.ay()->plegar(4);
        s.en(5);
        s.e("x");
        s.t(Qt::Key_Return);
        VER(vistas() == "11111100011111111");
        s.deshacer();
        s.deshacer();
        VER(s.texto().startsWith("# Uno\n\ntexto"));
        // Filtro
        s.tras("Ana");
        s.ay()->setProperty("filtrando", true);
        s.ay()->filtrar("lu");
        VER(vistas().endsWith("11011") && s.ay()->cuentaFiltro() == "1 de 2 filas");
        s.ay()->setProperty("filtrando", false);
        s.en(2);
        VER(vistas().endsWith("11111") && !s.ay()->filtrada());
        // Al azar, plegando y escribiendo: que no se caiga y que el texto se conserve al deshacer.
        std::mt19937 g(5);
        const auto az = [&](int n) { return int(g() % unsigned(n)); };
        const QString antes = s.texto();
        for (int i = 0; i < 1500; ++i) {
            switch (az(11)) {
            case 0: s.ay()->plegar(az(d->blockCount())); break;
            case 1: s.en(az(int(s.texto().size()) + 1)); break;
            case 2: s.t(Qt::Key_Return); break;
            case 3: s.t(Qt::Key_Tab); break;
            case 4: s.t(Qt::Key_Down); break;
            case 5: s.t(Qt::Key_Backspace); break;
            case 6: s.e("a#-|"); break;
            case 7: s.ay()->moverLineas(az(2) ? 1 : -1); break;
            case 8: s.deshacer(); break;
            case 9: s.ay()->plegarTodo(az(2)); break;
            case 10: s.t(Qt::Key_Up, Qt::ShiftModifier); break;
            }
            VER(d->findBlock(s.cursor()).isVisible());
            if (i % 50 == 0)
                QTest::qWait(1);
        }
        for (int i = 0; i < 5000 && d->isUndoAvailable(); ++i)
            s.deshacer();
        VER(s.texto() == antes || !d->isUndoAvailable());
    }
    { // La fila de guiones no se estropea al escribir, y Tab nunca mete espacios en una tabla.
        s.nota(T);
        s.en(int(s.texto().indexOf("----")) + 2);
        s.e("zz");
        VER(s.texto().contains("| ------ | ---- |") && s.texto().contains("| Anazz"));
        s.nota("| a | b |\nx");
        s.tras("a");
        s.t(Qt::Key_Tab);
        VER(s.texto() == "| a | b |\nx" && s.con().startsWith(QStringLiteral("| a | \u2503b")));
        s.t(Qt::Key_Tab);
        s.t(Qt::Key_Backtab, Qt::ShiftModifier);
        VER(s.texto() == "| a | b |\nx");
        // Con el ratón: al soltar en otra celda, y con doble clic, que deja la palabra seleccionada.
        const auto clic = [&](int p, bool doble) {
            QRectF r;
            QMetaObject::invokeMethod(s.ed(), "positionToRectangle", Q_RETURN_ARG(QRectF, r), Q_ARG(int, p));
            const QPoint q = s.ed()->mapToScene(r.center() + QPointF(3, 0)).toPoint();
            QTest::qWait(450); // que no cuente como doble con el anterior
            doble ? QTest::mouseDClick(ventana, Qt::LeftButton, {}, q) : QTest::mouseClick(ventana, Qt::LeftButton, {}, q);
            QTest::qWait(20);
        };
        s.nota("hola mundo");
        clic(6, true);
        const bool sirve = s.elegido() == "mundo"; // desde Qt 6.9, el doble clic de las pruebas no selecciona nada
        for (bool doble : {false, true}) {
            s.nota(T);
            s.tras("Ana");
            s.e(" Belen Garcia");
            clic(int(s.texto().indexOf("Luis")) + 1, doble);
            VER(s.texto().contains("| Luis             | 7    |"));
            VER(!doble || !sirve || s.elegido() == "Luis");
        }
        // Al perder el foco, aunque haya algo seleccionado.
        s.nota(T);
        s.tras("Ana");
        s.e(" Belen Garcia");
        s.t(Qt::Key_Left, Qt::ShiftModifier);
        s.ed()->setFocus(false);
        QTest::qWait(20);
        VER(s.texto().contains("| Luis             | 7    |") && s.elegido() == "a");
        s.ed()->forceActiveFocus();
        for (Qt::Key k : {Qt::Key_Up, Qt::Key_Down, Qt::Key_Right, Qt::Key_End, Qt::Key_Home}) {
            s.nota(T);
            s.tras("Ana");
            s.e("xxxxx");
            s.t(k);
            if (k == Qt::Key_Right)
                for (int i = 0; i < 6; ++i)
                    s.t(k);
            if (k != Qt::Key_Home) // sigue en la primera celda
                VER(s.texto().contains("| Luis     | 7    |"));
        }
    }
    { // Copiar para Excel.
        VER(tablas::sinFormato(QString::fromUtf8("==FINALIZACIÓN Y CIERRE==  ")) == QString::fromUtf8("FINALIZACIÓN Y CIERRE"));
        VER(tablas::sinFormato("**a** _b_ *c* ~~d~~ `==e==` ***f*** ==**g** h==") == "a b c d ==e== f g h");
        VER(tablas::sinFormato("[[Nota\\|alias]] [[Otra]] [web](http://x.y) a_b_c 2*3*4 a\\|b") == "alias Otra web a_b_c 2*3*4 a|b");
        s.nota("| ==A== | B |\n| --- | --- |\n| **uno** | -5 |\n| =x | tres |\nfuera");
        const auto porta = [] { return QGuiApplication::clipboard()->mimeData(); };
        s.tras("**uno");
        VER(s.ay()->copiarTabla() && porta()->text() == "A\tB\nuno\t-5\n=x\ttres" && porta()->html().contains("<b>uno</b>") && porta()->html().contains("mso-number-format:'\\@'\">=x") && !porta()->html().contains("\\@'\">-5"));
        const auto sel = [&](const char *a, const char *b) { QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, int(s.texto().indexOf(a))), Q_ARG(int, int(s.texto().indexOf(b)) + int(qstrlen(b)))); };
        sel("**uno", "tres");
        VER(s.ay()->tablaElegida() && s.ay()->copiarTabla() && porta()->text() == "uno\t-5\n=x\ttres");
        sel("-5", "-5");
        VER(s.ay()->copiarTabla() && porta()->text() == "-5");
        QMetaObject::invokeMethod(s.ed(), "selectAll");
        VER(s.ay()->copiarTabla() && porta()->text().startsWith("A\tB\nuno"));
        sel("fuera", "fuera");
        VER(!s.ay()->tablaElegida() && !s.ay()->copiarTabla());
        QMetaObject::invokeMethod(s.ed(), "selectAll");
        s.ay()->copiarTabla();
        s.nota("");
        s.ay()->pegar();
        VER(s.texto().contains("| ==A==   | B    |") && s.texto().contains("| **uno** | -5   |"));
    }
    { // Listas en las propiedades.
        s.nota("---\ntags:\n---\nfin");
        s.tras("tags:");
        s.t(Qt::Key_Return);
        s.e("uno");
        s.t(Qt::Key_Return);
        s.e("dos");
        VER(s.texto() == "---\ntags:\n  - uno\n  - dos\n---\nfin");
        s.t(Qt::Key_Tab);
        VER(s.texto().contains("\n    - dos\n"));
        s.t(Qt::Key_Backtab, Qt::ShiftModifier);
        s.t(Qt::Key_Return);
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("---\ntags:\n  - uno\n  - dos\n\u2503\n---\nfin"));
        s.e("a: 1");
        s.t(Qt::Key_Return);
        VER(s.con().contains(QStringLiteral("a: 1\n\u2503\n---")));
    }
    { // «#» tras una nota marcada en la lista de «[[»: sus títulos. Y las llamadas plegadas.
        { QFile f(caja.filePath("Destino largo.md")); if (f.open(QIODevice::WriteOnly)) f.write("# Primero\n## Segundo\n"); }
        s.boveda.refrescar();
        VER(QTest::qWaitFor([&] { return s.boveda.notaDe("Destino largo.md") >= 0; }, 5000));
        s.nota("");
        s.e("[[desti");
        VER(s.ay()->sugiriendo());
        s.e("#");
        VER(s.con() == QStringLiteral("[[Destino largo#\u2503") && s.ay()->sugiriendo() && s.ay()->sugerencias()->cuantas() == 2);
        s.e("seg");
        s.t(Qt::Key_Return);
        VER(s.con() == QStringLiteral("[[Destino largo#Segundo]]\u2503"));
        s.boveda.filtrarRapida("destino#seg");
        VER(s.boveda.rapida()->cuantas() == 1);
        s.nota("");
        s.ay()->formato("llamada-plegada");
        s.e("avi");
        s.t(Qt::Key_Return);
        VER(s.texto().startsWith("> [!warning]- Aviso"));
        s.nota("");
        s.ay()->formato("llamada");
        s.e("avi");
        s.t(Qt::Key_Return);
        VER(s.texto().startsWith("> [!warning] Aviso"));
        const QString l = "a [[N|x]] [w](http://a.b/c) www.z.es, #tag [n](Otra%20cosa.md) yo@a.es";
        const auto en = [&](const char *t) { return s.boveda.enlaceEscrito("uno\n" + l, 4 + int(l.indexOf(t)) + 1); };
        VER(en("[[N") == "nota:N" && en("[w]") == "http://a.b/c" && en("www") == "https://www.z.es" && en("#tag") == "etiqueta:#tag" && en("[n]") == "nota:Otra cosa.md" && en("yo@") == "mailto:yo@a.es" && s.boveda.enlaceEscrito("uno\n" + l, 2).isEmpty());
    }
    { // El esquema de una nota sin guardar, al día. Y las guardadas que no se ven dejan su sitio y vuelven igual.
        s.sesion.ponerAutomatico(false);
        s.nota("# Uno\n\ntexto\n\n## Dos\nfin");
        const QString esta = s.sesion.actual()->ruta();
        s.en(0);
        for (int i = 0; i < 5; ++i)
            s.t(Qt::Key_Return);
        VER(QTest::qWaitFor([&] { const auto x = s.boveda.seccionesDe(esta, 9); return x.size() == 2 && x[1].toMap()["linea"].toInt() == 9; }, 3000));
        s.nota("otra");
        const QString otra = s.sesion.actual()->ruta();
        s.sesion.soltarDormidas(0);
        VER(s.sesion.documentos()->de(esta) != nullptr); // sin guardar: no se toca
        VER(s.sesion.documentos()->de(esta)->guardar());
        const int pestanas = s.sesion.cuantas();
        s.sesion.soltarDormidas(0);
        QTest::qWait(5);
        VER(!s.sesion.documentos()->de(esta) && s.sesion.documentos()->de(otra) && s.sesion.cuantas() == pestanas);
        s.sesion.irA(esta);
        QTest::qWait(5);
        VER(s.texto() == "\n\n\n\n\n# Uno\n\ntexto\n\n## Dos\nfin" && s.cursor() == 5 && !s.sesion.actual()->sinGuardar());
        s.sesion.ponerAutomatico(true);
    }
    { // Lo que entiende la vista de lectura.
        Leyente l;
        l.nota = [](const QString &d, const QString &) { const bool si = d.startsWith("Otra"); return Leyente::Destino{si, si ? "c/Otra.md" : QString(), d.section('#', 1)}; };
        l.adjunto = [](const QString &d, const QString &) { return d.startsWith("si") ? "/x/" + d : QString(); };
        l.texto = [](const QString &) { return QStringLiteral("uno\n\n# A\n- [ ] dentro\n![[Otra#A]]\n# B\nfin"); };
        l.medir = [](const QString &x) { return x.size() * 8.0; };
        // Cada trozo, en una línea: tipo, línea, capas, marca y texto sin formato salvo negritas y enlaces.
        const auto trocear = [&](const char *t) {
            QStringList r;
            for (const Bloque &b : partirEnBloques(QString::fromUtf8(t), "n.md", l)) {
                QString h = b.tipo == Bloque::Fila ? b.celdas.join('|') : b.html;
                h.replace(QRegularExpression("<a href=\"([^\"]*)\"[^>]*>"), "<\\1>").replace("</a>", "</>").replace(QRegularExpression("<span style=\"background[^>]*>(.*?)</span>"), "{\\1}").replace(QRegularExpression("<span[^>]*>|</span>"), "");
                r += QStringLiteral("%1 %2%3 %4%5%6 %7").arg(QLatin1Char("THCFRI?LNP"[b.tipo])).arg(b.linea).arg(b.fin != b.linea ? "-" + QString::number(b.fin) : QString()).arg(b.capas.size()).arg(b.marca, b.casilla < 0 ? QString() : b.casilla ? "[x]" : "[ ]", h);
            }
            return r.join('\n');
        };
        const auto es = [&](const char *t, const char *bien, int linea) {
            ++hechas;
            if (const QString r = trocear(t); r != QString::fromUtf8(bien)) {
                ++fallos;
                std::printf("MAL linea %d\n--- sale\n%s\n--- se espera\n%s\n", linea, qPrintable(r), bien);
            }
        };
        es("# Uno\nHola **a** *b* ~~c~~ ==d==\notra", "H 0 0 Uno\nT 1-2 0 Hola <b>a</b> <i>b</i> <s>c</s> {d}<br/>otra", __LINE__);
        es("a == b == c\n\n==x **y** z== ==suelto", "T 0 0 a == b == c\nT 2 0 {x }<b>{y}</b>{ z} ==suelto", __LINE__);
        es("- a\n- [ ] b\n    - [x] c\n\n1. d\n2) e", "T 0 1• a\nT 1 1•[ ] b\nT 2 2◦[x] c\nT 4 11. d\nT 5 12) e", __LINE__);
        es("[[Otra|x]] [[No]] [w](http://a.b/c?d=1&e=2) #tag/a #12 a#b `#c`", "T 0 0 <nota:Otra>x</> <nota:No>No</> <http://a.b/c?d=1&amp;e=2>w</> <etiqueta:#tag/a>#tag/a</> #12 a#b #c", __LINE__);
        es("| a | b |\n| - | -: |\n| [[Otra\\|x]] | y<br>z |\n| 1 |", "F 0 0 a|b\nF 2 0 <nota:Otra>x</>|y<br/>z\nF 3 0 1|", __LINE__);
        es("> [!aviso]- Ojo **a**\n> b\n> - c\n\n> cita\n\n> [!tip]\n> d", "L 0 1 Ojo <b>a</b>\nT 1 1 b\nT 2 2• c\nT 4 1 cita\nL 6 1 Consejo\nT 7 1 d", __LINE__);
        es("a ![[si.png|300]] b\n![t|20x30](si%20x.png)\n![[no.png]]\n![[Nada]]", "T 0 0 a\nI 0 0 /x/si.png\nT 0 0 b\nI 1 0 /x/si x.png\n? 2 0 No se encuentra «no.png»\n? 3 0 No se encuentra la nota «Nada»", __LINE__);
        es("x\n\n![[Otra#A]]", "T 0 0 x\nN 2 1 Otra › A\nH 2 1 A\nT 2 2•[ ] dentro\nN 2 3 Otra › A", __LINE__);
        es("---\na: 1\n---\n```py\nx\ny\n```\nz", "P 1 1 a&nbsp;&nbsp;1\nC 3-5 0 x\ny\nT 7 0 z", __LINE__);
        es("```\n[[a\\|b]] ![[c]]\n```\n`![[c]]` \\![[Otra]]\n***", "C 0-1 0 [[a\\|b]] ![[c]]\nT 3 0 ![[c]] !<nota:Otra>Otra</>\nR 4 0 ", __LINE__);
        es("<b>no</b> &amp; &lt; <script>x</script>", "T 0 0 &lt;b&gt;no&lt;/b&gt; &amp; &lt; &lt;script&gt;x&lt;/script&gt;", __LINE__);
        // Con cualquier cosa: ni se rompe ni se sale de la nota, y las líneas van en orden.
        const QStringList trozos{"- ", "  ", "\t", "> ", "> [!nota]- ", "#", "# ", "#a", "|", "| - | - |", "\n", "\n", "\n\n", "```", "`", "**", "*", "==", "~~", "[[", "]]", "![[", "Otra", "si.png", "\\|", "\\", "[ ] ", "[x] ", "1. ", "a", "ñ 😀", "](", ")", "[", "http://a.b", "<br>", "&amp;", "&#0;", "---\n", "---", "\u0001", "!", "%"};
        std::mt19937 azar(6);
        for (int i = 0; i < 6000; ++i) {
            QString t;
            for (int k = int(azar() % 40); k >= 0; --k)
                t += trozos[int(azar() % trozos.size())];
            int antes = 0;
            const int ultima = int(t.count('\n'));
            bool bien = true;
            for (const Bloque &b : partirEnBloques(t, "n.md", l)) {
                bien = bien && b.linea >= antes && b.fin >= b.linea && b.fin <= ultima + 1 && (b.tipo != Bloque::Fila || (b.tabla && b.celdas.size() <= b.tabla->justos.size()));
                antes = b.linea;
            }
            if (!bien)
                for (const Bloque &b : partirEnBloques(t, "n.md", l))
                    std::printf("  tipo %d linea %d-%d de %d %s\n", b.tipo, b.linea, b.fin, ultima, qPrintable(b.html.left(40)));
            if (!bien)
                std::printf("%s\n", qPrintable(t.toHtmlEscaped().replace('\n', "⏎")));
            VER(bien);
        }
    }
    { // Leer: casillas, plegar llamadas, ir a una línea y seguir los cambios.
        QString t = "# Uno\n\n- [ ] a\n- [x] b\n\n> [!nota]- Cerrada\n> dentro\n\n";
        for (int i = 0; i < 300; ++i)
            t += QStringLiteral("Párrafo %1 con algo de texto.\n\n").arg(i);
        s.nota(t);
        s.sesion.grupo()->ponerModo(2);
        const auto leer = [&] { return s.una()->property("lectura").value<QQuickItem *>(); };
        VER(QTest::qWaitFor([&] { return leer() && leer()->property("cuantas").toInt() == 304; }, 3000));
        auto *m = leer() ? leer()->findChild<Lectura *>() : nullptr;
        VER(m != nullptr);
        if (m) {
            VER(!s.ed()->isVisible());
            VER(m->marcar(1) && s.texto().contains("- [x] a\n- [x] b"));
            VER(m->marcar(2) && s.texto().contains("- [x] a\n- [ ] b"));
            VER(!m->marcar(0) && s.sesion.actual()->sinGuardar());
            m->plegar(3);
            VER(m->cuantas() == 305);
            m->plegar(3);
            VER(m->cuantas() == 304);
            QMetaObject::invokeMethod(s.una(), "irALinea", Q_ARG(int, 6));
            VER(m->cuantas() == 305); // se despliega para enseñarla
            QMetaObject::invokeMethod(s.una(), "irALinea", Q_ARG(int, 408));
            QTest::qWait(30);
            const double alli = leer()->property("arriba").toDouble();
            VER(leer()->property("primera").toInt() >= 402 && leer()->property("primera").toInt() <= 408);
            // Al volver a editar se sigue más o menos por el mismo sitio, y al leer otra vez también.
            s.sesion.grupo()->ponerModo(0);
            QTest::qWait(30);
            VER(s.ed()->isVisible() && !leer());
            s.sesion.grupo()->ponerModo(1);
            QTest::qWait(30);
            VER(s.ed()->isVisible() && leer() && qAbs(leer()->property("arriba").toDouble() - alli) < 40);
            // Lo que se escribe aparece al momento, sin rehacer lo demás.
            auto *m2 = leer()->findChild<Lectura *>();
            int quitadas = 0;
            QObject::connect(m2, &Lectura::rowsRemoved, m2, [&] { ++quitadas; });
            s.tras("Párrafo 200");
            s.ed()->forceActiveFocus();
            s.e(" nuevo");
            VER(QTest::qWaitFor([&] { for (int i = 0; i < m2->cuantas(); ++i) if (m2->data(m2->index(i), Lectura::Plano).toString().contains("200 nuevo")) return true; return false; }, 2000));
            VER(quitadas == 0);
            s.sesion.grupo()->ponerModo(0);
        }
    }
    { // Buscar y reemplazar en la nota.
        QString largo = "hola uno\n| a    |\n| ---- |\n| hola |\n\nHola\n";
        for (int i = 0; i < 300; ++i)
            largo += QStringLiteral("línea %1\n").arg(i);
        largo += "hola fin\n";
        s.nota(largo);
        const auto cuadro = [&](const char *n) { return s.una()->findChild<QQuickItem *>(n); };
        const auto halla = [&] { return s.una()->property("hallador").value<Hallador *>(); };
        const auto cuenta = [&] { return cuadro("cuentaHallados")->property("text").toString(); };
        const auto abrir = [&](bool con) { QMetaObject::invokeMethod(s.una(), "abrirBuscar", Q_ARG(bool, con)); QTest::qWait(1); };
        const auto borrar = [&](const char *n) { QMetaObject::invokeMethod(cuadro(n), "clear"); };
        s.en(0);
        abrir(false);
        VER(halla() && cuadro("buscarEnNota") && cuadro("buscarEnNota")->hasActiveFocus());
        s.e("hola");
        VER(halla()->cuantos() == 4 && halla()->cual() == 1 && s.elegido() == "hola" && cuenta() == "1 de 4");
        s.t(Qt::Key_Return);
        VER(halla()->cual() == 2 && cuadro("buscarEnNota")->hasActiveFocus());
        s.t(Qt::Key_Down);
        s.t(Qt::Key_Down);
        VER(halla()->cual() == 4 && s.elegido() == "hola");
        auto *zona = s.ed()->parentItem()->parentItem(); // el Flickable
        VER(zona->property("contentY").toDouble() > 1000); // se ha ido hasta allí
        s.t(Qt::Key_Return);
        VER(halla()->cual() == 1);
        s.t(Qt::Key_Return, Qt::ShiftModifier);
        VER(halla()->cual() == 4);
        s.t(Qt::Key_Up);
        VER(halla()->cual() == 3 && s.elegido() == "Hola");
        s.t(Qt::Key_Escape);
        VER(!halla() && s.ed()->hasActiveFocus() && s.elegido() == "Hola");
        // Reemplazar: uno, y luego todos de una vez. Las tablas alineadas lo siguen estando.
        QMetaObject::invokeMethod(s.ed(), "deselect");
        s.en(0);
        abrir(true);
        VER(cuadro("reemplazarEnNota")->hasActiveFocus());
        s.e("adios");
        s.t(Qt::Key_Return); // aún no había ninguno elegido: va al primero
        VER(halla()->cual() == 1 && s.texto() == largo);
        s.t(Qt::Key_Return);
        VER(s.texto().startsWith("adios uno\n| a    |") && halla()->cuantos() == 3 && halla()->cual() == 1);
        s.t(Qt::Key_Return, Qt::ControlModifier);
        VER(halla()->cuantos() == 0 && s.texto().startsWith("adios uno\n| a     |\n| ----- |\n| adios |\n\nadios\n") && s.texto().endsWith("adios fin\n") && cuenta() == "3 cambiadas");
        s.t(Qt::Key_Escape);
        s.deshacer();
        VER(s.cursor() >= 10 && s.cursor() < 60); // y no al principio de la nota
        VER(s.texto().startsWith("adios uno\n| a    |") && s.texto().endsWith("hola fin\n"));
        s.deshacer();
        VER(s.texto() == largo);
        // Solo en lo seleccionado, también al reemplazar justo en los bordes.
        s.nota("a x a\na x a\na x a");
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, 6), Q_ARG(int, 11));
        abrir(true);
        borrar("reemplazarEnNota");
        borrar("buscarEnNota");
        cuadro("buscarEnNota")->forceActiveFocus();
        s.e("a");
        VER(halla()->cuantos() == 6 && halla()->limitar(true) && halla()->cuantos() == 2);
        cuadro("reemplazarEnNota")->forceActiveFocus();
        s.e("bb");
        VER(halla()->cual() == 1);
        s.t(Qt::Key_Return);
        VER(s.texto() == "a x a\nbb x a\na x a" && halla()->cuantos() == 1);
        s.t(Qt::Key_Return, Qt::ControlModifier);
        VER(s.texto() == "a x a\nbb x bb\na x a" && halla()->limitar(false) && halla()->cuantos() == 4);
        // Expresiones: principio de línea, grupos y una que no vale.
        QObject *lo = s.raiz->findChild<QObject *>("lo");
        lo->setProperty("regex", true);
        lo->setProperty("texto", "^(\\w+) x");
        lo->setProperty("pone", "> $1");
        VER(halla()->cuantos() == 3 && halla()->reemplazarTodos() == 3 && s.texto() == "> a a\n> bb bb\n> a a");
        lo->setProperty("texto", "(");
        VER(!halla()->error().isEmpty() && halla()->cuantos() == 0 && cuenta() == "No vale");
        lo->setProperty("regex", false);
        // Lo plegado se despliega para enseñarlo.
        if (Ayudas::puedePlegar()) {
            s.t(Qt::Key_Escape);
            s.nota("# A\nuno\nbuscado\n# B\nx");
            s.en(0);
            s.ay()->plegarTodo(true);
            VER(!s.doc()->findBlockByNumber(2).isVisible());
            lo->setProperty("texto", "buscado");
            abrir(false);
            s.t(Qt::Key_Return);
            VER(s.doc()->findBlockByNumber(2).isVisible() && s.elegido() == "buscado");
        }
        s.t(Qt::Key_Escape);
        // Leyendo se va al sitio sin cambiar de modo.
        s.nota(largo);
        s.sesion.grupo()->ponerModo(2);
        QTest::qWait(50);
        lo->setProperty("texto", "hola fin");
        abrir(false);
        s.t(Qt::Key_Return);
        QTest::qWait(20);
        auto *leer = s.una()->property("lectura").value<QQuickItem *>();
        VER(leer && leer->property("primera").toInt() > 200);
        VER(!cuadro("reemplazarEnNota")->isVisible());
        s.t(Qt::Key_Escape);
        s.sesion.grupo()->ponerModo(0);
        QTest::qWait(20);
    }
    { // Tamaño de letra: se sigue por el mismo sitio, y ni ensucia la nota ni se deshace.
        tema.ponerLetra(15);
        QString largo;
        for (int i = 0; i < 400; ++i)
            largo += i % 20 ? QStringLiteral("- elemento %1\n").arg(i) : QStringLiteral("# Título %1\n").arg(i);
        s.nota(largo);
        auto *zona = s.ed()->parentItem()->parentItem();
        zona->setProperty("contentY", 4000);
        QTest::qWait(10);
        const auto arriba = [&] { return Ayudas::bloqueEn(s.doc(), zona->property("contentY").toDouble() - s.ed()->y()).blockNumber(); };
        const int antes = arriba();
        const double colgaba = s.margen(1);
        const auto asentada = [&] {
            QTest::qWait(250);
            return QTest::qWaitFor([&] { return s.una()->property("lugarLetra").isNull(); }, 10000);
        };
        tema.ponerLetra(24);
        VER(asentada());
        VER(qAbs(arriba() - antes) <= 1);
        VER(s.margen(1) > colgaba * 1.4 && s.ed()->property("font").value<QFont>().pixelSize() == 24);
        const auto f = s.doc()->findBlockByNumber(20).layout()->formats();
        VER(!f.isEmpty() && f.first().format.intProperty(QTextFormat::FontPixelSize) == 41);
        VER(!s.sesion.actual()->sinGuardar() && !s.doc()->isUndoAvailable());
        tema.ponerLetra(200);
        VER(tema.letra() == 32);
        tema.ponerLetra(Tema::letraNormal());
        VER(asentada());
        VER(qAbs(arriba() - antes) <= 1 && qAbs(s.margen(1) - colgaba) < 0.1);
    }
    { // Archivos copiados, arrastrados o pedidos con «/»; y los adjuntos en «[[».
        { QFile f(caja.filePath("playa.png")); if (f.open(QIODevice::WriteOnly)) f.write("x"); }
        s.boveda.refrescar();
        s.nota("");
        QStringList traidos;
        int imagenes = 0, pedidos = 0;
        bool soltados = false;
        QObject::connect(s.ay(), &Ayudas::traidos, s.ay(), [&](const QStringList &l, bool si) { traidos = l; soltados = si; });
        QObject::connect(s.ay(), &Ayudas::traidaImagen, s.ay(), [&] { ++imagenes; });
        QObject::connect(s.ay(), &Ayudas::pedidoAdjunto, s.ay(), [&] { ++pedidos; });
        const auto pega = [&](QMimeData *m) { QGuiApplication::clipboard()->setMimeData(m); s.t(Qt::Key_V, Qt::ControlModifier); };
        auto *m = new QMimeData;
        m->setUrls({QUrl::fromLocalFile(caja.filePath("playa.png"))});
        m->setText(caja.filePath("playa.png"));
        pega(m);
        VER(traidos == QStringList{caja.filePath("playa.png")} && !soltados && s.texto().isEmpty());
        m = new QMimeData;
        m->setImageData(QImage(2, 2, QImage::Format_RGB32));
        pega(m);
        VER(imagenes == 1 && s.texto().isEmpty());
        m = new QMimeData; // Excel: manda el texto
        m->setImageData(QImage(2, 2, QImage::Format_RGB32));
        m->setText("hola");
        pega(m);
        VER(imagenes == 1 && s.texto() == "hola");
        m = new QMimeData; // una web no es un archivo
        m->setUrls({QUrl("https://a.org/x.png")});
        m->setText("https://a.org/x.png");
        traidos.clear();
        pega(m);
        VER(traidos.isEmpty() && s.texto().endsWith("https://a.org/x.png"));
        s.ay()->soltar({QUrl::fromLocalFile(caja.filePath("playa.png"))}, 2);
        VER(soltados && traidos.size() == 1 && s.cursor() == 2);
        s.nota("");
        VER(QTest::qWaitFor([&] { s.boveda.refrescar(); QTest::qWait(30); return s.boveda.arbol()->mostrar("playa.png") >= 0; }, 5000));
        s.e("[[playa");
        VER(s.ay()->sugiriendo() && s.ay()->sugerencias()->filas().last().titulo == "playa.png");
        s.t(Qt::Key_Return);
        VER(s.texto() == "[[playa.png]]");
        s.nota("");
        QObject::connect(s.ay(), &Ayudas::pedidoAdjunto, s.ay(), [&] { ++pedidos; });
        s.e("/adjunt");
        s.t(Qt::Key_Return);
        VER(pedidos > 0 && s.texto().isEmpty());
    }
    { // Colores de lo que no es Markdown.
        const auto en = [&](const char *nombre, const QString &t, const std::function<QColor(int, int)> *&c) {
            static QTextDocument *d = nullptr;
            delete d;
            d = new QTextDocument;
            d->setPlainText(t);
            auto *r = ColoresDeCodigo::para(nombre, d);
            if (r)
                r->rehighlight();
            static const std::function<QColor(int, int)> f = [](int l, int col) {
                for (const auto &x : d->findBlockByNumber(l).layout()->formats())
                    if (col >= x.start && col < x.start + x.length)
                        return x.format.foreground().color();
                return QColor();
            };
            c = &f;
            return r != nullptr;
        };
        const std::function<QColor(int, int)> *c = nullptr;
        VER(!en("a.txt", "x", c) && !en("a.log", "x", c));
        VER(en("a.csv", "n;\"a;b\nc\";z\n1;2;3", c) && (*c)(0, 0) != (*c)(0, 3) && (*c)(1, 0) == (*c)(0, 3) && (*c)(1, 3) != (*c)(1, 0) && (*c)(2, 2) == (*c)(1, 0) && (*c)(2, 1) == tema.tenue());
        VER(ColoresDeCodigo::separador("a\tb,\"c;d;e\"\tf") == QLatin1Char('\t'));
        VER(en("a.json", "{\"a\": \"b\", \"n\": 12, \"x\": true} // c", c) && (*c)(0, 1) == tema.acento() && (*c)(0, 6) == tema.positivo() && (*c)(0, 16) == tema.neutro() && (*c)(0, 25) == tema.neutro() && (*c)(0, 32) == tema.tenue());
        VER(en("a.html", "<p class=\"a\nb\">t &amp; <!-- c\nd --> e</p>", c) && (*c)(0, 1) == tema.acento() && (*c)(0, 3) == tema.enlace() && (*c)(1, 0) == tema.positivo() && !(*c)(1, 3).isValid() && (*c)(1, 6) == tema.neutro() && (*c)(2, 0) == tema.tenue() && !(*c)(2, 6).isValid() && (*c)(2, 9) == tema.acento());
        VER(en("a.css", "/* a\nb */ .c, p { color: #fff; margin: 3px }", c) && (*c)(1, 0) == tema.tenue() && (*c)(1, 5) == tema.acento() && (*c)(1, 14) == tema.acento() && (*c)(1, 21) == tema.neutro());
        VER(en("a.py", "def f(x):  # c\n  \"\"\"doc\nmás\"\"\" + 'a' + None", c) && (*c)(0, 0) == tema.acento() && (*c)(0, 4) == tema.enlace() && (*c)(0, 12) == tema.tenue() && (*c)(2, 1) == tema.positivo() && (*c)(2, 9) == tema.positivo() && (*c)(2, 16) == tema.neutro());
        VER(en("a.yaml", "a: 1 # c\nlista:\n  - b: \"x # y\"\n  - hola", c) && (*c)(0, 0) == tema.acento() && (*c)(0, 3) == tema.neutro() && (*c)(0, 6) == tema.tenue() && (*c)(2, 4) == tema.acento() && (*c)(2, 12) == tema.positivo() && !(*c)(3, 5).isValid());
        VER(en("a.ini", "[a]\nk = 2\n; c", c) && (*c)(0, 1) == tema.acento() && (*c)(1, 0) == tema.acento() && (*c)(1, 4) == tema.neutro() && (*c)(2, 0) == tema.tenue());
        std::mt19937 azar(5);
        const QString letras = QStringLiteral("a\"'`<>/*!-#:;=[]{}()\\\n ,1&.@$");
        for (int k = 0; k < 3000; ++k) { // que nada se cuelgue ni se salga
            QString t;
            for (int i = 0; i < 60; ++i)
                t += letras[int(azar() % letras.size())];
            en(std::vector<const char *>{"a.csv", "a.html", "a.css", "a.json", "a.yaml", "a.ini", "a.py", "a.js", "a.sh", "a.sql"}[k % 10], t, c);
        }
        VER(true);
    }
    { // Varios cursores.
        const auto otros = [&] { return s.ay()->cursores(); };
        const auto con = Qt::ControlModifier;
        s.nota("uno dos\nuno tres\nuno\n");
        s.en(0);
        VER(s.ay()->anadirCursor(1) && s.ay()->anadirCursor(1) && otros() == 3 && s.cursor() == 17);
        // Los añadidos se dibujan en la vista, uno por cursor, y con el mismo parpadeo.
        QTest::qWait(50);
        VER(s.ay()->otros().size() == 2 && s.ay()->otros().first().toMap().value("ancho").toDouble() > 2 && s.ay()->encendido());
        s.e("- x");
        VER(s.texto() == "- xuno dos\n- xuno tres\n- xuno\n" && otros() == 3);
        s.t(Qt::Key_Backspace);
        s.t(Qt::Key_End);
        s.e("!");
        VER(s.texto() == "- uno dos!\n- uno tres!\n- uno!\n");
        s.t(Qt::Key_Left, con);
        s.t(Qt::Key_Left, con | Qt::ShiftModifier);
        s.t(Qt::Key_Delete);
        const QString borrada = s.texto();
        VER(otros() == 3 && borrada != "- uno dos!\n- uno tres!\n- uno!\n");
        s.deshacer();
        VER(s.texto() == "- uno dos!\n- uno tres!\n- uno!\n" && otros() == 3);
        s.deshacer();
        VER(s.texto() == "- uno dos\n- uno tres\n- uno\n");
        s.deshacer(); // lo borrado
        VER(s.texto() == "- xuno dos\n- xuno tres\n- xuno\n");
        s.deshacer(); // y lo escrito seguido, de una vez
        VER(s.texto() == "uno dos\nuno tres\nuno\n");
        s.rehacer();
        VER(s.texto() == "- xuno dos\n- xuno tres\n- xuno\n" && otros() == 3);
        s.t(Qt::Key_Escape);
        VER(otros() == 1);
        s.e("z");
        VER(s.texto().count('z') == 1);
        // Intro y Tab en listas y negrita, con cada uno, y se deshace todo junto.
        s.nota("- a\ntexto\n- b\n");
        s.en(3);
        s.ay()->anadirCursor(1);
        s.ay()->anadirCursor(1);
        VER(otros() == 3 && s.cursor() == 13);
        s.t(Qt::Key_Return);
        s.e("n");
        VER(s.texto() == "- a\n- n\ntex\nnto\n- b\n- n\n");
        s.deshacer();
        s.deshacer();
        VER(s.texto() == "- a\ntexto\n- b\n");
        s.t(Qt::Key_Escape);
        // Apariciones: la palabra, la siguiente, y da la vuelta.
        s.nota("casa Casa casa\ncasa");
        s.en(12);
        VER(s.ay()->siguienteAparicion() && otros() == 1 && s.elegido() == "casa" && s.cursor() == 14);
        VER(s.ay()->siguienteAparicion() && otros() == 2 && s.cursor() == 19);
        VER(s.ay()->siguienteAparicion() && otros() == 3 && s.cursor() == 4 && !s.ay()->siguienteAparicion());
        VER(s.ay()->formato("negrita") && s.texto() == "**casa** Casa **casa**\n**casa**" && s.ay()->elegido() == "casa\ncasa\ncasa");
        s.t(Qt::Key_X, con);
        VER(s.texto() == "**** Casa ****\n****" && QGuiApplication::clipboard()->text() == "casa\ncasa\ncasa");
        QGuiApplication::clipboard()->setText("a\nb\nc\n");
        s.t(Qt::Key_V, con);
        VER(s.texto() == "**a** Casa **b**\n**c**");
        QGuiApplication::clipboard()->setText("zz");
        s.t(Qt::Key_V, con);
        VER(s.texto() == "**azz** Casa **bzz**\n**czz**");
        for (int i = 0; i < 4; ++i)
            s.deshacer();
        VER(s.texto() == "casa Casa casa\ncasa");
        s.t(Qt::Key_Escape);
        s.en(1);
        VER(s.ay()->todasLasApariciones() == 3 && s.cursor() == 4);
        s.e("nu");
        VER(s.texto() == "nu Casa nu\nnu");
        // Una letra compuesta (á) llega de otra manera.
        QInputMethodEvent pre("´", {});
        QCoreApplication::sendEvent(s.ed(), &pre);
        QInputMethodEvent com;
        com.setCommitString("á");
        QCoreApplication::sendEvent(s.ed(), &com);
        VER(s.texto() == "nuá Casa nuá\nnuá" && otros() == 3);
        s.t(Qt::Key_Home);
        VER(otros() == 2); // dos en la misma línea se juntan
        s.t(Qt::Key_Escape);
        // Pegados: lo de uno no arrastra al otro.
        s.nota("aabb");
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, 0), Q_ARG(int, 1));
        VER(s.ay()->todasLasApariciones() == 2);
        s.e("xy");
        VER(s.texto() == "xyxybb" && otros() == 2);
        s.t(Qt::Key_Backspace);
        VER(s.texto() == "xxbb");
        s.t(Qt::Key_Escape);
        // Órdenes de línea: una vez por línea aunque haya dos cursores en ella.
        s.nota("ab ab\nc");
        s.en(1);
        VER(s.ay()->todasLasApariciones() == 2 && s.ay()->formato("titulo1") && s.texto() == "# ab ab\nc");
        s.t(Qt::Key_Escape);
        // La misma nota en otro panel: también le llega.
        s.nota("uno\ndos\ntres");
        s.sesion.dividir(s.sesion.grupo(), 1);
        QTest::qWait(20);
        s.ed()->forceActiveFocus();
        s.en(0);
        s.ay()->anadirCursor(1);
        s.ay()->anadirCursor(1);
        s.e("> ");
        VER(s.texto() == "> uno\n> dos\n> tres" && otros() == 3);
        s.t(Qt::Key_End);
        s.t(Qt::Key_Return);
        s.e("k");
        VER(s.texto() == "> uno\n> k\n> dos\n> k\n> tres\n> k" && s.ed()->property("text").toString() == s.texto());
        s.sesion.cerrar(s.sesion.activa());
        QTest::qWait(20);
    }
    { // Un trabajo al azar con varios cursores: lo mismo que haciéndolo a mano en cada sitio, y deshacer lo deja como estaba.
        std::mt19937 azar(5);
        const auto al = [&](int n) { return int(azar() % unsigned(n)); };
        int mal = 0;
        for (int v = 0; v < 60 && !mal; ++v) {
            QString t;
            for (int i = 0, n = 2 + al(6); i < n; ++i)
                t += QString(al(9), QLatin1Char("abcdefghij"[al(10)])) + QLatin1Char('\n');
            s.nota(t);
            s.en(al(int(t.size())));
            for (int i = 0, n = 1 + al(4); i < n; ++i)
                s.ay()->anadirCursor(al(2) ? 1 : -1);
            for (int i = 0; i < 12; ++i) {
                switch (al(8)) {
                case 0: s.t(Qt::Key_Backspace); break;
                case 1: s.t(Qt::Key_Delete); break;
                case 2: s.t(Qt::Key_Left, al(2) ? Qt::ShiftModifier : Qt::NoModifier); break;
                case 3: s.t(Qt::Key_Right, al(2) ? Qt::ShiftModifier : Qt::NoModifier); break;
                case 4: s.t(al(2) ? Qt::Key_Home : Qt::Key_End); break;
                case 5: s.t(Qt::Key_Down); break;
                default: s.e("q"); break;
                }
            }
            for (int i = 0; i < 60 && s.doc()->isUndoAvailable(); ++i)
                s.deshacer();
            if (s.texto() != t) {
                ++mal;
                std::printf("vuelta %d: [%s] [%s]\n", v, qPrintable(t), qPrintable(s.texto()));
            }
            s.t(Qt::Key_Escape);
        }
        VER(mal == 0);
    }
    { // Líneas enteras, apartados y texto de un PDF.
        s.nota("b\na\n\n- 10\n- 9\n  - dentro\n");
        s.en(0);
        VER(s.ay()->transformar("az").isEmpty() && s.texto() == "a\nb\n\n- 10\n- 9\n  - dentro\n" && s.elegido() == "a\nb");
        s.tras("- 10");
        VER(s.ay()->transformar("az").isEmpty() && s.texto().endsWith("- 9\n  - dentro\n- 10\n"));
        VER(!s.ay()->transformar("az").isEmpty());
        s.deshacer();
        VER(s.texto().endsWith("- 10\n- 9\n  - dentro\n"));
        s.en(0);
        VER(!s.ay()->transformar("vacias").isEmpty() && s.ay()->transformar("unir").isEmpty() && s.texto().startsWith("a b\n\n"));
        s.nota("Dijo \"hola\" y `\"no\"`\n");
        VER(s.ay()->transformar("comillas").isEmpty() && s.texto() == "Dijo «hola» y `\"no\"`\n" && s.ay()->transformar("rectas").isEmpty() && s.texto() == "Dijo \"hola\" y `\"no\"`\n");
        s.nota("nada\n# A\nuno\n## B\ndos\n# C\ntres");
        s.en(0);
        VER(s.ay()->seccion().isEmpty());
        s.tras("un");
        QVariantMap a = s.ay()->seccion();
        VER(a["titulo"] == "A" && a["lineas"].toInt() == 4 && s.texto().mid(a["desde"].toInt(), a["hasta"].toInt() - a["desde"].toInt()) == "# A\nuno\n## B\ndos\n");
        a = s.ay()->seccion(6);
        VER(a["titulo"] == "C" && a["lineas"].toInt() == 2 && a["hasta"].toInt() == s.texto().size());
        s.nota("");
        int desde = -1;
        QString pegado;
        QObject::connect(s.ay(), &Ayudas::pegadoDePdf, s.ay(), [&](int d, const QString &x) { desde = d; pegado = x; });
        const QString pdf = "Una frase que sigue en la lí-\nnea de abajo y otra vez\nsigue hasta aquí.";
        QGuiApplication::clipboard()->setText(pdf);
        s.t(Qt::Key_V, Qt::ControlModifier);
        VER(s.texto() == pdf && desde == 0 && pegado == pdf);
        const QVariantMap l = Ayudas::limpiarPdf(pdf, true, {});
        VER(l["texto"] == "Una frase que sigue en la línea de abajo y otra vez sigue hasta aquí." && l["dudas"].toList().isEmpty());
        VER(!s.ay()->ponerTrozo(0, "otra cosa", "x") && s.ay()->ponerTrozo(0, pdf, l["texto"].toString(), false) && s.texto() == l["texto"].toString());
        s.deshacer();
        VER(s.texto() == pdf);
        // Una dirección pegada encima de una palabra.
        s.nota("mira esto");
        QMetaObject::invokeMethod(s.ed(), "select", Q_ARG(int, 5), Q_ARG(int, 9));
        QGuiApplication::clipboard()->setText("https://a.org/x\n");
        s.t(Qt::Key_V, Qt::ControlModifier);
        VER(s.texto() == "mira [esto](https://a.org/x)");
    }
    { // La rueda con Mayús y con Ctrl, también en una nota larga y aunque el ratón diga que es otra cosa.
        tema.ponerLetra(15);
        Rueda rueda(ventana);
        QString g;
        for (int i = 0; i < 300; ++i)
            g += QStringLiteral("línea %1 ").arg(i) + QString(300, QLatin1Char('x')) + QLatin1Char('\n');
        s.nota(g);
        auto *zona = s.ed()->parentItem()->parentItem();
        const auto girar = [&](int cuanto, Qt::KeyboardModifiers m) {
            QWheelEvent e({300, 300}, {300, 300}, {}, {0, cuanto}, Qt::NoButton, m, Qt::NoScrollPhase, false);
            e.setTimestamp(ulong(QDateTime::currentMSecsSinceEpoch() & 0x7fffffff)); // el desplazamiento de siempre mira la hora
            QCoreApplication::sendEvent(ventana, &e);
        };
        girar(120, Qt::ControlModifier);
        VER(tema.letra() == 16);
        for (int i = 0; i < 4; ++i) // ruedas que van a pasos pequeños
            girar(-30, Qt::ControlModifier);
        VER(tema.letra() == 15 && zona->property("contentY").toDouble() == 0);
        s.una()->setProperty("ajustar", false);
        QTest::qWait(200);
        girar(-120, Qt::ShiftModifier);
        VER(zona->property("contentX").toDouble() == 120 && zona->property("contentY").toDouble() == 0);
        for (int i = 0; i < 5; ++i) {
            girar(-120, {});
            QTest::qWait(60);
        }
        VER(zona->property("contentY").toDouble() > 0 && zona->property("contentX").toDouble() == 120); // sin teclas, como siempre
        s.una()->setProperty("ajustar", true);
        // Una tabla ancha, al leer.
        QString fila = "|", guiones = "|", otra = "|";
        for (int i = 0; i < 20; ++i) {
            fila += QStringLiteral(" columna número %1 |").arg(i);
            guiones += " --- |";
            otra += " un contenido que ocupa |";
        }
        QString filas;
        for (int i = 0; i < 40; ++i)
            filas += otra + QLatin1Char('\n');
        s.nota(fila + "\n" + guiones + "\n" + filas + "\n" + QString("texto\n\n").repeated(100));
        s.sesion.grupo()->ponerModo(2);
        QTest::qWait(60);
        auto *leer = s.una()->property("lectura").value<QQuickItem *>();
        double ido = 0;
        std::function<void(QQuickItem *)> mirar = [&](QQuickItem *i) {
            if (i->metaObject()->indexOfMethod("rodarDeLado(double)") >= 0)
                ido = qMax(ido, i->property("contentX").toDouble());
            for (QQuickItem *h : i->childItems())
                mirar(h);
        };
        girar(-120, Qt::ShiftModifier);
        mirar(leer);
        VER(ido == 120);
        s.sesion.grupo()->ponerModo(0);
        QTest::qWait(20);
    }
    { // Una nota grande: que escribir siga siendo inmediato.
        QString g;
        for (int i = 0; i < 6000; ++i)
            g += i % 40 == 0 ? QStringLiteral("## Apartado %1\n").arg(i) : QStringLiteral("%1- elemento número %2 con algo de texto\n").arg(QString(i % 3 * 2, QLatin1Char(' '))).arg(i);
        g += T;
        QElapsedTimer r;
        r.start();
        s.nota(g);
        const auto abrir = r.elapsed();
        s.en(int(g.size()) / 2);
        r.restart();
        for (int i = 0; i < 100; ++i)
            s.e("a");
        const double tecla = r.elapsed() / 100.0;
        r.restart();
        s.ay()->plegarTodo(true);
        QCoreApplication::processEvents();
        std::printf("%d KB: abrir %lld ms, cada tecla %.1f ms, plegar todo %lld ms\n", int(g.size() / 1024), abrir, tecla, r.elapsed());
        s.ay()->plegarTodo(false);
        r.restart();
        s.sesion.grupo()->ponerModo(2);
        QTest::qWait(1);
        auto *m = s.una()->property("lectura").value<QQuickItem *>()->findChild<Lectura *>();
        const auto pasar = r.elapsed();
        r.restart();
        m->actualizar();
        tema.ponerLetra(16);
        std::printf("letra: %lld ms\n", (r.restart(), QCoreApplication::processEvents(), r.elapsed()));
        tema.ponerLetra(15);
        std::printf("leer: %lld ms; volver a mirar el texto, %lld ms; %d trozos\n", pasar, r.elapsed(), m->cuantas());
        s.sesion.grupo()->ponerModo(0);
    }
    { // Seleccionar hasta el principio o el final del párrafo, y seguir con los de al lado.
        s.nota("uno dos\n\ntres cuatro\ncinco");
        s.tras("tres");
        s.ay()->seleccionarParrafo(true);
        VER(s.elegido() == " cuatro");
        s.ay()->seleccionarParrafo(true);
        VER(s.elegido() == " cuatro\ncinco");
        s.ay()->seleccionarParrafo(true); // ya no hay más
        VER(s.elegido() == " cuatro\ncinco");
        s.tras("tres");
        s.ay()->seleccionarParrafo(false);
        VER(s.elegido() == "tres");
        s.ay()->seleccionarParrafo(true); // de vuelta: hacia el otro lado
        VER(s.elegido() == " cuatro");
        VER(s.texto() == "uno dos\n\ntres cuatro\ncinco");
        // El párrafo entero, con su salto: las marcas se quedan dentro de él.
        for (const auto &[orden, queda] : {std::pair{"enlace", "[tres cuatro]()"}, {"negrita", "**tres cuatro**"}, {"wikilink", "[[tres cuatro]]"}}) {
            s.nota("uno dos\n\ntres cuatro\ncinco");
            s.tras("tres");
            s.ay()->formato("seleccionar-linea");
            VER(s.elegido() == "tres cuatro\n");
            s.ay()->formato(orden);
            VER(s.texto() == QStringLiteral("uno dos\n\n%1\ncinco").arg(queda));
        }
    }
    { // Contador de caracteres.
        using namespace contador;
        VER(maximo("contador:280") == 280 && maximo("contador: 60") == 60 && maximo("contador") < 0 && maximo("python") < 0);
        VER(contar(QString::fromUtf8("añ🎉")) == 3 && corte(QString::fromUtf8("a🎉b"), 2) == 3);
        VER(nivel(59, 100) == 0 && nivel(60, 100) == 1 && nivel(80, 100) == 2 && nivel(90, 100) == 3 && nivel(100, 100) == 3 && nivel(101, 100) == 4);
        QTextDocument d(QString::fromUtf8("a\n```contador:5\nuno\ndos\n```\n~~~contador:9\n```\n~~~\n```js\n```contador:3\n```\n```contador:2\nsin cerrar"));
        const auto b = bloques(&d);
        VER(b.size() == 3);
        VER(b.value(0).n == 7 && b.value(0).max == 5 && b.value(0).abre == 1 && b.value(0).cierra == 4);
        VER(b.value(1).n == 3 && b.value(1).max == 9);
        VER(b.value(2).n == 10 && b.value(2).cierra == 12);
        QTextDocument vacio(QStringLiteral("```contador:5\n```"));
        VER(bloques(&vacio).value(0).n == 0 && bloques(&vacio).size() == 1);
        s.nota("uno\ndos\ntres");
        s.tras("un");
        s.ay()->insertarContador(280);
        VER(s.texto() == "uno\n```contador:280\n\n```\ndos\ntres");
        s.nota("uno\ndos\ntres");
        s.ay()->elegirTrozo(1, 6);
        s.ay()->insertarContador(60);
        VER(s.texto() == "```contador:60\nuno\ndos\n```\ntres");
        s.ay()->deshacer();
        VER(s.texto() == "uno\ndos\ntres");
        s.nota("");
        s.ay()->insertarContador(60);
        VER(s.texto() == "```contador:60\n\n```");
    }
    { // Las fechas, como se elijan.
        const QDate f(2026, 12, 31);
        VER(datos::fechaEscrita(f, {}) == "2026-12-31" && datos::fechaEscrita(f, "dd/MM/yyyy") == "31/12/2026" && datos::fechaEscrita(f, "d 'de' MMMM 'de' yyyy") == "31 de diciembre de 2026");
        VER(datos::expandir("a {{date}} b", f, "dd-MM-yyyy") == "a 31-12-2026 b");
    }
    { // Ajustes que van con la bóveda.
        QTemporaryDir t;
        QSettings a = Preferencias::ajustes();
        const auto antes = Viaje::reunir();
        a.setValue("cursorForma", 1);
        a.setValue("letra", 22);
        a.setValue("atajos", QVariantMap{{"negrita", "Ctrl+J"}, {"cita", ""}});
        a.sync();
        const QString archivo = t.path() + "/.doctext/ajustes-plus.json";
        {
            Viaje v;
            v.ponerBoveda(t.path(), false);
            VER(!v.activo() && !v.llevar(true).isEmpty() && !QFile::exists(archivo));
            v.ponerBoveda(t.path(), true);
            VER(v.llevar(true).isEmpty() && v.activo() && QFile::exists(archivo));
            a.setValue("cursorForma", 2);
            a.sync();
            v.tocar();
        } // al cerrar, lo pendiente se apunta
        a.setValue("cursorForma", 0);
        a.setValue("letra", 12);
        a.remove("atajos");
        a.setValue("anchoTexto", 2); // en el otro equipo estaba como de fábrica
        a.sync();
        Viaje v;
        int veces = 0;
        QObject::connect(&v, &Viaje::traidos, [&] { ++veces; });
        v.ponerBoveda(t.path(), true);
        a.sync();
        VER(veces == 1 && a.value("cursorForma").toInt() == 2 && a.value("letra").toInt() == 12 && !a.contains("anchoTexto"));
        VER(a.value("atajos").toMap().value("negrita") == "Ctrl+J" && a.value("atajos").toMap().contains("cita"));
        VER(v.llevar(false).isEmpty() && !QFile::exists(archivo) && !v.activo());
        { // uno estropeado no se aplica ni se pisa
            QFile f(archivo);
            VER(f.open(QIODevice::WriteOnly));
            f.write("{ roto");
            f.close();
            Viaje otro;
            otro.ponerBoveda(t.path(), true);
            VER(!otro.activo());
        }
        a.remove("atajos");
        a.remove("cursorForma");
        a.remove("letra");
        Viaje::aplicar(antes);
    }
    enLaAgenda(s, false);
    enLasTarjetas(s, false);
    enLosProcesos(s, false);
    std::printf("Qt %s: %d comprobaciones, %d fallos\n", qVersion(), hechas, fallos);
    s.raiz->setParentItem(nullptr);
    return fallos ? 1 : 0;
}
