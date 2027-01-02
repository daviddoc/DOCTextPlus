#include "motor.h"

#include <QAudioOutput>
#include <QCollator>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QSettings>
#include <QtQml>

namespace {
QString clave(const QString &archivo)
{
    return QStringLiteral("audio/") + QString::fromLatin1(QCryptographicHash::hash(archivo.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}
QSettings ajustes() { return QSettings(QStringLiteral("DOCTextPlus"), QStringLiteral("DOCTextPlus")); }

QStringList hermanos(const QString &archivo)
{
    const QFileInfo f(archivo);
    if (!f.exists())
        return {archivo}; // «content:» de Android
    QStringList nombres = f.dir().entryList({QStringLiteral("*.mp3"), QStringLiteral("*.wav"), QStringLiteral("*.m4a"), QStringLiteral("*.ogg"),
                                             QStringLiteral("*.oga"), QStringLiteral("*.flac"), QStringLiteral("*.aac"), QStringLiteral("*.opus")},
                                            QDir::Files);
    QCollator orden{QLocale(QLocale::Spanish)};
    orden.setNumericMode(true);
    orden.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(nombres.begin(), nombres.end(), orden);
    for (QString &n : nombres)
        n = f.dir().filePath(n);
    return nombres;
}
}

MotorAudio::MotorAudio(QObject *padre)
    : QObject(padre)
    , m_medio(new QMediaPlayer(this))
    , m_salida(new QAudioOutput(this))
{
    m_medio->setAudioOutput(m_salida);
    connect(m_medio, &QMediaPlayer::playbackStateChanged, this, [this] {
        apuntar();
        emit cambioEstado();
    });
    connect(m_medio, &QMediaPlayer::positionChanged, this, [this](qint64 p) {
        if (qAbs(p - m_apuntado) > 5000)
            apuntar();
        emit cambioPosicion();
    });
    connect(m_medio, &QMediaPlayer::durationChanged, this, [this] {
        emit cambioDuracion();
    });
    connect(m_medio, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
        // Saltar antes de que esté cargado no hace nada: se espera a saberlo.
        if (m_ir > 0 && (s == QMediaPlayer::LoadedMedia || s == QMediaPlayer::BufferedMedia) && m_medio->duration() > 0) {
            const qint64 a = m_ir;
            m_ir = 0;
            if (a < m_medio->duration() - 3000)
                m_medio->setPosition(a);
        }
        if (s == QMediaPlayer::EndOfMedia) {
            ajustes().remove(clave(m_archivo));
            emit terminado();
        }
    });
    connect(m_medio, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &que) {
        m_error = tr("No se puede reproducir «%1»: %2").arg(nombre(m_archivo), que);
        emit cambioError();
    });
}

MotorAudio::~MotorAudio() { apuntar(); }

bool MotorAudio::sonando() const { return m_medio->playbackState() == QMediaPlayer::PlayingState; }
qint64 MotorAudio::posicion() const { return m_ir > 0 ? m_ir : m_medio->position(); }
qint64 MotorAudio::duracion() const { return m_medio->duration(); }
double MotorAudio::volumen() const { return m_salida->volume(); }

void MotorAudio::ponerVolumen(double v)
{
    m_salida->setVolume(float(qBound(0.0, v, 1.0)));
    emit cambioVolumen();
}

void MotorAudio::ponerVelocidad(double v)
{
    v = qBound(0.5, qRound(v * 100) / 100.0, 3.0);
    if (qFuzzyCompare(v, m_velocidad))
        return;
    m_velocidad = v;
    m_medio->setPlaybackRate(v);
    emit cambioVelocidad();
}

void MotorAudio::apuntar()
{
    const qint64 p = m_medio->position(), d = m_medio->duration();
    if (m_archivo.isEmpty() || d <= 0 || m_ir > 0)
        return;
    m_apuntado = p;
    auto a = ajustes();
    if (p < 3000 || p > d - 3000)
        a.remove(clave(m_archivo));
    else
        a.setValue(clave(m_archivo), p);
}

qint64 MotorAudio::guardado(const QString &archivo) const { return ajustes().value(clave(archivo)).toLongLong(); }

void MotorAudio::abrir(const QString &archivo, bool desdeCero)
{
    if (archivo == m_archivo && !desdeCero && m_error.isEmpty()) {
        m_medio->play();
        return;
    }
    apuntar();
    const qint64 desde = desdeCero ? 0 : guardado(archivo);
    m_archivo.clear(); // al parar vuelve a apuntar, y sería el cero
    m_medio->stop();
    m_archivo = archivo;
    m_ir = desde;
    m_apuntado = desde;
    m_error.clear();
    m_lista = hermanos(archivo);
    emit cambioError();
    emit cambioArchivo();
    m_medio->setSource(archivo.startsWith(QLatin1String("content:")) ? QUrl(archivo) : QUrl::fromLocalFile(archivo));
    m_medio->setPlaybackRate(m_velocidad);
    m_medio->play();
}

void MotorAudio::alternar()
{
    if (sonando())
        m_medio->pause();
    else
        m_medio->play();
}

void MotorAudio::pausar() { m_medio->pause(); }

void MotorAudio::irA(qint64 ms)
{
    if (duracion() <= 0) { // aún no está cargado: se salta al saberlo
        m_ir = qMax(qint64(0), ms);
        return;
    }
    m_ir = 0;
    m_medio->setPosition(qBound(qint64(0), ms, qMax(qint64(0), duracion() - 200)));
}

void MotorAudio::cerrar()
{
    apuntar();
    m_archivo.clear(); // antes de parar: que no apunte el cero
    m_medio->stop();
    m_medio->setSource({});
    m_lista.clear();
    m_ir = 0;
    emit cambioArchivo();
}

QString MotorAudio::nombre(const QString &archivo)
{
    return QFileInfo(QUrl::fromPercentEncoding(archivo.toUtf8())).completeBaseName();
}

QString MotorAudio::reloj(qint64 ms)
{
    const qint64 s = qMax(qint64(0), ms) / 1000;
    const QString resto = QStringLiteral("%1").arg(s % 60, 2, 10, QLatin1Char('0'));
    return s < 3600 ? QString::number(s / 60) + QLatin1Char(':') + resto
                    : QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(resto);
}

void registrarMotorAudio()
{
    qmlRegisterType<MotorAudio>("DOCTextAudio", 1, 0, "MotorAudio");
}
