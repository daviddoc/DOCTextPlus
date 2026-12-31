#include "datos.h"
#include "red.h"
#include "hallar.h"
#include "disco.h"
#include "texto.h"

#include <QLocale>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace datos {

namespace {

using RE = QRegularExpression;

QStringList lineasDe(QString t)
{
    return t.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).split(QLatin1Char('\n'));
}

// La valla que abre un bloque de código en esa línea; vacío si no hay.
QString valla(const QString &l)
{
    static const RE re(QStringLiteral("^\\s*(`{3,}|~{3,})"));
    return re.match(l).captured(1);
}

QStringList celdas(const QString &linea)
{
    static const RE br(QStringLiteral("<br\\s*/?>"), RE::CaseInsensitiveOption);
    QString t = linea.trimmed();
    if (t.startsWith(QLatin1Char('|')))
        t.remove(0, 1);
    if (t.endsWith(QLatin1Char('|')) && !t.endsWith(QLatin1String("\\|")))
        t.chop(1);
    QStringList r;
    QString esta;
    for (qsizetype i = 0; i < t.size(); ++i) {
        if (t[i] == QLatin1Char('\\') && i + 1 < t.size() && t[i + 1] == QLatin1Char('|')) {
            esta += QLatin1Char('|');
            ++i;
        } else if (t[i] == QLatin1Char('|')) {
            r += esta;
            esta.clear();
        } else {
            esta += t[i];
        }
    }
    r += esta;
    for (QString &c : r)
        c = c.trimmed().replace(br, QStringLiteral("\n"));
    return r;
}

bool algo(const QStringList &f)
{
    return std::any_of(f.begin(), f.end(), [](const QString &c) { return !c.trimmed().isEmpty(); });
}

const QStringList &camposNormales()
{
    static const QStringList c{QStringLiteral("Nombre"), QStringLiteral("Centro"), QStringLiteral("Cargo"), QStringLiteral("Correo"), QStringLiteral("Teléfono"), QStringLiteral("Notas")};
    return c;
}

} // namespace

QStringList leerEtiquetas(const QString &texto)
{
    static const RE item(QStringLiteral("^\\s*[-*+]\\s+(?:\\[.\\]\\s+)?(.*)$")), sola(QStringLiteral("^\\s*#[^\\s#]")),
        una(QStringLiteral("#[^\\s#,;]+")), sin(QStringLiteral("^[^\\s#][^\\s,;]*$")), fin(QStringLiteral("[.,;:]+$"));
    QStringList r;
    QSet<QString> vistas;
    QString abierta;
    for (const QString &l : lineasDe(texto)) {
        if (const QString v = valla(l); !v.isEmpty()) {
            if (abierta.isEmpty())
                abierta = v;
            else if (v[0] == abierta[0] && v.size() >= abierta.size())
                abierta.clear();
            continue;
        }
        if (!abierta.isEmpty())
            continue;
        QString resto;
        if (const auto m = item.match(l); m.hasMatch())
            resto = m.captured(1);
        else if (sola.match(l).hasMatch())
            resto = l;
        else
            continue;
        QStringList suyas;
        for (auto i = una.globalMatch(resto); i.hasNext();)
            suyas += i.next().captured().mid(1);
        if (suyas.isEmpty() && sin.match(resto.trimmed()).hasMatch())
            suyas += resto.trimmed();
        for (QString &t : suyas) {
            t.remove(fin);
            if (t.isEmpty() || vistas.contains(t.toLower()))
                continue;
            vistas += t.toLower();
            r += t;
        }
    }
    std::sort(r.begin(), r.end(), [](const QString &a, const QString &b) {
        const int n = sinTildes(a).compare(sinTildes(b));
        return n ? n < 0 : a < b;
    });
    return r;
}

