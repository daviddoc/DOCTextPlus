#include "ayudas.h"
#include "red.h"
#include "teclado.h"
#include "ordenes.h"
#include "tema.h"
#include "boveda.h"
#include "texto.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLibraryInfo>
#include <QRegularExpression>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QPointingDevice>
#include <QQuickTextDocument>
#include <QScopedValueRollback>
#include <QStyleHints>
#include <QQuickWindow>
#include <QSGRectangleNode>
#include <QTextLayout>
#include <QVersionNumber>

#include <utility>

namespace {

// Va pegado a la línea: si se borra, se va con ella.
struct Pliegue : QTextBlockUserData {
};

bool enCodigo(const QTextBlock &b) // el estado lo pone Resaltador: 1 código, 2 propiedades
{
    return b.userState() > 0 || (b.previous().isValid() && b.previous().userState() > 0);
}

bool enPropiedades(const QTextBlock &b) { return b.userState() == 2 && b.blockNumber() > 0; } // entre las rayas

int tituloDe(const QTextBlock &b)
{
    return enCodigo(b) ? 0 : listas::nivelTitulo(b.text());
}

int columnas(const QString &s)
{
    int n = 0;
    for (const QChar c : s)
        n += c == QLatin1Char('\t') ? 4 - n % 4 : 1;
    return n;
}

double relleno(const QQuickItem *e, const char *lado) { return e->property(lado).toDouble(); }

} // namespace

Ayudas::Ayudas(QQuickItem *padre)
    : QQuickItem(padre)
{
    setFlag(ItemHasContents);
    connect(this, &Ayudas::cambioAjustes, this, [this] { m_hechoHasta = -1; polish(); });
}

Ayudas::~Ayudas() = default;

// Con el Qt 6.4, esconder líneas hace que el editor se cierre de golpe. Probado con 6.11 y 6.12.
bool Ayudas::puedePlegar()
{
    static const bool si = QLibraryInfo::version() >= QVersionNumber(6, 8);
    return si;
}

void Ayudas::componentComplete()
{
    QQuickItem::componentComplete();
    auto *d = m_editor ? m_editor->property("textDocument").value<QQuickTextDocument *>() : nullptr;
    m_doc = d ? d->textDocument() : nullptr;
    if (!m_doc || !m_nota)
        return;
    m_editor->installEventFilter(this);
    m_dedoQuieto.setSingleShot(true);
    m_dedoQuieto.setInterval(300); // antes de que Android lo dé por pulsación larga: solo elige la palabra si la nota tiene el foco
    connect(&m_dedoQuieto, &QTimer::timeout, this, [this] {
        if (m_tocando && m_editor && !m_editor->hasActiveFocus())
            m_editor->forceActiveFocus(Qt::MouseFocusReason);
    });
    const auto clase = [this] {
        const bool si = m_nota->abierta() && (!m_nota->externa() || esMarkdown(m_nota->nombre()));
        if (si != m_prosa) {
            m_prosa = si;
            emit cambioProsa();
        }
    };
    clase();
    connect(m_doc, &QTextDocument::contentsChange, this, &Ayudas::cambiado);
    connect(m_nota, &Editor::cambioNota, this, [this, clase] {
        clase();
        tras(); // recién cargada: antes de que se vea
    });
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] {
        m_hechoHasta = -1;
        polish();
        if (enTabla() && !m_pendiente)
            mirarTabla();
    });
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] {
        m_hechoHasta = -1;
        polish();
    });
    // Con otro tamaño de letra, lo que cuelga de las listas va a otra distancia. En cola: antes, el editor cambia su letra.
    connect(Tema::actual(), &Tema::cambioLetra, this, [this] {
        if (m_prosa && principal() && !principal()->isRedoAvailable())
            colgar(0, m_doc->blockCount() - 1);
        m_hechoHasta = -1;
        polish();
        if (enTabla())
            mirarTabla();
    }, Qt::QueuedConnection);
    connect(m_editor, SIGNAL(cursorPositionChanged()), this, SLOT(alMoverCursor()));
    connect(m_editor, SIGNAL(inputMethodComposingChanged()), this, SLOT(alComponer()));
    connect(m_editor, SIGNAL(preeditTextChanged()), this, SLOT(alComponerPalabra()));
}

// En las notas largas Qt solo dibuja lo que se ve, pero se pierde si hay líneas escondidas y deja trozos en blanco.
// Mientras las haya, se dibuja entera, empezando de cero.
void Ayudas::dibujarEntera(bool si)
{
    if (!m_editor || si == m_entera)
        return;
    if (si && !m_editor->flags().testFlag(QQuickItem::ItemObservesViewport))
        return; // ya lo hace
    m_entera = si;
    m_editor->setFlag(QQuickItem::ItemObservesViewport, !si);
    if (!QMetaObject::invokeMethod(m_editor, "q_invalidate", Qt::DirectConnection))
        QMetaObject::invokeMethod(m_editor, "updateWholeDocument");
}

void Ayudas::ponerDesde(double y)
{
    if (m_desde == y)
        return;
    m_desde = y;
    emit cambioVista();
    if (y < m_hechoDesde || y + m_alto > m_hechoHasta)
        polish();
}

void Ayudas::ponerAlto(double a)
{
    if (m_alto == a)
        return;
    m_alto = a;
    emit cambioVista();
    if (m_desde + a > m_hechoHasta)
        polish();
}

bool Ayudas::editable() const { return m_doc && principal() && m_prosa && !m_nota->soloLectura(); }
bool Ayudas::componiendo() const { return m_editor && m_editor->property("inputMethodComposing").toBool(); }

listas::Leer Ayudas::lector() const
{
    return [d = m_doc.data()](int n) { return d->findBlockByNumber(n).text(); };
}

void Ayudas::elegir(int ancla, int cursor)
{
    if (ancla == cursor)
        m_editor->setProperty("cursorPosition", cursor); // también quita la selección
    else
        QMetaObject::invokeMethod(m_editor, "select", Q_ARG(int, ancla), Q_ARG(int, cursor));
}

// Como en los procesadores de texto: hasta el principio o el final del párrafo y, si ya se está ahí, el siguiente.
void Ayudas::seleccionarParrafo(bool abajo)
{
    if (!m_doc || !m_editor)
        return;
    soltarTeclado();
    unCursor();
    const int donde = cursor(), a = desdeSel(), b = hastaSel(), ancla = a == b ? donde : donde == a ? b : a;
    const QTextBlock bl = m_doc->findBlock(donde);
    const int limite = abajo ? bl.position() + bl.length() - 1 : bl.position();
    const QTextBlock otro = abajo ? bl.next() : bl.previous();
    const int hasta = donde != limite || !otro.isValid() ? limite : abajo ? otro.position() + otro.length() - 1 : otro.position();
    elegir(ancla, hasta);
}

void Ayudas::cambiar(int desde, int hasta, const QString &nuevo, bool junto)
{
    QTextDocument *d = principal();
    if (!d)
        return;
    const auto hacer = [&] { cambiarTrozo(d, desde, hasta, nuevo, junto || m_junto); };
    junto || m_junto ? m_nota->completar(hacer) : hacer();
}

bool Ayudas::enCodigoLinea(const QTextBlock &b) { return enCodigo(b); }

// En cola: el teclado manda varias cosas seguidas y solo cuenta cómo queda al final.
void Ayudas::alComponerPalabra()
{
    QMetaObject::invokeMethod(this, [this] {
        if (componiendo())
            mirarSugerencias(false);
    }, Qt::QueuedConnection);
}

void Ayudas::soltarTeclado(bool olvidar) { teclado::soltar(olvidar && !m_enTeclado); } // a mitad de una orden suya, no

