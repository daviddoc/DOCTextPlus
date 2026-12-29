#pragma once

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

// Colores para los archivos de texto que no son Markdown, según su extensión. En CSV y TSV, cada columna del suyo.
class ColoresDeCodigo : public QSyntaxHighlighter
{
public:
    // Nulo si para ese archivo no hay colores.
    static ColoresDeCodigo *para(const QString &nombre, QTextDocument *documento);
    // El separador más frecuente fuera de comillas: coma, punto y coma o tabulador.
    static QChar separador(const QString &linea);

protected:
    void highlightBlock(const QString &texto) override;

private:
    enum Clase { Csv, Marcas, Css, Json, Yaml, Ini, Python, Codigo, Guion, Sql };
    enum Estado { Normal = 0, Comentario = 1, Texto = 2, TextoDoble = 3, Etiqueta = 4, EnComillas = 5, EnComillasSimples = 6, Dentro = 7 };

    ColoresDeCodigo(Clase clase, QTextDocument *documento);
    void ponerColores();
    void csv(const QString &t);
    void marcas(const QString &t);
    void yaml(const QString &t);
    void codigo(const QString &t);
    void pintar(qsizetype a, qsizetype b, const QTextCharFormat &f) { setFormat(int(a), int(b - a), f); }

    Clase m_clase;
    QTextCharFormat m_tenue, m_clave, m_texto, m_numero, m_nombre, m_etiqueta, m_columnas[6], m_titulos[6];
};