QList<Snippet> leerSnippets(const QString &texto)
{
    static const RE titulo(QStringLiteral("^##\\s+(.+?)\\s*#*\\s*$"));
    const QStringList lineas = lineasDe(texto);
    QList<Snippet> r;
    Snippet s;
    bool hay = false, conTexto = false, dentro = false;
    QString abierta;
    QStringList bloque, suelto;
    const auto recortar = [](QStringList l) {
        while (!l.isEmpty() && l.first().trimmed().isEmpty())
            l.removeFirst();
        while (!l.isEmpty() && l.last().trimmed().isEmpty())
            l.removeLast();
        return l.join(QLatin1Char('\n'));
    };
    const auto cerrar = [&](int fin) {
        if (hay) {
            if (!conTexto)
                s.texto = dentro ? bloque.join(QLatin1Char('\n')) : recortar(suelto);
            s.fin = fin;
            r += s;
        }
        hay = conTexto = dentro = false;
        suelto.clear();
        bloque.clear();
        s = {};
    };
    for (int i = 0; i < lineas.size(); ++i) {
        const QString &l = lineas[i];
        if (!abierta.isEmpty()) {
            const QString t = l.trimmed();
            if (t.size() >= abierta.size() && t.count(abierta[0]) == t.size()) {
                if (dentro) {
                    s.texto = bloque.join(QLatin1Char('\n'));
                    conTexto = true;
                }
                dentro = false;
                abierta.clear();
            } else {
                (dentro ? bloque : suelto) += l;
            }
            continue;
        }
        if (const auto m = titulo.match(l); m.hasMatch() && !l.startsWith(QLatin1String("###"))) {
            cerrar(i);
            hay = true;
            s.nombre = m.captured(1).trimmed();
            s.primera = i;
            continue;
        }
        if (const QString v = valla(l); !v.isEmpty()) {
            abierta = v;
            // Solo el primer bloque, y sin nada escrito antes, es el texto del snippet.
            if (hay && !conTexto && std::all_of(suelto.cbegin(), suelto.cend(), [](const QString &x) { return x.trimmed().isEmpty(); }))
                dentro = true;
            else
                suelto += l;
            continue;
        }
        if (hay && !conTexto)
            suelto += l;
    }
    cerrar(int(lineas.size()));
    return r;
}

QString escribirSnippet(const QString &nombre, const QString &texto)
{
    static const RE re(QStringLiteral("`{3,}"));
    qsizetype mayor = 2;
    for (auto i = re.globalMatch(texto); i.hasNext();)
        mayor = qMax(mayor, i.next().capturedLength());
    const QString v(mayor + 1, QLatin1Char('`')), n = nombre.simplified();
    return QStringLiteral("## ") + (n.isEmpty() ? QStringLiteral("Sin nombre") : n) + QStringLiteral("\n\n") + v + QLatin1Char('\n') + texto + QLatin1Char('\n') + v + QLatin1Char('\n');
}

QString fechaEscrita(const QDate &f, const QString &formato)
{
    return formato.isEmpty() ? f.toString(Qt::ISODate) : QLocale(QLocale::Spanish, QLocale::Spain).toString(f, formato);
}
QString expandir(const QString &texto, const QDate &hoy, const QString &formato)
{
    return QString(texto).replace(QStringLiteral("{{date}}"), fechaEscrita(hoy, formato));
}

Personas leerPersonas(const QString &texto)
{
    static const RE guiones(QStringLiteral("^\\s*\\|?\\s*:?-{2,}:?\\s*(\\|\\s*:?-{2,}:?\\s*)*\\|?\\s*$"));
    const QStringList l = lineasDe(texto);
    const auto barra = [&](qsizetype i) { return l[i].contains(QLatin1Char('|')); };
    Personas p;
    for (qsizetype i = 0; i + 1 < l.size(); ++i) {
        if (!barra(i) || !guiones.match(l[i + 1]).hasMatch())
            continue;
        p.campos = celdas(l[i]);
        for (qsizetype k = 0; k < p.campos.size(); ++k)
            if (p.campos[k].isEmpty())
                p.campos[k] = QStringLiteral("Campo %1").arg(k + 1);
        qsizetype j = i + 2;
        for (; j < l.size() && barra(j); ++j) {
            QStringList f = celdas(l[j]);
            while (f.size() < p.campos.size())
                f += QString();
            f.resize(p.campos.size());
            if (algo(f))
                p.filas += f;
        }
        p.antes = l.mid(0, i).join(QLatin1Char('\n'));
        while (!p.antes.isEmpty() && p.antes.back().isSpace())
            p.antes.chop(1);
        p.despues = l.mid(j).join(QLatin1Char('\n')).trimmed();
        return p;
    }
    p.campos = camposNormales();
    p.antes = texto.trimmed().isEmpty() ? QStringLiteral("# Personas") : texto.trimmed();
    return p;
}

