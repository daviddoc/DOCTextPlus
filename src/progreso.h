#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>

// Cómo va cada tarjeta. En «.doctext/tarjetas-plus.json», con la misma forma que el de DOCText, que solo se lee la primera vez
// para seguir por donde se iba. Sin bóveda, o si no se puede escribir en ella, en los datos del programa.
class Progreso : public QObject
{
    Q_OBJECT
public:
    explicit Progreso(QObject *padre = nullptr);
    ~Progreso() override;
    static Progreso *actual(); // nulo si no hay (pruebas)

    void ponerBoveda(const QString &raiz, bool escribible);
    void mudar(const QString &desde, const QString &hasta); // un mazo, o una carpeta con ellos
    void ya();
    // Con qué nombre se guarda: el camino dentro de la bóveda; uno de fuera, su nombre (en el móvil la dirección cambia cada vez).
    QString nombreDe(const QString &archivo, const QString &nombre) const;
    // Dónde está lo aprendido de un mazo. El móvil lo abre desde fuera («ext:nombre») y el ordenador, por su camino:
    // si por el nombre solo puede ser uno, es el mismo.
    QString mazoDe(const QString &nombre);

    QJsonObject estado(const QString &mazo, const QString &id);
    void poner(const QString &mazo, const QString &id, const QJsonObject &estado); // vacío, se quita
    void cambiarId(const QString &mazo, const QString &de, const QString &a);
    int nuevasHoy(const QString &mazo);
    void sumarNueva(const QString &mazo, int cuantas);
    QJsonObject test(const QString &mazo);
    void ponerTest(const QString &mazo, const QJsonObject &t);
    void reiniciar(const QString &mazo);
    QVariant ajuste(const QString &clave, const QVariant &defecto);
    void ponerAjuste(const QString &clave, const QVariant &valor);
    bool traido() { leer(); return m_traido; } // del de DOCText, ahora

signals:
    void cambio();
    void fallo(const QString &error);

private:
    QString archivo() const;
    void leer();
    void guardar();
    static void fundir(QJsonObject &en, const QJsonObject &otro); // de cada tarjeta, lo último que se hizo
    QJsonObject mazo(const QString &m) const { return m_datos.value(QLatin1String("mazos")).toObject().value(m).toObject(); }
    void ponerMazo(const QString &m, const QJsonObject &o);

    QString m_raiz;
    bool m_escribible = false, m_leido = false, m_traido = false, m_avisado = false;
    QJsonObject m_datos;
    QTimer m_espera;
};
