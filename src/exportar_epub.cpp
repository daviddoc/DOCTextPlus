#include "exportar_html.h"
#include "zip.h"

#include <QBuffer>
#include <QDateTime>
#include <QSaveFile>
#include <QUuid>

namespace exportar {

namespace {

const char Estilo[] = R"(body { line-height: 1.5; margin: 1em; }
h1, h2, h3, h4, h5, h6 { line-height: 1.25; margin: 1.4em 0 .5em; page-break-after: avoid; break-after: avoid; } h1 { font-size: 1.6em; margin-top: .5em; } h2 { font-size: 1.35em; } h3 { font-size: 1.15em; } h4, h5, h6 { font-size: 1em; }
p { margin: .6em 0; } img { max-width: 100%; height: auto; } hr { border: 0; border-top: 1px solid #999; margin: 1.4em 0; }
ul, ol { margin: .6em 0; padding-left: 1.6em; } li > p { margin: .2em 0; } li.tarea { list-style-type: none; } .casilla { float: left; margin-left: -1.4em; }
code, pre { font-family: monospace; } pre { background-color: #f1f3f5; color: #232629; padding: .7em; white-space: pre-wrap; font-size: .85em; }
blockquote, .incrustada, .propiedades { margin: 1em 0; padding: 0 0 0 1em; border-left: 3px solid #999; } .incrustada { border-left-color: #1d78b5; } .cabecera { font-size: .85em; font-weight: bold; }
.llamada { margin: 1em 0; padding: .1em .9em .3em; border-left: 4px solid #1d78b5; color: #232629; } .llamada > .titulo { font-weight: bold; }
.tabla { margin: 1em 0; } table { border-collapse: collapse; font-size: .85em; } th, td { border: 1px solid #aaa; padding: .25em .5em; text-align: left; vertical-align: top; } th { background-color: #f1f3f5; color: #232629; }
.falta { font-style: italic; } .cuenta { font-size: .8em; }
nav ol { list-style-type: none; padding-left: 1.2em; } nav > ol { padding-left: 0; } nav li { margin: .3em 0; } nav a { text-decoration: none; } nav span { font-weight: bold; })";

QString xml(const QString &s)
{
    QString r;
    for (const QChar c : s)
        if ((c.unicode() >= 0x20 || c == QLatin1Char('\t') || c == QLatin1Char('\n')) && c.unicode() < 0xFFFE)
            r += c;
    return r.toHtmlEscaped();
}

struct Titulo { // dónde ha caído
    int nivel;
    QString texto, donde; // «c2.xhtml#t5»
};
struct Pagina {
    QString archivo, titulo;
    qsizetype desde, hasta;
    bool propia; // empieza por el nombre de la nota, que no está escrito en ella
};
struct Nota {
    QList<Pagina> paginas;
    QHash<QString, QString> anclas; // de cada título a su sitio
    QList<Titulo> titulos;
};

const QString Cabeza = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");

struct Renglon { // del índice
    int hondo;
    QString texto, donde; // vacío, una carpeta
};
QString listaDe(const QList<Renglon> &l) // listas unas dentro de otras
{
    QString r;
    int van = -1;
    for (const Renglon &x : l) {
        const int h = qMin(x.hondo, van + 1);
        if (h > van)
            r += QStringLiteral("\n<ol>\n");
        else
            r += QStringLiteral("</li>\n") + QStringLiteral("</ol>\n</li>\n").repeated(van - h);
        r += QStringLiteral("<li>") + (x.donde.isEmpty() ? QStringLiteral("<span>") + xml(x.texto) + QStringLiteral("</span>") : QStringLiteral("<a href=\"%1\">").arg(x.donde) + xml(x.texto) + QStringLiteral("</a>"));
        van = h;
    }
    return r + QStringLiteral("</li>\n</ol>\n").repeated(van + 1);
}

} // namespace

QString aEpub(const QList<Capitulo> &notas, const Leyente &l, const Opciones &todas, const QString &archivo)
{
    QSaveFile f(archivo);
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly))
        return f.errorString();
    const auto fuera = [&](const QString &e) {
        f.cancelWriting();
        return e;
    };
    const bool varias = notas.size() > 1 || !notas.first().leida;
    const auto opciones = [&](const Capitulo &c) {
        Opciones o = todas;
        o.titulo = c.titulo;
        o.conTitulo = o.conTitulo || varias; // en una carpeta, cada capítulo dice cuál es
        return o;
    };
    const auto partir = [&](const Capitulo &c) { return trozos(c.leida ? c.texto : l.texto(c.ruta), c.ruta, l, opciones(c)); };

    // Primero, qué páginas salen y dónde cae cada título: así los enlaces saben a dónde ir. Cada nota se vuelve a partir después; guardarlas todas ocuparía mucho.
    QList<Nota> hechas;
    QHash<QString, int> cual;
    int paginas = 0, titulos = 0;
    for (const Capitulo &c : notas) {
        if (cancelado(todas))
            return fuera(QStringLiteral("Cancelado."));
        if (!c.leida && !c.archivo.isEmpty() && !QFile(c.archivo).open(QIODevice::ReadOnly)) // mejor sin libro que con uno al que le falta algo
            return fuera(QStringLiteral("no se puede leer «%1».").arg(c.titulo));
        const QList<Bloque> b = partir(c);
        Nota n;
        QList<qsizetype> cortes{0};
        if (!varias) { // una sola nota: un capítulo por cada título grande
            for (qsizetype i = 0; i < b.size(); ++i)
                if (b[i].tipo == Bloque::Titulo && b[i].nivel == 1 && b[i].capas.isEmpty() && i > 0)
                    cortes += i;
        }
        cortes += b.size();
        for (qsizetype k = 0; k + 1 < cortes.size(); ++k) {
            const bool propia = k == 0 && Html::ponerTitulo(b, opciones(c));
            const Bloque *primero = cortes[k] < b.size() ? &b[cortes[k]] : nullptr;
            const bool suTitulo = !propia && !varias && primero && primero->tipo == Bloque::Titulo && primero->nivel == 1;
            n.paginas += Pagina{QStringLiteral("c%1.xhtml").arg(++paginas), suTitulo ? primero->plano.simplified() : c.titulo, cortes[k], cortes[k + 1], propia};
            for (qsizetype i = cortes[k]; i < cortes[k + 1]; ++i)
                if (b[i].tipo == Bloque::Titulo) {
                    const QString donde = QStringLiteral("%1#t%2").arg(n.paginas.last().archivo).arg(++titulos);
                    if (const QString a = ancla(b[i].plano); !n.anclas.contains(a))
                        n.anclas.insert(a, donde);
                    if (b[i].capas.isEmpty() && b[i].nivel <= 3)
                        n.titulos += Titulo{b[i].nivel, b[i].plano.simplified(), donde};
                }
        }
        cual.insert(c.ruta, int(hechas.size()));
        hechas += n;
    }

    Zip z(&f);
    z.poner("mimetype", "application/epub+zip", false); // el primero y sin comprimir: lo pide el formato
    z.poner("META-INF/container.xml", (Cabeza + QStringLiteral("<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\"><rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>\n")).toUtf8());
    z.poner("OEBPS/estilo.css", Estilo);
    const QString abre = Cabeza + QStringLiteral("<!DOCTYPE html>\n<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\" lang=\"%1\" xml:lang=\"%1\">\n<head>\n<meta charset=\"utf-8\"/>\n<title>%2</title>\n<link rel=\"stylesheet\" type=\"text/css\" href=\"estilo.css\"/>\n</head>\n<body>\n");
    const auto abrir = [&](const QString &titulo) { return QString(abre).replace(QLatin1String("%1"), todas.idioma).replace(QLatin1String("%2"), xml(titulo)); };

    QStringList fotos;
    QHash<QString, QString> puestas;
    int id = 0;
    for (qsizetype k = 0; k < notas.size(); ++k) {
        if (cancelado(todas))
            return fuera(QStringLiteral("Cancelado."));
        const QList<Bloque> b = partir(notas[k]);
        const Opciones o = opciones(notas[k]);
        for (const Pagina &p : std::as_const(hechas[k].paginas)) {
            QBuffer s;
            s.open(QIODevice::WriteOnly);
            s.write(abrir(p.titulo).toUtf8());
            if (p.propia)
                s.write((QStringLiteral("<h1>") + xml(o.titulo) + QStringLiteral("</h1>\n")).toUtf8());
            Html::Modo m;
            m.libro = true;
            m.id = [&id] { return QStringLiteral("t%1").arg(++id); };
            m.lleva = [&](const QString &d) -> QString {
                if (d.startsWith(QLatin1Char('#')))
                    return hechas[k].anclas.value(ancla(d.section(QLatin1Char('#'), -1)));
                const Leyente::Destino x = l.nota(d, notas[k].ruta);
                const int n = x.existe ? cual.value(x.ruta, -1) : -1;
                if (n < 0 || (n == k && x.encabezado.isEmpty()))
                    return {};
                return hechas[n].anclas.value(ancla(x.encabezado), hechas[n].paginas.first().archivo);
            };
            m.foto = [&](const QString &a) -> QString {
                if (const auto i = puestas.constFind(a); i != puestas.cend())
                    return *i;
                QString ext, n;
                if (const QByteArray d = prepararFoto(a, 1400, true, &ext); !d.isEmpty()) {
                    n = QStringLiteral("img/f%1.%2").arg(fotos.size() + 1).arg(ext);
                    z.poner("OEBPS/" + n.toUtf8(), d, ext == QLatin1String("svg"));
                    fotos += n;
                }
                puestas.insert(a, n);
                return n;
            };
            Html(s, o, m).cuerpo(b, p.desde, qMin(p.hasta, b.size()));
            s.write("</body>\n</html>\n");
            QByteArray d = s.data();
            for (char &c : d) // lo que XML no admite
                if (quint8(c) < 0x20 && c != '\n' && c != '\t' && c != '\r')
                    c = ' ';
            z.poner("OEBPS/" + p.archivo.toUtf8(), d);
        }
    }

    // El índice: de una nota, sus títulos; de una carpeta, sus notas.
    QList<Renglon> filas, sueltas;
    QStringList antes;
    if (varias) {
        for (qsizetype k = 0; k < notas.size(); ++k) {
            const QStringList &c = notas[k].carpetas;
            qsizetype igual = 0;
            while (igual < c.size() && igual < antes.size() && c[igual] == antes[igual])
                ++igual;
            for (; igual < c.size(); ++igual)
                filas += Renglon{int(igual), c[igual], {}};
            antes = c;
            filas += Renglon{int(c.size()), notas[k].titulo, hechas[k].paginas.first().archivo};
            sueltas += Renglon{0, (c + QStringList{notas[k].titulo}).join(QStringLiteral(" › ")), filas.last().donde};
        }
    } else {
        for (const Pagina &p : std::as_const(hechas.first().paginas)) {
            filas += Renglon{0, p.titulo, p.archivo};
            sueltas += filas.last();
            QList<int> pila; // los niveles por encima
            for (const Titulo &t : std::as_const(hechas.first().titulos)) {
                if (!t.donde.startsWith(p.archivo + QLatin1Char('#')) || t.texto.isEmpty() || (t.nivel == 1 && !p.propia))
                    continue;
                while (!pila.isEmpty() && pila.last() >= t.nivel)
                    pila.removeLast();
                pila += t.nivel;
                filas += Renglon{int(pila.size()), t.texto, t.donde};
            }
        }
    }
    z.poner("OEBPS/nav.xhtml", (abrir(todas.titulo) + QStringLiteral("<nav epub:type=\"toc\" id=\"toc\">\n<h1>%1</h1>\n").arg(xml(todas.titulo)) + listaDe(filas) + QStringLiteral("</nav>\n</body>\n</html>\n")).toUtf8());

    // El mismo libro, siempre con el mismo nombre por dentro: el lector lo cambia en vez de tener dos.
    const QString uid = QStringLiteral("urn:uuid:") + QUuid::createUuidV5(QUuid(QStringLiteral("{6ba7b811-9dad-11d1-80b4-00c04fd430c8}")), todas.clave + QLatin1Char('|') + todas.titulo).toString(QUuid::WithoutBraces);
    QString ncx;
    for (qsizetype i = 0; i < sueltas.size(); ++i) // para lectores antiguos
        ncx += QStringLiteral("<navPoint id=\"n%1\" playOrder=\"%1\"><navLabel><text>%2</text></navLabel><content src=\"%3\"/></navPoint>\n").arg(QString::number(i + 1), xml(sueltas[i].texto), sueltas[i].donde);
    z.poner("OEBPS/toc.ncx", (Cabeza + QStringLiteral("<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"><head><meta name=\"dtb:uid\" content=\"%1\"/></head><docTitle><text>%2</text></docTitle><navMap>\n").arg(uid, xml(todas.titulo)) + ncx + QStringLiteral("</navMap></ncx>\n")).toUtf8());

    QString cosas, orden;
    for (int i = 1; i <= paginas; ++i) {
        cosas += QStringLiteral("<item id=\"c%1\" href=\"c%1.xhtml\" media-type=\"application/xhtml+xml\"/>\n").arg(i);
        orden += QStringLiteral("<itemref idref=\"c%1\"/>\n").arg(i);
    }
    for (qsizetype i = 0; i < fotos.size(); ++i) {
        const QString e = fotos[i].section(QLatin1Char('.'), -1);
        cosas += QStringLiteral("<item id=\"f%1\" href=\"%2\" media-type=\"image/%3\"/>\n").arg(QString::number(i + 1), fotos[i], e == QLatin1String("jpg") ? QStringLiteral("jpeg") : e == QLatin1String("svg") ? QStringLiteral("svg+xml") : e);
    }
    z.poner("OEBPS/content.opf", (Cabeza + QStringLiteral("<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"uid\" xml:lang=\"%1\">\n<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n<dc:identifier id=\"uid\">%2</dc:identifier>\n<dc:title>%3</dc:title>\n<dc:language>%1</dc:language>\n%4<meta property=\"dcterms:modified\">%5</meta>\n</metadata>\n<manifest>\n"
                                                         "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>\n<item id=\"css\" href=\"estilo.css\" media-type=\"text/css\"/>\n")
                                      .arg(todas.idioma, uid, xml(todas.titulo), todas.autor.isEmpty() ? QString() : QStringLiteral("<dc:creator>") + xml(todas.autor) + QStringLiteral("</dc:creator>\n"), QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ")))
                                  + cosas + QStringLiteral("</manifest>\n<spine toc=\"ncx\">\n") + (varias || paginas > 1 ? QStringLiteral("<itemref idref=\"nav\"/>\n") : QString()) + orden + QStringLiteral("</spine>\n</package>\n")).toUtf8());
    return z.cerrar() && f.commit() ? QString() : f.errorString();
}

} // namespace exportar
