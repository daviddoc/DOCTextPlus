#include "indice.h"
#include "texto.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>

namespace {

using RE = QRegularExpression;

struct Reglas {
    RE yaml{QStringLiteral(R"(\A---\n([\s\S]*?)\n---(?=\n|\z))")};
    RE bloque{QStringLiteral(R"(^(```|~~~)[^\n]*\n[\s\S]*?^\1[^\n]*$)"), RE::MultilineOption};
    RE codigo{QStringLiteral(R"(`[^`\n]*`)")};
    RE wiki{QStringLiteral(R"(!?\[\[([^\]\n]+?)\]\])")};
    RE enlaceMd{QStringLiteral(R"(\[[^\]\n]*\]\(([^)\s]+?\.(?:md|markdown))(?:#[^)]*)?\))"), RE::CaseInsensitiveOption};
    RE esquema{QStringLiteral(R"(\A[a-z]+:)"), RE::CaseInsensitiveOption};
    RE encabezado{QStringLiteral(R"(^(#{1,6})[ \t]+(.+?)[ \t]*#*[ \t]*$)"), RE::MultilineOption};
    // Como en Obsidian: «#» y cualquier carácter salvo espacios y puntuación (valen «-», «_», «/» y «·»).
    RE etiqueta{QStringLiteral(R"((^|[^\p{L}\p{N}_#/&\\])#([^\s\x{FEFF}\x{2000}-\x{206F}\x{2E00}-\x{2E7F}'!"#$%&()*+,.:;<=>?@^`{|}~\[\]\\]+))"),
                RE::UseUnicodePropertiesOption};
    RE yamlClave{QStringLiteral(R"(\A(?:tags?|etiquetas)[ \t]*:[ \t]*(.*)\z)"), RE::CaseInsensitiveOption};
    RE yamlPalabra{QStringLiteral(R"([^\s,\[\]"'#]+)")};
    RE yamlItem{QStringLiteral(R"(\A\s*-\s+["']?#?([^"'\s]+))")};
    RE adjunto{QStringLiteral(R"(\.(png|jpe?g|gif|svg|webp|bmp|avif|ico|mp3|wav|m4a|og[ga]|flac|aac|opus|mp4|webm|ogv|mov|mkv|m4v|pdf)\z)"),
               RE::CaseInsensitiveOption};
};

const Reglas &reglas()
{
    static const Reglas r;
    return r;
}

void enBlanco(QString &s, qsizetype desde, qsizetype largo)
{
    for (qsizetype i = desde; i < desde + largo; ++i)
        if (s[i] != QLatin1Char('\n'))
            s[i] = QLatin1Char(' ');
}

// Tapa el código y las propiedades, sin mover nada de sitio.
QString sinCodigo(const QString &texto)
{
    const Reglas &r = reglas();
    QString s = texto;
    if (const auto m = r.yaml.match(s); m.hasMatch())
        enBlanco(s, 0, m.capturedLength());
    for (const RE *re : {&r.bloque, &r.codigo}) {
        const QString copia = s;
        for (auto it = re->globalMatch(copia); it.hasNext();) {
            const auto m = it.next();
            enBlanco(s, m.capturedStart(), m.capturedLength());
        }
    }
    return s;
}

QStringList etiquetasYaml(const QString &texto)
{
    const Reglas &r = reglas();
    const auto cabecera = r.yaml.match(texto);
    QStringList salida;
    if (!cabecera.hasMatch())
        return salida;
    const QStringList lineas = cabecera.captured(1).split(QLatin1Char('\n'));
    const auto palabras = [&](const QString &s) {
        for (auto it = r.yamlPalabra.globalMatch(s); it.hasNext();)
            salida += it.next().captured();
    };
    for (qsizetype i = 0; i < lineas.size(); ++i) {
        const auto m = r.yamlClave.match(lineas[i]);
        if (!m.hasMatch())
            continue;
        const QString valor = m.captured(1).trimmed();
        if (!valor.isEmpty()) {
            palabras(valor);
            if (valor.startsWith(QLatin1Char('[')) && !valor.contains(QLatin1Char(']'))) {
                for (qsizetype j = i + 1; j < lineas.size(); ++j) {
                    palabras(lineas[j]);
                    if (lineas[j].contains(QLatin1Char(']')))
                        break;
                }
            }
        } else {
            for (qsizetype j = i + 1; j < lineas.size(); ++j) {
                const auto item = r.yamlItem.match(lineas[j]);
                if (!item.hasMatch())
                    break;
                palabras(item.captured(1));
            }
        }
    }
    return salida;
}

bool soloNumeros(const QString &s)
{
    return std::all_of(s.cbegin(), s.cend(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); });
}

// Número de línea de posiciones que van en orden creciente.
class Lineas
{
public:
    explicit Lineas(const QString &s) : m_s(s) {}
    int de(qsizetype pos)
    {
        if (pos < m_pos) {
            m_pos = 0;
            m_linea = 0;
        }
        for (; m_pos < pos; ++m_pos)
            if (m_s[m_pos] == QLatin1Char('\n'))
                ++m_linea;
        return m_linea;
    }

private:
    const QString &m_s;
    qsizetype m_pos = 0;
    int m_linea = 0;
};

void analizar(const QString &texto, Nota &nota, QStringList &etiquetas)
{
    const Reglas &r = reglas();
    const QString limpio = sinCodigo(texto);
    {
        Lineas lineas(limpio);
        for (auto it = r.wiki.globalMatch(limpio); it.hasNext();) {
            const auto m = it.next();
            const QString destino = m.captured(1).section(QLatin1Char('|'), 0, 0).trimmed();
            const QString archivo = destino.section(QLatin1Char('#'), 0, 0).trimmed();
            if (destino.isEmpty() || (archivo.isEmpty() && destino.mid(1).trimmed().isEmpty()))
                continue;
            if (!archivo.isEmpty() && r.adjunto.match(archivo).hasMatch())
                continue;
            nota.enlaces.append({destino, lineas.de(m.capturedStart()), -1});
        }
    }
    {
        Lineas lineas(limpio);
        for (auto it = r.enlaceMd.globalMatch(limpio); it.hasNext();) {
            const auto m = it.next();
            if (r.esquema.match(m.captured(1)).hasMatch())
                continue;
            QString destino = QUrl::fromPercentEncoding(m.captured(1).toUtf8());
            if (destino.startsWith(QLatin1String("./")))
                destino.remove(0, 2);
            destino = destino.section(QLatin1Char('#'), 0, 0);
            nota.enlaces.append({destino, lineas.de(m.capturedStart()), -1});
        }
    }
    {
        Lineas lineas(limpio);
        for (auto it = r.encabezado.globalMatch(limpio); it.hasNext();) {
            const auto m = it.next();
            // Del texto original: un encabezado puede llevar `código`.
            nota.encabezados.append({texto.mid(m.capturedStart(2), m.capturedLength(2)),
                                     lineas.de(m.capturedStart()), int(m.capturedLength(1))});
        }
    }
    etiquetas = etiquetasYaml(texto);
    for (auto it = r.etiqueta.globalMatch(limpio); it.hasNext();) {
        const QString t = it.next().captured(2);
        if (!soloNumeros(t))
            etiquetas += t;
    }
}

void listar(const QString &carpeta, const QString &prefijo, QStringList &salida, const std::atomic_bool &cancelar)
{
    const auto entradas = QDir(carpeta).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &e : entradas) {
        if (cancelar)
            return;
        const QString nombre = e.fileName();
        if (nombre.startsWith(QLatin1Char('.')))
            continue; // .doctext, .obsidian, .git…
        if (e.isDir()) {
            if (nombre != QLatin1String("node_modules") && !e.isSymLink())
                listar(e.filePath(), prefijo + nombre + QLatin1Char('/'), salida, cancelar);
        } else if (esMarkdown(nombre)) {
            salida += prefijo + nombre;
        }
    }
}

QString sinExtension(const QString &ruta)
{
    const auto barra = ruta.lastIndexOf(QLatin1Char('/'));
    return sinTildes(ruta.left(barra + 1) + nombreDeNota(ruta));
}

LineaEncontrada fragmento(const QString &linea, int numero, QList<std::pair<int, int>> marcas)
{
    constexpr int Ancho = 140;
    std::sort(marcas.begin(), marcas.end());
    int inicio = 0;
    if (linea.size() > Ancho && !marcas.isEmpty())
        inicio = qMax(0, marcas.first().first - 30);
    LineaEncontrada l;
    l.linea = numero;
    l.texto = linea.mid(inicio, Ancho);
    int previo = 0;
    for (auto [a, largo] : marcas) {
        const int desde = qMax(previo, a - inicio);
        const int hasta = qMin(int(l.texto.size()), a - inicio + largo);
        if (hasta > desde) {
            l.marcas.append({desde, hasta - desde});
            previo = hasta;
        }
    }
    return l;
}

} // namespace

