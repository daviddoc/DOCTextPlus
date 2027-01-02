#pragma once

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QQuickImageProvider>

// Colores de Breeze (KDE), en oscuro y en claro. En QML se usa como «tema».
class Tema : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool claro READ claro WRITE ponerClaro NOTIFY cambio)
#define COLOR(n) Q_PROPERTY(QColor n READ n NOTIFY cambio)
    COLOR(vista) COLOR(ventana) COLOR(cabecera) COLOR(texto) COLOR(tenue) COLOR(acento) COLOR(enlace)
    COLOR(negativo) COLOR(neutro) COLOR(positivo) COLOR(borde) COLOR(sobre) COLOR(pulsado) COLOR(marcado)
    COLOR(seleccion) COLOR(sobreAcento) COLOR(fondoNegativo) COLOR(fondoPositivo) COLOR(lineaActiva) COLOR(hallado)
#undef COLOR
    Q_PROPERTY(bool tactil READ tactil CONSTANT) // botones y filas más grandes
    Q_PROPERTY(QString letraEditor READ letraEditor WRITE ponerFuente NOTIFY cambioLetra)
    Q_PROPERTY(QString fuenteNormal READ fuenteNormal CONSTANT)
    Q_PROPERTY(int cursorForma READ cursorForma WRITE ponerCursorForma NOTIFY cambioCursor) // 0 barra, 1 bloque, 2 subrayado
    Q_PROPERTY(QString cursorColor READ cursorColor WRITE ponerCursorColor NOTIFY cambioCursor) // «#rrggbb»; vacío, el del texto
    Q_PROPERTY(bool cursorParpadeo READ cursorParpadeo WRITE ponerCursorParpadeo NOTIFY cambioCursor)
    Q_PROPERTY(int anchoTexto READ anchoTexto WRITE ponerAnchoTexto NOTIFY cambioAncho) // 0 todo, 1 con un máximo, 2 con un máximo y centrado
    Q_PROPERTY(int letra READ letra NOTIFY cambioLetra) // tamaño del texto de las notas, en píxeles
    Q_PROPERTY(int letraPuesta READ letraPuesta WRITE ponerLetra NOTIFY cambioLetra) // el elegido: no depende del tamaño de la interfaz
    Q_PROPERTY(int letraNormal READ letraNormal CONSTANT)

public:
    explicit Tema(QObject *padre = nullptr);
    static Tema *actual(); // el del programa, o uno oscuro si no hay (pruebas)

    bool claro() const { return m_claro; }
    void ponerClaro(bool si);
    static bool tactil()
    {
#ifdef Q_OS_ANDROID
        return true;
#else
        static const bool si = qEnvironmentVariableIsSet("DOCTEXT_TACTIL"); // para las pruebas
        return si;
#endif
    }
    // Dónde se ha tocado la pantalla por última vez, en la ventana; (-1, -1) si lo último ha sido el ratón.
    Q_INVOKABLE static QPointF dedo() { return s_dedo; }
    static void ponerDedo(const QPointF &p) { s_dedo = p; }
    static int letraNormal() { return tactil() ? 17 : 15; }
    int letra() const { return qRound(m_letra / m_escala); }
    int letraPuesta() const { return m_letra; }
    void ponerLetra(int n); // entre 10 y 32
    static QString fuenteNormal() { return QStringLiteral("DejaVu Sans Mono"); }
    QString letraEditor() const { return m_fuente; }
    void ponerFuente(const QString &f);
    Q_INVOKABLE QStringList fuentes() const;             // las del equipo: primero las de ancho fijo
    Q_INVOKABLE bool anchoFijo(const QString &f) const; // con las demás, las tablas no se ven alineadas
    int cursorForma() const { return m_cursorForma; }
    void ponerCursorForma(int f);
    QString cursorColor() const { return m_cursorColor; }
    void ponerCursorColor(const QString &c);
    bool cursorParpadeo() const { return m_cursorParpadeo; }
    void ponerCursorParpadeo(bool si);
    int anchoTexto() const { return m_anchoTexto; }
    void ponerAnchoTexto(int a);
    Q_INVOKABLE void releer(); // los ajustes han llegado con la bóveda
    static int escalaPuesta(); // el tamaño de la interfaz, en tanto por ciento

    QColor vista() const { return m_claro ? QColor(255, 255, 255) : QColor(20, 22, 24); }
    QColor ventana() const { return m_claro ? QColor(239, 240, 241) : QColor(32, 35, 38); }
    QColor cabecera() const { return m_claro ? QColor(222, 224, 226) : QColor(41, 44, 48); }
    QColor texto() const { return m_claro ? QColor(35, 38, 41) : QColor(252, 252, 252); }
    QColor tenue() const { return m_claro ? QColor(112, 125, 138) : QColor(161, 169, 177); }
    QColor acento() const { return QColor(61, 174, 233); }
    QColor enlace() const { return m_claro ? QColor(41, 128, 185) : QColor(29, 153, 243); }
    QColor negativo() const { return QColor(218, 68, 83); }
    QColor neutro() const { return QColor(246, 116, 0); }
    QColor positivo() const { return QColor(39, 174, 96); }
    // Derivados
    QColor borde() const { return mezcla(ventana(), texto(), 0.2); }
    QColor sobre() const { return mezcla(ventana(), acento(), 0.15); }
    QColor pulsado() const { return mezcla(ventana(), acento(), 0.35); }
    QColor marcado() const { return mezcla(ventana(), acento(), 0.28); }
    QColor seleccion() const { return m_claro ? QColor(163, 212, 250) : QColor(30, 87, 116); } // las alternas de Breeze: se lee mejor el formato
    QColor sobreAcento() const { return m_claro ? QColor(255, 255, 255) : QColor(20, 22, 24); }
    QColor fondoNegativo() const { return mezcla(ventana(), negativo(), 0.3); }
    QColor fondoPositivo() const { return mezcla(ventana(), positivo(), 0.25); }
    QColor hallado() const { return m_claro ? QColor(255, 214, 90) : QColor(120, 92, 10); }
    QColor lineaActiva() const { return mezcla(vista(), texto(), 0.045); }

signals:
    void cambio();
    void antesDeLetra(); // para apuntar por dónde se va
    void cambioLetra();
    void cambioCursor();
    void cambioAncho();

private:
    static inline QPointF s_dedo{-1, -1};
    static QColor mezcla(const QColor &a, const QColor &b, double cuanto);
    void leer();
    int m_letra;
    double m_escala = 1;
    bool m_claro = false, m_cursorParpadeo = true;
    int m_cursorForma = 0, m_anchoTexto = 0;
    QString m_fuente = fuenteNormal(), m_cursorColor;
};

// Iconos de Breeze teñidos del color que toque: «image://icono/<nombre>/<color>».
class Iconos : public QQuickImageProvider
{
public:
    Iconos() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *tamano, const QSize &pedido) override;
};
