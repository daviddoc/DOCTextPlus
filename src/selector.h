#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantMap>

// Pide una carpeta o un archivo con el selector que tenga el sistema en el portal (por ejemplo, DOCFiles).
// Si no hay portal, avisa con «sinPortal» y la interfaz usa el de Qt.
class Selector : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void pedirCarpeta(const QString &titulo) { pedir(titulo, true); }
    Q_INVOKABLE void pedirArchivo(const QString &titulo) { pedir(titulo, false); }

signals:
    void elegida(const QUrl &carpeta);
    void elegidoArchivo(const QUrl &archivo);
    void sinPortal(bool carpeta);

private slots:
    void respuesta(uint codigo, const QVariantMap &datos);

private:
    void pedir(const QString &titulo, bool carpeta);
    bool m_carpeta = true;
    QString m_peticion;
    int m_numero = 0;
};
