#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

// Da formato al Markdown mientras se escribe. No cambia el texto: los símbolos
// (#, **, -) siguen ahí, en gris.
class Resaltador : public QSyntaxHighlighter
{
public:
    Resaltador(QTextDocument *documento, int tamanoBase);

protected:
    void highlightBlock(const QString &texto) override;

private:
    enum Estado { Normal = 0, EnBloqueDeCodigo = 1, EnPropiedades = 2 };

    // Añade un formato sin borrar el que ya hubiera (negrita dentro de un título).
    void mezclar(int inicio, int longitud, const QTextCharFormat &formato);
    void ponerColores();
    void enLinea(const QString &texto);

    int m_tamanoBase;
    QTextCharFormat m_simbolo, m_negrita, m_cursiva, m_codigo, m_lista, m_enlace, m_etiqueta, m_resaltado;
    QRegularExpression m_reTitulo, m_reLista, m_reValla, m_reCodigo;
    QRegularExpression m_reNegrita, m_reCursiva, m_reEnlace, m_reEtiqueta, m_reResaltado;
};
