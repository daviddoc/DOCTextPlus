// La parte de Ayudas que da formato al texto (negrita, listas, casillas…) y la que ofrece qué poner al escribir.
#include "ayudas.h"
#include "preferencias.h"
#include "boveda.h"
#include "texto.h"

#include <QGuiApplication>
#include <QRegularExpression>

using RE = QRegularExpression;

// Cambia el principio de unas líneas; cada extremo de la selección sigue junto a la misma letra.
void Ayudas::cambiarLineas(const QList<listas::Cambio> &cambios)
{
    if (cambios.isEmpty())
        return;
    const int a = desdeSel(), b = hastaSel(), c = cursor();
    const auto sitio = [&](int p) {
        const QTextBlock x = m_doc->findBlock(p);
        return std::pair<int, int>(x.blockNumber(), x.length() - 1 - (p - x.position())); // contando desde el final
    };
    const auto donde = [&](std::pair<int, int> s) {
        const QTextBlock x = m_doc->findBlockByNumber(s.first);
        return x.position() + qMax(0, x.length() - 1 - s.second);
    };
    const auto pa = sitio(a), pb = sitio(b);
    aplicar(cambios, m_junto);
    if (c == a)
        elegir(donde(pb), donde(pa));
    else
        elegir(donde(pa), donde(pb));
    tras();
}

void Ayudas::poner(int desde, int hasta, const QString &texto, int atras)
{
    cambiar(desde, hasta, texto, m_junto);
    const int fin = desde + int(texto.size()) - atras;
    elegir(fin, fin);
    tras();
}

void Ayudas::insertar(const QString &texto, int atras)
{
    if (!m_doc || !m_nota || m_nota->soloLectura())
        return;
    soltarTeclado();
    tras();
    if (!m_otros.isEmpty() && !m_turnando) {
        porCursor([&] { insertar(texto, atras); });
        return;
    }
    poner(desdeSel(), hastaSel(), texto, atras);
}

void Ayudas::deshacer(bool rehacer)
{
    if (!m_nota || m_nota->soloLectura())
        return;
    soltarTeclado();
    cerrarSugerencias();
    if (!m_otros.isEmpty()) { // cada cursor sigue en su sitio
        QTextCursor mio(principal());
        mio.setPosition(cursor());
        if (m_nota->deshacer(rehacer) >= 0)
            elegir(mio.position(), mio.position());
        int mia = 0;
        const auto s = seles(&mia);
        ponerSeles(s, mia);
        return;
    }
    if (const int donde = m_nota->deshacer(rehacer); donde >= 0)
        elegir(donde, donde);
}

void Ayudas::moverCursor(int paso)
{
    if (!m_doc)
        return;
    soltarTeclado(false);
    QTextCursor c(m_doc);
    c.setPosition(cursor());
    c.movePosition(paso < 0 ? QTextCursor::PreviousCharacter : QTextCursor::NextCharacter);
    elegir(c.position(), c.position());
}

void Ayudas::envolver(const QString &marca)
{
    const int a = desdeSel(), n = int(marca.size());
    int b = hastaSel();
    if (b > a && m_doc->characterAt(b - 1) == QChar::ParagraphSeparator)
        --b; // la marca, antes del salto de línea
    const auto hay = [&](int p) {
        for (int i = 0; i < n; ++i)
            if (p + i < 0 || p + i >= m_doc->characterCount() || m_doc->characterAt(p + i) != marca[i])
                return false;
        return true;
    };
    QTextCursor c(m_doc);
    c.setPosition(a);
    c.setPosition(b, QTextCursor::KeepAnchor);
    const QString dentro = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    if (hay(a - n) && hay(b)) { // ya está: se quita
        cambiar(a - n, b + n, dentro);
        elegir(a - n, b - n);
    } else if (dentro.size() > 2 * n && dentro.startsWith(marca) && dentro.endsWith(marca)) {
        cambiar(a, b, dentro.mid(n, dentro.size() - 2 * n));
        elegir(a, b - 2 * n);
    } else {
        cambiar(a, b, marca + dentro + marca);
        elegir(a + n, b + n);
    }
    tras();
}

