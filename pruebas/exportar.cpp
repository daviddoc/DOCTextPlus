// Pruebas de exportar: que no se pierda nada, que el PDF esté bien hecho y que las tablas anchas quepan.
#include "boveda.h"
#include "exportar.h"
#include "sesion.h"
#include "tema.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>

static int fallos = 0, hechas = 0;
#define VER(x) do { ++hechas; if (!(x)) { ++fallos; std::fprintf(stderr, "MAL linea %d  %s\n", __LINE__, #x); } } while (0)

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
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// Los nombres de lo que hay en un .zip, por su índice; vacío si el índice no cuadra.
static QStringList enZip(const QByteArray &z)
{
    const auto n = [&](qsizetype i, int cuantos) { quint32 v = 0; for (int k = cuantos; k-- > 0;) v = v << 8 | quint8(z.at(i + k)); return v; };
    const auto fin = z.lastIndexOf(QByteArray("PK\x05\x06", 4));
    QStringList r;
    qsizetype i = fin < 0 ? 0 : n(fin + 16, 4);
    for (quint32 k = 0; fin >= 0 && k < n(fin + 10, 2); ++k) {
        const quint32 largo = n(i + 28, 2), sitio = n(i + 42, 4);
        if (z.mid(i, 4) != QByteArray("PK\x01\x02", 4) || z.mid(sitio, 4) != QByteArray("PK\x03\x04", 4) || z.mid(sitio + 30, largo) != z.mid(i + 46, largo))
            return {};
        r += QString::fromUtf8(z.mid(i + 46, largo));
        i += 46 + largo;
    }
    return i == fin ? r : QStringList();
}
static int paginas(const QByteArray &pdf) { return int(pdf.count("/Type /Page\n") + pdf.count("/Type /Page\r")); }

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    for (const char *f : {"", "-Bold", "-Oblique", "-BoldOblique"})
        QFontDatabase::addApplicationFont(QStringLiteral(FUENTES "/DejaVuSansMono%1.ttf").arg(QLatin1String(f)));
    Tema tema;
    Sesion sesion;
    Boveda boveda(&sesion);
    Exportador e(&boveda);
    QString error;
    bool hecho = false;
    QObject::connect(&e, &Exportador::hecho, &e, [&](const QString &, const QString &x) { error = x; hecho = true; });
    const auto sacar = [&](const QString &ruta, const QString &destino, QVariantMap o = {}) {
        o.insert(QStringLiteral("ruta"), ruta);
        o.insert(QStringLiteral("texto"), boveda.textoDeNota(ruta));
        if (!o.contains(QStringLiteral("titulo")))
            o.insert(QStringLiteral("titulo"), QFileInfo(ruta).completeBaseName());
        o.insert(QStringLiteral("formato"), QFileInfo(destino).suffix());
        hecho = false;
        e.exportar(o, destino);
        return QTest::qWaitFor([&] { return hecho; }, 120000) && error.isEmpty();
    };
    const auto abrir = [&](const QString &carpeta) {
        boveda.abrir(carpeta);
        return QTest::qWaitFor([&] { return boveda.estado() == QLatin1String("lista"); }, 20000);
    };

    if (argc > 3) {
        QElapsedTimer t;
        abrir(QString::fromLocal8Bit(argv[1]));
        t.start();
        QVariantMap o;
        for (int i = 4; i < argc; ++i) {
            const QStringList p = QString::fromLocal8Bit(argv[i]).split(QLatin1Char('='));
            o.insert(p[0], p.value(1));
        }
        const bool bien = sacar(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]), o);
        std::printf("%s %s en %d ms\n", bien ? "bien" : "MAL", qPrintable(error), int(t.elapsed()));
        return !bien;
    }

    QTemporaryDir t, s;
    QImage foto(300, 200, QImage::Format_RGB32);
    foto.fill(Qt::red);
    QDir(t.path()).mkpath(QStringLiteral("img"));
    foto.save(t.filePath(QStringLiteral("img/foto.png")));
    QByteArray ancha = "| Paso |", raya = "| --- |", fila = "| uno |";
    for (int i = 1; i <= 40; ++i) {
        ancha += " Columna" + QByteArray::number(i) + " |";
        raya += " --- |";
        fila += " valor" + QByteArray::number(i) + " |";
    }
    poner(t.filePath(QStringLiteral("a.md")), "---\nclave: secreta\n---\n# Uno\n\nHola **negrita** y [web](https://ejemplo.es/?a=1&b=2), [[b]], #etiqueta y [malo](javascript:alert(1)).\n\n"
                                              "- punto\n    - dentro\n- [x] hecha\n- [ ] sin hacer\n\n3. tres\n4. cuatro\n\n> cita\n\n> [!warning] Cuidado\n> cuerpo\n\n## Dos\n\n| A | B |\n| --- | ---: |\n| 1 | <b> & |\n\n```cpp\nint x = 1; // <hola>\n```\n\n"
                                              "![[img/foto.png|120]]\n\n![[b]]\n\n![[nohay.png]]\n\n---\n\n[al dos](#Dos)\n\n# Tres\n");
    poner(t.filePath(QStringLiteral("b.md")), "Texto de otra nota.\n");
    poner(t.filePath(QStringLiteral("vacia.md")), "");
    poner(t.filePath(QStringLiteral("ancha.md")), "Antes.\n\n## Tabla\n\n" + ancha + "\n" + raya + "\n" + (fila + "\n").repeated(60) + "\nDespués.\n");
    poner(t.filePath(QStringLiteral("larga.md")), QByteArray("Una frase que se repite para llenar unas cuantas hojas de papel. ").repeated(20).append("\n\n").repeated(60));
    VER(abrir(t.path()));

    { // HTML
        VER(sacar(QStringLiteral("a.md"), s.filePath(QStringLiteral("a.html"))));
        const QByteArray h = ver(s.filePath(QStringLiteral("a.html")));
        VER(h.contains("<b>negrita</b>") && h.contains("https://ejemplo.es/?a=1&amp;b=2") && !h.contains("nota:") && !h.contains("etiqueta:") && !h.contains("javascript:") && !h.contains("secreta"));
        VER(h.contains("data:image/png;base64,iVBOR") && h.contains("width=\"120\"") && h.contains("Texto de otra nota.") && h.contains("nohay.png"));
        VER(h.contains("<ol start=\"3\">") && h.contains("class=\"tarea hecha\"") && h.contains("<blockquote>") && h.contains("class=\"llamada\"") && h.contains("&lt;b&gt; &amp;"));
        VER(h.contains("href=\"#dos\"") && h.contains("id=\"dos\"") && h.count("<h1") == 2);
        for (const char *x : {"ul", "ol", "li", "div", "blockquote", "p", "table", "tbody", "thead", "tr", "td", "th", "pre", "code", "span", "a"}) {
            static const QString re = QStringLiteral("<%1[ >]");
            const int abre = int(QString::fromUtf8(h).count(QRegularExpression(re.arg(QLatin1String(x))))), cierra = int(h.count("</" + QByteArray(x) + ">"));
            if (abre != cierra)
                std::fprintf(stderr, "<%s>: %d y %d\n", x, abre, cierra);
            VER(abre == cierra);
        }
        VER(sacar(QStringLiteral("a.md"), s.filePath(QStringLiteral("p.html")), {{QStringLiteral("propiedades"), true}}) && ver(s.filePath(QStringLiteral("p.html"))).contains("secreta"));
        VER(sacar(QStringLiteral("b.md"), s.filePath(QStringLiteral("b.html"))) && ver(s.filePath(QStringLiteral("b.html"))).contains("<h1>b</h1>"));
    }
    { // PDF: enlaces, índice y autor
        VER(sacar(QStringLiteral("a.md"), s.filePath(QStringLiteral("a.pdf")), {{QStringLiteral("autor"), QStringLiteral("Añá")}}));
        const QByteArray p = ver(s.filePath(QStringLiteral("a.pdf")));
        VER(p.startsWith("%PDF-") && p.contains("https://ejemplo.es") && !p.contains("nota:") && !p.contains("javascript"));
        VER(p.contains("/Type /Outlines") && p.contains("<FEFF0055006E006F>") && p.contains("<FEFF0044006F0073>") && p.contains("/Author <FEFF004100F100E1>") && p.count("/Dest [") == 3);
        VER(p.trimmed().endsWith("%%EOF") && p.contains("/Prev "));
    }
    { // Word. Lo de dentro se mira aparte, con el validador de Office; aquí, que esté entero.
        const QString w = s.filePath(QStringLiteral("a.docx"));
        VER(sacar(QStringLiteral("a.md"), w));
        const QStringList l = enZip(ver(w));
        for (const char *x : {"word/document.xml", "word/styles.xml", "word/numbering.xml", "word/footer1.xml", "word/_rels/document.xml.rels", "[Content_Types].xml", "_rels/.rels", "word/media/imagen1.png"})
            VER(l.contains(QLatin1String(x)));
        VER(sacar(QStringLiteral("a.md"), w, {{QStringLiteral("numeros"), false}}) && !enZip(ver(w)).contains(QStringLiteral("word/footer1.xml")));
        VER(sacar(QStringLiteral("vacia.md"), w) && sacar(QStringLiteral("ancha.md"), w) && enZip(ver(w)).size() == 9);
    }
    { // EPUB: una nota, una carpeta con otras dentro, y una sin notas. Lo de dentro lo mira epubcheck, aparte.
        const QString w = s.filePath(QStringLiteral("a.epub"));
        VER(sacar(QStringLiteral("a.md"), w));
        QStringList l = enZip(ver(w));
        VER(l.value(0) == QLatin1String("mimetype") && ver(w).mid(38, 20) == "application/epub+zip" && l.contains(QStringLiteral("OEBPS/nav.xhtml")) && l.contains(QStringLiteral("OEBPS/img/f1.png")));
        VER(l.filter(QStringLiteral("OEBPS/c")).filter(QStringLiteral(".xhtml")).size() == 2); // «Uno» y «Tres»
        VER(sacar({}, w, {{QStringLiteral("carpeta"), true}, {QStringLiteral("titulo"), QStringLiteral("Todo")}, {QStringLiteral("idioma"), QStringLiteral("no vale")}}));
        VER(enZip(ver(w)).filter(QStringLiteral("OEBPS/c")).filter(QStringLiteral(".xhtml")).size() == 5);
        QFile::rename(t.filePath(QStringLiteral("b.md")), t.filePath(QStringLiteral("b.quitada")));
        VER(!sacar({}, w, {{QStringLiteral("carpeta"), true}}) && error.contains(QStringLiteral("«b»"))); // no se deja nada sin decirlo
        QFile::rename(t.filePath(QStringLiteral("b.quitada")), t.filePath(QStringLiteral("b.md")));
        VER(!sacar(QStringLiteral("nohay"), w, {{QStringLiteral("carpeta"), true}}) && !error.isEmpty() && !e.ocupado());
    }
    { // PDF: páginas, tabla que no cabe, nota vacía y un destino imposible
        VER(sacar(QStringLiteral("larga.md"), s.filePath(QStringLiteral("larga.pdf"))) && paginas(ver(s.filePath(QStringLiteral("larga.pdf")))) > 10);
        VER(sacar(QStringLiteral("ancha.md"), s.filePath(QStringLiteral("ancha.pdf"))));
        const QByteArray p = ver(s.filePath(QStringLiteral("ancha.pdf")));
        VER(paginas(p) > 6 && p.contains("[0 0 842") && p.contains("[0 0 595"));
        VER(sacar(QStringLiteral("vacia.md"), s.filePath(QStringLiteral("vacia.pdf"))) && paginas(ver(s.filePath(QStringLiteral("vacia.pdf")))) == 1);
        VER(!sacar(QStringLiteral("a.md"), s.filePath(QStringLiteral("no/hay/a.pdf"))) && !error.isEmpty());
        VER(!e.ocupado());
    }
    VER(e.nombre(QStringLiteral("#-A/B: c?"), QStringLiteral("pdf")) == QLatin1String("#-A B c.pdf") && e.nombre(QStringLiteral("..."), QStringLiteral("html")) == QLatin1String("Nota.html"));

    std::printf("Exportar, Qt %s: %d comprobaciones, %d fallos\n", qVersion(), hechas, fallos);
    return fallos ? 1 : 0;
}
