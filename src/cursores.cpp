// La parte de Ayudas que lleva varios cursores a la vez, los apartados y las órdenes que cambian líneas enteras.
#include <QStyleHints>
#include "ayudas.h"
#include "indice.h"
#include "ordenes.h"
#include "tema.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QTextLayout>

#include <algorithm>


// ---------- Cuáles hay ----------

QList<Ayudas::Sel> Ayudas::seles(int *mia) const
{
    const int a = desdeSel(), b = hastaSel(), c = cursor();
    const Sel suya{c == a ? b : a, c};
    QList<Sel> s{suya};
    for (const QTextCursor &x : m_otros)
        if (!x.isNull())
            s.append({x.anchor(), x.position()});
    std::sort(s.begin(), s.end(), [](const Sel &x, const Sel &y) { return x.desde() != y.desde() ? x.desde() < y.desde() : x.hasta() < y.hasta(); });
    if (mia)
        *mia = int(std::find_if(s.cbegin(), s.cend(), [&](const Sel &x) { return x.ancla == suya.ancla && x.cursor == suya.cursor; }) - s.cbegin());
    return s;
}

void Ayudas::ponerSeles(QList<Sel> s, int mia)
{
    QTextDocument *d = principal();
    if (!d || s.isEmpty())
        return;
    const int tope = d->characterCount() - 1;
    for (Sel &x : s)
        x = {qBound(0, x.ancla, tope), qBound(0, x.cursor, tope)};
    Sel suya = s.value(mia, s.first());
    std::sort(s.begin(), s.end(), [](const Sel &x, const Sel &y) { return x.desde() != y.desde() ? x.desde() < y.desde() : x.hasta() < y.hasta(); });
    // Los que se pisan se juntan.
    QList<Sel> r;
    for (const Sel &x : std::as_const(s)) {
        if (!r.isEmpty() && (x.desde() < r.last().hasta() || (x.desde() == r.last().hasta() && (x.ancla == x.cursor || r.last().ancla == r.last().cursor)))) {
            const Sel antes = r.last();
            const int a = antes.desde(), b = qMax(antes.hasta(), x.hasta());
            r.last() = antes.cursor < antes.ancla ? Sel{b, a} : Sel{a, b};
            if ((suya.ancla == x.ancla && suya.cursor == x.cursor) || (suya.ancla == antes.ancla && suya.cursor == antes.cursor))
                suya = r.last();
        } else {
            r.append(x);
        }
    }
    const auto cuantos = m_otros.size();
    m_otros.clear();
    bool quitada = false;
    for (const Sel &x : std::as_const(r)) {
        if (!quitada && x.ancla == suya.ancla && x.cursor == suya.cursor) {
            quitada = true;
            continue;
        }
        QTextCursor c(d);
        c.setPosition(x.ancla);
        c.setPosition(x.cursor, QTextCursor::KeepAnchor);
        m_otros.append(c);
    }
    elegir(suya.ancla, suya.cursor);
    if (m_otros.isEmpty()) {
        m_colOtros = -1;
        m_parpadeo.stop();
    } else {
        if (!m_parpadeo.isActive()) {
            disconnect(&m_parpadeo, nullptr, this, nullptr);
            connect(&m_parpadeo, &QTimer::timeout, this, [this] {
                const bool parpadea = Tema::actual()->cursorParpadeo() && QGuiApplication::styleHints()->cursorFlashTime() > 0;
                encender(!parpadea || !m_parpadea);
            });
        }
        encender(true);
        m_parpadeo.start(qMax(300, QGuiApplication::styleHints()->cursorFlashTime() / 2));
        cerrarSugerencias();
    }
    polish();
    if (cuantos != m_otros.size())
        emit cambioCursores();
}

void Ayudas::unCursor()
{
    if (m_otros.isEmpty())
        return;
    m_otros.clear();
    m_colOtros = m_pasosOtros = -1;
    m_parpadeo.stop();
    polish();
    emit cambioCursores();
}

