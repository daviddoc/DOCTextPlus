// Las tablas de procesos. Sin argumentos, pasa las pruebas; con un archivo de casos (JSON), compara con el motor de DOCText.
#include "procesos.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

using namespace procesos;
static int total = 0, malas = 0;
static QTextStream sal(stdout);
#define VER(c) do { ++total; if (!(c)) { ++malas; sal << "MAL " << __LINE__ << ": " << #c << "\n"; } } while (false)

static Estado estado(const QString &s) { return s == "done" ? Hecho : s == "na" ? NoAplica : Pendiente; }

static int comparar(const QString &archivo)
{
    QFile f(archivo);
    if (!f.open(QIODevice::ReadOnly))
        return 2;
    static const char *const clases[] = {"header", "md", "value", "process", "sub", "step", "rota"};
    static const char *const cols[] = {"data", "gap", "legend", "desc"};
    static const char *const estados[] = {"none", "pending", "done", "na", "value"};
    const auto igual = [&](const QString &que, const QString &esperado, const QString &sale) {
        ++total;
        if (esperado != sale && ++malas <= 25)
            sal << "MAL " << que << "\n  JS : " << esperado.left(400) << "\n  C++: " << sale.left(400) << "\n";
    };
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject c = v.toObject();
        const Documento d = leer(c["texto"].toString());
        QJsonArray ts;
        for (const Tabla &t : d.tablas) {
            QJsonArray filas, columnas, ents, est;
            for (int i = 0; i < t.filas.size(); ++i) {
                const Renglon &r = t.filas[i];
                filas.append(QString("%1|%2|%3|%4|%5").arg(clases[r.clase], r.codigo, r.desc, r.nombre).arg(r.dep));
                QString s;
                for (int j = 0; r.clase != Rota && j < t.cols.size(); ++j)
                    s += QString(estados[t.estado(i, j)]).left(2);
                est.append(s);
            }
            for (const Columna &x : t.cols)
                columnas.append(QString("%1|%2|%3").arg(cols[x.clase], x.nombre).arg(x.ancho));
            for (const Entidad &e : t.entidades) {
                QString s = QString("%1|%2|%3|").arg(e.col).arg(e.nombre, e.etiqueta);
                for (int x : e.extras)
                    s += QString::number(x) + ',';
                int tt = -1, cc = -1;
                const bool hay = hallarEtiqueta(d, e.etiqueta, &tt, &cc);
                ents.append(s + QString("|%1.%2").arg(hay ? tt : -1).arg(hay ? cc : -1));
            }
            ts.append(QJsonObject{{"t", t.titulo}, {"act", t.actividades}, {"ancho", t.ancho}, {"filas", filas}, {"cols", columnas}, {"ents", ents}, {"est", est}});
        }
        igual("tablas", QJsonDocument(c["tablas"].toArray()).toJson(QJsonDocument::Compact), QJsonDocument(ts).toJson(QJsonDocument::Compact));
        QStringList av;
        for (const auto &a : avisos(d))
            av += QString::number(a.first) + a.second;
        igual("avisos", c["avisos"].toString(), av.join('\n'));
        for (const QJsonValue &x : c["cambios"].toArray()) {
            const QJsonObject o = x.toObject();
            const int t = o["t"].toInt();
            Resultado r;
            if (o["que"] == "varias") {
                QList<Cambio> l;
                for (const QJsonValue &y : o["lista"].toArray())
                    l.append({y["r"].toInt(), y["c"].toInt(), estado(y["state"].toString())});
                r = marcar(d, t, l);
            } else if (const QString q = o["que"].toString(); q == "centro" || q == "actividad") {
                r = (q == "centro" ? nuevoCentro : nuevaActividad)(d, o["et"].toString(), {o["vs"][0].toString()}, o["at"].toInt());
            } else if (q == "ponente") {
                r = nuevoPonente(d, t, o["c"].toInt());
            } else if (q == "quitarCol") {
                r = quitarColumna(d, t, o["c"].toInt());
            } else if (q == "moverCol") {
                r = moverEntidad(d, t, o["c"].toInt(), o["at"].toInt());
            } else if (q == "nombrar") {
                r = renombrarEntidad(d, t, o["c"].toInt(), o["n"].toString());
            } else if (q == "hueco") {
                r = ponerHueco(d, t, o["at"].toInt());
            } else if (q == "sinHueco") {
                r = quitarHueco(d, t, o["at"].toInt());
            } else if (q == "paso") {
                r = nuevoPaso(d, t, o["r"].toInt(), o["cod"].toString(), o["de"].toString());
            } else if (q == "raya") {
                r = nuevaRaya(d, t, o["r"].toInt(), o["p"].toBool(), o["n"].toString());
            } else if (q == "sinFila") {
                r = quitarFila(d, t, o["r"].toInt());
            } else if (q == "moverFila") {
                r = moverFila(d, t, o["r"].toInt(), o["b"].toInt());
            } else if (q == "editar") {
                r = editarFila(d, t, o["r"].toInt(), o["cod"].toString(), o["de"].toString());
            } else if (q == "vaciar") {
                QList<int> l;
                for (const QJsonValue &y : o["l"].toArray())
                    l += y.toInt();
                r = vaciar(d, t, l);
            } else if (o["que"] == "estado") {
                r = ponerEstado(d, t, o["r"].toInt(), o["c"].toInt(), estado(o["v"].toString()));
            } else {
                r = ponerTexto(d, t, o["r"].toInt(), o["c"].toInt(), o["v"].toString());
            }
            igual("cambio " + o["que"].toString() + ' ' + o["v"].toString(), o["error"].toBool() ? "error" : o["texto"].toString(), r.error.isEmpty() ? r.texto : "error");
        }
    }
    sal << total << " comparaciones, " << malas << " distintas\n";
    return malas ? 1 : 0;
}

