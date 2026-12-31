#include "sugerir.h"
#include "texto.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {

using RE = QRegularExpression;
constexpr auto Uni = RE::UseUnicodePropertiesOption;

template<class T> struct Puntuada {
    int puntos;
    T que;
};
template<class T> void ordenar(QList<Puntuada<T>> &l, qsizetype tope)
{
    std::stable_sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.puntos > b.puntos; });
    if (l.size() > tope)
        l.resize(tope);
}

Sugerencias enlaces(const Contexto &c, const QString &q, const Indice &indice)
{
    Sugerencias r;
    r.desde = int(c.antes.size() - q.size());
    const QString consulta = sinTildes(q).simplified();
    QList<Puntuada<Sugerencia>> todas;

    // Encabezados: [[Nota#…]] o [[#…]]. El nombre de una nota también puede llevar «#».
    const auto almohadilla = q.indexOf(QLatin1Char('#'));
    if (almohadilla >= 0) {
        qsizetype corte = -1;
        for (auto i = q.lastIndexOf(QLatin1Char('#')); i > 0; i = q.lastIndexOf(QLatin1Char('#'), i - 1))
            if (indice.resolver(q.left(i), c.nota) >= 0) {
                corte = i;
                break;
            }
        const bool propia = almohadilla == 0 && corte < 0;
        if (propia || corte > 0) {
            const QString archivo = propia ? QString() : q.left(corte), buscado = sinTildes(q.mid(propia ? 1 : corte + 1)).simplified();
            const QList<Encabezado> suyos = propia ? c.titulos : indice.notas[indice.resolver(archivo, c.nota)].encabezados;
            static const RE raros(QStringLiteral("[#|^:%[\\]]"));
            for (const Encabezado &e : suyos)
                if (const int n = buscado.isEmpty() ? 0 : parecido(buscado, sinTildes(e.texto)); n >= 0)
                    todas.append({n, {e.texto, QStringLiteral("H%1").arg(e.nivel), QStringLiteral("titulo"),
                                      archivo + QLatin1Char('#') + QString(e.texto).replace(raros, QStringLiteral(" ")).simplified(), {}, 0, true}});
        }
    }
    for (int i = 0; i < indice.notas.size(); ++i) {
        const QString &ruta = indice.notas[i].ruta, nombre = nombreDeNota(ruta);
        if (i == c.nota || (almohadilla >= 0 && !nombre.contains(QLatin1Char('#'))))
            continue;
        int n = 0;
        if (!consulta.isEmpty()) {
            n = parecido(consulta, sinTildes(nombre));
            n = n >= 0 ? n + 1000 : parecido(consulta, sinTildes(ruta));
            if (n < 0)
                continue;
        }
        todas.append({n, {nombre, carpetaDe(ruta), QStringLiteral("nota"), indice.textoEnlace(i), {}, 0, true}});
    }
    ordenar(todas, 50);
    for (auto &x : todas)
        r.lista += std::move(x.que);
    if (consulta.isEmpty() || almohadilla >= 0)
        return r;
    // Imágenes, audio, vídeo y PDF, detrás de las notas.
    todas.clear();
    for (const QString &a : indice.otros) {
        if (tipoDeAdjunto(a).isEmpty())
            continue;
        const QString nombre = a.mid(a.lastIndexOf(QLatin1Char('/')) + 1);
        if (const int n = parecido(consulta, sinTildes(nombre)); n >= 0)
            todas.append({n, {nombre, carpetaDe(a), QStringLiteral("adjunto"), a, {}, 0, true}});
    }
    ordenar(todas, 20);
    for (auto &x : todas) {
        x.que.texto = indice.textoAdjunto(x.que.texto);
        r.lista += std::move(x.que);
    }
    return r;
}