Personas leerPersonasCsv(const QString &texto)
{
    QList<QStringList> todas;
    QStringList fila;
    QString campo;
    bool entre = false;
    const QString &t = texto;
    for (qsizetype i = 0; i < t.size(); ++i) {
        const QChar c = t[i];
        if (entre) {
            if (c != QLatin1Char('"')) {
                campo += c;
            } else if (i + 1 < t.size() && t[i + 1] == c) {
                campo += c;
                ++i;
            } else {
                entre = false;
            }
        } else if (c == QLatin1Char('"')) {
            entre = true;
        } else if (c == QLatin1Char(',')) {
            fila += campo;
            campo.clear();
        } else if (c == QLatin1Char('\r') || c == QLatin1Char('\n')) {
            fila += campo;
            todas += fila;
            fila.clear();
            campo.clear();
            if (c == QLatin1Char('\r') && i + 1 < t.size() && t[i + 1] == QLatin1Char('\n'))
                ++i;
        } else {
            campo += c;
        }
    }
    if (!campo.isEmpty() || !fila.isEmpty()) {
        fila += campo;
        todas += fila;
    }
    Personas p;
    p.csv = true;
    if (!todas.isEmpty())
        p.campos = todas.takeFirst();
    todas.removeIf([](const QStringList &f) { return !algo(f); });
    qsizetype ancho = p.campos.size();
    for (const QStringList &f : std::as_const(todas))
        ancho = qMax(ancho, f.size());
    while (p.campos.size() < ancho)
        p.campos += QString();
    for (qsizetype k = 0; k < ancho; ++k)
        if (p.campos[k].isEmpty())
            p.campos[k] = QStringLiteral("Campo %1").arg(k + 1);
    for (QStringList &f : todas)
        while (f.size() < ancho)
            f += QString();
    p.filas = todas;
    if (p.campos.isEmpty())
        p.campos = camposNormales();
    return p;
}

QString escribirPersonas(const Personas &p)
{
    QStringList lineas;
    if (p.csv) {
        static const RE raro(QStringLiteral("[\",\\r\\n]"));
        const auto fila = [&](const QStringList &f) {
            QStringList r;
            for (QString c : f)
                r += c.contains(raro) ? QLatin1Char('"') + c.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"') : c;
            return r.join(QLatin1Char(','));
        };
        lineas += fila(p.campos);
        for (const QStringList &f : p.filas)
            lineas += fila(f);
        return lineas.join(QLatin1Char('\n')) + QLatin1Char('\n');
    }
    const auto celda = [](QString s) { return s.replace(QLatin1Char('|'), QStringLiteral("\\|")).replace(QLatin1Char('\n'), QStringLiteral("<br>")).trimmed(); };
    QList<qsizetype> anchos;
    for (qsizetype k = 0; k < p.campos.size(); ++k) {
        qsizetype n = qMax<qsizetype>(3, celda(p.campos[k]).size());
        for (const QStringList &f : p.filas)
            n = qMax(n, celda(f.value(k)).size());
        anchos += n;
    }
    const auto fila = [&](const QStringList &f) {
        QStringList r;
        for (qsizetype k = 0; k < p.campos.size(); ++k)
            r += celda(f.value(k)).leftJustified(anchos[k]);
        return QStringLiteral("| ") + r.join(QStringLiteral(" | ")) + QStringLiteral(" |");
    };
    lineas += fila(p.campos);
    QStringList rayas;
    for (qsizetype n : std::as_const(anchos))
        rayas += QString(n, QLatin1Char('-'));
    lineas += QStringLiteral("| ") + rayas.join(QStringLiteral(" | ")) + QStringLiteral(" |");
    for (const QStringList &f : p.filas)
        lineas += fila(f);
    return (p.antes.isEmpty() ? QString() : p.antes + QStringLiteral("\n\n")) + lineas.join(QLatin1Char('\n')) + QLatin1Char('\n')
        + (p.despues.isEmpty() ? QString() : QLatin1Char('\n') + p.despues + QLatin1Char('\n'));
}

