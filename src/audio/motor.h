#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class QAudioOutput;
class QMediaPlayer;

// Lo que suena. Va en una librería aparte que solo se carga con el primer audio.
class MotorAudio : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString archivo READ archivo NOTIFY cambioArchivo)
    Q_PROPERTY(bool sonando READ sonando NOTIFY cambioEstado)
    Q_PROPERTY(qint64 posicion READ posicion NOTIFY cambioPosicion) // en milisegundos
    Q_PROPERTY(qint64 duracion READ duracion NOTIFY cambioDuracion)
    Q_PROPERTY(double velocidad READ velocidad WRITE ponerVelocidad NOTIFY cambioVelocidad)
    Q_PROPERTY(double volumen READ volumen WRITE ponerVolumen NOTIFY cambioVolumen)
    Q_PROPERTY(QString error READ error NOTIFY cambioError)
    // Los audios de la misma carpeta, por nombre (el 2 antes que el 10).
    Q_PROPERTY(QStringList lista READ lista NOTIFY cambioArchivo)
public:
    explicit MotorAudio(QObject *padre = nullptr);
    ~MotorAudio() override;

    QString archivo() const { return m_archivo; }
    bool sonando() const;
    qint64 posicion() const;
    qint64 duracion() const;
    double velocidad() const { return m_velocidad; }
    void ponerVelocidad(double v);
    double volumen() const;
    void ponerVolumen(double v);
    QString error() const { return m_error; }
    QStringList lista() const { return m_lista; }

    // Abre un audio y sigue por donde se dejó (salvo «desdeCero»).
    Q_INVOKABLE void abrir(const QString &archivo, bool desdeCero = false);
    Q_INVOKABLE void alternar();
    Q_INVOKABLE void pausar();
    Q_INVOKABLE void irA(qint64 ms);
    Q_INVOKABLE void saltar(qint64 ms) { irA(posicion() + ms); }
    Q_INVOKABLE void cerrar();
    Q_INVOKABLE qint64 guardado(const QString &archivo) const; // por dónde se iba en ese
    Q_INVOKABLE static QString nombre(const QString &archivo); // sin carpeta ni extensión
    Q_INVOKABLE static QString reloj(qint64 ms);

signals:
    void cambioArchivo();
    void cambioEstado();
    void cambioPosicion();
    void cambioDuracion();
    void cambioVelocidad();
    void cambioVolumen();
    void cambioError();
    void terminado();

private:
    void apuntar();

    QMediaPlayer *m_medio;
    QAudioOutput *m_salida;
    QString m_archivo, m_error;
    QStringList m_lista;
    double m_velocidad = 1;
    qint64 m_ir = 0;      // a dónde saltar cuando se sepa cuánto dura
    qint64 m_apuntado = 0; // última posición guardada
};

extern "C" Q_DECL_EXPORT void registrarMotorAudio();