Sugerencias conEtiqueta(const Contexto &c, const QString &q, const QList<Etiqueta> &etiquetas, const Datos &datos)
{
    Sugerencias r;
    r.desde = int(c.antes.size() - q.size() - 1);
    if (q.isEmpty() && !c.pedido && r.desde == 0)
        return r; // al principio de la línea será un título
    const QString consulta = sinTildes(q);
    QHash<QString, QString> base;
    for (const QString &t : datos.etiquetas())
        base.insert(t.toLower(), t);
    QSet<QString> vistas;
    QList<Puntuada<Sugerencia>> todas;
    const auto poner = [&](const QString &t, int veces) {
        const int n = consulta.isEmpty() ? 0 : parecido(consulta, sinTildes(t));
        if (n >= 0 && !(veces == 1 && t == q)) // la que se está escribiendo no se ofrece a sí misma
            todas.append({n * 1000 + qMin(veces, 999), {QLatin1Char('#') + t, veces ? QString::number(veces) : QStringLiteral("base"), QStringLiteral("etiqueta"), QLatin1Char('#') + t, {}, 0, false}});
    };
    for (const Etiqueta &e : etiquetas) {
        vistas += e.clave;
        poner(base.value(e.clave, e.texto), e.notas);
    }
    for (const QString &t : datos.etiquetas())
        if (!vistas.contains(t.toLower()))
            poner(t, 0);
    ordenar(todas, 50);
    for (auto &x : todas)
        r.lista += std::move(x.que);
    return r;
}

struct Llamada {
    const char *id, *nombre, *alias;
};
constexpr Llamada LLAMADAS[] = {
    {"note", "Nota", "nota"}, {"abstract", "Resumen", "summary tldr resumen"}, {"info", "Información", "informacion"}, {"todo", "Por hacer", "pendiente tarea"},
    {"tip", "Consejo", "hint important consejo importante"}, {"success", "Éxito", "check done exito hecho"}, {"question", "Pregunta", "help faq pregunta ayuda"},
    {"warning", "Aviso", "caution attention aviso cuidado"}, {"failure", "Fallo", "fail missing fallo"}, {"danger", "Peligro", "error peligro"},
    {"bug", "Error de programa", "bug fallo de programa"}, {"example", "Ejemplo", "ejemplo"}, {"quote", "Cita", "cite cita"}};

