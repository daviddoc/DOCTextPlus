// La agenda. Sin argumentos, pasa las pruebas; con un archivo de casos (JSON), compara con el motor de DOCText.
#include "agenda.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

using namespace agenda;
static int total = 0, malas = 0;
static QTextStream sal(stdout);
#define VER(c) do { ++total; if (!(c)) { ++malas; sal << "MAL " << __LINE__ << ": " << #c << "\n"; } } while (false)

static QString nombre(Clase c) { return QStringList{QStringLiteral("tarea"), QStringLiteral("evento"), QStringLiteral("espera"), QStringLiteral("difusion")}[c]; }
static QJsonValue nulo(const QString &s) { return s.isEmpty() ? QJsonValue() : QJsonValue(s); }
static QJsonObject aJson(const Elemento &e)
{
    return {{"kind", nombre(e.clase)}, {"done", e.hecha}, {"doneDate", nulo(e.hechaEl)}, {"date", nulo(e.dia)}, {"end", nulo(e.fin)}, {"start", nulo(e.hora)},
            {"endTime", nulo(e.horaFin)}, {"tu", e.incierta}, {"projects", QJsonArray::fromStringList(e.proyectos)}, {"persons", QJsonArray::fromStringList(e.personas)},
            {"text", e.texto}, {"nets", e.conRedes ? QJsonValue(QJsonArray::fromStringList(e.redes)) : QJsonValue()}, {"notes", QJsonArray::fromStringList(e.notas)}, {"cat", nulo(e.categoria)}};
}

static int comparar(const QString &archivo)
{
    QFile f(archivo);
    if (!f.open(QIODevice::ReadOnly))
        return 2;
    const QJsonArray casos = QJsonDocument::fromJson(f.readAll()).array();
    const auto mal = [&](const QString &que, const QString &esperado, const QString &sale) {
        if (++malas <= 25)
            sal << "MAL " << que << "\n  JS : " << esperado << "\n  C++: " << sale << "\n";
    };
    for (const QJsonValue &v : casos) {
        const QJsonObject c = v.toObject();
        const QString texto = c["texto"].toString(), hoy = c["hoy"].toString();
        const Documento d = leer(texto, hoy);
        const QJsonArray items = c["items"].toArray();
        ++total;
        if (items.size() != d.elementos.size())
            mal("cuántos", QString::number(items.size()), QString::number(d.elementos.size()));
        for (int i = 0; i < qMin(items.size(), d.elementos.size()); ++i) {
            QJsonObject a = items[i].toObject(), b = aJson(d.elementos[i]);
            const QString fa = a.take("fmt").toString(), fb = formatear(d.elementos[i]);
            const int ln = a.take("ln").toInt();
            ++total;
            if (a != b || ln != d.elementos[i].ln)
                mal("elemento " + QString::number(ln), QJsonDocument(a).toJson(QJsonDocument::Compact), QString::number(d.elementos[i].ln) + QJsonDocument(b).toJson(QJsonDocument::Compact));
            else if (fa != fb)
                mal("formato", fa, fb);
        }
        for (const QJsonValue &x : c["acciones"].toArray()) {
            const QJsonObject o = x.toObject();
            const Elemento *e = d.enLinea(o["ln"].toInt());
            ++total;
            if (!e)
                continue;
            const Resultado r = accion(texto, *e, o["a"].toString(), {o["v"].toString(), o["v2"].toString(), o["vln"].toInt(-1)}, hoy);
            const QString que = o["a"].toString() + " " + o["v"].toString() + " en " + texto.section('\n', e->ln, e->ln);
            if (r.vale != o["vale"].toBool())
                mal(que, o["vale"].toBool() ? "cambia" : "no cambia", r.vale ? "cambia" : "no cambia");
            else if (r.vale && r.texto != o["texto"].toString()) {
                const QStringList A = o["texto"].toString().split('\n'), B = r.texto.split('\n');
                int k = 0;
                while (k < A.size() && k < B.size() && A[k] == B[k])
                    ++k;
                mal(que, A.mid(qMax(0, k - 2), 6).join("⏎"), B.mid(qMax(0, k - 2), 6).join("⏎"));
            } else if (r.vale && r.ln != o["ir"].toInt())
                mal(que + " (línea)", QString::number(o["ir"].toInt()), QString::number(r.ln));
        }
        for (const QJsonValue &x : c["cats"].toArray()) {
            const QJsonObject o = x.toObject();
            QString error;
            const Resultado r = categoria(texto, o["que"].toString(), o["n"].toString(), o["nuevo"].toString(), o["paso"].toInt(), hoy, &error);
            const QString que = "categoria " + QJsonDocument(o).toJson(QJsonDocument::Compact).left(90);
            ++total;
            if (r.vale != o["vale"].toBool() || error.isEmpty() != !o["error"].toBool())
                mal(que, o["vale"].toBool() ? "cambia" : "no cambia", error);
            else if (r.vale && r.texto != o["texto"].toString())
                mal(que, o["texto"].toString().left(600), r.texto.left(600));
        }
        for (const QJsonValue &x : c["rapidos"].toArray()) {
            const QJsonObject o = x.toObject();
            QStringList personas, tipos;
            for (const QJsonValue &p : c["personas"].toArray())
                personas += p.toString();
            for (const auto &t : d.tipos)
                tipos += t.first;
            const Rapido r = leerRapido(o["s"].toString(), hoy, personas, tipos);
            QJsonObject a = o["r"].toObject(), b = aJson(r.e);
            for (const char *k : {"done", "doneDate", "tu", "nets", "notes", "cat"})
                b.remove(k);
            if (!r.e.hora.isEmpty() && r.e.horaFin.isEmpty()) // aquí una hora sola ya es un evento
                a.remove("kind"), b.remove("kind");
            ++total;
            if (a != b)
                mal(o["s"].toString(), QJsonDocument(a).toJson(QJsonDocument::Compact), QJsonDocument(b).toJson(QJsonDocument::Compact));
        }
    }
    sal << total << " comparaciones, " << malas << " distintas\n";
    return malas ? 1 : 0;
}