void Ayudas::insertarContador(int maximo)
{
    if (!editable() || maximo <= 0)
        return;
    unCursor();
    tras();
    const int a = desdeSel(), b = hastaSel();
    const QTextBlock la = m_doc->findBlock(a);
    int desde = la.position() + la.length() - 1, hasta = desde;
    QString cuerpo, antes;
    if (a != b) { // las líneas elegidas, enteras
        QTextBlock lb = m_doc->findBlock(b);
        if (lb.position() == b && lb != la)
            lb = lb.previous();
        desde = la.position();
        hasta = lb.position() + lb.length() - 1;
        QTextCursor c(m_doc);
        c.setPosition(desde);
        c.setPosition(hasta, QTextCursor::KeepAnchor);
        cuerpo = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    } else if (!la.text().trimmed().isEmpty()) {
        antes = QStringLiteral("\n");
    } else {
        desde = la.position();
    }
    const QString cabeza = antes + QStringLiteral("```contador:%1\n").arg(maximo);
    cambiar(desde, hasta, cabeza + cuerpo + QStringLiteral("\n```"));
    const int fin = desde + int(cabeza.size() + cuerpo.size());
    elegir(fin, fin);
    tras();
}

bool Ayudas::formato(const QString &orden)
{
    if (orden == QLatin1String("adjuntar")) {
        emit pedidoAdjunto();
        return true;
    }
    if (!editable())
        return false;
    soltarTeclado();
    tras();
    if (!m_otros.isEmpty() && !m_turnando) {
        static const QStringList enTexto{QStringLiteral("negrita"), QStringLiteral("cursiva"), QStringLiteral("tachado"), QStringLiteral("resaltar"), QStringLiteral("codigo"),
                                         QStringLiteral("mayusculas"), QStringLiteral("minusculas"), QStringLiteral("oracion"), QStringLiteral("camel")},
            enLinea{QStringLiteral("tarea"), QStringLiteral("casilla"), QStringLiteral("vinetas"), QStringLiteral("numerada"), QStringLiteral("cita"), QStringLiteral("seleccionar-linea"),
                    QStringLiteral("duplicar-linea"), QStringLiteral("borrar-linea")};
        const bool linea = enLinea.contains(orden) || orden.startsWith(QLatin1String("titulo"));
        if (linea || enTexto.contains(orden)) {
            porCursor([&] { formato(orden); }, linea);
            return true;
        }
        unCursor(); // las demás ponen una sola cosa
    }
    static const QHash<QString, QString> marcas{{QStringLiteral("negrita"), QStringLiteral("**")}, {QStringLiteral("cursiva"), QStringLiteral("*")}, {QStringLiteral("tachado"), QStringLiteral("~~")},
                                                {QStringLiteral("resaltar"), QStringLiteral("==")}, {QStringLiteral("codigo"), QStringLiteral("`")}};
    if (const QString m = marcas.value(orden); !m.isEmpty()) {
        envolver(m);
        return true;
    }
    const auto es = [&](const char *s) { return orden == QLatin1String(s); };
    const int a = desdeSel();
    int b = hastaSel();
    if ((es("enlace") || es("wikilink")) && b > a && m_doc->characterAt(b - 1) == QChar::ParagraphSeparator)
        --b; // el párrafo entero lleva el salto del final, que no es parte del enlace
    const QTextBlock la = m_doc->findBlock(a);
    int primera = la.blockNumber(), ultima = m_doc->findBlock(b).blockNumber();
    if (ultima > primera && inicio(ultima) == b)
        --ultima;
    const auto linea = lector();
    const QString t = la.text();
    const auto blancos = [](const QString &s) {
        int i = 0;
        while (i < s.size() && s[i].isSpace())
            ++i;
        return i;
    };
    QTextCursor sel(m_doc);
    sel.setPosition(a);
    sel.setPosition(b, QTextCursor::KeepAnchor);
    const QString elegido = sel.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));

    if (orden.startsWith(QLatin1String("titulo"))) {
        const int nivel = orden.back().digitValue();
        static const RE re(QStringLiteral("^(\\s*)(#{1,6})\\s+"));
        QList<listas::Cambio> cambios;
        for (int n = primera; n <= ultima; ++n) {
            const auto m = re.match(linea(n));
            const int nuevo = m.hasMatch() && m.capturedLength(2) == nivel ? 0 : nivel; // si ya es ese, se quita
            cambios.append({n, 0, int(m.capturedLength()), nuevo ? QString(nuevo, QLatin1Char('#')) + QLatin1Char(' ') : QString()});
        }
        cambiarLineas(cambios);
    } else if (es("tarea") || es("casilla")) {
        static const RE re(QStringLiteral("^(\\s*)(?:([-*+]|\\d+[.)])\\s+)?(\\[([ xX])\\]\\s+)?"));
        QList<listas::Cambio> cambios;
        for (int n = primera; n <= ultima; ++n) {
            const auto m = re.match(linea(n));
            const QString v = m.captured(2);
            const bool caja = m.capturedLength(3) > 0 && !v.isEmpty();
            cambios.append({n, 0, int(m.capturedLength()), m.captured(1) + (v.isEmpty() ? QStringLiteral("-") : v) + QLatin1String(caja && m.captured(4) == QLatin1String(" ") ? " [x] " : " [ ] ")});
        }
        cambiarLineas(cambios);
    } else if (es("vinetas") || es("numerada") || es("cita")) {
        static const RE vineta(QStringLiteral("^\\s*[-*+]\\s+(?!\\[[ xX]\\])")), numero(QStringLiteral("^\\s*\\d+[.)]\\s+")), cita(QStringLiteral("^(\\s*)>\\s?")),
            lista(QStringLiteral("^(\\s*)([-*+]\\s+(?:\\[[ xX]\\]\\s+)?|\\d+[.)]\\s+)?"));
        const RE &prueba = es("vinetas") ? vineta : es("numerada") ? numero : cita;
        bool todas = true;
        for (int n = primera; n <= ultima; ++n)
            todas &= prueba.match(linea(n)).hasMatch();
        QList<std::pair<int, int>> cuentas; // nivel y por qué número va
        QList<listas::Cambio> cambios;
        for (int n = primera; n <= ultima; ++n) {
            const QString s = linea(n);
            if (es("cita")) {
                const auto m = cita.match(s);
                if (todas)
                    cambios.append({n, 0, int(m.capturedLength()), m.captured(1)});
                else
                    cambios.append({n, 0, 0, QStringLiteral("> ")});
                continue;
            }
            const int w = listas::columnaInicial(s);
            while (!cuentas.isEmpty() && cuentas.last().first > w)
                cuentas.removeLast();
            if (!cuentas.isEmpty() && cuentas.last().first == w)
                ++cuentas.last().second;
            else
                cuentas.append({w, 1});
            const auto m = lista.match(s);
            cambios.append({n, int(m.capturedLength(1)), int(m.capturedLength()), todas ? QString() : es("vinetas") ? QStringLiteral("- ") : QStringLiteral("%1. ").arg(cuentas.last().second)});
        }
        cambiarLineas(cambios);
    } else if (es("tabla")) {
        insertarTabla();
    } else if (es("bloque")) {
        const QString s = t.left(blancos(t)), resto = t.mid(s.size());
        poner(la.position(), la.position() + int(t.size()), s + QStringLiteral("```\n") + s + resto + QLatin1Char('\n') + s + QStringLiteral("```"), 4 + int(s.size()));
    } else if (es("separador")) {
        const QString s = t.left(blancos(t));
        const bool hay = la.next().isValid();
        poner(la.position(), la.position() + int(t.size()), s + QLatin1String(hay ? "---" : "---\n"), 0);
    } else if (es("wikilink")) {
        poner(a, b, QStringLiteral("[[") + elegido + QStringLiteral("]]"), elegido.isEmpty() ? 2 : 0);
        if (elegido.isEmpty())
            mirarSugerencias(true);
    } else if (es("enlace")) { // [texto](…), o si no hay nada elegido, a una nota
        static const RE url(QStringLiteral("^https?://\\S+$"));
        if (elegido.isEmpty())
            return formato(QStringLiteral("wikilink"));
        if (url.match(elegido).hasMatch())
            poner(a, b, QStringLiteral("[](") + elegido + QLatin1Char(')'), int(elegido.size()) + 3);
        else
            poner(a, b, QLatin1Char('[') + elegido + QStringLiteral("]()"), 1);
    } else if (es("contador")) {
        insertarContador(Preferencias().valor(QStringLiteral("contador-maximo"), 280).toInt());
    } else if (es("etiqueta") || es("arroba") || es("barra")) {
        const QChar s = QLatin1Char(es("etiqueta") ? '#' : es("arroba") ? '@' : '/');
        const QChar previo = a > la.position() ? m_doc->characterAt(a - 1) : QChar(QLatin1Char(' '));
        poner(a, b, previo.isSpace() ? QString(s) : QLatin1Char(' ') + QString(s), 0);
        mirarSugerencias(true);
    } else if (es("llamada") || es("llamada-plegada")) {
        static const RE vacia(QStringLiteral("^[ \\t]*(?:>[ \\t]*)*$"));
        if (vacia.match(t).hasMatch())
            poner(la.position() + int(t.size()), la.position() + int(t.size()), QStringLiteral("@"), 0);
        else // debajo de lo que haya
            poner(la.position() + int(t.size()), la.position() + int(t.size()), QStringLiteral("\n@"), 0);
        mirarSugerencias(true);
        m_plegada = es("llamada-plegada");
    } else if (es("seleccionar-linea")) {
        const QTextBlock lb = m_doc->findBlockByNumber(ultima);
        elegir(la.position(), qMin(lb.position() + lb.length(), m_doc->characterCount() - 1));
    } else if (es("duplicar-linea")) {
        QStringList s;
        for (int n = primera; n <= ultima; ++n)
            s += linea(n);
        const QTextBlock lb = m_doc->findBlockByNumber(ultima);
        const QString copia = QLatin1Char('\n') + s.join(QLatin1Char('\n'));
        const int fin = lb.position() + lb.length() - 1, mueve = int(copia.size());
        cambiar(fin, fin, copia, m_junto);
        elegir(a + mueve, b + mueve);
        tras();
    } else if (es("borrar-linea")) {
        const QTextBlock lb = m_doc->findBlockByNumber(ultima);
        int desde = la.position(), hasta = lb.position() + lb.length();
        if (hasta > m_doc->characterCount() - 1) { // la última: se va con el salto de antes
            hasta = m_doc->characterCount() - 1;
            desde = qMax(0, desde - 1);
        }
        cambiar(desde, hasta, QString(), m_junto);
        const int queda = qMin(desde, m_doc->characterCount() - 1);
        elegir(queda, queda);
        tras();
    } else if (es("mayusculas") || es("minusculas") || es("oracion") || es("camel")) {
        int x = a, y = b;
        if (a == b) { // sin selección, la palabra del cursor
            const auto letra = [&](int p) { return p >= la.position() && p < la.position() + t.size() && m_doc->characterAt(p).isLetterOrNumber(); };
            while (letra(x - 1))
                --x;
            while (letra(y))
                ++y;
            if (x == y)
                return true;
        }
        sel.setPosition(x);
        sel.setPosition(y, QTextCursor::KeepAnchor);
        const QString viejo = sel.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')), nuevo = cambiarLetras(viejo, orden);
        cambiar(x, y, nuevo, m_junto);
        if (a == b)
            elegir(qMin(a, x + int(nuevo.size())), qMin(a, x + int(nuevo.size())));
        else
            elegir(x, x + int(nuevo.size()));
        tras();
    } else {
        return false;
    }
    return true;
}