std::shared_ptr<const Indice> Indice::construir(const QString &raiz, const std::atomic_bool &cancelar, const Avance &avance)
{
    const QFileInfo info(raiz);
    if (!info.isDir() || !info.isReadable())
        return nullptr;

    auto indice = std::make_shared<Indice>();
    indice->raiz = raiz;
    QStringList rutas;
    listar(raiz, QString(), rutas, cancelar);

    QCollator orden{QLocale(QLocale::Spanish)};
    orden.setNumericMode(true);
    orden.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(rutas.begin(), rutas.end(), [&](const QString &a, const QString &b) {
        const int c = orden.compare(a, b);
        return c ? c < 0 : a < b;
    });

    QHash<QString, int> numeroDeEtiqueta;
    indice->notas.reserve(rutas.size());
    for (qsizetype i = 0; i < rutas.size(); ++i) {
        if (cancelar)
            return nullptr;
        Nota nota;
        nota.ruta = rutas[i];
        bool bien = false;
        const QString texto = leerTexto(raiz + QLatin1Char('/') + nota.ruta, &bien);
        if (bien) {
            QStringList etiquetas;
            analizar(texto, nota, etiquetas);
            for (const QString &t : std::as_const(etiquetas)) {
                const QString clave = t.toLower();
                auto it = numeroDeEtiqueta.constFind(clave);
                if (it == numeroDeEtiqueta.cend()) {
                    it = numeroDeEtiqueta.insert(clave, int(indice->etiquetas.size()));
                    indice->etiquetas.append({t, clave, 0});
                }
                if (!nota.etiquetas.contains(*it))
                    nota.etiquetas.append(*it);
            }
        } else {
            ++indice->ilegibles;
        }
        nota.enlaces.squeeze();
        nota.encabezados.squeeze();
        nota.etiquetas.squeeze();
        indice->notas.append(std::move(nota));
        if (avance && (i % 50 == 0 || i + 1 == rutas.size()))
            avance(int(i + 1), int(rutas.size()));
    }

    indice->prepararNombres();
    for (int i = 0; i < indice->notas.size(); ++i) {
        for (int e = 0; e < indice->notas[i].enlaces.size(); ++e) {
            Enlace &enlace = indice->notas[i].enlaces[e];
            enlace.destino = indice->resolver(enlace.texto, i);
            if (enlace.destino < 0 || enlace.destino == i)
                continue;
            auto &entrantes = indice->notas[enlace.destino].entrantes;
            const bool ya = std::any_of(entrantes.cbegin(), entrantes.cend(), [&](const Entrante &x) {
                return x.origen == i && x.linea == enlace.linea;
            });
            if (!ya)
                entrantes.append({i, enlace.linea});
        }
    }
    return indice;
}

