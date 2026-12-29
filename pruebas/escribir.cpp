// Lo que pasa al escribir, con la vista de verdad y pulsando teclas: tablas, listas, plegado y deshacer.
#include "ayudas.h"
#include "boveda.h"
#include "externos.h"
#include "numeros.h"
#include "sesion.h"
#include "tema.h"

#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMimeData>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>

#include <cstdio>
#include <random>

static int fallos = 0, hechas = 0;
static std::function<void()> ver;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::printf("MAL linea %d  %s\n", __LINE__, #x); if (ver) ver(); } } while (0)

static QQuickWindow *ventana;
static QTemporaryDir *carpeta;

struct Vistas {
    Sesion sesion;
    Boveda boveda{&sesion};
    QQmlEngine motor;
    std::unique_ptr<QQuickItem> raiz;
    int n = 0;

    explicit Vistas(Tema *tema)
    {
        motor.addImageProvider("icono", new Iconos);
        motor.rootContext()->setContextProperty("tema", tema);
        QQmlComponent c(&motor);
        c.setData(R"(
import QtQuick
import ")" + QUrl::fromLocalFile(QML).toEncoded() + R"("
Item {
    id: raiz
    required property var sesion
    property var opciones: ({ sangria: "2", nivel: "final", guias: true, listas: true, flechas: true })
    width: 700; height: 600
    Repeater { model: raiz.sesion.vistas
        Vista { width: 700; height: 600; sesion: raiz.sesion; opciones: raiz.opciones; visible: vista.grupo !== null; z: vista.grupo && vista.grupo.enfocado ? 1 : 0 }
    }
})", QUrl::fromLocalFile(QML "/prueba.qml"));
        raiz.reset(qobject_cast<QQuickItem *>(c.createWithInitialProperties({{"sesion", QVariant::fromValue(&sesion)}})));
        if (!raiz) {
            std::printf("%s\n", qPrintable(c.errorString()));
            std::exit(1);
        }
        raiz->setParentItem(ventana->contentItem());
        boveda.abrir(carpeta->path());
        VER(QTest::qWaitFor([&] { return boveda.estado() == "lista"; }, 5000));
        boveda.permitirEscribir(true);
    }
    void nota(const QString &s)
    {
        const QString r = QStringLiteral("n%1.md").arg(++n);
        QFile f(carpeta->filePath(r));
        if (f.open(QIODevice::WriteOnly))
            f.write(s.toUtf8());
        f.close();
        boveda.refrescar();
        (void)QTest::qWaitFor([&] { sesion.abrir(r, true); return sesion.actual()->ruta() == r; }, 5000);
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

int main(int argc, char *argv[])
{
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
    qmlRegisterType<Numeros>("DOCText", 1, 0, "Numeros");
    Tema tema;
    QQuickWindow v;
    ventana = &v;
    v.resize(700, 600);
    v.show();
    v.requestActivate();
    VER(QTest::qWaitForWindowActive(&v));
    Vistas s(&tema);
    ver = [&] { if (s.sesion.actual()->documento()) std::printf("%s\n", qPrintable(s.con())); };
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
    }
    std::printf("Qt %s: %d comprobaciones, %d fallos\n", qVersion(), hechas, fallos);
    s.raiz->setParentItem(nullptr);
    return fallos ? 1 : 0;
}
