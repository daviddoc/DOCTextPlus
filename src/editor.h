#pragma once

#include "disco.h"
#include "externos.h"
#include "historial.h"
#include "lista.h"
#include "vigia.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTextDocument>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

// Lo que comparten todas las notas abiertas de una bóveda.
struct Entorno {
    QString raiz;
    bool permiso = false; // si se puede escribir en la bóveda
    bool memoria = false; // la de ejemplo: los cambios no van al disco
    bool automatico = true;
    std::shared_ptr<Historial> historial;
    std::shared_ptr<Historial> historialExternas; // el de los archivos de fuera de la bóveda
    QHash<QString, QString> enMemoria;
    QHash<QString, Contenido> traidas; // de otra app: ya leídas, para abrirlas sin volver a pedirlas
    std::function<void(const QString &)> quedo; // no se ha podido guardar y su pestaña ya no está
    Vigia vigia; // uno para todas: el sistema limita cuántos puede haber
};

// Cambia ese trozo tocando solo lo que es distinto, línea a línea si hay las mismas; «junto»: se deshace a la vez que lo último.
void cambiarTrozo(QTextDocument *d, int desde, int hasta, const QString &nuevo, bool junto = false);

// Una nota abierta: la carga, la guarda y vigila si cambia desde fuera.
// Regla: antes de escribir se comprueba que el disco sigue como lo dejamos. Si no, no se escribe.
class Editor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString ruta READ ruta NOTIFY cambioNota)
    Q_PROPERTY(QString titulo READ titulo NOTIFY cambioNota)
    Q_PROPERTY(QString nombre READ nombre NOTIFY cambioNota)   // con su extensión
    Q_PROPERTY(bool externa READ externa NOTIFY cambioNota)    // de fuera de la bóveda
    Q_PROPERTY(bool direccion READ direccion NOTIFY cambioNota) // de otra app de Android
    Q_PROPERTY(bool lineaEnorme READ lineaEnorme NOTIFY cambioNota)
    Q_PROPERTY(bool soloLectura READ soloLectura NOTIFY cambioNota)
    Q_PROPERTY(bool pdf READ pdf NOTIFY cambioNota) // se ve en el visor; no hay texto
    Q_PROPERTY(QString archivo READ archivo NOTIFY cambioNota) // dónde está en el disco
    Q_PROPERTY(bool sinGuardar READ sinGuardar NOTIFY cambioEstado)
    Q_PROPERTY(bool conflicto READ conflicto NOTIFY cambioEstado)
    Q_PROPERTY(bool borradaFuera READ borradaFuera NOTIFY cambioEstado)
    Q_PROPERTY(QString estado READ estado NOTIFY cambioEstado) // para enseñarlo: «Guardado», «Sin guardar»…
    Q_PROPERTY(QString error READ error NOTIFY cambioEstado)
    Q_PROPERTY(int palabras READ palabras NOTIFY cambioCuenta)
    Q_PROPERTY(int caracteres READ caracteres NOTIFY cambioCuenta)
    Q_PROPERTY(Lista *diferencias READ diferencias CONSTANT)
    Q_PROPERTY(Lista *versiones READ versiones CONSTANT)

public:
    explicit Editor(std::shared_ptr<Entorno> entorno, QObject *padre = nullptr);
    ~Editor() override;

    // El TextEdit de la interfaz. Su documento es la única copia del texto abierto.
    void conectar(QObject *textEdit, QTextDocument *documento);
    // Otro TextEdit con la misma nota (en otro panel): cada uno tiene su texto y se copian los cambios.
    void anadirEspejo(QTextDocument *espejo);
    void quitarEspejo(QTextDocument *espejo);
    int deshacer(bool rehacer = false); // devuelve dónde ha sido el cambio; -1 si no había nada
    // Hace un cambio que completa al anterior (alinear, numerar): se deshacen los dos a la vez.
    // joinPreviousEditBlock no basta: Qt no une nada a lo escrito letra a letra.
    void completar(const std::function<void()> &cambio);
    void agrupar(const QList<int> &cortes); // lo hecho entre el primero y el último (son availableUndoSteps()) se deshace a la vez
    // Cambia el texto como si lo hubiera escrito la persona: queda sin guardar y se puede deshacer.
    void cambiarTexto(const QString &nuevo);
    void recargarPermiso();
    bool cargando() const { return m_cargando; }      // el texto lo está poniendo el programa
    void sinContar(const std::function<void()> &cambio); // algo que no es texto: no deja la nota sin guardar

    QString ruta() const { return m_ruta; }
    QString titulo() const;
    QString nombre() const;
    bool externa() const;
    bool direccion() const;
    bool soloLectura() const { return m_soloLectura; }
    bool pdf() const { return m_ruta.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive); }
    bool lineaEnorme() const { return m_lineaEnorme; } // más de medio millón de letras seguidas
    bool sinGuardar() const { return m_sinGuardar; }
    bool conflicto() const { return m_conflicto; }
    bool borradaFuera() const { return m_borrada; }
    QString estado() const;
    QString error() const { return m_error; }
    int palabras() const { return m_palabras; }
    int caracteres() const { return m_caracteres; }
    void cambiaAutomatico();
    Lista *diferencias() { return &m_diferencias; }
    Lista *versiones() { return &m_versiones; }
    QTextDocument *documento() const { return m_documento; }
    // Guardada y sin nada pendiente: volver a leerla da lo mismo.
    bool sePuedeSoltar() const { return abierta() && !m_sinGuardar && !m_conflicto && !m_borrada && !m_recuperada && !m_aparcada && m_error.isEmpty() && !enMemoria() && !direccion(); }
    bool abierta() const { return !m_ruta.isEmpty(); }

    void anunciar(const QString &ruta) { m_ruta = ruta; } // se va a abrir esta: la vista ya puede saber de qué clase es
    void abrir(const QString &ruta);
    void renombrada(const QString &nueva);

    Q_INVOKABLE QString texto() const;
    QString textoEntero() const; // con lo que el teclado tenga a medias
    Q_INVOKABLE bool guardar();
    // Antes de dejar la nota. Falso: hay que decidir algo (ver conflicto, error o sinGuardar).
    Q_INVOKABLE bool dejar();
    // Deja de lado los cambios; antes los apunta en el historial.
    Q_INVOKABLE void descartar();
    // Deja los cambios en una copia de recuperación para decidir otro día.
    Q_INVOKABLE bool aparcar();
    Q_INVOKABLE void comprobarDisco();
    void volver(); // la unidad de red responde otra vez, o toca reintentar lo que no se pudo guardar
    void alSalir(); // se pasa a otra app, y puede que no se vuelva

    Q_INVOKABLE void prepararConflicto();
    Q_INVOKABLE bool quedarseLaMia();
    Q_INVOKABLE void quedarseLaDelDisco();
    Q_INVOKABLE QString guardarAparte(); // devuelve la ruta de la nota nueva; vacío si falla

    Q_INVOKABLE void cargarVersiones();
    Q_INVOKABLE QString textoDeVersion(int fila) const;
    Q_INVOKABLE void restaurarVersion(int fila);

