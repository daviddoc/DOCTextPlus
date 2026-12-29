#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantMap>

// Pide una carpeta con el selector que tenga el sistema en el portal (por ejemplo, DOCFiles).
// Si no hay portal, avisa con «sinPortal» y la interfaz usa el de Qt.
class Selector : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void pedirCarpeta(const QString &titulo);

signals:
    void elegida(const QUrl &carpeta);
    void sinPortal();

private slots:
    void respuesta(uint codigo, const QVariantMap &datos);

private:
    QString m_peticion;
    int m_numero = 0;
};
