#pragma once

#include <QObject>
#include <QVariant>

// Una parte que se carga la primera vez que hace falta: el visor de PDF o el audio.
class Visor : public QObject
{
    Q_OBJECT
public:
    enum Que { Pdf, Audio };
    explicit Visor(Que que = Pdf, QObject *padre = nullptr) : QObject(padre), m_que(que) {}
    Q_INVOKABLE bool hay(); // falso: falta la librería (ver «falta»)
    // Un enlace con «#page=5»: el sitio se guarda hasta que el visor lo recoge. «rect»: «x1,y1,x2,y2» en puntos.
    Q_INVOKABLE void pedir(const QString &archivo, int pagina, const QString &rect = {}, const QString &cita = {})
    {
        m_pedido = archivo;
        m_sitio = {{QStringLiteral("pagina"), pagina}, {QStringLiteral("rect"), rect}, {QStringLiteral("cita"), cita}};
        emit pedida();
    }
    Q_INVOKABLE QString falta() const { return m_falta; }
    Q_INVOKABLE QVariantMap recoger(const QString &archivo)
    {
        if (archivo != m_pedido)
            return {};
        m_pedido.clear();
        return m_sitio;
    }

signals:
    void pedida();

private:
    QString m_pedido;
    QVariantMap m_sitio;
    Que m_que;
    bool m_hay = false;
    QString m_falta;
};
