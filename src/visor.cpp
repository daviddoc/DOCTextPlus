#include "visor.h"

#ifdef VISOR_DENTRO
#include "pdf/visorpdf.h"
#else
#include <QCoreApplication>
#include <QLibrary>
#endif

bool Visor::hay()
{
    if (m_hay)
        return true;
#if defined(VISOR_DENTRO)
    registrarVisorPdf();
    m_hay = true;
#elif defined(VISOR_APARTE)
    QLibrary l(QCoreApplication::applicationDirPath() + QStringLiteral("/libvisorpdf.so"));
    if (const auto registrar = reinterpret_cast<void (*)()>(l.resolve("registrarVisorPdf"))) {
        registrar();
        m_hay = true;
    } else {
        m_falta = l.errorString().contains(QLatin1String("libQt6Pdf")) ? tr("Para ver los PDF falta el paquete «libqt6pdf6».")
                                                                        : tr("No se puede cargar el visor de PDF: %1").arg(l.errorString());
    }
#else
    m_falta = tr("Esta compilación no lleva visor de PDF.");
#endif
    return m_hay;
}