int main(int n, char **a)
{
    if (n > 1)
        return comparar(QString::fromLocal8Bit(a[1]));
    const QString H = QStringLiteral("2026-12-29"); // martes
    const QString T = QStringLiteral(
        "---\ntipos:\n  VISITA: \"#27AE60\"\ncurso: 2026-09-01--2027-07-31\nfestivos:\n  - 2027-01-06\nproyectos:\n  - \"#-UNO·cur·RADIO···\"\n---\n\n# Agenda\n\n## Tareas\n\n"
        "- [ ] 2026-12-20 #-UNO·cur·RADIO··· @Ana García López | Pedir micros\n    - [ ] uno\n- [ ] Llamar\n\n## En espera\n- [ ] Factura\n\n## Calendario\n\n"
        "### Diciembre 2026-Enero 2027 · semana del 28 - 01\n\nMartes\n    - 2026-12-29 16:00-18:00 #-UNO·cur·RADIO··· | SESIÓN 1/3\nMiércoles\n    - 2026-12-30\n\n## Notas\n\nnada\n");
    VER(esAgenda(T) && !esAgenda(QStringLiteral("# Notas\n\n## Calendario\n")));
    const Documento d = leer(T, H);
    VER(d.elementos.size() == 4 && d.festivos.contains(QStringLiteral("2027-01-06")) && d.tipos.size() == 1);
    const Elemento tarea = d.elementos[0], sesion = d.elementos[3];
    VER(tarea.personas == QStringList{QStringLiteral("Ana García López")} && tarea.notas.size() == 1 && sesion.clase == Evento && sesion.horaFin == QLatin1String("18:00"));
    // De tarea a evento y vuelta: conserva proyecto, persona y subtareas.
    Resultado r = accion(T, tarea, QStringLiteral("tipo"), {QStringLiteral("evento")}, H);
    VER(r.vale && r.texto.section(u'\n', r.ln, r.ln).trimmed() == QStringLiteral("- 2026-12-20 ----------- #-UNO·cur·RADIO··· @Ana García López | Pedir micros"));
    VER(r.texto.contains(QStringLiteral("Domingo\n    - 2026-12-20")));
    {
        const Documento d2 = leer(r.texto, H);
        const Elemento *e = d2.enLinea(r.ln);
        VER(e && e->clase == Evento && e->notas == tarea.notas);
        const Resultado v = accion(r.texto, *e, QStringLiteral("tipo"), {QStringLiteral("tarea")}, H);
        const Documento d3 = leer(v.texto, H);
        VER(d3.enLinea(v.ln) && d3.enLinea(v.ln)->clase == Tarea && d3.enLinea(v.ln)->notas == tarea.notas && !v.texto.contains(QStringLiteral("Domingo")));
    }
    // Un evento a tarea: su día se queda con el hueco.
    r = accion(T, sesion, QStringLiteral("tipo"), {QStringLiteral("tarea")}, H);
    VER(r.texto.contains(QStringLiteral("Martes\n    - 2026-12-29\nMiércoles")) && r.texto.contains(QStringLiteral("- [ ] 2026-12-29 16:00-18:00 #-UNO·cur·RADIO··· | SESIÓN 1/3")));
    // Todo de una vez, en su sitio si no cambia de día ni de clase.
    Elemento x = tarea;
    x.texto = QStringLiteral("Otro");
    r = cambiar(T, tarea, x, H);
    VER(r.ln == tarea.ln && r.texto.size() == T.size() - 8);
    x = sesion;
    x.dia = QStringLiteral("2026-12-30");
    r = cambiar(T, sesion, x, H);
    VER(r.texto.contains(QStringLiteral("Miércoles\n    - 2026-12-30 16:00-18:00 #-UNO·cur·RADIO··· | SESIÓN 1/3\n")));
    VER(!cambiar(T, sesion, sesion, H).vale);
    { // Varias a la vez, aunque al mover una cambien de línea las otras.
        Resultado v = enVarias(T, {tarea.ln, sesion.ln, tarea.ln + 2}, QStringLiteral("fecha"), {QStringLiteral("2027-01-08")}, H);
        VER(v.vale && !v.texto.contains(QChar(0xE0B7)));
        const Documento d2 = leer(v.texto, H);
        VER(std::count_if(d2.elementos.cbegin(), d2.elementos.cend(), [](const Elemento &e) { return e.dia == QLatin1String("2027-01-08"); }) == 3 && d2.elementos.size() == 4);
        VER(v.texto.contains(QStringLiteral("- [ ] 2027-01-08 #-UNO·cur·RADIO··· @Ana García López | Pedir micros\n    - [ ] uno\n")) && v.texto.contains(QStringLiteral("- 2027-01-08 16:00-18:00 #-UNO·cur·RADIO··· | SESIÓN 1/3\n")));
        v = enVarias(T, {tarea.ln, tarea.ln + 2}, QStringLiteral("eliminar"), {}, H);
        VER(leer(v.texto, H).elementos.size() == 2 && !v.texto.contains(QStringLiteral("micros")) && !v.texto.contains(QStringLiteral("uno\n")));
    }
    { // Categorías propias.
        QString error;
        Resultado c = categoria(T, QStringLiteral("crear"), QStringLiteral("Revisar"), {}, 0, H, &error);
        VER(c.vale && c.texto.contains(QStringLiteral("categorias:\n  - Revisar\n---")) && leer(c.texto, H).categorias == QStringList{QStringLiteral("Revisar")});
        c = accion(c.texto, *leer(c.texto, H).enLinea(tarea.ln + 2), QStringLiteral("tipo"), {QStringLiteral("cat:Revisar")}, H);
        VER(c.vale && c.texto.contains(QStringLiteral("## Revisar\n")));
        VER(!categoria(c.texto, QStringLiteral("borrar"), QStringLiteral("Revisar"), {}, 0, H, &error).vale && !error.isEmpty());
        c = categoria(c.texto, QStringLiteral("renombrar"), QStringLiteral("Revisar"), QStringLiteral("Mirar"), 0, H, &error);
        VER(c.vale && c.texto.contains(QStringLiteral("## Mirar\n")) && !c.texto.contains(QStringLiteral("Revisar")));
        VER(!pegaDeCategoria(c.texto, QStringLiteral("mirar"), {}, H).isEmpty() && !pegaDeCategoria(T, QStringLiteral("Notas"), {}, H).isEmpty()
            && !pegaDeCategoria(T, QStringLiteral("Tareas"), {}, H).isEmpty() && pegaDeCategoria(T, QStringLiteral("Ideas"), {}, H).isEmpty());
    }
    // Escribir deprisa.
    const QStringList P{QStringLiteral("Ana García López"), QStringLiteral("Marta Ruiz Gómez"), QStringLiteral("María Ruiz")}, V{QStringLiteral("VISITA")};
    Rapido q = leerRapido(QStringLiteral("mañana 17:00 #-UNO·cur·RADIO··· @marta Visita al centro"), H, P, V);
    VER(q.e.dia == QLatin1String("2026-12-30") && q.e.hora == QLatin1String("17:00") && q.e.clase == Evento && q.e.texto == QLatin1String("Visita al centro") && q.e.personas == QStringList{P[1]});
    q = leerRapido(QStringLiteral("12, 14 y 21 abr 16:30-18:30 Sesión"), H, P, V);
    VER(q.dias == QStringList({QStringLiteral("2027-04-12"), QStringLiteral("2027-04-14"), QStringLiteral("2027-04-21")}) && q.e.clase == Evento && q.e.texto == QStringLiteral("Sesión"));
    q = leerRapido(QStringLiteral("SESIÓN 2/4 aula 9"), H, P, V);
    VER(q.e.dia.isEmpty() && q.e.clase == Tarea && q.e.texto == QStringLiteral("SESIÓN 2/4 aula 9"));
    VER(leerRapido(QStringLiteral("jueves #visita centro"), H, P, V).e.texto == QStringLiteral("#VISITA centro"));
    VER(dudosa(leer(QStringLiteral("## Calendario\n### Enero 2027 · semana del 04 - 08\nLunes\n    - 2027-01-04 16.00-18.00 Reunión\n"), H).elementos.value(0)) != QString());
    sal << total << " comprobaciones, " << malas << " fallos\n";
    return malas ? 1 : 0;
}
