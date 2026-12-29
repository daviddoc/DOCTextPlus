#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// Versiones anteriores de las notas y copias de recuperación.
// Viven en los datos del programa, en este equipo: nunca dentro de la bóveda.
class Historial
{
public:
    struct Version {
        QString archivo;
        QDateTime fecha;
        qint64 tamano = 0;
    };

    // «base»: carpeta de datos del programa. «boveda»: ruta de la bóveda (cada una lleva lo suyo).
    Historial(const QString &base, const QString &boveda);

    // Guarda una versión. Sin «siempre», como mucho una cada diez minutos. No repite la última.
    bool anotar(const QString &ruta, const QString &texto, bool siempre = false,
                const QDateTime &ahora = QDateTime::currentDateTime());
    QList<Version> versiones(const QString &ruta) const; // la más reciente, primero
    QStringList conHistorial() const; // rutas de todas las notas que tienen versiones
    static QString leer(const QString &archivo, bool *bien = nullptr);
    void mover(const QString &desde, const QString &hasta);

    // Texto sin guardar, por si el programa se cierra o no se puede escribir en la bóveda.
    bool ponerRecuperacion(const QString &ruta, const QString &texto);
    void quitarRecuperacion(const QString &ruta);
    QString recuperacion(const QString &ruta, bool *hay) const;
    QStringList pendientes() const; // rutas con recuperación

    // Todo lo de 24 horas; una al día durante 30 días; una a la semana hasta 6 meses. 50 MB en total.
    void podar(const QDateTime &ahora = QDateTime::currentDateTime(), qint64 tope = 50 * 1024 * 1024);

private:
    QString carpeta(const QString &ruta) const;
    QString m_raiz;
};