// ---------- Qué poner ----------

void Ayudas::cerrarSugerencias()
{
    m_plegada = false;
    m_sugDesde = -1;
    m_elegibles.clear();
    if (m_sugerencias.cuantas())
        m_sugerencias.poner({});
    if (m_sugiriendo) {
        m_sugiriendo = false;
        emit cambioSugerencias();
    }
}

void Ayudas::mirarSugerencias(bool pedido)
{
    if (!m_fuente || !m_doc || !editable() || !m_editor->hasActiveFocus() || desdeSel() != hastaSel() || !m_otros.isEmpty()) {
        cerrarSugerencias();
        return;
    }
    const QTextBlock l = m_doc->findBlock(cursor());
    const int c = cursor() - l.position();
    // En el móvil, la palabra a medias todavía no es parte del texto.
    const QString a_medias = m_editor->property("preeditText").toString();
    if (pedido)
        m_callado = -1;
    if (enCodigoLinea(l)) {
        cerrarSugerencias();
        return;
    }
    Contexto x;
    x.antes = l.text().left(c) + a_medias;
    x.despues = c < l.text().size() ? l.text().at(c) : QChar();
    x.pedido = pedido || m_sugiriendo;
    x.fecha = m_fecha;
    const Sugerencias s = m_fuente->sugerencias(x, m_nota->ruta(), m_doc);
    const int desde = l.position() + s.desde;
    if (s.lista.isEmpty() || s.desde > c + a_medias.size() || desde == m_callado) {
        if (desde != m_callado && !s.lista.isEmpty())
            m_callado = -1;
        cerrarSugerencias();
        return;
    }
    m_callado = -1;
    m_sugDesde = desde;
    m_elegibles = s.lista;
    QList<Fila> filas;
    for (const Sugerencia &g : s.lista)
        filas.append({g.titulo, g.detalle, g.tipo});
    m_sugerencias.poner(std::move(filas));
    m_sugiriendo = true;
    m_marcada = 0;
    QRectF r;
    QMetaObject::invokeMethod(m_editor, "positionToRectangle", Q_RETURN_ARG(QRectF, r), Q_ARG(int, qMin(desde, cursor())));
    m_lugar = r;
    emit cambioSugerencias();
}