void Indice::prepararNombres()
{
    for (int i = 0; i < notas.size(); ++i) {
        const QString &ruta = notas[i].ruta;
        m_porRuta.insert(sinExtension(ruta), i);
        const QString nombre = sinTildes(nombreDeNota(ruta));
        const auto ya = m_porNombre.constFind(nombre);
        // Si hay varias con el mismo nombre, gana la menos anidada (como Obsidian).
        if (ya == m_porNombre.cend()
            || ruta.count(QLatin1Char('/')) < notas[*ya].ruta.count(QLatin1Char('/')))
            m_porNombre.insert(nombre, i);
    }
}

int Indice::resolverNota(const QString &destino, const QString &carpeta) const
{
    const QString limpio = destino.trimmed();
    const QString clave = sinExtension(limpio);
    if (clave.isEmpty())
        return -1;
    if (const auto it = m_porRuta.constFind(clave); it != m_porRuta.cend())
        return *it;
    if (!carpeta.isEmpty()) {
        const auto it = m_porRuta.constFind(sinExtension(carpeta + QLatin1Char('/') + limpio));
        if (it != m_porRuta.cend())
            return *it;
    }
    return m_porNombre.value(clave.mid(clave.lastIndexOf(QLatin1Char('/')) + 1), -1);
}

int Indice::resolver(const QString &destino, int desde) const
{
    const QString carpeta = desde >= 0 ? carpetaDe(notas[desde].ruta) : QString();
    const QString d = destino.trimmed();
    // El nombre de una nota puede llevar «#» («#-ABIERTO·cur.md»): gana el más largo que exista.
    int n = resolverNota(d, carpeta);
    for (auto i = d.lastIndexOf(QLatin1Char('#')); n < 0 && i > 0; i = d.lastIndexOf(QLatin1Char('#'), i - 1))
        n = resolverNota(d.left(i), carpeta);
    return n;
}

QList<Etiqueta> Indice::resumenEtiquetas() const
{
    QHash<QString, Etiqueta> cuenta;
    for (const Nota &nota : notas) {
        QSet<QString> vistas;
        for (int e : nota.etiquetas) {
            const QString &t = etiquetas[e].texto;
            for (qsizetype fin = t.indexOf(QLatin1Char('/'));; fin = t.indexOf(QLatin1Char('/'), fin + 1)) {
                const QString parte = fin < 0 ? t : t.left(fin);
                const QString clave = parte.toLower();
                Etiqueta &x = cuenta[clave];
                if (x.texto.isEmpty() || (x.texto == clave && parte != clave))
                    x.texto = parte;
                x.clave = clave;
                if (!vistas.contains(clave)) {
                    vistas.insert(clave);
                    ++x.notas;
                }
                if (fin < 0)
                    break;
            }
        }
    }
    QList<Etiqueta> salida = cuenta.values();
    QCollator orden{QLocale(QLocale::Spanish)};
    orden.setNumericMode(true);
    orden.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(salida.begin(), salida.end(), [&](const Etiqueta &a, const Etiqueta &b) {
        const int c = orden.compare(a.texto, b.texto);
        return c ? c < 0 : a.clave < b.clave;
    });
    return salida;
}