Sugerencias conArroba(const Contexto &c, const QString &q, const QString &antes, const Datos &datos)
{
    Sugerencias r;
    r.desde = int(antes.size());
    const QString consulta = sinTildes(q).simplified();
    static const RE principio(QStringLiteral("^[ \\t]*(?:>[ \\t]*)*$"));
    const bool alPrincipio = principio.match(antes).hasMatch();
    static const char *const dias[] = {"lun", "mar", "mié", "jue", "vie", "sáb", "dom"};
    if (!alPrincipio || !consulta.isEmpty()) {
        QList<Sugerencia> fechas;
        bool justa = consulta.isEmpty(); // se ha escrito una fecha entera
        for (const auto &[nombre, f] : fechasPara(q, c.hoy)) {
            justa = justa || sinTildes(nombre) == consulta || !consulta[0].isLetter();
            fechas += {nombre, QString::fromUtf8(dias[f.dayOfWeek() - 1]) + QLatin1Char(' ') + datos::fechaEscrita(f, c.fecha), QStringLiteral("fecha"), datos::fechaEscrita(f, c.fecha), {}, 0, false};
        }
        QList<Puntuada<Sugerencia>> gente;
        bool suya = false; // el nombre de alguien empieza así
        const QString hueco = c.despues.isNull() || c.despues.isSpace() ? QString() : QStringLiteral(" ");
        for (const datos::Persona &p : datos.arroba()) {
            const QString nombre = sinTildes(p.insertar);
            const int n = consulta.isEmpty() ? 0 : parecido(consulta, nombre);
            if (n < 0)
                continue;
            suya |= nombre.startsWith(consulta) || nombre.contains(QLatin1Char(' ') + consulta);
            gente.append({n, {QLatin1Char('@') + p.nombre, p.detalle.isEmpty() ? QStringLiteral("persona") : p.detalle, QStringLiteral("persona"), QLatin1Char('@') + p.insertar + hueco, {}, 0, false}});
        }
        ordenar(gente, 12);
        const bool antesGente = suya && !justa;
        if (!antesGente)
            r.lista = fechas;
        for (auto &x : gente)
            r.lista += std::move(x.que);
        if (antesGente)
            r.lista += fechas;
    }
    if (alPrincipio && !q.contains(QLatin1Char(' '))) {
        const bool enCita = antes.contains(QLatin1Char('>'));
        QList<Puntuada<Sugerencia>> tipos;
        for (const Llamada &l : LLAMADAS) {
            const QString id = QString::fromUtf8(l.id), nombre = QString::fromUtf8(l.nombre);
            int n = consulta.isEmpty() ? 0 : qMax(parecido(consulta, sinTildes(nombre)), parecido(consulta, id));
            if (!consulta.isEmpty())
                for (const QString &a : QString::fromUtf8(l.alias).split(QLatin1Char(' ')))
                    n = qMax(n, parecido(consulta, a));
            if (n >= 0)
                tipos.append({n, {nombre, QStringLiteral("[!%1]").arg(id), QStringLiteral("llamada"),
                                  QStringLiteral("%1[!%2] %3\n%4").arg(enCita ? QString() : QStringLiteral("> "), id, nombre, enCita ? antes.trimmed() + QLatin1Char(' ') : QStringLiteral("> ")), {}, 0, false}});
        }
        ordenar(tipos, 20);
        for (auto &x : tipos)
            r.lista += std::move(x.que);
    }
    return r;
}

struct Bloque {
    const char *accion, *nombre, *detalle, *claves;
    int donde; // 0: solo al principio de una línea; 1: también tras una viñeta; 2: en cualquier sitio
};
constexpr Bloque BLOQUES[] = {
    {"titulo1", "Encabezado 1", "#", "titulo h1", 0}, {"titulo2", "Encabezado 2", "##", "titulo h2", 0}, {"titulo3", "Encabezado 3", "###", "titulo h3", 0},
    {"tarea", "Tarea", "- [ ]", "casilla pendiente todo checkbox", 1}, {"vinetas", "Lista con viñetas", "-", "vinetas bullet", 0}, {"numerada", "Lista numerada", "1.", "numeros ordenada", 0},
    {"cita", "Cita", ">", "quote bloque", 0}, {"llamada", "Llamada…", "[!aviso]", "callout nota aviso info", 0}, {"llamada-plegada", "Llamada plegada…", "[!aviso]-", "callout nota aviso cerrada", 0}, {"tabla", "Tabla", "| a | b |", "columnas filas", 0}, {"adjuntar", "Adjuntar un archivo…", "imagen, PDF…", "imagen foto audio video pdf adjunto insertar", 0},
    {"contador", "Contador de caracteres", "```contador:280", "twitter x post tuit maximo limite contar", 0}, {"bloque", "Bloque de código", "```", "code programacion", 0}, {"separador", "Separador", "---", "linea horizontal regla", 0},
    {"fecha", "Fecha de hoy", "", "hoy dia", 2}, {"arroba", "Otra fecha o persona…", "@", "mañana lunes calendario contacto", 2}, {"hora", "Hora actual", "", "reloj", 2},
    {"wikilink", "Enlace a una nota", "[[ ]]", "wikilink nota link", 2}, {"etiqueta", "Etiqueta", "#", "tag", 2}};