void Ayudas::moverSugerencia(int a)
{
    a = qBound(0, a, int(m_elegibles.size()) - 1);
    if (a != m_marcada) {
        m_marcada = a;
        emit cambioSugerencias();
    }
}

void Ayudas::elegirSugerencia(int cual)
{
    if (cual < 0 || cual >= m_elegibles.size())
        return;
    Sugerencia s = m_elegibles[cual];
    if (m_plegada && s.tipo == QLatin1String("llamada"))
        s.texto.replace(s.texto.indexOf(QLatin1Char(']')), 1, QStringLiteral("]-"));
    const int desde = m_sugDesde;
    m_tecleado = false;
    soltarTeclado(); // la palabra a medias pasa al texto
    m_tecleado = false;
    tras();
    cerrarSugerencias();
    const int hasta = cursor();
    if (hasta < desde)
        return;
    if (!s.accion.isEmpty()) {
        cambiar(desde, hasta, {});
        elegir(desde, desde);
        m_junto = true; // se deshace de una vez
        formato(s.accion);
        m_junto = false;
        return;
    }
    const bool cerrado = s.cierra && m_doc->characterAt(hasta) == QLatin1Char(']') && m_doc->characterAt(hasta + 1) == QLatin1Char(']');
    poner(desde, hasta, s.texto + QLatin1String(s.cierra && !cerrado ? "]]" : ""), s.atras);
    if (cerrado)
        elegir(cursor() + 2, cursor() + 2);
}

