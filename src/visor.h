#pragma once

#include <QObject>

// Una parte que se carga la primera vez que hace falta: el visor de PDF o el audio.
class Visor : public QObject
{
    Q_OBJECT
public:
    enum Que { Pdf, Audio };
    explicit Visor(Que que = Pdf, QObject *padre = nullptr) : QObject(padre), m_que(que) {}
    Q_INVOKABLE bool hay(); // falso: falta la librería (ver «falta»)
    // Un enlace con «#page=5»: la página se guarda hasta que el visor la recoge.
    Q_INVOKABLE void pedir(const QString &archivo, int pagina)
    {
        m_pedido = archivo;
        m_pagina = pagina;
        emit pedida();
    }
    Q_INVOKABLE QString falta() const { return m_falta; }
    Q_INVOKABLE int recoger(const QString &archivo)
    {
        if (archivo != m_pedido)
            return 0;
        m_pedido.clear();
        return m_pagina;
    }

signals:
    void pedida();

private:
    QString m_pedido;
    int m_pagina = 0;
    Que m_que;
    bool m_hay = false;
    QString m_falta;
};