int columna(const QStringList &campos, const char *cual)
{
    static const QHash<QByteArray, RE> como{
        {"nombre", RE(QStringLiteral("^nombre"))}, {"centro", RE(QStringLiteral("centro|organiza|empresa|instituci|colegio"))},
        {"cargo", RE(QStringLiteral("cargo|puesto|funcion"))}, {"correo", RE(QStringLiteral("correo|mail"))},
        {"telefono", RE(QStringLiteral("tele?fono|movil|tlf|telf|^tel"))}, {"insertar", RE(QStringLiteral("insertar|escribir como|alias"))}};
    const RE re = como.value(cual);
    for (int i = 0; i < campos.size(); ++i)
        if (re.match(sinTildes(campos[i])).hasMatch())
            return i;
    return qstrcmp(cual, "nombre") == 0 ? 0 : -1;
}

QList<Persona> paraArroba(const Personas &p)
{
    const int nombre = columna(p.campos, "nombre"), centro = columna(p.campos, "centro"), cargo = columna(p.campos, "cargo"), insertar = columna(p.campos, "insertar");
    const auto en = [](const QStringList &f, int k) { return k < 0 ? QString() : f.value(k).trimmed(); };
    QHash<QString, int> cuantas;
    for (const QStringList &f : p.filas)
        ++cuantas[sinTildes(en(f, nombre))];
    QList<Persona> r;
    for (int i = 0; i < p.filas.size(); ++i) {
        const QStringList &f = p.filas[i];
        const QString n = en(f, nombre), c = en(f, centro), g = en(f, cargo), propio = en(f, insertar);
        if (n.isEmpty())
            continue;
        QString escrito = propio.isEmpty() ? n : propio;
        // Dos con el mismo nombre se distinguen por el centro.
        if (const QString extra = c.isEmpty() ? g : c; propio.isEmpty() && cuantas.value(sinTildes(n)) > 1 && !extra.isEmpty())
            escrito = QStringLiteral("%1 (%2)").arg(n, extra);
        QStringList d{g, c};
        d.removeAll(QString());
        r += {n, escrito, d.join(QStringLiteral(" · ")), i};
    }
    return r;
}

} // namespace datos

// ---------- De dónde salen ----------

