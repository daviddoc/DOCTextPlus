#include "unica.h"

#ifdef CON_PORTAL
#include <QDBusConnection>
#include <QDBusMessage>
#endif
#ifdef Q_OS_WIN
#include <QElapsedTimer>
#include <QThread>
#include <windows.h>
#endif

void Unica::abrir(const QString &ruta, const QString &testigo)
{
    if (!testigo.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", testigo.toUtf8()); // Wayland solo deja ponerse delante con él
    emit pedido(ruta);
}

#ifdef CON_PORTAL

Unica::~Unica() = default;

bool Unica::primera(const QString &ruta)
{
    static const QString Nombre = QStringLiteral("es.doc.doctextplus");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return true;
    // El objeto va antes que el nombre: en cuanto se tiene el nombre, puede llegar un encargo.
    bus.registerObject(QStringLiteral("/"), this, QDBusConnection::ExportScriptableSlots);
    if (bus.registerService(Nombre))
        return true;
    QDBusMessage m = QDBusMessage::createMethodCall(Nombre, QStringLiteral("/"), Nombre, QStringLiteral("abrir"));
    m << ruta << QString::fromUtf8(qgetenv("XDG_ACTIVATION_TOKEN"));
    return bus.call(m, QDBus::Block, 3000).type() == QDBusMessage::ErrorMessage; // si no contesta, mejor otra ventana que ninguna
}

#elif defined(Q_OS_WIN)

namespace {

constexpr wchar_t Clase[] = L"DOCTextPlusUnica";
constexpr ULONG_PTR Marca = 0x444F4354;
Unica *laUnica = nullptr;

LRESULT CALLBACK recibir(HWND ventana, UINT que, WPARAM w, LPARAM l)
{
    if (que != WM_COPYDATA)
        return DefWindowProcW(ventana, que, w, l);
    const auto *c = reinterpret_cast<const COPYDATASTRUCT *>(l);
    if (!laUnica || !c || c->dwData != Marca)
        return FALSE;
    const QString ruta = QString::fromUtf8(static_cast<const char *>(c->lpData), qsizetype(c->cbData));
    QMetaObject::invokeMethod(laUnica, [ruta] { laUnica->abrir(ruta, {}); }, Qt::QueuedConnection);
    return TRUE;
}

} // namespace

Unica::~Unica()
{
    if (m_ventana)
        DestroyWindow(static_cast<HWND>(m_ventana));
    if (m_cerrojo)
        CloseHandle(static_cast<HANDLE>(m_cerrojo));
    if (laUnica == this)
        laUnica = nullptr;
}

bool Unica::primera(const QString &ruta)
{
    m_cerrojo = CreateMutexW(nullptr, FALSE, L"Local\\DOCTextPlusUnica");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // La otra puede estar arrancando todavía.
        QElapsedTimer t;
        t.start();
        HWND otra = nullptr;
        while (!(otra = FindWindowExW(HWND_MESSAGE, nullptr, Clase, nullptr)) && t.elapsed() < 2000)
            QThread::msleep(50);
        if (otra) {
            DWORD proceso = 0;
            GetWindowThreadProcessId(otra, &proceso);
            AllowSetForegroundWindow(proceso);
            QByteArray datos = ruta.toUtf8();
            COPYDATASTRUCT c{Marca, DWORD(datos.size()), datos.data()};
            DWORD_PTR r = 0;
            if (SendMessageTimeoutW(otra, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&c), SMTO_ABORTIFHUNG, 3000, &r) && r)
                return false;
        }
        return true;
    }
    laUnica = this;
    WNDCLASSW clase{};
    clase.lpfnWndProc = recibir;
    clase.hInstance = GetModuleHandleW(nullptr);
    clase.lpszClassName = Clase;
    RegisterClassW(&clase);
    m_ventana = CreateWindowExW(0, Clase, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, clase.hInstance, nullptr);
    return true;
}

#else

Unica::~Unica() = default;
bool Unica::primera(const QString &) { return true; }

#endif