QList<Resultado> Indice::buscar(const QString &consulta, const QHash<int, QString> &cambiadas,
                                const std::atomic_bool &cancelar, int maxLineas) const
{
    static const RE partes(QStringLiteral(R"re("([^"]+)"|(\S+))re"));
    QStringList terminos, conEtiqueta, carpetas;
    for (auto it = partes.globalMatch(consulta); it.hasNext();) {
        const auto m = it.next();
        const QString t = m.captured(2);
        if (m.hasCaptured(1))
            terminos += sinTildes(m.captured(1));
        else if (t.startsWith(QLatin1Char('#')) && t.size() > 1)
            conEtiqueta += t.mid(1).toLower();
        else if (t.startsWith(QLatin1String("ruta:"), Qt::CaseInsensitive))
            carpetas += sinTildes(t.mid(5));
        else
            terminos += sinTildes(t);
    }
    terminos.removeAll(QString());
    QList<Resultado> salida;
    if (terminos.isEmpty() && conEtiqueta.isEmpty() && carpetas.isEmpty())
        return salida;
    QStringList marcar = terminos;
    for (const QString &e : std::as_const(conEtiqueta))
        marcar += sinTildes(QLatin1Char('#') + e);

    for (int i = 0; i < notas.size(); ++i) {
        if (cancelar)
            return {};
        const Nota &nota = notas[i];
        const QString ruta = sinTildes(nota.ruta);
        if (!std::all_of(carpetas.cbegin(), carpetas.cend(), [&](const QString &c) { return ruta.contains(c); }))
            continue;
        const bool etiquetada = std::all_of(conEtiqueta.cbegin(), conEtiqueta.cend(), [&](const QString &e) {
            return std::any_of(nota.etiquetas.cbegin(), nota.etiquetas.cend(), [&](int n) {
                const QString &clave = etiquetas[n].clave;
                return clave == e || clave.startsWith(e + QLatin1Char('/'));
            });
        });
        if (!etiquetada)
            continue;

        Resultado r;
        r.nota = i;
        if (!marcar.isEmpty()) {
            const auto editada = cambiadas.constFind(i);
            const QString texto = editada != cambiadas.cend() ? *editada : leerTexto(archivo(i));
            const QString plano = sinTildes(texto);
            const QString nombre = sinTildes(nombreDeNota(nota.ruta));
            if (!std::all_of(terminos.cbegin(), terminos.cend(),
                             [&](const QString &t) { return plano.contains(t) || nombre.contains(t); }))
                continue;
            r.enNombre = std::any_of(terminos.cbegin(), terminos.cend(), [&](const QString &t) { return nombre.contains(t); });

            // Las dos versiones tienen las mismas líneas: se recorren a la vez.
            qsizetype a = 0, b = 0;
            for (int numero = 0; a <= plano.size(); ++numero) {
                qsizetype finA = plano.indexOf(QLatin1Char('\n'), a);
                if (finA < 0)
                    finA = plano.size();
                qsizetype finB = texto.indexOf(QLatin1Char('\n'), b);
                if (finB < 0)
                    finB = texto.size();
                const QStringView linea = QStringView(plano).mid(a, finA - a);
                QList<std::pair<int, int>> marcas;
                for (const QString &t : std::as_const(marcar))
                    for (qsizetype p = linea.indexOf(t); p >= 0; p = linea.indexOf(t, p + t.size()))
                        marcas.append({int(p), int(t.size())});
                if (!marcas.isEmpty()) {
                    r.veces += int(marcas.size());
                    if (r.lineas.size() < maxLineas) {
                        const QString original = texto.mid(b, finB - b);
                        if (original.size() != linea.size())
                            marcas.clear(); // se quitó algún signo: las posiciones ya no casan
                        r.lineas.append(fragmento(original, numero, marcas));
                    }
                }
                a = finA + 1;
                b = finB + 1;
            }
        }
        salida.append(r);
    }
    std::stable_sort(salida.begin(), salida.end(), [](const Resultado &x, const Resultado &y) {
        if (x.enNombre != y.enNombre)
            return x.enNombre;
        return x.veces > y.veces;
    });
    return salida;
}
