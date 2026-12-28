#pragma once

#include "disco.h"
#include "historial.h"
#include "lista.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <memory>

class QTextDocument;

// La nota abierta: la carga, la guarda y vigila si cambia desde fuera.
// Regla: antes de escribir se comprueba que el disco sigue como lo dejamos. Si no, no se escribe.
class Editor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString ruta READ ruta NOTIFY cambioNota)
    Q_PROPERTY(QString titulo READ titulo NOTIFY cambioNota)
    Q_PROPERTY(bool soloLectura READ soloLectura NOTIFY cambioNota)
    Q_PROPERTY(bool sinGuardar READ sinGuardar NOTIFY cambioEstado)
    Q_PROPERTY(bool conflicto READ conflicto NOTIFY cambioEstado)
    Q_PROPERTY(bool borradaFuera READ borradaFuera NOTIFY cambioEstado)
    Q_PROPERTY(QString estado READ estado NOTIFY cambioEstado) // para enseñarlo: «Guardado», «Sin guardar»…
    Q_PROPERTY(QString error READ error NOTIFY cambioEstado)
    Q_PROPERTY(bool automatico READ automatico WRITE ponerAutomatico NOTIFY cambioAjustes)
    Q_PROPERTY(Lista *diferencias READ diferencias CONSTANT)
    Q_PROPERTY(Lista *versiones READ versiones CONSTANT)

public:
    explicit Editor(QObject *padre = nullptr);

    // El TextEdit de la interfaz. Su documento es la única copia del texto abierto.
    void conectar(QObject *textEdit, QTextDocument *documento);

    // «permiso»: si se puede escribir en la bóveda. «memoria»: de ejemplo, los cambios no van al disco.
    void ponerBoveda(const QString &raiz, bool permiso, bool memoria, std::shared_ptr<Historial> historial);
    void ponerPermiso(bool si);

    QString ruta() const { return m_ruta; }
    QString titulo() const;
    bool soloLectura() const { return m_soloLectura; }
    bool sinGuardar() const { return m_sinGuardar; }
    bool conflicto() const { return m_conflicto; }
    bool borradaFuera() const { return m_borrada; }
    QString estado() const;
    QString error() const { return m_error; }
    bool automatico() const { return m_automatico; }
    void ponerAutomatico(bool si);
    Lista *diferencias() { return &m_diferencias; }
    Lista *versiones() { return &m_versiones; }
    bool abierta() const { return !m_ruta.isEmpty(); }

    void abrir(const QString &ruta);
    void cerrar(); // sin preguntar ni guardar
    void renombrada(const QString &nueva);

    Q_INVOKABLE QString texto() const;
    Q_INVOKABLE bool guardar();
    // Antes de dejar la nota. Falso: hay que decidir algo (ver conflicto, error o sinGuardar).
    Q_INVOKABLE bool dejar();
    // Deja de lado los cambios; antes los apunta en el historial.
    Q_INVOKABLE void descartar();
    // Deja los cambios en una copia de recuperación para decidir otro día.
    Q_INVOKABLE bool aparcar();
    Q_INVOKABLE void comprobarDisco();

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
    void cambioAjustes();
    void guardada(const QString &ruta);      // se ha escrito en el disco
    void cambiadaFuera(const QString &ruta); // se ha recargado del disco
    void creada(const QString &ruta);

private:
    QString archivo() const { return m_raiz + QLatin1Char('/') + m_ruta; }
    void tocada();
    void ponerTexto(const QString &texto);        // sin poder deshacer: nota nueva
    void reemplazar(const QString &texto);        // solo lo que cambia, y se puede deshacer
    void cargarDe(const Contenido &c);
    void marcarGuardada(const QByteArray &huella);
    void vigilar();
    bool fallar(const QString &error);
    void avisar() { emit cambioEstado(); }

    QPointer<QObject> m_textEdit;
    QPointer<QTextDocument> m_documento;
    QString m_raiz, m_ruta, m_error, m_motivo;
    bool m_permiso = false, m_memoria = false;
    bool m_soloLectura = true, m_sinGuardar = false, m_conflicto = false, m_borrada = false;
    bool m_automatico = true, m_cargando = false, m_recuperada = false;
    Formato m_formato;
    QByteArray m_huella; // la del disco la última vez que lo leímos o escribimos
    std::shared_ptr<Historial> m_historial;
    QHash<QString, QString> m_enMemoria;
    QTimer m_espera, m_mirar;
    QFileSystemWatcher m_vigia;
    Lista m_diferencias, m_versiones;
};
