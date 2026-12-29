#pragma once

#include <QColor>
#include <QObject>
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
    Q_PROPERTY(QString letraEditor READ letraEditor CONSTANT)
    Q_PROPERTY(int letra READ letra WRITE ponerLetra NOTIFY cambioLetra) // tamaño del texto de las notas, en píxeles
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
    static int letraNormal() { return tactil() ? 17 : 15; }
    int letra() const { return m_letra; }
    void ponerLetra(int n); // entre 10 y 32
    QString letraEditor() const { return QStringLiteral("DejaVu Sans Mono"); }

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

private:
    static QColor mezcla(const QColor &a, const QColor &b, double cuanto);
    int m_letra;
    bool m_claro = false;
};

// Iconos de Breeze teñidos del color que toque: «image://icono/<nombre>/<color>».
class Iconos : public QQuickImageProvider
{
public:
    Iconos() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *tamano, const QSize &pedido) override;
};