bool Ayudas::anadirCursor(int sentido)
{
    if (!m_doc || !m_nota || m_nota->soloLectura())
        return false;
    soltarTeclado();
    tras();
    int mia = 0;
    QList<Sel> s = seles(&mia);
    const auto columna = [&](int p) { return p - m_doc->findBlock(p).position(); };
    if (m_otros.isEmpty())
        m_colOtros = columna(cursor());
    QTextBlock b = m_doc->findBlock(sentido < 0 ? s.first().cursor : s.last().cursor);
    do
        b = sentido < 0 ? b.previous() : b.next();
    while (b.isValid() && !b.isVisible());
    if (!b.isValid())
        return false;
    const int p = b.position() + qMin(qMax(0, m_colOtros), b.length() - 1), col = m_colOtros;
    s.append({p, p});
    ponerSeles(s, int(s.size()) - 1);
    m_colOtros = col;
    return true;
}

bool Ayudas::siguienteAparicion()
{
    if (!m_doc)
        return false;
    soltarTeclado();
    tras();
    int mia = 0;
    QList<Sel> s = seles(&mia);
    if (std::any_of(s.cbegin(), s.cend(), [](const Sel &x) { return x.ancla == x.cursor; })) { // primero, las palabras
        bool hay = false;
        for (Sel &x : s) {
            if (x.ancla != x.cursor)
                continue;
            QTextCursor c(m_doc);
            c.setPosition(x.cursor);
            const auto letra = [&](int p) { return p >= 0 && (m_doc->characterAt(p).isLetterOrNumber() || m_doc->characterAt(p) == QLatin1Char('_')); };
            int a = x.cursor, b = a;
            while (letra(a - 1))
                --a;
            while (letra(b))
                ++b;
            hay |= a != b;
            x = {a, b};
        }
        if (hay)
            ponerSeles(s, mia);
        return hay;
    }
    const QString t = m_nota->texto();
    const auto de = [&](const Sel &x) { return QStringView(t).mid(x.desde(), x.hasta() - x.desde()); };
    const QString busco = de(s[mia]).toString();
    if (std::any_of(s.cbegin(), s.cend(), [&](const Sel &x) { return de(x) != busco; }))
        return false;
    const auto libre = [&](qsizetype p) { return std::none_of(s.cbegin(), s.cend(), [&](const Sel &x) { return p < x.hasta() && p + busco.size() > x.desde(); }); };
    qsizetype p = s[mia].hasta();
    for (int vuelta = 0; vuelta < 2; ++vuelta, p = 0)
        while ((p = t.indexOf(busco, p)) >= 0) {
            if (libre(p)) {
                s.append({int(p), int(p + busco.size())});
                ponerSeles(s, int(s.size()) - 1);
                return true;
            }
            p += 1;
        }
    return false;
}

int Ayudas::todasLasApariciones()
{
    if (!m_doc)
        return 0;
    if (desdeSel() == hastaSel() && (unCursor(), !siguienteAparicion()))
        return 0;
    const QString t = m_nota->texto(), busco = t.mid(desdeSel(), hastaSel() - desdeSel());
    const int aqui = desdeSel();
    QList<Sel> s;
    int mia = 0;
    for (qsizetype p = 0; (p = t.indexOf(busco, p)) >= 0 && s.size() < 2000; p += busco.size()) {
        if (p == aqui)
            mia = int(s.size());
        s.append({int(p), int(p + busco.size())});
    }
    ponerSeles(s, mia);
    return cursores();
}

QString Ayudas::elegido() const
{
    if (!m_doc)
        return {};
    const QString t = m_nota->texto();
    QStringList r;
    for (const Sel &x : seles())
        if (x.ancla != x.cursor)
            r += t.mid(x.desde(), x.hasta() - x.desde());
    return r.join(QLatin1Char('\n'));
}

