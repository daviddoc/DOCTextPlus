#pragma once

#include "exportar_dentro.h"

#include <QFile>
#include <QHash>
#include <QMimeDatabase>

namespace exportar {

// De los trozos, cada uno con lo que lleva alrededor, a listas y citas unas dentro de otras.
class Html
{
public:
    struct Modo { // un libro tiene sus reglas; sin nada, una página suelta
        bool libro = false;
        Lleva lleva;
        std::function<QString()> id;                       // el del título que toca
        std::function<QString(const QString &)> foto;      // la guarda aparte y dice cómo se llama; vacío si no se puede
    };
    Html(QIODevice &s, const Opciones &o) : Html(s, o, Modo()) {}
    Html(QIODevice &s, const Opciones &o, Modo modo) : m_s(s), m_o(o), m_modo(std::move(modo))
    {
        if (!m_modo.lleva)
            m_modo.lleva = [](const QString &d) { return d.startsWith(QLatin1Char('#')) ? QLatin1Char('#') + ancla(d.section(QLatin1Char('#'), -1)) : QString(); };
    }

    // Lo de dentro de la página: esos trozos.
    void cuerpo(const QList<Bloque> &b, qsizetype desde, qsizetype hasta)
    {
        for (qsizetype i = desde; i < hasta && !cancelado(m_o); ++i) {
            capas(b[i]);
            trozo(b[i]);
        }
        cerrarHasta(0);
    }
    static bool ponerTitulo(const QList<Bloque> &b, const Opciones &o) { return o.conTitulo && !o.titulo.isEmpty() && (b.isEmpty() || b.first().tipo != Bloque::Titulo || b.first().nivel != 1); }

private:
    struct Abierta {
        bool lista, numerada;
        int id;
        int numero;
        bool cita;
    };
    void poner(const QString &s) { m_s.write(s.toUtf8()); }
    void cerrarHasta(qsizetype n)
    {
        while (m_abiertas.size() > n) {
            const Abierta a = m_abiertas.takeLast();
            poner(a.cita ? QStringLiteral("</blockquote>\n") : !a.lista ? QStringLiteral("</div>\n") : a.numerada ? QStringLiteral("</li>\n</ol>\n") : QStringLiteral("</li>\n</ul>\n"));
        }
    }
    void capas(const Bloque &b)
    {
        const bool punto = !b.marca.isEmpty() || b.casilla >= 0;
        qsizetype suyo = -1; // la lista de la que es el punto
        for (qsizetype i = b.capas.size() - 1; punto && suyo < 0 && i >= 0; --i)
            if (!b.capas[i].id)
                suyo = i;
        qsizetype n = 0;
        while (n < m_abiertas.size() && n < b.capas.size() && n != suyo && m_abiertas[n].id == b.capas[n].id && (b.capas[n].id || m_abiertas[n].numerada == (b.capas[n].ancho == 30)))
            ++n;
        const int numero = b.marca.isEmpty() ? 0 : b.marca.left(b.marca.size() - 1).toInt();
        const QString li = b.casilla < 0 ? QStringLiteral("<li>")
            : m_modo.libro ? QStringLiteral("<li class=\"tarea%1\"><span class=\"casilla\">%2</span>").arg(b.casilla ? QStringLiteral(" hecha") : QString(), b.casilla ? QStringLiteral("☑") : QStringLiteral("☐")) : QStringLiteral("<li class=\"tarea%1\"><input type=\"checkbox\" disabled%2>").arg(b.casilla ? QStringLiteral(" hecha") : QString(), b.casilla ? QStringLiteral(" checked") : QString());
        if (n == suyo && n < m_abiertas.size() && m_abiertas[n].lista && m_abiertas[n].numerada == (b.capas[n].ancho == 30) && (!m_abiertas[n].numerada || numero == m_abiertas[n].numero + 1)) {
            cerrarHasta(n + 1);
            poner(QStringLiteral("</li>\n") + li);
            m_abiertas[n].numero = numero;
            ++n;
        } else {
            cerrarHasta(n);
        }
        for (; n < b.capas.size(); ++n) {
            const Capa &c = b.capas[n];
            const bool numerada = !c.id && c.ancho == 30;
            if (c.id)
                poner(c.fondo ? QStringLiteral("<div class=\"llamada\" style=\"border-left-color:%1;background-color:%2\">\n").arg(c.color.name(), sobreBlanco(c.color).name())
                              : b.tipo == Bloque::Nota ? QStringLiteral("<div class=\"incrustada\">\n") : b.tipo == Bloque::Propiedad ? QStringLiteral("<div class=\"propiedades\">\n") : QStringLiteral("<blockquote>\n"));
            else
                poner((numerada ? numero > 1 && n == suyo ? QStringLiteral("<ol start=\"%1\">\n").arg(numero) : QStringLiteral("<ol>\n") : QStringLiteral("<ul>\n")) + (n == suyo ? li : QStringLiteral("<li>")));
            m_abiertas += Abierta{!c.id, numerada, c.id, n == suyo ? numero : 0, c.id && !c.fondo && b.tipo != Bloque::Nota && b.tipo != Bloque::Propiedad};
        }
    }
    static QColor sobreBlanco(const QColor &c) { return QColor(255 - (255 - c.red()) / 10, 255 - (255 - c.green()) / 10, 255 - (255 - c.blue()) / 10); }
    void trozo(const Bloque &b)
    {
        QString h = sinPropios(b.html, m_modo.lleva);
        if (m_modo.libro)
            h.replace(QLatin1String("&nbsp;"), QLatin1String("&#160;"));
        switch (b.tipo) {
        case Bloque::Texto:
        case Bloque::Propiedad:
            poner(QStringLiteral("<p>") + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Titulo: {
            QString id = m_modo.id ? m_modo.id() : ancla(b.plano);
            if (const int n = m_ids[id]++; n > 0)
                id += QStringLiteral("-%1").arg(n + 1);
            poner(QStringLiteral("<h%1 id=\"%2\">%3</h%1>\n").arg(QString::number(b.nivel), id.toHtmlEscaped(), h));
            break;
        }
        case Bloque::Codigo:
            if (b.nivel & 1)
                poner((b.cuenta.isEmpty() ? QString() : QStringLiteral("<div class=\"cuenta\">%1</div>").arg(b.cuenta)) + QStringLiteral("<pre><code>"));
            poner(h + (b.nivel & 2 ? QStringLiteral("</code></pre>\n") : QStringLiteral("\n")));
            break;
        case Bloque::Fila: {
            if (b.nivel == 0)
                poner(QStringLiteral("<div class=\"tabla\"><table>\n<thead>\n"));
            QString f = QStringLiteral("<tr>");
            const QString t = b.nivel ? QStringLiteral("td") : QStringLiteral("th");
            for (int i = 0; i < b.tabla->lados.size(); ++i) {
                const QString &l = b.tabla->lados[i];
                f += QLatin1Char('<') + t + (l == QLatin1String("left") ? QString() : QStringLiteral(" style=\"text-align:%1\"").arg(l)) + QLatin1Char('>') + sinPropios(b.celdas.value(i), m_modo.lleva) + QStringLiteral("</") + t + QLatin1Char('>');
            }
            poner(f + QStringLiteral("</tr>\n") + (b.nivel ? QString() : QStringLiteral("</thead>\n<tbody>\n")));
            if (b.nivel == b.tabla->filas - 1)
                poner(QStringLiteral("</tbody>\n</table></div>\n"));
            break;
        }
        case Bloque::Raya:
            poner(QStringLiteral("<hr/>\n"));
            break;
        case Bloque::Imagen: {
            const QString nombre = b.html.section(QLatin1Char('/'), -1);
            if (m_modo.foto) {
                const QString f = m_modo.foto(b.html);
                poner(f.isEmpty() ? QStringLiteral("<p class=\"falta\">No se puede enseñar «%1»</p>\n").arg(nombre.toHtmlEscaped())
                                  : QStringLiteral("<p><img alt=\"%1\"%2 src=\"%3\"/></p>\n").arg(nombre.toHtmlEscaped(), b.nivel > 0 ? QStringLiteral(" style=\"width:%1px\"").arg(b.nivel) : QString(), f));
                break;
            }
            QFile f(b.html);
            if (!f.open(QIODevice::ReadOnly)) {
                poner(QStringLiteral("<p class=\"falta\">No se puede leer «%1»</p>\n").arg(nombre.toHtmlEscaped()));
                break;
            }
            poner(QStringLiteral("<p><img alt=\"%1\"%2 src=\"data:%3;base64,").arg(nombre.toHtmlEscaped(), b.nivel > 0 ? QStringLiteral(" width=\"%1\"").arg(b.nivel) : QString(), QMimeDatabase().mimeTypeForFile(b.html, QMimeDatabase::MatchExtension).name()));
            while (!f.atEnd()) // de tres en tres: así los trozos encajan
                m_s.write(f.read(3 * 64 * 1024).toBase64());
            poner(QStringLiteral("\"></p>\n"));
            break;
        }
        case Bloque::Falta:
            poner(QStringLiteral("<p class=\"falta\">") + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Llamada:
            poner(QStringLiteral("<p class=\"titulo\"%1>").arg(b.capas.isEmpty() ? QString() : QStringLiteral(" style=\"color:%1\"").arg(b.capas.last().color.darker(125).name())) + h + QStringLiteral("</p>\n"));
            break;
        case Bloque::Nota:
            poner(QStringLiteral("<p class=\"cabecera\">") + h + QStringLiteral("</p>\n"));
            break;
        }
    }

    QIODevice &m_s;
    const Opciones &m_o;
    Modo m_modo;
    QList<Abierta> m_abiertas;
    QHash<QString, int> m_ids;
};

} // namespace exportar
