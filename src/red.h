#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <functional>

// Unidades de red. Si se desconectan, el sistema deja parado a quien pregunte por un archivo, a veces durante minutos.
// Por eso lo que hace el hilo de la pantalla con ellas va en otro hilo, y se le espera solo un poco.
// Si no contesta, la unidad se da por caída: desde ese momento no se espera nada, y se avisa cuando vuelva.
// En los discos del equipo, y en los demás hilos, todo se hace directamente.
namespace red {

class Aviso : public QObject
{
    Q_OBJECT
signals:
    void cayo();
    void volvio();
};
Aviso *aviso();

bool lejos(const QString &ruta); // está en una unidad de red (o en algo que puede no contestar)
bool caida(const QString &ruta);
bool algunaCaida();
QString mensaje(); // para enseñarlo

// Falso: no ha contestado. El trabajo puede seguir vivo, así que no debe tocar nada de quien llama;
// si «dejado» es verdadero, ya nadie lo espera y no debe cambiar nada más.
bool hacer(const QString &ruta, std::function<void(const std::atomic_bool &dejado)> trabajo, int ms = 1200);
bool responde(const QString &ruta);
// Pregunta sin esperar. Llama a «luego» si contesta (enseguida, si es un disco del equipo).
void preguntar(const QString &ruta, QObject *quien, std::function<void()> luego);

// Lo que diga «si_no» si no contesta.
bool existe(const QString &ruta, bool si_no = false);
bool esArchivo(const QString &ruta, bool si_no = false);
bool esCarpeta(const QString &ruta, bool si_no = false);

// Para las pruebas: qué está lejos y qué pasa antes de cada trabajo.
struct Prueba {
    std::function<bool(const QString &)> lejos;
    std::function<void()> atasco;
};
extern Prueba prueba;

} // namespace red
