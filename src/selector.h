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
    Q_INVOKABLE void pedirCarpeta(const QString &titulo) { pedir(titulo, QStringLiteral("carpeta")); }
    Q_INVOKABLE void pedirArchivo(const QString &titulo) { pedir(titulo, QStringLiteral("archivo")); }
    Q_INVOKABLE void pedirVarios(const QString &titulo) { pedir(titulo, QStringLiteral("varios")); }
    Q_INVOKABLE void pedirNotas(const QString &titulo, const QString &carpeta) { pedir(titulo, QStringLiteral("notas"), {}, carpeta); } // para importar
    // Dónde guardar algo. El sistema pregunta si ya existe. «carpeta»: por dónde empezar.
    Q_INVOKABLE void pedirDestino(const QString &titulo, const QString &nombre, const QString &carpeta) { pedir(titulo, QStringLiteral("destino"), nombre, carpeta); }

signals:
    void elegida(const QUrl &carpeta);
    void elegidoArchivo(const QUrl &archivo);
    void elegidasNotas(const QUrl &archivo);
    void elegidos(const QList<QUrl> &archivos);
    void elegidoDestino(const QUrl &archivo);
    void sinPortal(const QString &que, const QString &nombre, const QString &carpeta); // «carpeta», «archivo», «varios» o «destino»

private slots:
    void respuesta(uint codigo, const QVariantMap &datos);

private:
    void pedir(const QString &titulo, const QString &que, const QString &nombre = {}, const QString &carpeta = {});
    QString m_que, m_nombre, m_carpeta;
    QString m_peticion;
    int m_numero = 0;
};
