#include "indice.h"
#include "red.h"

#include "agenda.h"
#include "procesos.h"
#include "texto.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <filesystem>

namespace {

using RE = QRegularExpression;

struct Reglas {
    RE yaml{QStringLiteral(R"(\A---\n([\s\S]*?)\n---(?=\n|\z))")};
    RE bloque{QStringLiteral(R"(^(```|~~~)[^\n]*\n[\s\S]*?^\1[^\n]*$)"), RE::MultilineOption};
    RE codigo{QStringLiteral(R"(`[^`\n]*`)")};
    RE wiki{QStringLiteral(R"(!?\[\[([^\]\n]+?)\]\])")};
    RE enlaceMd{QStringLiteral(R"(\[(?:\\.|[^\]\\\n])*\]\((?:<([^<>#\n]+\.(?:md|markdown))(?:#[^<>\n]*)?>|([^)\s<]+?\.(?:md|markdown))(?:#[^)\s]*)?)(?:\s+"[^"\n]*")?\))"), RE::CaseInsensitiveOption};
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

QList<EtiquetaEscrita> etiquetasYaml(const QString &texto)
{
    const Reglas &r = reglas();
    const auto cabecera = r.yaml.match(texto);
    QList<EtiquetaEscrita> salida;
    if (!cabecera.hasMatch())
        return salida;
    const QStringList lineas = cabecera.captured(1).split(QLatin1Char('\n'));
    const auto palabras = [&](const QString &s, qsizetype desde) {
        for (auto it = r.yamlPalabra.globalMatch(s); it.hasNext();) {
            const auto m = it.next();
            salida.append({m.captured(), desde + m.capturedStart()});
        }
    };
    qsizetype inicio = cabecera.capturedStart(1); // de la línea «i»
    for (qsizetype i = 0; i < lineas.size(); inicio += lineas[i++].size() + 1) {
        const auto m = r.yamlClave.match(lineas[i]);
        if (!m.hasMatch())
            continue;
        const QString valor = m.captured(1).trimmed();
        qsizetype alli = inicio + lineas[i].size() + 1;
        if (!valor.isEmpty()) {
            palabras(m.captured(1), inicio + m.capturedStart(1));
            if (valor.startsWith(QLatin1Char('[')) && !valor.contains(QLatin1Char(']'))) {
                for (qsizetype j = i + 1; j < lineas.size(); alli += lineas[j++].size() + 1) {
                    palabras(lineas[j], alli);
                    if (lineas[j].contains(QLatin1Char(']')))
                        break;
                }
            }
        } else {
            for (qsizetype j = i + 1; j < lineas.size(); alli += lineas[j++].size() + 1) {
                const auto item = r.yamlItem.match(lineas[j]);
                if (!item.hasMatch())
                    break;
                palabras(item.captured(1), alli + item.capturedStart(1));
            }
        }
    }
    return salida;
}

bool soloNumeros(const QString &s)
{
    return std::all_of(s.cbegin(), s.cend(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); });
}

QList<EtiquetaEscrita> etiquetasEn(const QString &texto, const QString &limpio)
{
    QList<EtiquetaEscrita> salida = etiquetasYaml(texto);
    for (auto it = reglas().etiqueta.globalMatch(limpio); it.hasNext();) {
        const auto m = it.next();
        if (const QString t = m.captured(2); !soloNumeros(t))
            salida.append({t, m.capturedStart(2)});
    }
    return salida;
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
            const QString destino = sinBarra(m.captured(1).section(QLatin1Char('|'), 0, 0)).trimmed();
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
            const QString escrito = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
            if (r.esquema.match(escrito).hasMatch())
                continue;
            QString destino = QUrl::fromPercentEncoding(escrito.toUtf8());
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
    for (const EtiquetaEscrita &e : etiquetasEn(texto, limpio))
        etiquetas += e.texto;
}

struct Archivo {
    QString ruta;
    qint64 fecha = 0;
    qint64 tamano = 0;
};

// Qt no avisa si una carpeta no se deja leer: parece vacía. Aquí se comprueba.
bool seDejaLeer(const QString &carpeta)
{
    if (carpeta.startsWith(QLatin1Char(':')))
        return true;
#ifdef Q_OS_WIN
    if (carpeta.size() > 240)
        return true; // rutas largas: Qt las lee, la biblioteca estándar no
#endif
    std::error_code error;
    std::filesystem::directory_iterator it(QFileInfo(carpeta).filesystemFilePath(), error);
    return !error;
}

void listar(const QString &carpeta, const QString &prefijo, QList<Archivo> &salida, QStringList &carpetas,
            QStringList &ilegibles, QHash<QString, QString> &adjuntos, QStringList &otros, const std::atomic_bool &cancelar)
{
    carpetas += carpeta;
    const auto entradas = QDir(carpeta).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    if (entradas.isEmpty() && !seDejaLeer(carpeta))
        ilegibles += prefijo;
    for (const QFileInfo &e : entradas) {
        if (cancelar)
            return;
        const QString nombre = e.fileName();
        if (nombre.startsWith(QLatin1Char('.')))
            continue; // .doctext, .obsidian, .git…
        if (e.isDir()) {
            if (nombre != QLatin1String("node_modules") && !e.isSymLink())
                listar(e.filePath(), prefijo + nombre + QLatin1Char('/'), salida, carpetas, ilegibles, adjuntos, otros, cancelar);
        } else if (esMarkdown(nombre)) {
            salida.append({prefijo + nombre, e.lastModified().toMSecsSinceEpoch(), e.size()});
        } else if (!tipoDeAdjunto(nombre).isEmpty()) {
            QString &a = adjuntos[sinTildes(nombre)];
            if (a.isEmpty() || prefijo.count(QLatin1Char('/')) < a.count(QLatin1Char('/'))) // el menos anidado
                a = prefijo + nombre;
            otros += prefijo + nombre;
        } else if (esTextoPlano(nombre)) {
            otros += prefijo + nombre;
        }
    }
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

QList<EtiquetaEscrita> etiquetasDe(const QString &texto)
{
    return etiquetasEn(texto, sinCodigo(texto));
}

void analizarNota(const QString &texto, Nota &nota, QStringList &etiquetas)
{
    analizar(texto, nota, etiquetas);
}

std::shared_ptr<const Indice> Indice::construir(const QString &raiz, const std::atomic_bool &cancelar,
                                                const Avance &avance, std::shared_ptr<const Indice> anterior)
{
    const QFileInfo info(raiz);
    if (!info.isDir() || !info.isReadable())
        return nullptr;

    auto indice = std::make_shared<Indice>();
    indice->raiz = raiz;
    QList<Archivo> archivos;
    listar(raiz, QString(), archivos, indice->carpetas, indice->ilegibles, indice->adjuntos, indice->otros, cancelar);

    QCollator orden{QLocale(QLocale::Spanish)};
    orden.setNumericMode(true);
    orden.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(archivos.begin(), archivos.end(), [&](const Archivo &a, const Archivo &b) {
        const int c = orden.compare(a.ruta, b.ruta);
        return c ? c < 0 : a.ruta < b.ruta;
    });

    indice->notas.reserve(archivos.size());
    for (qsizetype i = 0; i < archivos.size(); ++i) {
        if (cancelar)
            return nullptr;
        const Archivo &a = archivos[i];
        const int previa = anterior ? anterior->numeroDe(a.ruta) : -1;
        if (previa >= 0 && anterior->notas[previa].fecha == a.fecha && anterior->notas[previa].tamano == a.tamano) {
            Nota nota = anterior->notas[previa];
            QStringList etiquetas;
            for (int e : std::as_const(nota.etiquetas))
                etiquetas += anterior->etiquetas[e].texto;
            indice->anadir(std::move(nota), etiquetas);
        } else {
            indice->leer(a.ruta, a.fecha, a.tamano);
        }
        if (avance && (i % 50 == 0 || i + 1 == archivos.size()))
            avance(int(i + 1), int(archivos.size()));
    }
    indice->terminar();
    return indice;
}

std::shared_ptr<const Indice> Indice::releer(const std::shared_ptr<const Indice> &anterior, const QStringList &rutas)
{
    auto indice = std::make_shared<Indice>();
    indice->raiz = anterior->raiz;
    indice->carpetas = anterior->carpetas;
    indice->ilegibles = anterior->ilegibles;
    indice->adjuntos = anterior->adjuntos;
    indice->otros = anterior->otros;
    indice->notas.reserve(anterior->notas.size());
    for (const Nota &n : anterior->notas) {
        if (rutas.contains(n.ruta)) {
            const QFileInfo info(anterior->raiz + QLatin1Char('/') + n.ruta);
            indice->ilegibles.removeAll(n.ruta);
            indice->leer(n.ruta, info.lastModified().toMSecsSinceEpoch(), info.size());
        } else {
            QStringList etiquetas;
            for (int e : n.etiquetas)
                etiquetas += anterior->etiquetas[e].texto;
            indice->anadir(n, etiquetas);
        }
    }
    indice->terminar();
    return indice;
}

void Indice::leer(const QString &ruta, qint64 fecha, qint64 tamano)
{
    Nota nota;
    nota.ruta = ruta;
    bool bien = false;
    const QString texto = leerTexto(raiz + QLatin1Char('/') + ruta, &bien);
    QStringList escritas;
    if (bien) {
        nota.fecha = fecha;
        nota.tamano = tamano;
        analizar(texto, nota, escritas);
        nota.agenda = agenda::esAgenda(texto);
        nota.procesos = !nota.agenda && procesos::esProcesos(texto);
        nota.enlaces.squeeze();
        nota.encabezados.squeeze();
    } else {
        nota.fecha = -1; // se volverá a intentar
        ilegibles += ruta;
    }
    anadir(std::move(nota), escritas);
}

void Indice::anadir(Nota nota, const QStringList &escritas)
{
    nota.etiquetas.clear();
    nota.entrantes.clear();
    for (const QString &t : escritas) {
        const QString clave = t.toLower();
        auto it = m_numeroEtiqueta.constFind(clave);
        if (it == m_numeroEtiqueta.cend()) {
            it = m_numeroEtiqueta.insert(clave, int(etiquetas.size()));
            etiquetas.append({t, clave, 0});
        }
        if (!nota.etiquetas.contains(*it))
            nota.etiquetas.append(*it);
    }
    nota.etiquetas.squeeze();
    m_numero.insert(nota.ruta, int(notas.size()));
    notas.append(std::move(nota));
}

QStringList Indice::rutas() const
{
    QStringList r;
    r.reserve(notas.size());
    for (const Nota &n : notas)
        r += n.ruta;
    return r;
}

void Indice::terminar()
{
    m_nombres = Nombres(rutas());
    for (int i = 0; i < notas.size(); ++i) {
        for (int e = 0; e < notas[i].enlaces.size(); ++e) {
            Enlace &enlace = notas[i].enlaces[e];
            enlace.destino = resolver(enlace.texto, i);
            if (enlace.destino < 0 || enlace.destino == i)
                continue;
            auto &entrantes = notas[enlace.destino].entrantes;
            const bool ya = std::any_of(entrantes.cbegin(), entrantes.cend(), [&](const Entrante &x) {
                return x.origen == i && x.linea == enlace.linea;
            });
            if (!ya)
                entrantes.append({i, enlace.linea});
        }
    }
}

int Indice::resolver(const QString &destino, int desde) const
{
    return m_nombres.buscar(destino, desde >= 0 ? carpetaDe(notas[desde].ruta) : QString()).nota;
}

Indice::Lugar Indice::lugarDe(const QString &destino, const QString &desde) const
{
    const QString d = destino.trimmed();
    if (d.startsWith(QLatin1Char('#')))
        if (const int n = numeroDe(desde); n >= 0 && m_nombres.buscar(d, {}).nota < 0)
            return {n, d.mid(1)};
    const Nombres::Destino r = m_nombres.buscar(d, carpetaDe(desde));
    return {r.nota, r.nota < 0 ? QString() : d.mid(r.largo).section(QLatin1Char('#'), 1)};
}

QString Indice::adjunto(const QString &destino, const QString &carpeta, bool pedido) const
{
    // Sin el ancla; si aun así no está, como siempre: hasta la primera «#».
    const Destino partido = partirAncla(destino.trimmed());
    if (partido.ancla.isEmpty() && partido.archivo.contains(QLatin1Char('#'))) {
        if (const QString a = archivoDe(partido.archivo, carpeta, pedido); !a.isEmpty())
            return a;
        return archivoDe(partido.archivo.section(QLatin1Char('#'), 0, 0), carpeta, pedido);
    }
    return archivoDe(partido.archivo, carpeta, pedido);
}

QString Indice::archivoDe(const QString &d, const QString &carpeta, bool pedido) const
{
    if (d.isEmpty())
        return {};
    // Al dibujar una nota, Windows preguntaría a ese servidor sin que nadie lo haya pedido.
    if (!pedido)
        if (const QString red = QDir::fromNativeSeparators(d); red.startsWith(QLatin1String("//")) && (raiz.isEmpty() || !red.startsWith(raiz + QLatin1Char('/'), Qt::CaseInsensitive)))
            return {};
    if (QDir::isAbsolutePath(d))
        return red::esArchivo(d) ? d : QString();
    // Junto a la nota, desde la raíz o, si no, donde haya uno que se llame así.
    QStringList sitios{carpeta};
    if (!raiz.isEmpty() && raiz != carpeta)
        sitios += raiz;
    for (const QString &s : std::as_const(sitios))
        if (const QString a = QDir::cleanPath(s + QLatin1Char('/') + d); !s.isEmpty() && red::esArchivo(a))
            return a;
    const QString a = adjuntos.value(sinTildes(d.section(QLatin1Char('/'), -1)));
    return a.isEmpty() ? QString() : raiz + QLatin1Char('/') + a;
}

QString Indice::textoAdjunto(const QString &ruta) const
{
    const QString nombre = ruta.mid(ruta.lastIndexOf(QLatin1Char('/')) + 1), clave = sinTildes(nombre);
    int n = 0;
    for (const QString &o : otros)
        n += sinTildes(o.mid(o.lastIndexOf(QLatin1Char('/')) + 1)) == clave;
    return n > 1 || tipoDeAdjunto(nombre).isEmpty() ? ruta : nombre;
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

static QString centroDe(const QString &etiqueta) // «-roble» de «-roble------»; vacío si no es de un centro
{
    static const RE re(QStringLiteral("^(-[^·-]+(?:-[^·-]+)?)-{3,}$"));
    return re.match(etiqueta).captured(1);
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
        else if (t.startsWith(QLatin1Char('@')) && t.size() > 1) // @Marta_Ruiz
            terminos += sinTildes(t.mid(1)).replace(QLatin1Char('_'), QLatin1Char(' '));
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
                if (clave == e || clave.startsWith(e + QLatin1Char('/')))
                    return true;
                // La de un centro («-ROBLE------») incluye las de sus actividades («-ROBLE·cur·IA»).
                const QString centro = centroDe(e);
                return !centro.isEmpty() && clave.startsWith(centro) && (clave[centro.size()] == QLatin1Char('-') || clave[centro.size()] == u'·');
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

QString Indice::textoEnlace(int nota) const
{
    const QString &ruta = notas[nota].ruta, nombre = nombreDeNota(ruta), carpeta = carpetaDe(ruta);
    return m_nombres.unico(nombre) || carpeta.isEmpty() ? nombre : carpeta + QLatin1Char('/') + nombre;
}
