#include "visor.h"

#include <QCoreApplication>
#ifdef VISOR_DENTRO
#include "pdf/visorpdf.h"
#endif
#ifdef AUDIO_DENTRO
#include "audio/motor.h"
#endif
#include <QLibrary>

namespace {
#if defined(VISOR_APARTE) || defined(AUDIO_APARTE)
// Carga la librería que acompaña al programa y llama a su registro.
bool cargar(const char *libreria, const char *registro, const char *deQt, const QString &paquete, QString *falta)
{
    QLibrary l(QCoreApplication::applicationDirPath() + QLatin1Char('/') + QLatin1String(libreria));
    if (const auto registrar = reinterpret_cast<void (*)()>(l.resolve(registro))) {
        registrar();
        return true;
    }
    *falta = l.errorString().contains(QLatin1String(deQt)) ? QCoreApplication::translate("Visor", "Falta el paquete «%1».").arg(paquete)
                                                          : QCoreApplication::translate("Visor", "No se puede cargar: %1").arg(l.errorString());
    return false;
}
#endif
}

bool Visor::hay()
{
    if (m_hay)
        return true;
    m_falta = tr("Esta compilación no lleva esa parte.");
    if (m_que == Pdf) {
#if defined(VISOR_DENTRO)
        registrarVisorPdf();
        m_hay = true;
#elif defined(VISOR_APARTE)
        m_hay = cargar("libvisorpdf.so", "registrarVisorPdf", "libQt6Pdf", QStringLiteral("libqt6pdf6"), &m_falta);
#endif
    } else {
#if defined(AUDIO_DENTRO)
        registrarMotorAudio();
        m_hay = true;
#elif defined(AUDIO_APARTE)
        m_hay = cargar("libaudio.so", "registrarMotorAudio", "libQt6Multimedia", QStringLiteral("libqt6multimedia6"), &m_falta);
#endif
    }
    return m_hay;
}
