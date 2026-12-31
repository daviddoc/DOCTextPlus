#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>

// Los ajustes que van con la bóveda, en «.doctext/ajustes-plus.json». Solo si se pide: hay archivo o no lo hay.
// Los de DOCText están en otro archivo, que no se toca. No viajan los de cada pantalla: tamaños, paneles y barra del móvil.
class Viaje : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool activo READ activo NOTIFY cambio)
public:
    explicit Viaje(QObject *padre = nullptr);
    ~Viaje() override { ya(); }

    bool activo() const { return m_activo; }
    Q_INVOKABLE void ponerBoveda(const QString &raiz, bool escribible); // si los lleva, los trae
    Q_INVOKABLE QString llevar(bool si);                                // el error, o vacío
    Q_INVOKABLE void tocar(); // ha cambiado alguno: se apuntan enseguida
    void ya();                // sin esperar

    static QJsonObject reunir();
    static void aplicar(const QJsonObject &o);

signals:
    void cambio();
    void traidos(); // hay que volver a leerlos

private:
    QString archivo() const { return m_raiz + QStringLiteral("/.doctext/ajustes-plus.json"); }
    QString guardar();
    QString m_raiz;
    bool m_escribible = false, m_activo = false;
    QJsonObject m_ultimos;
    QTimer m_espera;
};
