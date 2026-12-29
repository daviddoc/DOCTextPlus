#pragma once

#include "teclado.h"

#include <QInputMethodEvent>
#include <QTextCharFormat>

// Un teclado de Android de mentira: manda al editor lo mismo que el Qt de Android (las palabras a medias, lo que borra, la
// palabra que vuelve a coger al tocarla) cuando se usa un teclado como el de Google.
class Movil
{
public:
    Movil()
    {
        teclado::dePrueba = [this](bool olvidar) { parar(); if (olvidar) soltar(); };
    }
    ~Movil() { teclado::dePrueba = nullptr; }

    // Como quien escribe: letras en una palabra a medias; espacio y signos, de una vez.
    void escribir(const QString &s)
    {
        for (const QChar c : s) {
            if (c.isLetterOrNumber()) {
                poner(m_texto + c);
            } else if (c == QLatin1Char(' ') && !m_texto.isEmpty()) {
                comprometer(m_texto + c);
            } else {
                acabar();
                comprometer(c);
            }
            QCoreApplication::processEvents();
        }
    }
    void intro() { escribir(QStringLiteral("\n")); }
    void borrar()
    {
        if (!m_texto.isEmpty()) {
            poner(m_texto.chopped(1));
        } else {
            QInputMethodEvent e;
            e.setCommitString({}, -1, 1);
            mandar(e);
        }
        QCoreApplication::processEvents();
    }
    // Al tocar una palabra, el teclado la coge: sale del texto y queda a medias.
    void coger(int desde, int hasta, const QString &doc)
    {
        acabar();
        m_texto = doc.mid(desde, hasta - desde);
        m_inicio = desde;
        reanudar();
        QCoreApplication::processEvents();
    }
    // Lo que hace Qt al acabar cada orden: si recuerda una palabra y el cursor está en ella, la vuelve a poner a medias.
    void reanudar()
    {
        const int c = absoluta();
        if (m_cursor >= 0 || m_texto.isEmpty() || m_texto.contains(QLatin1Char('\n')) || c < m_inicio || c > m_inicio + m_texto.size())
            return;
        m_cursor = c;
        QInputMethodEvent e(m_texto, {{QInputMethodEvent::Cursor, c - m_inicio, 1}, raya()});
        e.setCommitString({}, m_inicio - c, int(m_texto.size()));
        mandar(e);
    }
    void acabar() { parar(); soltar(); }

private:
    static QObject *quien() { return QGuiApplication::focusObject(); }
    static void mandar(QInputMethodEvent &e) { if (quien()) QCoreApplication::sendEvent(quien(), &e); }
    static int pregunta(Qt::InputMethodQuery q)
    {
        QInputMethodQueryEvent e(q);
        if (quien())
            QCoreApplication::sendEvent(quien(), &e);
        return e.value(q).toInt();
    }
    static int absoluta() { return pregunta(Qt::ImAbsolutePosition); }
    static int bloque() { return absoluta() - pregunta(Qt::ImCursorPosition); }
    QInputMethodEvent::Attribute raya() const
    {
        QTextCharFormat f;
        f.setFontUnderline(true);
        return {QInputMethodEvent::TextFormat, 0, int(m_texto.size()), f};
    }
    void soltar() { m_texto.clear(); m_inicio = m_cursor = -1; }
    void parar()
    {
        if (m_cursor < 0)
            return;
        const int aqui = m_cursor - bloque();
        m_cursor = -1;
        QInputMethodEvent e;
        e.setCommitString(m_texto);
        mandar(e);
        QInputMethodEvent s({}, {{QInputMethodEvent::Selection, aqui, 0}});
        mandar(s);
    }
    void poner(const QString &nuevo)
    {
        const bool estaba = m_cursor >= 0;
        const int viejo = int(m_texto.size()), c = absoluta();
        if (m_inicio < 0)
            m_inicio = c;
        m_texto = nuevo;
        if (!nuevo.isEmpty() && !nuevo.contains(QLatin1Char('\n'))) {
            m_cursor = m_inicio + int(nuevo.size());
            QInputMethodEvent e(nuevo, {raya(), {QInputMethodEvent::Cursor, int(nuevo.size()), 1}});
            if (viejo > 0 && !estaba)
                e.setCommitString({}, m_inicio - c, viejo);
            mandar(e);
            return;
        }
        m_cursor = -1;
        QInputMethodEvent e;
        if (estaba)
            e.setCommitString(nuevo);
        else
            e.setCommitString(nuevo, m_inicio - c, viejo);
        if (nuevo.isEmpty())
            soltar();
        mandar(e);
    }
    void comprometer(const QString &s) { poner(s); acabar(); }

    QString m_texto;
    int m_inicio = -1, m_cursor = -1;
};