int main(int n, char **a)
{
    if (n > 1)
        return comparar(QString::fromLocal8Bit(a[1]));
    const QString X = QStringLiteral(
        "# ▒ ACTIVIDADES ▒▒▒\n\n"
        "| ROBLE    |          | OLMO     | ░░░ | CENTRO   |                    |\n"
        "| -------- | -------- | -------- | --- | -------- | ------------------ |\n"
        "| cur      |          | sem      | ░░░ | TIPO     |                    |\n"
        "| RADIO··· |          | HUERTO·· | ░░░ | TÍTULO   |                    |\n"
        "| ──────── |          | ──────── | ░░░ | ──────── | ==CIERRE==         |\n"
        "| FIR_ORIG |          | ████████ | ░░░ | FIR_ORIG | Firmado            |\n"
        "| 'MEMORIA |          | ▒▒▒▒▒▒▒▒ | ░░░ | 'MEMORIA | Recibida memoria   |\n"
        "| ──────── | ──────── | ──────── | ░░░ | ──────── | ==PONENTES==       |\n"
        "| Marta    | Ponente  | Ponente  | ░░░ | Ponente  | Nombre             |\n"
        "| Domíngue | Ponente  | Ponente  | ░░░ | Ponente  | Apellido           |\n"
        "|   8h 60€ |   300,00 |   8h 60€ | ░░░ |   8h 60€ | Importe enseñanzas |\n");
    VER(esProcesos(X) && !esProcesos(QStringLiteral("| a | b |\n| --- | --- |\n| 1 | 2 |\n")));
    const Documento d = leer(X);
    VER(d.tablas.size() == 1 && avisos(d).isEmpty());
    const Tabla &t = d.tablas[0];
    VER(t.actividades && t.entidades.size() == 2 && t.entidades[0].extras == QList<int>{1} && t.nombre(t.entidades[0]) == QStringLiteral("ROBLE·cur·RADIO"));
    VER(t.entidades[0].etiqueta == QStringLiteral("#-ROBLE·cur·RADIO···"));
    VER(t.estado(5, 0) == Pendiente && t.estado(5, 1) == Nada && t.estado(5, 2) == Hecho && t.estado(6, 2) == NoAplica && t.filas[6].dep);
    VER(t.ponente(0) == QStringLiteral("Marta Domíngue") && t.ponente(1).isEmpty() && t.bloques().size() == 2);
    VER(t.tipo(10) == Ensenanza && !t.cerrada(10, 0) && t.cerrada(10, 1) && t.tipo(5) == Casilla && t.tipo(8) == Texto);
    Resultado r = marcar(d, 0, {{5, 0, Hecho}, {5, 1, Hecho}, {6, 0, NoAplica}, {10, 1, Hecho}});
    VER(r.error.isEmpty() && r.texto == QString(X).replace(QStringLiteral("| FIR_ORIG |          |"), QStringLiteral("| ████████ |          |")).replace(QStringLiteral("| 'MEMORIA |          |"), QStringLiteral("| ▒▒▒▒▒▒▒▒ |          |")));
    r = marcar(leer(r.texto), 0, {{5, 0, Pendiente}, {6, 0, Pendiente}});
    VER(r.texto == X);
    r = ponerTexto(d, 0, 10, 0, QStringLiteral("480,00"));
    VER(r.texto.contains(QStringLiteral("|   480,00 |   300,00 |")) && !ponerTexto(d, 0, 10, 0, QStringLiteral("123456789")).error.isEmpty());
    Horas h;
    VER(leerHoras(QStringLiteral("2,5h 60€"), &h) && importeDe(h) == QLatin1String("150,00") && escribirHoras(h, 8) == QStringLiteral("2,5h 60€") && escribirHoras({12.5, 60}, 8) == QStringLiteral("12,5 60€"));
    { // Los gastos: la suma, mientras nadie los escriba a mano.
        const QString G = QString(X) + QStringLiteral(
            "| DESP▒▒▒▒ | DESP▒▒▒▒ | DESP▒▒▒▒ | ░░░ | DESP▒▒▒▒ | Importe desplazamientos |\n"
            "| €_REFORA | €_REFORA | €_REFORA | ░░░ | €_REFORA | Gastos en REFORACEN |\n");
        QString s = G, aviso;
        const auto pon = [&](int f, int c, const QString &v) {
            const Documento a = leer(s);
            aviso.clear();
            s = conGastos(a, 0, v == QLatin1String("n") ? ponerEstado(a, 0, f, c, NoAplica) : v == QLatin1String("p") ? ponerEstado(a, 0, f, c, Pendiente) : ponerTexto(a, 0, f, c, v), &aviso).texto;
        };
        const auto gasto = [&](int c) { return leer(s).tablas[0].filas[12].celdas[c].trimmed(); };
        const QString pide = QStringLiteral("€_REFORA"), nada = QStringLiteral("▒▒▒▒▒▒▒▒");
        VER(filaDeGastos(leer(s).tablas[0]) == 12 && filaDeGastos(t) == -1);
        pon(10, 0, QStringLiteral("300,00"));
        VER(gasto(0) == pide); // falta el desplazamiento
        pon(11, 0, QStringLiteral("5,72"));
        VER(gasto(0) == QLatin1String("305,72") && gasto(1) == pide && gasto(2) == pide);
        pon(11, 0, QStringLiteral("n"));
        VER(gasto(0) == QLatin1String("300,00"));
        pon(10, 0, QStringLiteral("8h 60€")); // otra vez previsto
        VER(gasto(0) == pide);
        pon(10, 0, QStringLiteral("n"));
        VER(gasto(0) == nada);
        pon(10, 0, QStringLiteral("245,00"));
        VER(gasto(0) == QLatin1String("245,00"));
        pon(12, 0, QStringLiteral("180,00")); // a mano
        VER(gasto(0) == QLatin1String("180,00"));
        pon(11, 0, QStringLiteral("65,00"));
        VER(gasto(0) == QLatin1String("180,00") && aviso.contains(QLatin1String("310,00")) && sumaDeGastos(leer(s).tablas[0], 0) == QLatin1String("310,00"));
        pon(12, 0, QStringLiteral("310,00")); // y vuelve a la suma
        pon(11, 0, QStringLiteral("70,00"));
        VER(gasto(0) == QLatin1String("315,00") && aviso.isEmpty());
        pon(11, 1, QStringLiteral("10,00")); // el otro ponente, lo suyo
        VER(gasto(1) == QLatin1String("310,00") && gasto(0) == QLatin1String("315,00"));
    }
    int tt = 0, cc = 0;
    VER(hallarEtiqueta(d, QStringLiteral("#-olmo·sem·huerto"), &tt, &cc) && cc == 2 && !hallarEtiqueta(d, QStringLiteral("#-OLMO------"), &tt, &cc));
    sal << total << " comprobaciones, " << malas << " fallos\n";
    return malas ? 1 : 0;
}