namespace {

const QStringList Archivos{QStringLiteral("etiquetas.md"), QStringLiteral("snippets.md"), QStringLiteral("personas.md"), QStringLiteral("personas.csv")};

QSettings ajustes() { return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")); }

bool conAlguno(const QString &carpeta)
{
    return std::any_of(Archivos.begin(), Archivos.end(), [&](const QString &a) { return QFileInfo(carpeta + QLatin1Char('/') + a).isFile(); });
}

} // namespace

QString Datos::elegida() { return ajustes().value(QStringLiteral("datos")).toString(); }

void Datos::elegir(const QString &carpeta)
{
    if (carpeta.isEmpty())
        ajustes().remove(QStringLiteral("datos"));
    else
        ajustes().setValue(QStringLiteral("datos"), QDir::cleanPath(carpeta));
    m_mirado = false;
    mirar();
}

void Datos::mirar(const QString &boveda, bool escribible)
{
    m_boveda = boveda;
    m_permiso = escribible;
    // En una unidad que no contesta, se queda lo que había.
    for (const QString &c : {boveda, elegida()})
        if (!c.isEmpty() && !red::responde(c) && red::caida(c))
            return;
    struct Sitio {
        QString carpeta, donde;
        bool escribible;
    };
    const QString oculta = QStringLiteral("/.doctext");
    QList<Sitio> sitios;
    if (!boveda.isEmpty() && !boveda.startsWith(QLatin1Char(':')))
        sitios += {boveda + oculta, tr("la bóveda"), escribible};
#ifndef Q_OS_ANDROID
    sitios += {QCoreApplication::applicationDirPath() + oculta, tr("la carpeta del programa"), true};
#endif
    if (const QString e = elegida(); !e.isEmpty())
        sitios += {QDir(e).dirName() == QLatin1String(".doctext") || conAlguno(e) ? e : e + oculta, tr("la carpeta elegida"), true};
    sitios += {QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + oculta, tr("este equipo"), true};
    const Sitio *s = nullptr;
    for (const Sitio &x : std::as_const(sitios))
        if (conAlguno(x.carpeta)) {
            s = &x;
            break;
        }
    // Sin ninguno, se crearán en la bóveda; si no se puede, en la carpeta elegida o en este equipo.
    if (!s)
        s = !boveda.isEmpty() && escribible && !boveda.startsWith(QLatin1Char(':')) ? &sitios.first() : elegida().isEmpty() ? &sitios.last() : &sitios[sitios.size() - 2];

    bool cambia = !m_mirado || m_carpeta != s->carpeta || m_escribible != s->escribible;
    if (m_carpeta != s->carpeta)
        m_firmas.clear();
    m_mirado = true;
    m_carpeta = s->carpeta;
    m_donde = s->donde;
    m_escribible = s->escribible;
    for (const QString &a : Archivos) {
        const QFileInfo f(m_carpeta + QLatin1Char('/') + a);
        const QString firma = f.isFile() ? QStringLiteral("%1 %2").arg(f.lastModified().toMSecsSinceEpoch()).arg(f.size()) : QStringLiteral("-");
        if (m_firmas.value(a) == firma)
            continue;
        cambia = true;
        QString t;
        if (f.isFile()) {
            const Contenido c = leerNota(f.filePath());
            if (!c.legible)
                continue; // a medio sincronizar: se queda lo que había y se vuelve a mirar
            t = c.texto;
        }
        m_firmas[a] = firma;
        m_textos[a] = t;
        if (a == Archivos[0]) {
            m_etiquetas = datos::leerEtiquetas(t);
        } else if (a == Archivos[1]) {
            m_snippets = datos::leerSnippets(t);
        }
    }
    if (!cambia)
        return;
    m_personas = m_firmas.value(Archivos[2]) == QLatin1String("-") && m_firmas.value(Archivos[3]) != QLatin1String("-")
        ? datos::leerPersonasCsv(m_textos.value(Archivos[3])) : datos::leerPersonas(m_textos.value(Archivos[2]));
    m_arroba = datos::paraArroba(m_personas);
    emit cambio();
}

QVariantList Datos::ficha(int tipo, int cual) const
{
    QVariantList r;
    const auto poner = [&](const QString &nombre, const QString &valor, bool largo) {
        r += QVariantMap{{QStringLiteral("nombre"), nombre}, {QStringLiteral("valor"), valor}, {QStringLiteral("largo"), largo}};
    };
    if (tipo == Snippets) {
        const datos::Snippet s = m_snippets.value(cual);
        poner(tr("Nombre"), s.nombre, false);
        poner(tr("Texto"), s.texto, true);
        return r;
    }
    const QStringList f = m_personas.filas.value(cual);
    for (int k = 0; k < m_personas.campos.size(); ++k) {
        const QString c = sinTildes(m_personas.campos[k]);
        poner(m_personas.campos[k], f.value(k), f.value(k).contains(QLatin1Char('\n')) || c.startsWith(QLatin1String("nota")) || c.contains(QLatin1String("observ")) || c.contains(QLatin1String("coment")));
    }
    return r;
}

// Cambia un archivo partiendo de lo que hay de verdad en el disco.
QString Datos::escribir(const QString &nombre, const std::function<QString(const QString &)> &hacer)
{
    if (!m_escribible)
        return tr("La bóveda está en solo lectura: permite guardar en ella para cambiar esto.");
    const QString archivo = m_carpeta + QLatin1Char('/') + nombre;
    if (ocupado && ocupado(archivo))
        return tr("Tienes «%1» abierto con cambios sin guardar. Guárdalo antes.").arg(nombre);
    const Contenido c = leerNota(archivo);
    if (c.existe && (!c.legible || !c.utf8))
        return tr("No se puede leer «%1», así que no lo toco.").arg(nombre);
    if (c.texto != m_textos.value(nombre)) {
        m_firmas.remove(nombre);
        mirar();
        return tr("«%1» ha cambiado fuera del programa. Ya lo he releído: repite el cambio.").arg(nombre);
    }
    const QByteArray datos = codificar(hacer(c.texto), c.formato);
    QString error;
    if (!(c.existe ? escribirSeguro(archivo, datos, &error) : crearArchivo(archivo, datos, &error)))
        return tr("No se ha podido guardar «%1»: %2").arg(nombre, error);
    m_firmas.remove(nombre); // dos cambios seguidos pueden tener la misma hora
    mirar();
    emit escrito(archivo, c.texto);
    return {};
}

QString Datos::guardar(int tipo, int cual, const QStringList &valores)
{
    if (valores.value(tipo == Personas ? datos::columna(m_personas.campos, "nombre") : 0).trimmed().isEmpty())
        return tr("Falta el nombre.");
    if (tipo == Snippets) {
        const datos::Snippet s = m_snippets.value(cual);
        const QString trozo = datos::escribirSnippet(valores[0], valores.value(1));
        return escribir(Archivos[1], [&](const QString &t) {
            if (cual < 0) {
                QString r = t.trimmed().isEmpty() ? QStringLiteral("# Snippets") : t;
                while (r.back().isSpace())
                    r.chop(1);
                return r + QStringLiteral("\n\n") + trozo;
            }
            // Solo cambia su trozo: lo demás del archivo se queda igual.
            QStringList l = t.split(QLatin1Char('\n'));
            const bool ultimo = s.fin >= l.size();
            const QStringList tras = l.mid(s.fin);
            l = l.mid(0, s.primera) + trozo.split(QLatin1Char('\n')) + (ultimo ? QStringList() : tras);
            return l.join(QLatin1Char('\n'));
        });
    }
    return escribir(nombreArchivo(tipo), [&](const QString &) {
        datos::Personas p = m_personas;
        QStringList f = valores;
        while (f.size() < p.campos.size())
            f += QString();
        if (cual < 0)
            p.filas += f;
        else
            p.filas[cual] = f;
        return datos::escribirPersonas(p);
    });
}

QString Datos::ponerEtiquetas(const QString &texto)
{
    return escribir(Archivos[0], [&](const QString &) { return texto; });
}

QString Datos::renombrarEtiqueta(const QString &vieja, const QString &nueva)
{
    return escribir(Archivos[0], [&](const QString &t) {
        using RE = QRegularExpression;
        static const RE una(QStringLiteral("#([^\\s#,;]+)|^[ \\t]*[-*+][ \\t]+(?:\\[.\\][ \\t]+)?([^\\s#][^\\s,;]*)[ \\t]*$"), RE::MultilineOption), fin(QStringLiteral("[.,;:]+$"));
        QString r;
        qsizetype pos = 0;
        for (auto i = una.globalMatch(t); i.hasNext();) {
            const auto m = i.next();
            const int g = m.capturedLength(1) > 0 ? 1 : 2;
            if (!esDeEtiqueta(m.captured(g).remove(fin), vieja))
                continue;
            r += QStringView(t).mid(pos, m.capturedStart(g) - pos);
            r += nueva;
            pos = m.capturedStart(g) + vieja.size();
        }
        return r.append(QStringView(t).mid(pos));
    });
}

QString Datos::borrar(int tipo, int cual)
{
    if (tipo == Snippets) {
        const datos::Snippet s = m_snippets.value(cual);
        if (!s.fin)
            return {};
        return escribir(Archivos[1], [&](const QString &t) {
            QStringList l = t.split(QLatin1Char('\n'));
            l.remove(s.primera, qMin<qsizetype>(s.fin, l.size()) - s.primera);
            QString r = l.join(QLatin1Char('\n'));
            while (!r.isEmpty() && r.back().isSpace())
                r.chop(1);
            return r + QLatin1Char('\n');
        });
    }
    if (cual < 0 || cual >= m_personas.filas.size())
        return {};
    return escribir(nombreArchivo(tipo), [&](const QString &) {
        datos::Personas p = m_personas;
        p.filas.removeAt(cual);
        return datos::escribirPersonas(p);
    });
}

QString Datos::archivo(const QString &nombre, QString *error)
{
    const QString a = m_carpeta + QLatin1Char('/') + nombre;
    if (!m_escribible) {
        *error = tr("La bóveda está en solo lectura: permite guardar en ella para cambiar esto.");
        return {};
    }
    if (!QFileInfo::exists(a)) {
        const QString t = nombre == Archivos[0] ? QStringLiteral("# Etiquetas\n\n") : nombre == Archivos[1] ? QStringLiteral("# Snippets\n\n") : datos::escribirPersonas(datos::leerPersonas({}));
        if (!crearArchivo(a, t.toUtf8(), error))
            return {};
        mirar();
    }
    return a;
}