// «#» con una nota marcada en la lista de «[[»: se queda con ella y enseña sus títulos.
bool Ayudas::titulosDeMarcada()
{
    if (m_marcada >= m_elegibles.size() || m_elegibles[m_marcada].tipo != QLatin1String("nota"))
        return false;
    const Sugerencia s = m_elegibles[m_marcada];
    const int desde = m_sugDesde;
    const QString escrito = m_doc->findBlock(desde).text().mid(desde - m_doc->findBlock(desde).position(), cursor() - desde) + m_editor->property("preeditText").toString();
    // «#» también puede ser parte del nombre de una nota.
    for (const Sugerencia &x : std::as_const(m_elegibles))
        if (x.tipo == QLatin1String("nota") && sinTildes(x.texto).startsWith(sinTildes(escrito) + QLatin1Char('#')))
            return false;
    if (escrito.trimmed().isEmpty())
        return false;
    soltarTeclado();
    tras();
    cerrarSugerencias();
    poner(desde, cursor(), s.texto + QLatin1Char('#'), 0);
    mirarSugerencias(true);
    return true;
}

// Las teclas que son de la lista mientras está a la vista.
bool Ayudas::teclaDeSugerencias(int tecla)
{
    constexpr int Pagina = 7;
    switch (tecla) {
    case Qt::Key_Down: moverSugerencia(m_marcada + 1); return true;
    case Qt::Key_Up: moverSugerencia(m_marcada - 1); return true;
    case Qt::Key_PageDown: moverSugerencia(m_marcada + Pagina); return true;
    case Qt::Key_PageUp: moverSugerencia(m_marcada - Pagina); return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Tab: elegirSugerencia(m_marcada); return true;
    case Qt::Key_Escape:
        m_callado = m_sugDesde; // no vuelve a salir para esto mismo
        cerrarSugerencias();
        return true;
    default: return false;
    }
}