Sugerencias conBarra(const Contexto &c, const QString &q, const QString &antes, const Datos &datos)
{
    static const RE vineta(QStringLiteral("^\\s*[-*+]\\s+$")), palabras(QStringLiteral("[^a-z0-9ñ]+"));
    Sugerencias r;
    const bool inicio = antes.trimmed().isEmpty(), tras = vineta.match(antes).hasMatch();
    if (q.isEmpty() && !c.pedido && !inicio)
        return r; // en medio de una línea hace falta una letra
    // Dentro de un enlace, «/» es parte de la dirección.
    if (antes.lastIndexOf(QLatin1String("[[")) > antes.lastIndexOf(QLatin1String("]]")) || antes.lastIndexOf(QLatin1String("](")) > antes.lastIndexOf(QLatin1Char(')')))
        return r;
    if (antes.count(QLatin1Char('`')) % 2)
        return r;
    r.desde = int(antes.size());
    const QString consulta = sinTildes(q);
    // Primero lo que empieza así; después lo que se parece.
    const auto puntos = [&](const QString &nombre, const QString &claves) {
        if (consulta.isEmpty())
            return 0;
        const QString n = sinTildes(nombre);
        if (n.startsWith(consulta))
            return 30000;
        for (const QString &p : (n + QLatin1Char(' ') + sinTildes(claves)).split(palabras))
            if (p.startsWith(consulta))
                return 20000;
        return parecido(consulta, n);
    };
    QList<Puntuada<Sugerencia>> todas;
    for (const Bloque &b : BLOQUES) {
        if ((b.donde == 0 && !inicio) || (b.donde == 1 && !inicio && !tras))
            continue;
        const QString nombre = QString::fromUtf8(b.nombre), accion = QString::fromUtf8(b.accion);
        const int n = puntos(nombre, QString::fromUtf8(b.claves));
        if (n < 0)
            continue;
        Sugerencia s{nombre, QString::fromUtf8(b.detalle), QStringLiteral("bloque"), {}, accion, 0, false};
        if (accion == QLatin1String("fecha") || accion == QLatin1String("hora")) {
            s.detalle = s.texto = accion == QLatin1String("hora") ? c.hora : datos::fechaEscrita(c.hoy, c.fecha);
            s.accion.clear();
        }
        todas.append({n, s});
    }
    for (const datos::Snippet &x : datos.snippets()) {
        const int n = puntos(x.nombre, {});
        if (n < 0)
            continue;
        QString linea;
        for (const QString &l : x.texto.split(QLatin1Char('\n')))
            if (linea = l.trimmed(); !linea.isEmpty())
                break;
        Sugerencia s{x.nombre, linea.size() > 40 ? linea.left(40) + QStringLiteral("…") : linea, QStringLiteral("snippet"), datos::expandir(x.texto, c.hoy, c.fecha), {}, 0, false};
        if (const auto i = s.texto.indexOf(QLatin1String("{{cursor}}")); i >= 0) {
            s.texto.remove(i, 10);
            s.atras = int(s.texto.size() - i);
        }
        todas.append({n, s});
    }
    ordenar(todas, 60);
    for (auto &x : todas)
        r.lista += std::move(x.que);
    return r;
}

} // namespace

