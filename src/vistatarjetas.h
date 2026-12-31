#pragma once

#include "editor.h"
#include "lista.h"
#include "mazo.h"

#include <QPointer>
#include <QTimer>

// Un mazo de tarjetas abierto. Como la agenda, no tiene copia propia: lee el texto del editor y cada cambio es una edición suya.
class VistaTarjetas : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *editor READ editor WRITE ponerEditor NOTIFY cambioEditor) // el TextEdit
    Q_PROPERTY(Editor *documento MEMBER m_documento WRITE ponerDocumento NOTIFY cambioEditor)
    Q_PROPERTY(bool es READ es NOTIFY cambioEs)
    Q_PROPERTY(bool activa READ activa WRITE ponerActiva NOTIFY cambioActiva)
    Q_PROPERTY(int version READ version NOTIFY cambio)
    Q_PROPERTY(int cuantas READ cuantas NOTIFY cambio)
    Q_PROPERTY(Lista *fichas READ fichas CONSTANT)

public:
    explicit VistaTarjetas(QObject *padre = nullptr);

    QObject *editor() const { return m_editor; }
    void ponerEditor(QObject *e);
    void ponerDocumento(Editor *d);
    bool es() const { return m_es; }
    bool activa() const { return m_activa; }
    void ponerActiva(bool si);
    int version() const { return m_version; }
    int cuantas() const;
    Lista *fichas() { return &m_fichas; }

    // { total, nuevas, aprendiendo, repasar, aprendidas, hoy, cola, traido, test: { aciertos, total, fecha, falladas } }
    Q_INVOKABLE QVariantMap resumen();
    Q_INVOKABLE QStringList cola(bool adelantar); // las de una sesión; «adelantar»: aunque hoy no toque ninguna
    Q_INVOKABLE QVariantMap carta(const QString &clave) const; // vacía si ya no está
    Q_INVOKABLE QString intervalo(const QString &clave, int nota) const;
    Q_INVOKABLE QVariantMap calificar(const QString &clave, int nota); // lo que había, para «descalificar»
    Q_INVOKABLE void descalificar(const QVariantMap &antes);
    Q_INVOKABLE bool acierta(const QString &clave, const QString &escrita) const;
    Q_INVOKABLE QVariantList preguntas(int cuantas, bool barajar, bool barajarOpciones, bool soloFalladas); // [{ clave, orden }]
    Q_INVOKABLE void apuntarTest(int aciertos, int total, const QStringList &falladas);
    Q_INVOKABLE void reiniciar();
    Q_INVOKABLE QVariant ajuste(const QString &clave, const QVariant &defecto) const;
    Q_INVOKABLE void ponerAjuste(const QString &clave, const QVariant &valor);

    // ---------- Editar ----------
    Q_INVOKABLE void filtrar(const QString &texto);
    Q_INVOKABLE QString claveEn(int linea) const; // la de esa fila de «fichas»
    Q_INVOKABLE int filaDe(const QString &clave) const;
    Q_INVOKABLE QVariantList campos(const QString &clave) const; // [{ columna, nombre, clase: largo, corto, opciones o respuesta, valor }]
    // Devuelven { ok, mensaje, clave }: al cambiar la pregunta, cambia la clave.
    Q_INVOKABLE QVariantMap poner(const QString &clave, int columna, const QString &valor);
    Q_INVOKABLE QVariantMap anadir();
    Q_INVOKABLE QVariantMap duplicar(const QString &clave);
    Q_INVOKABLE QVariantMap borrar(const QString &clave);
    Q_INVOKABLE void deshacer();

    // Para seguir en el texto lo que se ve aquí, y al revés.
    Q_INVOKABLE QVariantMap zonaDe(const QString &clave) const; // { desde, largo }; -1 si no está
    Q_INVOKABLE QString claveDe(int posicion);

    Q_INVOKABLE void mirar();

signals:
    void cambioEditor();
    void cambioEs();
    void cambioActiva();
    void cambio();
    void cambioEstados(); // el progreso

private:
    QString nombre() const; // con el que se guarda el progreso
    QJsonObject estado(const mazo::Carta &c) const;
    const mazo::Carta *de(const QString &clave) const;
    QVariantMap aplicar(const QString &nuevo, const QString &clave, const QString &mensaje = {});
    QString impedimento();
    void rellenar();

    QPointer<QObject> m_editor;
    QPointer<QTextDocument> m_texto;
    QPointer<Editor> m_documento;
    bool m_es = false, m_activa = false, m_sucio = true;
    int m_version = 0;
    QString m_leido, m_filtro;
    mazo::Mazo m_mazo;
    Lista m_fichas;
    QTimer m_espera;
};