signals:
    void cambioNota();
    void cambioEstado();
    void cambioCuenta();
    void guardada(const QString &ruta);      // se ha escrito en el disco
    void cambiadaFuera(const QString &ruta); // se ha recargado del disco
    void creada(const QString &ruta);
    void cambiadoEn(int posicion); // lo ha cambiado la agenda o los procesos: dónde

private:
    QString archivo() const { return externa() ? m_ruta : m_entorno->raiz + QLatin1Char('/') + m_ruta; }
    bool enMemoria() const { return m_entorno->memoria && !externa(); }
    bool puedeEscribirse() const;
    bool hayCarpeta() const; // la bóveda, o la carpeta del archivo, sigue ahí
    void tocada();
    void contar();
    void ponerTexto(const QString &texto);        // sin poder deshacer: nota nueva
    void reemplazar(const QString &texto);        // solo lo que cambia, y se puede deshacer
    void cargarDe(const Contenido &c);
    void llegada(const Contenido &c); // lo leído al abrir
    void mirado(const Contenido &c);  // lo que hay ahora en el disco
    // Los de otra app se leen y se escriben en un hilo aparte: puede ser una nube lenta.
    struct Subida {
        enum { Bien, Mal, SinLeer, Cambiada } que = Bien;
        QByteArray datos, huella;
        QString texto, error;
        Contenido disco;
        int numero = 0;
    };
    bool subir(const QByteArray &datos, const QByteArray &huella);
    void subida(const Subida &s);
    void marcarGuardada(const QByteArray &huella);
    void vigilar();
    bool fallar(const QString &error);
    void limpiar();
    void reflejar(QTextDocument *desde);
    Historial *historial() const { return (externa() ? m_entorno->historialExternas : m_entorno->historial).get(); }
    void avisar() { emit cambioEstado(); }

    QPointer<QObject> m_textEdit;
    QPointer<QTextDocument> m_documento;
    QList<QPointer<QTextDocument>> m_espejos;
    bool m_reflejando = false;
    QList<std::pair<int, int>> m_unidos; // pasos de deshacer antes y después de cada completar()
    std::shared_ptr<Entorno> m_entorno;
    QString m_ruta, m_error, m_motivo;
    bool m_soloLectura = true, m_sinGuardar = false, m_conflicto = false, m_borrada = false;
    bool m_cargando = false, m_recuperada = false, m_aparcada = false;
    Formato m_formato;
    QByteArray m_enviada; // la de lo último que se intentó escribir: si aparece en el disco, es nuestro
    bool m_sinLeer = false; // al abrirla, la unidad de red no contestaba
    QByteArray m_huella; // la del disco la última vez que lo leímos o escribimos
    QTimer m_espera, m_mirar, m_contar;
    QElapsedTimer m_desde; // cuánto lleva escribiendo sin guardar
    std::shared_ptr<Encargo> m_subida, m_bajada;
    QByteArray m_subiendo;           // la huella de lo que se está escribiendo
    int m_vez = 0, m_numero = 0, m_llegado = 0;
    bool m_abriendo = false, m_lineaEnorme = false;
    std::optional<Contenido> m_delDisco; // en un conflicto con otra app, lo que hay en su archivo
    int m_palabras = 0, m_caracteres = 0;
    QString m_vigilado;
    Lista m_diferencias, m_versiones;
};