QList<std::pair<QString, QDate>> fechasPara(const QString &escrito, const QDate &hoy)
{
    struct Una {
        QString nombre;
        QDate fecha;
        QStringList alias;
    };
    const auto s = [](const char *t) { return QString::fromUtf8(t); };
    QList<Una> lista{{s("hoy"), hoy, {s("today")}}, {s("mañana"), hoy.addDays(1), {s("tomorrow")}}, {s("pasado mañana"), hoy.addDays(2), {}},
                     {s("ayer"), hoy.addDays(-1), {s("yesterday")}}, {s("anteayer"), hoy.addDays(-2), {}},
                     {s("semana que viene"), hoy.addDays(7), {s("proxima semana"), s("next week"), s("en una semana")}},
                     {s("mes que viene"), hoy.addMonths(1), {s("proximo mes"), s("next month")}},
                     {s("fin de mes"), QDate(hoy.year(), hoy.month(), hoy.daysInMonth()), {s("final de mes"), s("end of month")}}};
    const char *const dias[][2] = {{"lunes", "monday"}, {"martes", "tuesday"}, {"miércoles", "wednesday"}, {"jueves", "thursday"}, {"viernes", "friday"}, {"sábado", "saturday"}, {"domingo", "sunday"}};
    const QString n = sinTildes(escrito).simplified();
    QList<std::pair<QString, QDate>> r;
    if (n.isEmpty()) {
        for (const Una &u : std::as_const(lista))
            r.append({u.nombre, u.fecha});
        return r;
    }
    for (int i = 0; i < 7; ++i) {
        const QString d = s(dias[i][0]), sin = sinTildes(d);
        lista += {d, hoy.addDays((i + 1 - hoy.dayOfWeek() + 6) % 7 + 1), {s(dias[i][1]), s("proximo ") + sin, s("el ") + sin}};
    }
    static const RE cuanto(QStringLiteral("^(?:en )?(-?\\d{1,3}) ?(d|di|dia|dias|s|sem|semana|semanas|m|mes|meses)?$")), dia(QStringLiteral("^(?:en )?(\\d{1,2}) ?/ ?(\\d{1,2})$"));
    if (const auto m = cuanto.match(n); m.hasMatch()) {
        const int k = m.captured(1).toInt();
        const QString u = m.captured(2);
        const bool sem = u.startsWith(QLatin1Char('s')), mes = u.startsWith(QLatin1Char('m'));
        r.append({QStringLiteral("en %1 %2").arg(k).arg(sem ? s("semanas") : mes ? s("meses") : s("días")), sem ? hoy.addDays(k * 7) : mes ? hoy.addMonths(k) : hoy.addDays(k)});
    }
    if (const auto m = dia.match(n); m.hasMatch()) {
        QDate f(hoy.year(), m.captured(2).toInt(), m.captured(1).toInt());
        if (f.isValid() && f < hoy.addDays(-180))
            f = f.addYears(1);
        if (f.isValid())
            r.append({QStringLiteral("%1/%2").arg(m.captured(1).toInt()).arg(m.captured(2).toInt()), f});
    }
    for (const Una &u : std::as_const(lista))
        if (sinTildes(u.nombre).startsWith(n) || std::any_of(u.alias.begin(), u.alias.end(), [&](const QString &a) { return a.startsWith(n); }))
            r.append({u.nombre, u.fecha});
    return r;
}

Sugerencias sugerir(const Contexto &c, const Indice *indice, const QList<Etiqueta> &etiquetas, const Datos &datos)
{
    static const RE enlace(QStringLiteral("\\[\\[([^\\[\\]|]*)$")), etiqueta(QStringLiteral("(?:^|[\\s(])#([^\\s#,;()\\[\\]{}\"'`|<>]*)$")),
        arroba(QStringLiteral("(?:^|[\\s(])@([\\p{L}\\p{N}/ ]{0,24})$"), Uni), barra(QStringLiteral("(?:^|\\s)/([\\p{L}\\p{N}]*)$"), Uni);
    if (const auto m = enlace.match(c.antes); m.hasMatch())
        return indice ? enlaces(c, m.captured(1), *indice) : Sugerencias();
    if (c.antes.count(QLatin1Char('`')) % 2)
        return {}; // en código
    if (const auto m = etiqueta.match(c.antes); m.hasMatch())
        return conEtiqueta(c, m.captured(1), etiquetas, datos);
    if (const auto m = arroba.match(c.antes); m.hasMatch())
        return conArroba(c, m.captured(1), c.antes.left(m.capturedStart(1) - 1), datos);
    if (const auto m = barra.match(c.antes); m.hasMatch() && !c.antes.trimmed().startsWith(QLatin1Char('|')))
        return conBarra(c, m.captured(1), c.antes.left(m.capturedStart(1) - 1), datos);
    return {};
}