void Ayudas::copiarElegido(bool cortar)
{
    const QString t = elegido();
    if (t.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(t);
    if (cortar && m_nota && !m_nota->soloLectura())
        enTodos([](QTextCursor &c) { c.removeSelectedText(); });
}

QString Ayudas::portapapeles()
{
    return QGuiApplication::clipboard()->text().replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
}

// ---------- Cambiar con todos ----------

void Ayudas::enTodos(const std::function<void(QTextCursor &)> &cambio, bool seguido)
{
    QTextDocument *d = principal();
    if (!d || m_nota->soloLectura())
        return;
    int mia = 0;
    const QList<Sel> s = seles(&mia);
    QList<QTextCursor> cs;
    for (const Sel &x : s) {
        QTextCursor c(d);
        c.setPosition(x.ancla);
        c.setPosition(x.cursor, QTextCursor::KeepAnchor);
        c.setKeepPositionOnInsert(true); // lo que escriban los de al lado no es suyo
        cs.append(c);
    }
    QTextCursor paso(d);
    if (seguido && m_pasosOtros == d->availableUndoSteps() && m_pasosOtros > 0 && m_desdeTecla.isValid() && m_desdeTecla.elapsed() < 1200)
        paso.joinPreviousEditBlock();
    else
        paso.beginEditBlock();
    for (auto i = cs.size() - 1; i >= 0; --i) { // de abajo arriba
        cs[i].setKeepPositionOnInsert(false);
        cambio(cs[i]);
    }
    paso.endEditBlock();
    QList<Sel> r;
    for (const QTextCursor &c : std::as_const(cs))
        r.append({c.anchor(), c.position()});
    const int col = m_colOtros;
    ponerSeles(r, mia);
    m_colOtros = col;
    tras();
    m_pasosOtros = seguido ? d->availableUndoSteps() : -1;
    m_desdeTecla.start();
}

void Ayudas::porCursor(const std::function<void()> &orden, bool porLinea)
{
    QTextDocument *d = principal();
    if (!d || m_turnando)
        return;
    int mia = 0;
    const QList<Sel> s = seles(&mia);
    QList<QTextCursor> cs;
    for (const Sel &x : s) {
        QTextCursor c(d);
        c.setPosition(x.ancla);
        c.setPosition(x.cursor, QTextCursor::KeepAnchor);
        c.setKeepPositionOnInsert(true);
        cs.append(c);
    }
    QList<int> cortes{d->availableUndoSteps()};
    m_turnando = true;
    int hecha = -1; // la línea más alta que ya se ha cambiado
    for (auto i = cs.size() - 1; i >= 0; --i) {
        if (const int ultima = d->findBlock(cs[i].selectionEnd()).blockNumber(); porLinea && hecha >= 0 && ultima >= hecha)
            continue;
        hecha = d->findBlock(cs[i].selectionStart()).blockNumber();
        elegir(cs[i].anchor(), cs[i].position());
        orden();
        tras();
        if (const int n = d->availableUndoSteps(); n != cortes.last())
            cortes += n;
        const int a = desdeSel(), b = hastaSel(), c = cursor();
        cs[i].setKeepPositionOnInsert(false);
        cs[i].setPosition(c == a ? b : a);
        cs[i].setPosition(c, QTextCursor::KeepAnchor);
    }
    m_turnando = false;
    m_nota->agrupar(cortes);
    m_pasosOtros = -1;
    QList<Sel> r;
    for (const QTextCursor &c : std::as_const(cs))
        r.append({c.anchor(), c.position()});
    ponerSeles(r, mia);
}

void Ayudas::escribirEnTodos(const QString &texto)
{
    enTodos([&](QTextCursor &c) { c.insertText(texto); }, true);
}

// Si hay tantas líneas como cursores, una para cada uno.
void Ayudas::pegarEnTodos(const QString &pegado)
{
    QString t = pegado;
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    const QStringList l = (t.endsWith(QLatin1Char('\n')) ? t.chopped(1) : t).split(QLatin1Char('\n'));
    if (l.size() == cursores()) {
        auto i = l.size();
        enTodos([&](QTextCursor &c) { c.insertText(l[--i]); });
    } else {
        enTodos([&](QTextCursor &c) { c.insertText(t); });
    }
}

// ---------- Teclado ----------

void Ayudas::moverOtros(const QKeyEvent *t)
{
    struct Mov {
        QKeySequence::StandardKey tecla;
        QTextCursor::MoveOperation a;
        bool elige;
    };
    static const Mov movs[] = {
        {QKeySequence::MoveToNextChar, QTextCursor::Right, false}, {QKeySequence::MoveToPreviousChar, QTextCursor::Left, false},
        {QKeySequence::SelectNextChar, QTextCursor::Right, true}, {QKeySequence::SelectPreviousChar, QTextCursor::Left, true},
        {QKeySequence::MoveToNextWord, QTextCursor::WordRight, false}, {QKeySequence::MoveToPreviousWord, QTextCursor::WordLeft, false},
        {QKeySequence::SelectNextWord, QTextCursor::WordRight, true}, {QKeySequence::SelectPreviousWord, QTextCursor::WordLeft, true},
        {QKeySequence::MoveToNextLine, QTextCursor::Down, false}, {QKeySequence::MoveToPreviousLine, QTextCursor::Up, false},
        {QKeySequence::SelectNextLine, QTextCursor::Down, true}, {QKeySequence::SelectPreviousLine, QTextCursor::Up, true},
        {QKeySequence::MoveToStartOfLine, QTextCursor::StartOfLine, false}, {QKeySequence::MoveToEndOfLine, QTextCursor::EndOfLine, false},
        {QKeySequence::SelectStartOfLine, QTextCursor::StartOfLine, true}, {QKeySequence::SelectEndOfLine, QTextCursor::EndOfLine, true}};
    const auto m = std::find_if(std::begin(movs), std::end(movs), [&](const Mov &x) { return t->matches(x.tecla); });
    if (m == std::end(movs))
        return;
    int mia = 0;
    QList<Sel> s = seles(&mia);
    for (Sel &x : s) {
        QTextCursor c(m_doc);
        c.setPosition(x.ancla);
        c.setPosition(x.cursor, QTextCursor::KeepAnchor);
        if (!m->elige && c.hasSelection() && (m->a == QTextCursor::Left || m->a == QTextCursor::Right))
            c.setPosition(m->a == QTextCursor::Left ? c.selectionStart() : c.selectionEnd());
        else
            c.movePosition(m->a, m->elige ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        x = {c.anchor(), c.position()};
    }
    m_pasosOtros = -1;
    ponerSeles(s, mia);
}

// Verdadero: ya está hecha.
bool Ayudas::teclaEnTodos(QKeyEvent *t)
{
    const auto es = [&](QKeySequence::StandardKey k) { return t->matches(k); };
    const auto quitar = [&](QTextCursor::MoveOperation hasta) {
        enTodos([=](QTextCursor &c) {
            if (!c.hasSelection())
                c.movePosition(hasta, QTextCursor::KeepAnchor);
            c.removeSelectedText();
        });
    };
    const bool mayus = t->modifiers() & Qt::ShiftModifier;
    const auto otras = t->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
    if (t->key() == Qt::Key_Escape) {
        unCursor();
        return true;
    }
    if (es(QKeySequence::Undo) || es(QKeySequence::Redo)) {
        deshacer(es(QKeySequence::Redo));
        return true;
    }
    if (es(QKeySequence::Copy) || es(QKeySequence::Cut)) {
        copiarElegido(es(QKeySequence::Cut));
        return true;
    }
    if (es(QKeySequence::Paste)) {
        pegar();
        return true;
    }
    if (es(QKeySequence::SelectAll) || es(QKeySequence::MoveToStartOfDocument) || es(QKeySequence::MoveToEndOfDocument) || es(QKeySequence::MoveToNextPage) || es(QKeySequence::MoveToPreviousPage)) {
        unCursor();
        return false;
    }
    if (es(QKeySequence::DeleteStartOfWord))
        quitar(QTextCursor::WordLeft);
    else if (es(QKeySequence::DeleteEndOfWord))
        quitar(QTextCursor::WordRight);
    else if (t->key() == Qt::Key_Backspace)
        quitar(QTextCursor::PreviousCharacter);
    else if (es(QKeySequence::Delete))
        quitar(QTextCursor::NextCharacter);
    else if (!otras && (t->key() == Qt::Key_Return || t->key() == Qt::Key_Enter)) {
        if (editable())
            porCursor([&] { intro(mayus); });
        else
            escribirEnTodos(QStringLiteral("\n"));
    } else if (!otras && (t->key() == Qt::Key_Tab || t->key() == Qt::Key_Backtab)) {
        const bool atras = mayus || t->key() == Qt::Key_Backtab;
        if (editable())
            porCursor([&] { tabular(atras); });
        else if (!atras)
            escribirEnTodos(QStringLiteral("\t"));
    } else if (!t->text().isEmpty() && t->text().at(0).isPrint() && (!(otras & Qt::ControlModifier) || (otras & Qt::AltModifier)) && !(otras & Qt::MetaModifier)) {
        escribirEnTodos(t->text());
    } else {
        const int antes = cursor(), b = hastaSel() - desdeSel();
        moverOtros(t);
        return antes != cursor() || b != hastaSel() - desdeSel() || (t->key() >= Qt::Key_Home && t->key() <= Qt::Key_Down);
    }
    return true;
}

// ---------- Cómo se ven ----------

// Las selecciones van detrás del texto; los cursores los dibuja la vista, iguales que el del editor.
void Ayudas::encender(bool si)
{
    if (m_parpadea == si)
        return;
    m_parpadea = si;
    emit cambioEncendido();
}

void Ayudas::pintarOtros(QList<Trazo> &trazos, QVariantList &puestos, double hasta) const
{
    if (m_otros.isEmpty())
        return;
    const double arriba = m_editor->property("topPadding").toDouble(), izquierda = m_editor->property("leftPadding").toDouble();
    auto *capa = m_doc->documentLayout();
    const Tema *tema = Tema::actual();
    const int tope = m_doc->characterCount() - 1, primera = bloqueEn(m_doc, m_desde - m_alto / 2 - arriba).position();
    for (const QTextCursor &c : m_otros) {
        const int a = qMin(c.selectionStart(), tope), b = qMin(c.selectionEnd(), tope), p = qMin(c.position(), tope);
        if (b < primera)
            continue;
        for (QTextBlock x = m_doc->findBlock(a); x.isValid() && x.position() <= b; x = x.next()) {
            if (!x.isVisible() || x.position() + x.length() <= primera)
                continue;
            const QRectF r = capa->blockBoundingRect(x).translated(0, arriba);
            if (r.y() > hasta)
                break;
            const double origen = izquierda + x.layout()->position().x();
            for (int i = 0; i < x.layout()->lineCount(); ++i) {
                const QTextLine l = x.layout()->lineAt(i);
                const int la = x.position() + l.textStart(), lz = la + l.textLength(), y = qMax(a, la), z = qMin(b, lz);
                if (z > y) {
                    const double x1 = l.cursorToX(y - x.position()), x2 = l.cursorToX(z - x.position());
                    trazos.append({QRectF(origen + qMin(x1, x2), r.y() + l.y(), qAbs(x2 - x1), l.height()), tema->seleccion()});
                }
                const bool ultima = i == x.layout()->lineCount() - 1;
                if (p >= la && (p < lz || (ultima && p < x.position() + x.length()))) {
                    // Lo que ocupa la letra de delante; al final de la línea, lo de un espacio.
                    const double aqui = l.cursorToX(p - x.position()), despues = p < lz ? l.cursorToX(p + 1 - x.position()) : aqui;
                    const double ancho = despues > aqui + 1 && despues - aqui < l.height() * 3 ? despues - aqui : l.height() * 0.5;
                    puestos.append(QVariantMap{{QStringLiteral("x"), origen + aqui}, {QStringLiteral("y"), r.y() + l.y()},
                                               {QStringLiteral("ancho"), ancho}, {QStringLiteral("alto"), l.height()}});
                }
            }
        }
    }
}

// ---------- Apartados y líneas enteras ----------

QVariantMap Ayudas::seccion(int linea) const
{
    if (!m_doc || !m_prosa)
        return {};
    if (linea < 0)
        linea = m_doc->findBlock(cursor()).blockNumber();
    Nota n;
    QStringList nada;
    analizarNota(m_nota->texto(), n, nada);
    int cual = -1;
    for (int i = 0; i < n.encabezados.size() && n.encabezados[i].linea <= linea; ++i)
        cual = i;
    if (cual < 0)
        return {};
    const Encabezado &e = n.encabezados[cual];
    int fin = -1;
    for (int i = cual + 1; i < n.encabezados.size() && fin < 0; ++i)
        if (n.encabezados[i].nivel <= e.nivel)
            fin = n.encabezados[i].linea;
    const int desde = inicio(e.linea), hasta = fin < 0 ? m_doc->characterCount() - 1 : inicio(fin);
    const int ultima = m_doc->findBlock(qMax(desde, hasta - 1)).blockNumber();
    return {{QStringLiteral("desde"), desde}, {QStringLiteral("hasta"), hasta}, {QStringLiteral("titulo"), e.texto}, {QStringLiteral("lineas"), ultima - e.linea + 1}};
}

QString Ayudas::transformar(const QString &orden)
{
    if (!m_doc || !m_nota || m_nota->soloLectura())
        return tr("Aquí no se puede escribir.");
    soltarTeclado();
    unCursor();
    tras();
    const auto es = [&](const char *s) { return orden == QLatin1String(s); };
    const bool comillas = es("comillas") || es("rectas");
    int desde = desdeSel(), hasta = hastaSel();
    if (desde != hasta) {
        if (!comillas) { // líneas enteras
            const QTextBlock b = m_doc->findBlock(hasta);
            desde = m_doc->findBlock(desde).position();
            hasta = hasta == b.position() ? hasta - 1 : b.position() + b.length() - 1;
        }
    } else if (comillas) {
        desde = 0;
        hasta = m_doc->characterCount() - 1;
    } else if (es("vacias")) {
        return tr("Selecciona primero el texto.");
    } else {
        QTextBlock a = m_doc->findBlock(desde), b = a;
        const auto llena = [](const QTextBlock &x) { return x.isValid() && !x.text().trimmed().isEmpty(); };
        if (es("unir")) {
            if (!a.next().isValid())
                return tr("No hay ninguna línea debajo.");
            b = a.next();
        } else {
            if (!llena(a))
                return tr("Pon el cursor en el texto, o selecciónalo.");
            while (llena(a.previous()))
                a = a.previous();
            while (llena(b.next()))
                b = b.next();
        }
        desde = a.position();
        hasta = b.position() + b.length() - 1;
    }
    const QString antes = m_nota->texto().mid(desde, hasta - desde);
    const QString nuevo = es("unir") ? ordenes::unirLineas(antes) : es("unir-parrafos") ? ordenes::unirParrafos(antes) : es("vacias") ? ordenes::quitarVacias(antes)
        : comillas ? ordenes::comillas(antes, es("comillas")) : ordenes::ordenar(antes, orden);
    if (nuevo == antes)
        return tr("No había nada que cambiar.");
    cambiar(desde, hasta, nuevo);
    elegir(desde, desde + int(nuevo.size()));
    tras();
    return {};
}

QVariantMap Ayudas::trozo() const
{
    if (!m_doc)
        return {};
    int a = desdeSel(), b = hastaSel();
    if (a == b) {
        a = 0;
        b = m_doc->characterCount() - 1;
    }
    return {{QStringLiteral("desde"), a}, {QStringLiteral("hasta"), b}, {QStringLiteral("texto"), m_nota->texto().mid(a, b - a)}};
}

bool Ayudas::ponerTrozo(int desde, const QString &antes, const QString &nuevo, bool elegirlo)
{
    if (!m_doc || !m_nota || m_nota->soloLectura())
        return false;
    unCursor();
    tras();
    if (m_nota->texto().mid(desde, antes.size()) != antes)
        return false;
    cambiar(desde, desde + int(antes.size()), nuevo);
    const int fin = desde + int(nuevo.size());
    elegir(elegirlo ? desde : fin, fin);
    tras();
    return true;
}

QVariantMap Ayudas::limpiarPdf(const QString &texto, bool paginas, const QVariantMap &decisiones)
{
    QHash<int, bool> d;
    for (auto it = decisiones.cbegin(); it != decisiones.cend(); ++it)
        d.insert(it.key().toInt(), it.value().toBool());
    const ordenes::Limpio l = ordenes::limpiarPdf(texto, paginas, d);
    QVariantList dudas;
    for (const ordenes::Duda &x : l.dudas)
        dudas += QVariantMap{{QStringLiteral("con"), x.conGuion}, {QStringLiteral("sin"), x.sinGuion}, {QStringLiteral("unir"), x.unir}};
    return {{QStringLiteral("texto"), l.texto}, {QStringLiteral("dudas"), dudas}};
}
