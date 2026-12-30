#pragma once

#include <QObject>

// Una sola ventana en el ordenador: si el programa ya está abierto, lo que se pida abrir se le pasa a él.
// En Linux, por D-Bus; en Windows, con un mensaje entre ventanas. En Android no hace falta.
class Unica : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "es.doc.doctextplus")
public:
    using QObject::QObject;
    ~Unica() override;
    // Falso: ya había otra y se ha quedado con el encargo. «ruta»: archivo o carpeta, o nada.
    bool primera(const QString &ruta);

public slots:
    Q_SCRIPTABLE void abrir(const QString &ruta, const QString &testigo);

signals:
    void pedido(const QString &ruta);

private:
    void *m_ventana = nullptr, *m_cerrojo = nullptr;
};
