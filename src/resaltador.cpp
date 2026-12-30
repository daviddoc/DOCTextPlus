#include "resaltador.h"
#include "tema.h"

#include <QFont>
#include <QTextBlock>
#include <QTextDocument>

Resaltador::Resaltador(QTextDocument *documento, int tamanoBase)
    : QSyntaxHighlighter(documento)
    , m_tamanoBase(tamanoBase)
    , m_reTitulo(QStringLiteral(R"(^(#{1,6})\s+)"))
    , m_reLista(QStringLiteral(R"(^\s*([-*+]|\d+[.)])\s+(\[[ xX]\]\s)?)"))
    , m_reValla(QStringLiteral(R"(^\s*(```|~~~))"))
    , m_reCodigo(QStringLiteral(R"(`[^`]+`)"))
    , m_reNegrita(QStringLiteral(R"((\*\*|__)(?=\S)(.+?)(?<=\S)\1)"))
    , m_reCursiva(QStringLiteral(
          R"((?<![*\w])\*(?![*\s])[^*]+(?<![*\s])\*(?!\*)|(?<![_\w])_(?![_\s])[^_]+(?<![_\s])_(?![_\w]))"))
    , m_reEnlace(QStringLiteral(R"(!?\[\[[^\]\n]+\]\])"))
    , m_reEtiqueta(QStringLiteral(R"((?<![\p{L}\p{N}_#/&\\])#(?=[^#]*[^#0-9\s])[^\s\x{2000}-\x{206F}'!"#$%&()*+,.:;<=>?@^`{|}~\[\]\\]+)"))
    , m_reResaltado(QStringLiteral(R"(==(?=\S)[^=\n]+?(?<=\S)==)"))
{
    connect(Tema::actual(), &Tema::cambio, this, [this] {
        ponerColores();
        rehighlight();
    });
    // Solo los títulos llevan su tamaño puesto; lo demás sigue al del editor.
    connect(Tema::actual(), &Tema::cambioLetra, this, [this] {
        const int antes = m_tamanoBase;
        m_tamanoBase = Tema::actual()->letra();
        if (antes == m_tamanoBase)
            return;
        for (QTextBlock b = this->document()->begin(); b.isValid(); b = b.next())
            if (b.text().startsWith(QLatin1Char('#')))
                rehighlightBlock(b);
    });
    ponerColores();
}

void Resaltador::ponerColores()
{
    const Tema *t = Tema::actual();
    m_simbolo.setForeground(t->tenue());
    m_negrita.setFontWeight(QFont::Bold);
    m_cursiva.setFontItalic(true);
    m_codigo.setFontFamilies({t->letraEditor()});
    m_codigo.setForeground(t->neutro());
    m_lista.setForeground(t->acento());
    m_lista.setFontWeight(QFont::Bold);
    m_enlace.setForeground(t->enlace());
    m_etiqueta.setForeground(t->positivo());
    m_resaltado.setBackground(QColor(255, 208, 0, 90));
}

void Resaltador::mezclar(int inicio, int longitud, const QTextCharFormat &formato)
{
    for (int i = inicio; i < inicio + longitud; ++i) {
        QTextCharFormat f = format(i);
        f.merge(formato);
        setFormat(i, 1, f);
    }
}

void Resaltador::highlightBlock(const QString &texto)
{
    // Propiedades (YAML) del principio de la nota.
    const bool raya = texto == QLatin1String("---");
    if ((raya && currentBlock().blockNumber() == 0) || previousBlockState() == EnPropiedades) {
        setFormat(0, int(texto.size()), m_simbolo);
        setCurrentBlockState(raya && previousBlockState() == EnPropiedades ? Normal : EnPropiedades);
        return;
    }

    const bool valla = m_reValla.match(texto).hasMatch();
    if (previousBlockState() == EnBloqueDeCodigo) {
        setFormat(0, int(texto.size()), m_codigo);
        if (valla)
            mezclar(0, int(texto.size()), m_simbolo);
        setCurrentBlockState(valla ? Normal : EnBloqueDeCodigo);
        return;
    }
    if (valla) {
        setFormat(0, int(texto.size()), m_codigo);
        mezclar(0, int(texto.size()), m_simbolo);
        setCurrentBlockState(EnBloqueDeCodigo);
        return;
    }
    setCurrentBlockState(Normal);
    if (texto.size() > 100000)
        return; // una línea así no la ha escrito nadie: sin colores, para no tardar más

    const auto titulo = m_reTitulo.match(texto);
    if (titulo.hasMatch()) {
        static constexpr double escala[] = {1.7, 1.45, 1.25, 1.12, 1.0, 1.0};
        const int nivel = int(titulo.capturedLength(1));
        QTextCharFormat f;
        f.setProperty(QTextFormat::FontPixelSize, qRound(m_tamanoBase * escala[nivel - 1]));
        f.setFontWeight(QFont::Bold);
        setFormat(0, int(texto.size()), f);
        mezclar(0, nivel, m_simbolo);
    } else {
        const auto lista = m_reLista.match(texto);
        if (lista.hasMatch())
            mezclar(0, int(QString(QLatin1Char('.') + lista.captured(0)).trimmed().size()) - 1, m_lista); // sin el espacio: si no, Qt colorea también la palabra a medias
    }
    enLinea(texto);
}

void Resaltador::enLinea(const QString &texto)
{
    // Lo que va entre comillas invertidas no lleva negritas ni cursivas.
    QString libre = texto;
    for (auto it = m_reCodigo.globalMatch(texto); it.hasNext();) {
        const auto c = it.next();
        const int inicio = int(c.capturedStart());
        const int largo = int(c.capturedLength());
        mezclar(inicio, largo, m_codigo);
        mezclar(inicio, 1, m_simbolo);
        mezclar(inicio + largo - 1, 1, m_simbolo);
        libre.replace(inicio, largo, QString(largo, QLatin1Char('x')));
    }
    for (auto it = m_reEnlace.globalMatch(libre); it.hasNext();) {
        const auto c = it.next();
        const int inicio = int(c.capturedStart());
        const int largo = int(c.capturedLength());
        mezclar(inicio, largo, m_enlace);
        libre.replace(inicio, largo, QString(largo, QLatin1Char('x')));
    }
    for (auto it = m_reEtiqueta.globalMatch(libre); it.hasNext();) {
        const auto c = it.next();
        const int inicio = int(c.capturedStart());
        const int largo = int(c.capturedLength());
        mezclar(inicio, largo, m_etiqueta);
        libre.replace(inicio, largo, QString(largo, QLatin1Char('x')));
    }
    const auto marcar = [&](const QRegularExpression &re, const QTextCharFormat &formato, int simbolos) {
        for (auto it = re.globalMatch(libre); it.hasNext();) {
            const auto c = it.next();
            const int inicio = int(c.capturedStart());
            const int largo = int(c.capturedLength());
            mezclar(inicio, largo, formato);
            mezclar(inicio, simbolos, m_simbolo);
            mezclar(inicio + largo - simbolos, simbolos, m_simbolo);
        }
    };
    marcar(m_reResaltado, m_resaltado, 2);
    marcar(m_reNegrita, m_negrita, 2);
    marcar(m_reCursiva, m_cursiva, 1);
}