void Ayudas::aplicar(const QList<listas::Cambio> &cambios, bool junto)
{
    if (junto && m_junto && m_nota) {
        m_junto = false;
        m_nota->completar([&] { aplicar(cambios, true); });
        m_junto = true;
        return;
    }
    QTextDocument *d = principal();
    if (!d || cambios.isEmpty())
        return;
    QTextCursor c(d);
    if (junto)
        c.joinPreviousEditBlock();
    else
        c.beginEditBlock();
    for (const listas::Cambio &x : cambios) {
        const int p = d->findBlockByNumber(x.linea).position();
        // Primero lo nuevo y luego fuera lo viejo: un cursor que esté justo detrás sigue detrás.
        c.setPosition(p + x.hasta);
        c.insertText(x.texto);
        c.setPosition(p + x.desde);
        c.setPosition(p + x.hasta, QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    c.endEditBlock();
}

// ---------- Después de cada cambio ----------

void Ayudas::cambiado(int desde, int quitados, int puestos)
{
    if (m_propio)
        return;
    const int tope = m_doc->characterCount() - 1;
    const int hasta = qMin(desde + puestos, tope);
    if (m_nota->cargando()) {
        m_todo = m_deFuera = true;
        if (!m_otros.isEmpty())
            QMetaObject::invokeMethod(this, &Ayudas::unCursor, Qt::QueuedConnection);
    } else if (m_cambios++ == 0 && m_a < 0) {
        m_a = desde;
        m_b = hasta;
        m_cifras = puestos < 12;
        for (int i = desde; i < hasta && m_cifras; ++i)
            m_cifras = m_doc->characterAt(i).isDigit();
    } else {
        m_b = desde <= m_b ? qMax(m_b + puestos - quitados, hasta) : hasta;
        m_a = qMin(m_a, desde);
        m_cifras = false;
    }
    if (!m_pendiente) {
        m_pendiente = true;
        QMetaObject::invokeMethod(this, [this] { tras(); }, Qt::QueuedConnection);
    }
}

void Ayudas::tras()
{
    if (!m_pendiente || !m_doc || !m_nota || componiendo()) // mientras el teclado compone una palabra, no se toca nada
        return;
    m_pendiente = false;
    const int a = qBound(0, m_a, m_doc->characterCount() - 1), b = qBound(a, m_b, m_doc->characterCount() - 1);
    const bool todo = m_todo || m_a < 0, deFuera = m_deFuera, cifras = m_cifras, alineada = m_recienAlineada;
    m_todo = m_deFuera = m_recienAlineada = false;
    m_a = m_b = -1;
    m_cambios = 0;
    if (!m_prosa)
        return;
    // Si queda algo por rehacer es que se acaba de deshacer: ese texto se queda como está.
    const bool escrito = !deFuera && editable() && !principal()->isRedoAvailable();
    int primera = m_doc->findBlock(a).blockNumber(), ultima = m_doc->findBlock(b).blockNumber();
    if (escrito) {
        if (soyPrincipal() && m_numerar) {
            QList<int> aMano;
            if (cifras)
                for (int n = primera; n <= ultima; ++n) {
                    const listas::Marca m = listas::marca(m_doc->findBlockByNumber(n).text());
                    const int p = inicio(n);
                    if (m.numero >= 0 && a <= p + m.sangria + m.vineta.size() - 1 && b >= p + m.sangria)
                        aMano += n;
                }
            renumerar(primera, ultima, &ultima, aMano);
        }
        if (m_editor->hasActiveFocus() && !alineada && tablas::esFila(m_doc->findBlock(b).text())) {
            m_celda = QTextCursor(m_doc);
            m_celda.setPosition(qBound(a, cursor(), b));
        } else if (alineada) {
            m_celda = {};
        }
    } else {
        m_celda = {};
    }
    if (todo || !principal() || !principal()->isRedoAvailable()) {
        if (todo)
            colgar(0, m_doc->blockCount() - 1);
        else
            colgar(qMax(0, primera - 1), qMin(m_doc->blockCount() - 1, ultima + 1));
    }
    if (m_hayPliegues || m_hayOcultos || filtrada())
        repasarVisibles();
    mirarTabla();
    m_hechoHasta = -1;
    polish();
    if (const bool tecleado = std::exchange(m_tecleado, false); tecleado && escrito)
        mirarSugerencias(false);
    else if (m_sugiriendo)
        cerrarSugerencias();
}

void Ayudas::alComponer()
{
    if (!componiendo())
        QMetaObject::invokeMethod(this, [this] { tras(); }, Qt::QueuedConnection);
}

void Ayudas::renumerar(int primera, int ultima, int *hasta, const QList<int> &aMano)
{
    const auto linea = lector();
    const int cuantas = m_doc->blockCount();
    QList<listas::Cambio> cambios;
    int visto = -1;
    // Una por encima y otra por debajo: al borrar o mover, la lista puede quedar justo al lado.
    for (int n : {primera - 1, primera, ultima, ultima + 1}) {
        if (n <= visto)
            continue;
        const listas::Tramo z = listas::zona(linea, cuantas, n);
        if (!z.vale())
            continue;
        visto = z.ultima;
        if (enCodigo(m_doc->findBlockByNumber(z.primera)))
            continue;
        cambios += listas::renumerar(linea, z, [&](int i) { return aMano.contains(i); });
        if (!cambios.isEmpty())
            *hasta = qMax(*hasta, cambios.last().linea);
    }
    if (cambios.isEmpty())
        return;
    // De todo esto ya se ocupa quien llama; a los demás paneles les llega solo.
    m_propio = true;
    m_nota->completar([&] { aplicar(cambios, true); });
    m_propio = false;
}

void Ayudas::colgar(int primera, int ultima)
{
    // Un ``` cambia lo que es código de ahí en adelante.
    bool codigo = false, propiedades = false;
    if (primera > 0)
        for (int n = primera; n <= ultima; ++n)
            if (listas::esValla(m_doc->findBlockByNumber(n).text())) {
                primera = 0;
                ultima = m_doc->blockCount() - 1;
                break;
            }
    const bool entera = primera == 0 && ultima == m_doc->blockCount() - 1;
    const double espacio = QFontMetricsF(m_editor->property("font").value<QFont>()).horizontalAdvance(QLatin1Char(' '));
    struct Uno {
        int linea;
        double sangria;
    };
    QList<Uno> cambios;
    int n = primera;
    for (QTextBlock b = m_doc->findBlockByNumber(primera); b.isValid() && n <= ultima; b = b.next(), ++n) {
        const QString t = b.text();
        bool fuera = false; // no es prosa
        if (entera) {
            const bool raya = t == QLatin1String("---");
            if (raya && (n == 0 || propiedades)) {
                propiedades = n == 0;
                fuera = true;
            } else if (listas::esValla(t) && !propiedades) {
                codigo = !codigo;
                fuera = true;
            }
            fuera |= codigo || propiedades;
        } else {
            fuera = enCodigo(b);
        }
        double w = 0;
        if (!fuera && !t.isEmpty() && !tablas::esFila(t)) {
            const QString pre = listas::colgante(t);
            if (pre.size() < t.size() && columnas(pre) <= 40)
                w = columnas(pre) * espacio;
        }
        if (qAbs(b.blockFormat().leftMargin() - w) > 0.01)
            cambios.append({n, w});
    }
    if (cambios.isEmpty())
        return;
    // Es solo cómo se ve: ni cuenta como cambio ni es un paso de deshacer.
    m_propio = true;
    const auto hacer = [&] {
        const bool sinPasado = m_doc->isUndoRedoEnabled() && !m_doc->isUndoAvailable() && !m_doc->isRedoAvailable();
        if (sinPasado)
            m_doc->setUndoRedoEnabled(false);
        QTextCursor c(m_doc);
        c.joinPreviousEditBlock();
        for (const Uno &x : std::as_const(cambios)) {
            const QTextBlock b = m_doc->findBlockByNumber(x.linea);
            c.setPosition(b.position());
            QTextBlockFormat f = b.blockFormat();
            f.setLeftMargin(x.sangria);
            f.setTextIndent(-x.sangria);
            c.setBlockFormat(f);
        }
        c.endEditBlock();
        if (sinPasado)
            m_doc->setUndoRedoEnabled(true);
    };
    if (soyPrincipal())
        m_nota->completar([&] { m_nota->sinContar(hacer); });
    else
        hacer();
    m_propio = false;
}

void Ayudas::alMoverCursor()
{
    if (!m_doc || m_pendiente || m_propio)
        return; // se ha movido por escribir
    if (!componiendo())
        cerrarSugerencias();
    if (m_hayOcultos)
        verTodoLoDelCursor();
    alinearAlSalir(false);
    mirarTabla();
    if (const int n = m_doc->findBlock(cursor()).blockNumber(); m_guias && n != m_lineaCursor) {
        m_lineaCursor = n;
        m_hechoHasta = -1;
        polish();
    }
}

// ---------- Tablas ----------

tablas::Tabla Ayudas::tablaEn(int posicion) const
{
    const QTextBlock b = m_doc->findBlock(posicion);
    if (!m_prosa || !b.isValid() || !tablas::esFila(b.text()) || enCodigo(b))
        return {};
    return tablas::leer(lector(), m_doc->blockCount(), b.blockNumber(), posicion - b.position());
}

bool Ayudas::hayTabla(int posicion) const { return m_doc && tablaEn(posicion).vale(); }

QSet<int> Ayudas::filasOcultas(const tablas::Tabla &t) const
{
    QSet<int> s;
    if (filtrada())
        for (int n = t.primera + 2; n <= t.ultima; ++n)
            if (!m_doc->findBlockByNumber(n).isVisible())
                s += n - t.primera - 1;
    return s;
}

bool Ayudas::poner(const tablas::Tabla &t, const tablas::Escrita &e, bool junto)
{
    if (!e.vale)
        return false;
    const QTextBlock fin = m_doc->findBlockByNumber(t.ultima);
    const int desde = inicio(t.primera);
    m_recienAlineada = true;
    m_celda = {};
    cambiar(desde, fin.position() + fin.length() - 1, e.texto, junto);
    m_recienAlineada = m_pendiente;
    elegir(desde + e.ancla, desde + e.cursor);
    tras();
    return true;
}

bool Ayudas::enTablaHacer(const QString &orden)
{
    if (componiendo())
        soltarTeclado();
    if (!editable())
        return false;
    tras();
    const tablas::Tabla t = tablaEn(cursor());
    if (!t.vale())
        return false;
    QList<int> elegidas;
    if (const int a = m_doc->findBlock(desdeSel()).blockNumber(), b = m_doc->findBlock(hastaSel()).blockNumber(); a != b)
        for (int n = qMax(a, t.primera); n <= qMin(b, t.ultima); ++n)
            if (n > t.primera + 1)
                elegidas += n - t.primera - 1;
    if (orden == QLatin1String("align")) {
        const QTextBlock b = m_doc->findBlock(cursor());
        poner(t, tablas::alinear(lector(), t, b.blockNumber(), cursor() - b.position()));
        return true;
    }
    poner(t, tablas::operar(orden, t, elegidas, filtrada()));
    return true;
}

void Ayudas::alinearAlSalir(bool aunqueSiga)
{
    if (m_pulsado && !m_tocando && QGuiApplication::mouseButtons() == Qt::NoButton)
        m_pulsado = false; // se soltó donde no nos hemos enterado
    if (m_celda.isNull() || m_pendiente || m_pulsado || !editable() || componiendo() || !m_otros.isEmpty())
        return;
    const int ancla = cursor() == desdeSel() ? hastaSel() : desdeSel();
    if (m_doc->findBlock(ancla) != m_doc->findBlock(cursor()))
        return; // está seleccionando varias líneas: al terminar
    const QTextBlock suya = m_celda.block(), aqui = m_doc->findBlock(cursor());
    const int donde = m_celda.positionInBlock(), caracter = cursor() - aqui.position();
    const tablas::Tabla t = tablaEn(m_celda.position());
    if (!t.vale()) {
        m_celda = {};
        return;
    }
    if (!aunqueSiga && suya == aqui
        && (suya.blockNumber() == t.primera + 1 || tablas::columnaEn(suya.text(), donde) == tablas::columnaEn(aqui.text(), caracter)))
        return; // sigue en la misma celda
    const int n = aqui.blockNumber();
    tablas::Escrita e = tablas::alinear(lector(), t, n, caracter);
    if (ancla != cursor()) // lo seleccionado lo sigue estando
        e.ancla = tablas::alinear(lector(), t, n, ancla - aqui.position()).cursor;
    if (n >= t.primera && n <= t.ultima) {
        poner(t, e, true);
        return;
    }
    const QTextBlock fin = m_doc->findBlockByNumber(t.ultima);
    m_celda = {};
    m_recienAlineada = true;
    cambiar(inicio(t.primera), fin.position() + fin.length() - 1, e.texto, true);
    m_recienAlineada = m_pendiente;
    tras();
}

void Ayudas::alinearYa()
{
    tras();
    alinearAlSalir(true);
}

bool Ayudas::copiarTabla()
{
    if (!m_doc)
        return false;
    const int a = desdeSel(), b = hastaSel();
    tablas::Tabla t = tablaEn(cursor());
    if (a != b) { // lo seleccionado: sus filas enteras o, en una sola fila, sus celdas
        QTextBlock la = m_doc->findBlock(a), lb = m_doc->findBlock(b);
        if (lb.position() == b && lb != la)
            lb = lb.previous();
        t = {};
        for (QTextBlock x = la; x.isValid() && x.blockNumber() <= lb.blockNumber() && !t.vale(); x = x.next())
            t = tablaEn(x.position());
        if (!t.vale())
            return false;
        const auto fila = [&](int n) { return n <= t.primera + 1 ? (n <= t.primera ? 0 : 1) : n - t.primera - 1; };
        const int f0 = fila(la.blockNumber()), f1 = qMin(int(t.filas.size()) - 1, lb.blockNumber() == t.primera + 1 ? 0 : fila(lb.blockNumber()));
        if (la == lb && la.blockNumber() != t.primera + 1) {
            const int c0 = qMin(t.columnas() - 1, tablas::columnaEn(la.text(), a - la.position())), c1 = qMin(t.columnas() - 1, tablas::columnaEn(la.text(), b - la.position()));
            t = tablas::parte(t, f0, f0, c0, qMax(c0, c1));
        } else if (f1 >= f0) {
            t = tablas::parte(t, f0, f1, 0, t.columnas() - 1);
        }
    }
    if (!t.vale())
        return false;
    auto *m = new QMimeData;
    m->setText(tablas::paraExcel(t));
    m->setHtml(tablas::paraExcelHtml(t));
    // Al pegarla aquí, tal como estaba.
    m->setData(QStringLiteral("application/x-doctext-tabla"), QJsonDocument(QJsonArray::fromVariantList([&] {
        QVariantList l;
        for (const QStringList &f : t.filas)
            l += QVariant(f);
        return l;
    }())).toJson(QJsonDocument::Compact));
    QGuiApplication::clipboard()->setMimeData(m);
    return true;
}

bool Ayudas::tablaElegida() const
{
    if (!m_doc || !m_editor)
        return false;
    const int b = hastaSel();
    for (QTextBlock x = m_doc->findBlock(desdeSel()); x.isValid() && x.position() <= b; x = x.next())
        if (tablaEn(x.position()).vale())
            return true;
    return false;
}

void Ayudas::insertarTabla()
{
    if (componiendo())
        soltarTeclado();
    if (!editable())
        return;
    const QTextBlock b = m_doc->findBlock(cursor());
    const bool escrita = !b.text().trimmed().isEmpty();
    const int fin = b.position() + b.length() - 1, donde = escrita ? fin : b.position();
    const QString antes = QLatin1String(escrita ? "\n\n" : "");
    const QString t = QStringLiteral("| Columna 1 | Columna 2 | Columna 3 |\n| --------- | --------- | --------- |\n|           |           |           |\n");
    cambiar(donde, fin, antes + t);
    elegir(donde + int(antes.size()) + 2, donde + int(antes.size()) + 11);
    tras();
}

bool Ayudas::csvEnTabla()
{
    if (componiendo())
        soltarTeclado();
    if (!editable() || desdeSel() == hastaSel())
        return false;
    // Las líneas enteras que toca la selección.
    const int a = m_doc->findBlock(desdeSel()).position();
    int b = hastaSel();
    if (m_doc->findBlock(b).position() == b)
        --b;
    const QTextBlock ultima = m_doc->findBlock(b);
    QStringList lineas;
    for (QTextBlock x = m_doc->findBlock(a); x.isValid() && x.blockNumber() <= ultima.blockNumber(); x = x.next())
        lineas += x.text();
    const auto filas = tablas::deCsv(lineas.join(QLatin1Char('\n')));
    if (filas.isEmpty())
        return false;
    const QString t = tablas::nueva(filas);
    cambiar(a, ultima.position() + ultima.length() - 1, t);
    elegir(a + int(t.size()), a + int(t.size()));
    return true;
}

// Solo si todos son archivos de verdad.
static QStringList archivosDe(const QList<QUrl> &urls)
{
    QStringList r;
    for (const QUrl &u : urls) {
        const QString a = u.scheme() == QLatin1String("content") ? u.toString(QUrl::FullyEncoded) : u.toLocalFile();
        if (a.isEmpty() || (u.isLocalFile() && !red::esArchivo(a)))
            return {};
        r += a;
    }
    return r;
}

void Ayudas::soltar(const QList<QUrl> &archivos, int posicion)
{
    const QStringList l = archivosDe(archivos);
    if (l.isEmpty())
        return;
    if (editable()) {
        if (componiendo())
            soltarTeclado();
        unCursor();
        m_editor->forceActiveFocus();
        const int p = qBound(0, posicion, m_doc->characterCount() - 1);
        elegir(p, p);
    }
    emit traidos(l, true);
}

void Ayudas::pegar(bool sinConvertir)
{
    if (componiendo())
        soltarTeclado();
    if (!m_editor || !m_doc || m_nota->soloLectura())
        return;
    const QMimeData *m = QGuiApplication::clipboard()->mimeData();
    if (!m)
        return;
    const auto normal = [&] {
        if (sinConvertir && m->hasText()) {
            const int a = desdeSel();
            QString s = m->text();
            s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
            cambiar(a, hastaSel(), s);
            elegir(a + int(s.size()), a + int(s.size()));
        } else {
            QMetaObject::invokeMethod(m_editor, "paste");
        }
    };
    if (!m_otros.isEmpty()) {
        pegarEnTodos(m->text());
        return;
    }
    if (sinConvertir || !editable() || enCodigo(m_doc->findBlock(desdeSel()))) {
        normal();
        return;
    }
    // Archivos copiados en el gestor de archivos, o una imagen suelta. Excel también pone una imagen: si hay texto, manda el texto.
    if (const QStringList l = archivosDe(m->urls()); !l.isEmpty()) {
        emit traidos(l, false);
        return;
    }
    if (m->hasImage() && m->text().trimmed().isEmpty()) {
        emit traidaImagen();
        return;
    }
    tras();
    QString plano = m->text();
    plano.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    // Una dirección sobre un texto elegido: un enlace.
    if (const QString sel = m_editor->property("selectedText").toString(); !sel.isEmpty() && !sel.contains(QLatin1Char('\n'))) {
        static const QRegularExpression url(QStringLiteral("^https?://\\S+$"));
        if (const QString u = plano.trimmed(); url.match(u).hasMatch() && !url.match(sel).hasMatch() && tablas::deCsv(plano).isEmpty()) {
            const int a = desdeSel();
            const QString s = QLatin1Char('[') + sel + QStringLiteral("](") + u + QLatin1Char(')');
            cambiar(a, hastaSel(), s);
            elegir(a + int(s.size()), a + int(s.size()));
            return;
        }
    }
    QList<QStringList> filas;
    if (const QByteArray suya = m->data(QStringLiteral("application/x-doctext-tabla")); !suya.isEmpty())
        for (const QJsonValue &f : QJsonDocument::fromJson(suya).array()) {
            QStringList l;
            for (const QJsonValue &c : f.toArray())
                l += c.toString();
            filas += l;
        }
    if (filas.isEmpty() && m->hasHtml())
        filas = tablas::deHtml(m->html());
    if (filas.isEmpty() && plano.contains(QLatin1Char('\t')))
        filas = tablas::deTabulado(plano.endsWith(QLatin1Char('\n')) ? plano.chopped(1) : plano);
    bool csv = false;
    if (filas.isEmpty()) {
        filas = tablas::deCsv(plano);
        csv = !filas.isEmpty();
    }
    qsizetype columnas = 0;
    for (const QStringList &f : std::as_const(filas))
        columnas = qMax(columnas, f.size());
    if (filas.isEmpty() || (columnas < 2 && filas.size() < 2)) { // una sola celda: como siempre
        const int a = desdeSel();
        const bool pdf = filas.isEmpty() && ordenes::pareceDePdf(plano);
        if (pdf) { // tal cual, para poder limpiarlo o dejarlo
            cambiar(a, hastaSel(), plano);
            elegir(a + int(plano.size()), a + int(plano.size()));
            emit pegadoDePdf(a, plano);
        } else {
            normal();
        }
        return;
    }
    if (const tablas::Tabla t = tablaEn(cursor()); t.vale()) {
        poner(t, tablas::rellenar(t, filas));
        return;
    }
    const int a = desdeSel(), b = hastaSel();
    const QTextBlock la = m_doc->findBlock(a), lb = m_doc->findBlock(b);
    const QString antes = QLatin1String(a > la.position() ? "\n\n" : la.previous().isValid() && !la.previous().text().trimmed().isEmpty() ? "\n" : "");
    const QString despues = QLatin1String(b == m_doc->characterCount() - 1 ? "\n" : b == lb.position() + lb.length() - 1 && lb.next().text().trimmed().isEmpty() ? "" : "\n\n");
    const QString t = antes + tablas::nueva(filas) + despues;
    if (csv) { // primero tal cual y luego convertido: al deshacer se queda el CSV
        cambiar(a, b, plano);
        tras();
        cambiar(a, a + int(plano.size()), t);
    } else {
        cambiar(a, b, t);
    }
    m_recienAlineada = m_pendiente;
    const int fin = a + int(t.size() - despues.size());
    elegir(fin, fin);
    tras();
}

QString Ayudas::cuentaFiltro() const
{
    return filtrada() ? tr("%1 de %2 filas").arg(m_vistas).arg(m_total) : QString();
}

void Ayudas::filtrar(const QString &texto)
{
    const QString q = texto.trimmed();
    if (!m_doc || q == m_filtro || !puedePlegar())
        return;
    if (!filtrada()) {
        const tablas::Tabla t = tablaEn(cursor());
        if (!t.vale())
            return;
        m_filtroEn = QTextCursor(m_doc);
        m_filtroEn.setPosition(inicio(t.primera) + 1);
    }
    m_filtro = q;
    repasarVisibles();
    mirarTabla();
    emit cambioFiltro();
}

void Ayudas::mirarTabla()
{
    QRectF r;
    bool tapa = false;
    if (m_editor && !m_nota->soloLectura()) {
        const tablas::Tabla t = tablaEn(cursor());
        if (filtrada() && !m_filtrando && (!t.vale() || !m_filtroEn.block().isValid() || m_filtroEn.block().blockNumber() != t.primera)) {
            m_filtro.clear(); // fuera de la tabla se vuelve a ver todo
            repasarVisibles();
            emit cambioFiltro();
        }
        if (t.vale()) {
            auto *capa = m_doc->documentLayout();
            QTextBlock a = m_doc->findBlockByNumber(t.primera), b = m_doc->findBlockByNumber(t.ultima);
            while (!b.isVisible() && b.blockNumber() > t.primera)
                b = b.previous();
            const QRectF ra = capa->blockBoundingRect(a);
            r = QRectF(relleno(m_editor, "leftPadding"), ra.y() + relleno(m_editor, "topPadding"), qMax(1.0, ra.width()), capa->blockBoundingRect(b).bottom() - ra.y());
            // La barra ocupa unos 40 píxeles por encima.
            for (QTextBlock x = a.previous();; x = x.previous()) {
                if (!x.isValid() || (x.isVisible() && !x.text().trimmed().isEmpty() && capa->blockBoundingRect(x).bottom() > ra.y() - 40))
                    tapa = true;
                if (!x.isValid() || (x.isVisible() && capa->blockBoundingRect(x).y() <= ra.y() - 40))
                    break;
            }
        }
    }
    if (r != m_tabla || tapa != m_tapa) {
        m_tabla = r;
        m_tapa = tapa;
        emit cambioTabla();
    }
}

// ---------- Teclado ----------

bool Ayudas::eventFilter(QObject *quien, QEvent *evento)
{
    if (quien != m_editor) { // la ventana, mientras hay un dedo: si se lo queda otro (al desplazar), el editor no se entera
        const auto tipo = evento->type();
        const bool fin = tipo == QEvent::TouchEnd || tipo == QEvent::TouchCancel;
        const bool lejos = tipo == QEvent::TouchUpdate && !static_cast<QTouchEvent *>(evento)->points().isEmpty()
            && !cerca(static_cast<QTouchEvent *>(evento)->points().constFirst().scenePosition());
        if (m_tocando && m_abajo && (fin || lejos))
            QMetaObject::invokeMethod(this, [this] {
                if (m_abajo)
                    levantar(false);
            }, Qt::QueuedConnection);
        return false;
    }
    switch (evento->type()) {
    case QEvent::MouseButtonPress: {
        const auto *r = static_cast<QMouseEvent *>(evento);
        if (r->button() == Qt::LeftButton && r->modifiers() == Qt::AltModifier) { // otro cursor ahí, o fuera si ya estaba
            int p = 0;
            QMetaObject::invokeMethod(m_editor, "positionAt", Q_RETURN_ARG(int, p), Q_ARG(double, r->position().x()), Q_ARG(double, r->position().y()));
            m_editor->forceActiveFocus();
            int mia = 0;
            QList<Sel> s = seles(&mia);
            const auto hay = std::find_if(s.cbegin(), s.cend(), [&](const Sel &x) { return p >= x.desde() && p <= x.hasta(); });
            if (hay == s.cend()) {
                s.append({p, p});
                ponerSeles(s, int(s.size()) - 1);
            } else if (s.size() > 1) {
                s.removeAt(hay - s.cbegin());
                ponerSeles(s, 0);
            }
            return true;
        }
        if (r->button() == Qt::LeftButton) {
            if (r->pointingDevice() && r->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen)
                tocar(r);
            else {
                unCursor();
                m_editor->forceActiveFocus(Qt::MouseFocusReason); // en el móvil, con un ratón
            }
        }
        m_pulsado = true;
        break;
    }
    case QEvent::MouseButtonRelease:
    case QEvent::UngrabMouse:
        if (m_tocando && m_abajo) {
            m_abajo = false;
            const bool toque = evento->type() == QEvent::MouseButtonRelease && cerca(static_cast<QMouseEvent *>(evento)->scenePosition());
            QMetaObject::invokeMethod(this, [this, toque] { levantar(toque); }, Qt::QueuedConnection); // detrás de lo que haga el editor
        }
        if (m_pulsado) {
            m_pulsado = false;
            QMetaObject::invokeMethod(this, [this] { alinearAlSalir(false); }, Qt::QueuedConnection);
        }
        break;
    case QEvent::InputMethod: {
        if (!m_reenviando && delTeclado(static_cast<QInputMethodEvent *>(evento)))
            return true;
        m_tecleado = true;
        break;
    }
    case QEvent::FocusOut:
        cerrarSugerencias();
        if (const auto r = static_cast<QFocusEvent *>(evento)->reason(); r != Qt::PopupFocusReason && !m_filtrando) {
            m_pulsado = false;
            QMetaObject::invokeMethod(this, [this] {
                if (m_editor && !m_editor->hasActiveFocus())
                    alinearYa();
            }, Qt::QueuedConnection);
        }
        break;
    case QEvent::KeyPress: {
        auto *t = static_cast<QKeyEvent *>(evento);
        if (!m_doc || !m_nota || m_nota->soloLectura())
            break;
        if (componiendo()) {
            // Con una letra a medias (una tilde), Tab en una tabla cambia de celda igual.
            if ((t->key() != Qt::Key_Tab && t->key() != Qt::Key_Backtab) || !tablas::esFila(m_doc->findBlock(cursor()).text()))
                break;
            soltarTeclado();
        }
        if (!m_otros.isEmpty())
            return teclaEnTodos(t);
        if (t->text() == QLatin1String("#") && m_sugiriendo && titulosDeMarcada())
            return true;
        if (m_sugiriendo && !(t->modifiers() & ~Qt::KeypadModifier) && teclaDeSugerencias(t->key()))
            return true;
        m_tecleado = (!t->text().isEmpty() && t->text().at(0).isPrint()) || (m_sugiriendo && t->key() == Qt::Key_Backspace);
        if (const bool atras = t->matches(QKeySequence::Undo); atras || t->matches(QKeySequence::Redo)) {
            deshacer(!atras);
            return true;
        }
        if (t->matches(QKeySequence::Paste)) {
            pegar();
            return true;
        }
        const auto otras = t->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
        const bool mayus = t->modifiers() & Qt::ShiftModifier;
        if (fueraDeGuiones(t))
            return false;
        if (otras || !editable())
            break;
        if (t->key() == Qt::Key_Tab || t->key() == Qt::Key_Backtab)
            return tabular(t->key() == Qt::Key_Backtab || mayus);
        if (t->key() == Qt::Key_Return || t->key() == Qt::Key_Enter)
            return intro(mayus);
        break;
    }
    default:
        break;
    }
    return QQuickItem::eventFilter(quien, evento);
}

// Lo que llega del teclado de la pantalla, que casi nunca son teclas sueltas.
bool Ayudas::delTeclado(QInputMethodEvent *m)
{
    if (m_callar)
        return true; // lo que dice al soltar la palabra: ya está en el texto
    const QString texto = m->commitString();
    const bool vacio = texto.isEmpty() && m->preeditString().isEmpty() && !m->replacementLength();
    if (std::exchange(m_tragar, false) && vacio)
        return true; // pone el cursor donde él cree; lo último lo hemos escrito nosotros y ya está en su sitio
    if (!m_doc || !m_nota || m_nota->soloLectura())
        return false;
    const auto aparte = [&](const auto &hacer) {
        QScopedValueRollback guarda(m_enTeclado, true);
        hacer();
    };
    const auto limpiar = [&] { // fuera la palabra a medias
        QScopedValueRollback guarda(m_reenviando, true);
        QInputMethodEvent nada;
        QCoreApplication::sendEvent(m_editor, &nada);
    };
    const auto tragar = [&] {
        m_tragar = true;
        QMetaObject::invokeMethod(this, [this] { m_tragar = false; }, Qt::QueuedConnection);
    };
    // Intro llega como un salto de línea escrito: ha de seguir las listas, bajar en las tablas o elegir lo que se ofrece.
    if (texto.endsWith(QLatin1Char('\n')) && texto.count(QLatin1Char('\n')) == 1) {
        aparte([&] {
            if (texto.size() > 1 || m->replacementLength() || componiendo()) {
                QInputMethodEvent resto;
                resto.setCommitString(texto.chopped(1), m->replacementStart(), m->replacementLength());
                QCoreApplication::sendEvent(m_editor, &resto);
            }
            QKeyEvent abajo(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
            QCoreApplication::sendEvent(m_editor, &abajo);
            QKeyEvent arriba(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"));
            QCoreApplication::sendEvent(m_editor, &arriba);
        });
        return true;
    }
    if (m_otros.isEmpty()) {
        if (texto == QLatin1String("#") && m_sugiriendo) { // con una nota marcada en «[[»: sus títulos
            bool hecho = false;
            aparte([&] { limpiar(); hecho = titulosDeMarcada(); });
            if (hecho)
                tragar();
            return hecho;
        }
        return false;
    }
    if (Tema::tactil() && !componiendo())
        return delTecladoATodos(m);
    if (!texto.isEmpty()) { // una letra compuesta (á) o una palabra del móvil: en todos
        QInputMethodEvent resto(m->preeditString(), m->attributes());
        limpiar();
        escribirEnTodos(texto);
        if (!resto.preeditString().isEmpty()) {
            QScopedValueRollback guarda(m_reenviando, true);
            QCoreApplication::sendEvent(m_editor, &resto);
        }
        tragar();
        return true;
    }
    if (const int n = m->replacementLength(); n > 0 && m->replacementStart() == -n) { // borrar
        for (int i = 0; i < n; ++i)
            enTodos([](QTextCursor &c) { c.deletePreviousChar(); }, i > 0);
        return true;
    }
    return false;
}

// El teclado de Android no manda letras: coge la palabra en la que está el cursor, la saca del texto y la vuelve a poner cambiada.
// Aquí nunca se queda fuera: se mira qué ha cambiado de ella, y ese mismo cambio se hace en todos los cursores.
bool Ayudas::delTecladoATodos(QInputMethodEvent *m)
{
    const QString nuevo = m->commitString() + m->preeditString();
    const int n = m->replacementLength(), c = cursor(), tope = m_doc->characterCount() - 1;
    if (nuevo.isEmpty() && n <= 0)
        return false; // solo mueve el cursor
    if (nuevo.isEmpty() && m->replacementStart() == -n) { // borrar
        for (int i = 0; i < n; ++i)
            enTodos([](QTextCursor &x) { x.deletePreviousChar(); }, i > 0);
        m_cogida = {};
        return true;
    }
    int a = qBound(0, c + m->replacementStart(), tope), b = qBound(a, a + n, tope);
    // Él cuenta desde el principio del texto, y lo escrito en los cursores de más arriba la ha corrido.
    if (n > 0 && !m_cogida.isNull() && m_cogida.selectionStart() <= c && m_cogida.selectionEnd() >= c && m_cogida.selectionEnd() - m_cogida.selectionStart() == n) {
        a = m_cogida.selectionStart();
        b = m_cogida.selectionEnd();
    }
    const QString viejo = m_nota->texto().mid(a, b - a);
    int antes = 0, detras = 0;
    const int corto = int(qMin(viejo.size(), nuevo.size()));
    while (antes < corto && viejo[antes] == nuevo[antes])
        ++antes;
    while (detras < corto - antes && viejo[viejo.size() - 1 - detras] == nuevo[nuevo.size() - 1 - detras])
        ++detras;
    const int da = a + antes - c, db = b - detras - c;
    const QString pone = nuevo.mid(antes, nuevo.size() - antes - detras);
    const bool cambia = da != db || !pone.isEmpty();
    if (cambia) {
        enTodos([&](QTextCursor &x) {
            if (!x.hasSelection()) {
                const QTextBlock l = x.block();
                const int p = x.position(), fin = l.position() + l.length() - 1;
                x.setPosition(qBound(l.position(), p + da, fin));
                x.setPosition(qBound(x.position(), p + db, fin), QTextCursor::KeepAnchor);
            }
            x.insertText(pone);
        }, true);
    }
    m_cogida = {};
    if (!m->preeditString().isEmpty()) { // la sigue recordando, pero como texto ya puesto
        const int ini = cambia ? cursor() - int(pone.size()) - antes : a, fin = ini + int(nuevo.size());
        if (ini >= 0) {
            m_cogida = QTextCursor(m_doc);
            m_cogida.setPosition(ini);
            m_cogida.setPosition(fin, QTextCursor::KeepAnchor);
        }
        QScopedValueRollback guarda(m_callar, true);
        teclado::soltar(false);
    } else {
        m_tragar = true; // pone el cursor donde él cree
        QMetaObject::invokeMethod(this, [this] { m_tragar = false; }, Qt::QueuedConnection);
    }
    return true;
}

// Con el dedo, el cursor se pone al levantarlo y donde se tocó: entre medias sale el teclado y la nota se mueve.
void Ayudas::tocar(const QMouseEvent *r)
{
    if (!m_doc)
        return;
    if (componiendo())
        soltarTeclado(false);
    int p = 0;
    QMetaObject::invokeMethod(m_editor, "positionAt", Q_RETURN_ARG(int, p), Q_ARG(double, r->position().x()), Q_ARG(double, r->position().y()));
    m_dedo = QTextCursor(m_doc);
    m_dedo.setPosition(qBound(0, p, m_doc->characterCount() - 1));
    m_dedoEn = r->scenePosition();
    m_abajo = true;
    m_dedoQuieto.start();
    window()->installEventFilter(this);
    if (!m_tocando) {
        m_tocando = true;
        emit cambioTocando();
    }
}

bool Ayudas::cerca(const QPointF &p) const { return (p - m_dedoEn).manhattanLength() < 2 * QGuiApplication::styleHints()->startDragDistance(); }

void Ayudas::levantar(bool toque)
{
    m_abajo = m_pulsado = false;
    if (window())
        window()->removeEventFilter(this);
    m_dedoQuieto.stop();
    if (toque && m_editor && !m_dedo.isNull() && desdeSel() == hastaSel()) { // si hay algo elegido, ha sido una pulsación larga
        unCursor();
        m_editor->forceActiveFocus(Qt::MouseFocusReason);
        elegir(m_dedo.position(), m_dedo.position());
        salirDeGuiones();
        if (m_nota && !m_nota->soloLectura())
            QGuiApplication::inputMethod()->show();
    }
    m_dedo = {};
    if (m_tocando) {
        m_tocando = false;
        emit cambioTocando();
    }
}

// En la fila de guiones no se escribe: la tabla dejaría de serlo. Lo escrito va a la celda de debajo.
bool Ayudas::fueraDeGuiones(const QKeyEvent *t)
{
    return !t->text().isEmpty() && t->text()[0].isPrint() && !QStringLiteral("-:| ").contains(t->text()) && salirDeGuiones();
}

bool Ayudas::salirDeGuiones()
{
    if (!editable() || desdeSel() != hastaSel())
        return false;
    const QTextBlock l = m_doc->findBlock(cursor());
    const tablas::Tabla x = tablaEn(cursor());
    if (!x.vale() || l.blockNumber() != x.primera + 1)
        return false;
    const int fila = x.ultima > l.blockNumber() ? l.blockNumber() + 1 : x.primera;
    const QTextBlock d = m_doc->findBlockByNumber(fila);
    const QString s = d.text();
    int i = int(s.indexOf(QLatin1Char('|'))) + 1;
    while (i < s.size() && tablas::columnaEn(s, i) < x.columna)
        ++i;
    int fin = i;
    while (fin < s.size() && tablas::columnaEn(s, fin + 1) == x.columna)
        ++fin;
    while (fin > i && s[fin - 1] == QLatin1Char(' '))
        --fin;
    if (fin == i && i < s.size() && s[i] == QLatin1Char(' '))
        ++fin; // vacía: tras el primer espacio
    elegir(d.position() + fin, d.position() + fin);
    return true;
}

bool Ayudas::tabular(bool atras)
{
    tras();
    if (const tablas::Tabla t = tablaEn(cursor()); t.vale() && m_doc->findBlock(desdeSel()) == m_doc->findBlock(hastaSel()))
        return poner(t, tablas::celdaSiguiente(t, atras ? -1 : 1, filasOcultas(t)));
    // Una fila suelta o a medio escribir: a la celda de al lado, sin meter espacios.
    if (const QTextBlock l = m_doc->findBlock(cursor()); tablas::esFila(l.text()) && !enCodigo(l) && desdeSel() >= l.position()) {
        const QString s = l.text();
        const int c = cursor() - l.position(), suya = tablas::columnaEn(s, c), otra = suya + (atras ? -1 : 1);
        for (int i = 1; otra >= 0 && i <= s.size(); ++i)
            if (tablas::columnaEn(s, i) == otra && s[i - 1] == QLatin1Char('|')) {
                const int p = l.position() + i + (i < s.size() && s[i] == QLatin1Char(' ') ? 1 : 0);
                elegir(p, p);
                break;
            }
        return true;
    }
    sangrar(!atras);
    return true;
}

void Ayudas::sangrar(bool dentro)
{
    if (componiendo())
        soltarTeclado();
    if (!editable())
        return;
    if (!m_otros.isEmpty() && !m_turnando) {
        porCursor([&] { sangrar(dentro); }, true);
        return;
    }
    tras();
    const int a = desdeSel(), b = hastaSel();
    const int la = m_doc->findBlock(a).blockNumber();
    int lb = m_doc->findBlock(b).blockNumber();
    if (lb > la && inicio(lb) == b)
        --lb; // la selección acaba al principio de la siguiente: esa no
    const bool tab = m_sangria == QLatin1String("tab");
    const int paso = tab ? 4 : m_sangria.toInt();
    const QString unidad = tab ? QStringLiteral("\t") : QString(paso, QLatin1Char(' '));
    QList<listas::Cambio> cambios;
    const bool yaml = enPropiedades(m_doc->findBlockByNumber(la)) && listas::marca(m_doc->findBlockByNumber(la).text()).vale();
    if ((!yaml && enCodigo(m_doc->findBlockByNumber(la))) || !listas::sangrar(lector(), m_doc->blockCount(), la, lb, dentro, paso, tab, &cambios)) {
        cambios.clear();
        if (dentro && a == b) {
            cambiar(a, a, unidad);
            elegir(a + int(unidad.size()), a + int(unidad.size()));
            return;
        }
        for (int n = la; n <= lb; ++n) {
            const QString t = m_doc->findBlockByNumber(n).text();
            if (dentro) {
                if (!t.trimmed().isEmpty())
                    cambios.append({n, 0, 0, unidad});
                continue;
            }
            int quitar = t.startsWith(QLatin1Char('\t')) ? 1 : 0;
            while (!t.startsWith(QLatin1Char('\t')) && quitar < paso && quitar < t.size() && t[quitar] == QLatin1Char(' '))
                ++quitar;
            if (quitar)
                cambios.append({n, 0, quitar, QString()});
        }
    }
    cambiarLineas(cambios);
}

bool Ayudas::intro(bool dentro)
{
    tras();
    const int a = desdeSel(), b = hastaSel();
    const QTextBlock l = m_doc->findBlock(a);
    const QString t = l.text();
    const int c = a - l.position();
    const auto escribir = [&](int hasta, const QString &s) {
        cambiar(a, hasta, s);
        elegir(a + int(s.size()), a + int(s.size()));
        tras();
        return true;
    };
    const auto blancos = [&](int n) { // hasta donde esté el cursor
        int i = 0;
        while (i < n && i < t.size() && (t[i] == QLatin1Char(' ') || t[i] == QLatin1Char('\t')))
            ++i;
        return t.left(i);
    };
    if (enPropiedades(l) && !dentro && a == b) {
        static const QRegularExpression item(QStringLiteral("^([ \\t]*)-(?:[ \\t]+(.*))?$")), clave(QStringLiteral("^([ \\t]*)(-[ \\t]+)?[^\\s#\\-][^:]*:[ \\t]*$"));
        if (const auto m = item.match(t); m.hasMatch() && c > m.capturedLength(1)) {
            if (m.captured(2).trimmed().isEmpty()) { // vacío: se acaba la lista
                cambiar(l.position(), l.position() + int(t.size()), QString());
                elegir(l.position(), l.position());
                return true;
            }
            return escribir(b, QLatin1Char('\n') + m.captured(1) + QStringLiteral("- "));
        }
        // «tags:» sin nada detrás: empieza una lista, si no la hay ya debajo.
        if (const auto m = clave.match(t); m.hasMatch() && c == t.size() && !item.match(l.next().text()).hasMatch())
            return escribir(b, QLatin1Char('\n') + m.captured(1) + QString(m.capturedLength(2), QLatin1Char(' ')) + QStringLiteral("  - "));
    }
    if (enCodigo(l) && l.userState() > 0)
        return escribir(b, QLatin1Char('\n') + blancos(c));
    if (!dentro && a == b)
        if (const tablas::Tabla x = tablaEn(a); x.vale())
            return poner(x, tablas::filaSiguiente(x, filasOcultas(x)));
    const listas::Marca m = listas::marca(t);
    if (dentro) { // sigue en el mismo elemento
        const QString pre = c >= listas::colgante(t).size() ? listas::colgante(t) : QString();
        return escribir(b, QLatin1Char('\n') + QString(columnas(pre), QLatin1Char(' ')));
    }
    // Lo que hay detrás del cursor pasa a la línea nueva sin sus espacios.
    int hasta = b;
    const auto sinHuecos = [&] {
        while (m_doc->characterAt(hasta) == QLatin1Char(' '))
            ++hasta;
    };
    if (m.vale() && c >= m.total) {
        if (a == b && t.size() == m.total) { // vacío: sube un nivel o sale de la lista
            const QString s = listas::subir(lector(), l.blockNumber());
            cambiar(l.position(), l.position() + int(t.size()), s);
            elegir(l.position() + int(s.size()), l.position() + int(s.size()));
            tras();
            return true;
        }
        sinHuecos();
        return escribir(hasta, QLatin1Char('\n') + t.left(m.sangria) + (m.numero >= 0 ? QString::number(m.numero + 1) + m.vineta.back() : m.vineta) + m.hueco + QLatin1String(m.tarea ? "[ ] " : ""));
    }
    if (listas::esCita(t)) {
        int i = 0;
        while (i < t.size() && (t[i] == QLatin1Char(' ') || t[i] == QLatin1Char('>')))
            ++i;
        if (c >= i) {
            if (a == b && i == t.size()) { // vacía: se acaba la cita
                cambiar(l.position(), l.position() + int(t.size()), QString());
                elegir(l.position(), l.position());
                return true;
            }
            sinHuecos();
            return escribir(hasta, QLatin1Char('\n') + t.left(i));
        }
    }
    return escribir(b, QLatin1Char('\n') + blancos(c));
}

void Ayudas::moverLineas(int sentido)
{
    if (componiendo())
        soltarTeclado();
    if (!editable())
        return;
    unCursor();
    tras();
    const auto linea = lector();
    const int cuantas = m_doc->blockCount();
    listas::Tramo e = listas::elemento(linea, cuantas, m_doc->findBlock(cursor()).blockNumber()), otro;
    if (e.vale() && !enCodigo(m_doc->findBlock(cursor()))) {
        otro = listas::hermano(linea, cuantas, e, sentido);
    } else {
        e = {m_doc->findBlock(desdeSel()).blockNumber(), m_doc->findBlock(hastaSel()).blockNumber()};
        const int n = sentido < 0 ? e.primera - 1 : e.ultima + 1;
        if (n >= 0 && n < cuantas)
            otro = {n, n};
    }
    if (!otro.vale())
        return; // es una lista, pero no hay adónde ir
    const auto texto = [&](listas::Tramo x) {
        QStringList s;
        for (int i = x.primera; i <= x.ultima; ++i)
            s += linea(i);
        return s.join(QLatin1Char('\n'));
    };
    const QString suyo = texto(e), ajeno = texto(otro);
    const int desde = inicio(qMin(e.primera, otro.primera)), hasta = desde + int(suyo.size() + ajeno.size()) + 1;
    const int mover = sentido < 0 ? -int(ajeno.size() + 1) : int(ajeno.size() + 1);
    const int a = desdeSel() + mover, b = hastaSel() + mover;
    const bool alReves = cursor() == desdeSel();
    cambiar(desde, hasta, sentido < 0 ? suyo + QLatin1Char('\n') + ajeno : ajeno + QLatin1Char('\n') + suyo);
    alReves ? elegir(b, a) : elegir(a, b);
    tras();
}

// ---------- Plegado y filtro ----------

bool Ayudas::plegado(const QTextBlock &b) { return dynamic_cast<Pliegue *>(b.userData()) != nullptr; }

bool Ayudas::plegable(const QTextBlock &b)
{
    const int nivel = tituloDe(b);
    if (!nivel && !listas::marca(b.text()).vale())
        return false;
    for (QTextBlock x = b.next(); x.isValid(); x = x.next()) {
        const QString t = x.text();
        if (nivel) {
            if (t.trimmed().isEmpty())
                continue;
            const int otro = tituloDe(x);
            return !otro || otro > nivel;
        }
        return !t.trimmed().isEmpty() && listas::columnaInicial(t) > listas::columnaInicial(b.text()) && !enCodigo(b);
    }
    return false;
}

bool Ayudas::plegar(int linea)
{
    if (!m_doc || !m_prosa || !puedePlegar())
        return false;
    QTextBlock b = m_doc->findBlockByNumber(linea >= 0 ? linea : m_doc->findBlock(cursor()).blockNumber());
    if (linea < 0) { // lo que contiene al cursor
        const int aqui = b.blockNumber();
        const auto titulo = [this](int n) { return tituloDe(m_doc->findBlockByNumber(n)); };
        while (b.isValid() && !plegado(b) && listas::finPlegable(lector(), m_doc->blockCount(), b.blockNumber(), titulo) < aqui + (b.blockNumber() == aqui)) {
            if (tituloDe(b))
                return false;
            b = b.previous();
        }
    }
    if (!b.isValid() || (!plegado(b) && !plegable(b)))
        return false;
    if (plegado(b)) {
        b.setUserData(nullptr);
    } else {
        b.setUserData(new Pliegue);
        m_hayPliegues = true;
        // El cursor no se queda dentro.
        const auto titulo = [this](int n) { return tituloDe(m_doc->findBlockByNumber(n)); };
        const int fin = listas::finPlegable(lector(), m_doc->blockCount(), b.blockNumber(), titulo), n = m_doc->findBlock(cursor()).blockNumber();
        if (n > b.blockNumber() && n <= fin)
            elegir(b.position() + b.length() - 1, b.position() + b.length() - 1);
    }
    repasarVisibles();
    return true;
}

void Ayudas::plegarTodo(bool si)
{
    if (!m_doc || !m_prosa || !puedePlegar())
        return;
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next())
        if (si ? plegable(b) && !plegado(b) : plegado(b))
            b.setUserData(si ? new Pliegue : nullptr);
    m_hayPliegues = si;
    if (si) { // el cursor sube a lo que quede a la vista
        const auto titulo = [this](int n) { return tituloDe(m_doc->findBlockByNumber(n)); };
        const int n = m_doc->findBlock(cursor()).blockNumber();
        for (QTextBlock b = m_doc->begin(); b.isValid() && b.blockNumber() < n;) {
            const int fin = plegado(b) ? listas::finPlegable(lector(), m_doc->blockCount(), b.blockNumber(), titulo) : -1;
            if (fin >= n) {
                elegir(b.position() + b.length() - 1, b.position() + b.length() - 1);
                break;
            }
            b = fin >= 0 ? m_doc->findBlockByNumber(fin + 1) : b.next();
        }
    }
    repasarVisibles();
}

// Si el cursor ha ido a parar a algo plegado (una búsqueda, un enlace, deshacer), se despliega.
void Ayudas::verTodoLoDelCursor()
{
    if (!m_doc->findBlock(cursor()).isVisible())
        repasarVisibles();
}

void Ayudas::repasarVisibles()
{
    if (!puedePlegar())
        return;
    const int aqui = m_doc->findBlock(cursor()).blockNumber();
    const auto linea = lector();
    const auto titulo = [this](int n) { return tituloDe(m_doc->findBlockByNumber(n)); };
    listas::Tramo tabla;
    if (filtrada())
        if (const tablas::Tabla t = tablaEn(m_filtroEn.position()); t.vale())
            tabla = {t.primera + 2, t.ultima};
    m_vistas = m_total = 0;
    int tapadoHasta = -1, a = -1, b = -1, n = 0;
    m_hayPliegues = m_hayOcultos = false;
    for (QTextBlock x = m_doc->begin(); x.isValid(); x = x.next(), ++n) {
        const int antes = tapadoHasta; // lo que tapan los de arriba
        if (plegado(x)) {
            const int fin = listas::finPlegable(linea, m_doc->blockCount(), n, titulo);
            if (fin < 0 || (aqui > n && aqui <= fin)) {
                x.setUserData(nullptr); // ya no hay nada debajo, o el cursor está ahí
            } else {
                m_hayPliegues = true;
                tapadoHasta = qMax(tapadoHasta, fin);
            }
        }
        bool ver = n > antes;
        if (tabla.vale() && n >= tabla.primera && n <= tabla.ultima) {
            const bool pasa = tablas::cuadra(x.text(), m_filtro);
            ++m_total;
            m_vistas += pasa;
            ver = ver && (pasa || (n == aqui && !m_filtrando));
        }
        m_hayOcultos |= !ver;
        if (x.isVisible() != ver) {
            x.setVisible(ver);
            a = a < 0 ? n : a;
            b = n;
        }
    }
    if (a >= 0) {
        const QTextBlock x = m_doc->findBlockByNumber(a), y = m_doc->findBlockByNumber(b);
        m_doc->markContentsDirty(x.position(), y.position() + y.length() - x.position());
        // El editor no se entera solo de que ha cambiado de tamaño.
        QMetaObject::invokeMethod(m_editor, "updateWholeDocument");
        QMetaObject::invokeMethod(m_editor, "q_textChanged");
        dibujarEntera(m_hayOcultos);
    }
    m_hechoHasta = -1;
    polish();
    emit cambioPliegues();
    if (filtrada())
        emit cambioFiltro();
}

QTextBlock Ayudas::bloqueEn(const QTextDocument *d, double y)
{
    // Las líneas escondidas no tienen sitio: se mira la visible anterior.
    int a = 0, b = d->blockCount() - 1;
    auto *capa = d->documentLayout();
    while (a < b) {
        const int medio = (a + b) / 2;
        QTextBlock v = d->findBlockByNumber(medio);
        while (!v.isVisible() && v.blockNumber() > a)
            v = v.previous();
        if (v.isVisible() && capa->blockBoundingRect(v).bottom() > y)
            b = v.blockNumber();
        else
            a = medio + 1;
    }
    QTextBlock r = d->findBlockByNumber(a);
    while (r.isValid() && !r.isVisible() && r.previous().isValid())
        r = r.previous();
    return r;
}

// ---------- Lo que se dibuja ----------

void Ayudas::updatePolish()
{
    if (!m_doc || !m_editor)
        return;
    // Con el Qt 6.4, dibujar una línea que aún no se ha medido (tras cambiar la letra o el ancho) cierra el programa.
    if (!puedePlegar()) {
        auto *capa = m_doc->documentLayout();
        const QTextBlock ultimo = m_doc->lastBlock();
        capa->blockBoundingRect(ultimo); // documentSize() no obliga a medir
        if (!ultimo.layout()->lineCount()) { // y esto, a veces, tampoco
            m_doc->markContentsDirty(0, m_doc->characterCount());
            capa->blockBoundingRect(ultimo);
        }
    }
    const double a = m_desde - m_alto / 2, b = m_desde + m_alto * 1.5;
    const double arriba = relleno(m_editor, "topPadding"), izquierda = relleno(m_editor, "leftPadding");
    m_hechoDesde = a;
    m_hechoHasta = b;
    QList<Trazo> trazos;
    QVariantList marcas;
    if (m_prosa) {
        auto *capa = m_doc->documentLayout();
        const double espacio = QFontMetricsF(m_editor->property("font").value<QFont>()).horizontalAdvance(QLatin1Char(' '));
        const QTextBlock primera = bloqueEn(m_doc, a - arriba);
        const int n0 = primera.blockNumber();

        // La rama del cursor: la guía de su padre, en otro color.
        int ramaCol = -1, ramaDesde = 0, ramaHasta = -1;
        if (m_guias) {
            const QTextBlock aqui = m_doc->findBlock(cursor());
            const int w = listas::columnaInicial(aqui.text());
            if (!aqui.text().trimmed().isEmpty() && w > 0) {
                int tope = 2000;
                for (QTextBlock x = aqui.previous(); x.isValid() && tope-- > 0; x = x.previous()) {
                    const QString t = x.text();
                    const int wi = listas::columnaInicial(t);
                    if (t.trimmed().isEmpty())
                        continue;
                    if (wi < w) {
                        if (listas::marca(t).vale()) {
                            ramaCol = wi;
                            ramaDesde = x.blockNumber() + 1;
                            ramaHasta = aqui.blockNumber();
                            for (QTextBlock y = aqui.next(); y.isValid(); y = y.next()) {
                                if (y.text().trimmed().isEmpty())
                                    continue;
                                if (listas::columnaInicial(y.text()) <= wi)
                                    break;
                                ramaHasta = y.blockNumber();
                            }
                        }
                        break;
                    }
                    if (wi == 0)
                        break;
                }
            }
        }

        // Se empieza un poco antes, para saber en qué lista o llamada se está.
        QTextBlock x = primera;
        for (int tope = 0; tope < 500 && x.previous().isValid(); ++tope) {
            const QString t = x.text();
            if (!t.trimmed().isEmpty() && listas::columnaInicial(t) == 0 && !(listas::esCita(t) && !listas::abreLlamada(t)))
                break;
            x = x.previous();
        }
        QList<int> pila;
        unsigned llamada = 0;
        for (int n = x.blockNumber(); x.isValid(); x = x.next(), ++n) {
            const QString t = x.text();
            const bool vacia = t.trimmed().isEmpty();
            const QRectF r = x.isVisible() ? capa->blockBoundingRect(x).translated(0, arriba) : QRectF();
            if (x.isVisible() && r.y() > b)
                break;
            const bool codigo = enCodigo(x), pintar = n >= n0 && x.isVisible();
            // Llamadas
            unsigned color = 0;
            if (!codigo && listas::abreLlamada(t, &color))
                llamada = color;
            else if (codigo || !listas::esCita(t))
                llamada = 0;
            if (llamada && pintar) {
                QColor c = QColor::fromRgb(llamada);
                trazos.append({QRectF(izquierda - 9, r.y(), 3, r.height()), c});
                c.setAlphaF(0.1f);
                trazos.append({QRectF(izquierda - 6, r.y(), qMax(0.0, width() - izquierda - relleno(m_editor, "rightPadding") + 12), r.height()), c});
            }
            // Guías de las listas
            if (m_guias && !vacia) {
                const int w = listas::columnaInicial(t);
                const bool es = !codigo && listas::marca(t).vale();
                if (w == 0 || codigo)
                    pila.clear();
                while (!pila.isEmpty() && pila.last() >= w)
                    pila.removeLast();
                if (pintar)
                    for (int col : std::as_const(pila)) {
                        const bool activa = col == ramaCol && n >= ramaDesde && n <= ramaHasta;
                        trazos.append({QRectF(qRound(izquierda + (col + 0.5) * espacio), r.y(), 1, r.height()), activa ? m_colorRama : m_colorGuia});
                    }
                if (es && (w == 0 || !pila.isEmpty()))
                    pila += w;
            }
            // Nivel del título y «…» de lo plegado
            if (!pintar || !x.layout()->lineCount())
                continue;
            const int nivel = m_nivel == QLatin1String("no") ? 0 : tituloDe(x);
            const bool cerrado = m_hayPliegues && plegado(x);
            const auto marca = [&](const QString &texto, double donde, const QTextLine &l, bool boton) {
                marcas += QVariantMap{{QStringLiteral("texto"), texto}, {QStringLiteral("x"), donde}, {QStringLiteral("y"), r.y() + l.y()},
                                      {QStringLiteral("alto"), l.height()}, {QStringLiteral("linea"), n}, {QStringLiteral("plegado"), boton}};
            };
            const QTextLine ultima = x.layout()->lineAt(x.layout()->lineCount() - 1);
            double fin = izquierda + ultima.x() + ultima.naturalTextWidth() + 8;
            if (nivel && m_nivel == QLatin1String("izquierda")) {
                marca(QStringLiteral("H%1").arg(nivel), 3, x.layout()->lineAt(0), false);
            } else if (nivel) {
                marca(QStringLiteral("H%1").arg(nivel), fin, ultima, false);
                fin += 22;
            }
            if (cerrado)
                marca(QStringLiteral("…"), fin, ultima, true);
        }
    }
    QVariantList otros;
    pintarOtros(trazos, otros, b);
    if (otros != m_marcasOtros) {
        m_marcasOtros = otros;
        emit cambioOtros();
    }
    if (marcas != m_marcas) {
        m_marcas = marcas;
        emit cambioMarcas();
    }
    if (trazos != m_trazos) {
        m_trazos = trazos;
        update();
    }
}

QSGNode *Ayudas::updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *)
{
    delete viejo;
    if (m_trazos.isEmpty())
        return nullptr;
    auto *raiz = new QSGNode;
    for (const Trazo &t : std::as_const(m_trazos)) {
        QSGRectangleNode *r = window()->createRectangleNode();
        r->setRect(t.zona);
        r->setColor(t.color);
        raiz->appendChildNode(r);
    }
    return raiz;
}
