#pragma once

#include <QObject>
#include <QVariantMap>

// Atajos de teclado: los que ha cambiado la persona y cómo se escriben.
class Teclas : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap cambiados READ cambiados NOTIFY cambio) // orden → atajo; vacío: sin atajo
public:
    explicit Teclas(QObject *padre = nullptr);

    QVariantMap cambiados() const { return m_cambiados; }
    Q_INVOKABLE void poner(const QString &orden, const QString &atajo);
    Q_INVOKABLE void restablecer(const QString &orden);
    Q_INVOKABLE void restablecerTodo();
    Q_INVOKABLE void releer();
    // «Ctrl+Shift+F» a partir de una pulsación; vacío si solo son teclas de función (Ctrl, Mayús…).
    Q_INVOKABLE QString deTecla(int tecla, int modificadores) const;
    // Para enseñarlo: «Ctrl+Mayús+F».
    Q_INVOKABLE QString bonito(const QString &atajo) const;

signals:
    void cambio();

private:
    void guardar();
    QVariantMap m_cambiados;
};
