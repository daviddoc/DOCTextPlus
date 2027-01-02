#pragma once

#include "editor.h"

#include <QPointer>
#include <QTimer>
#include <QVariant>

class Boveda;

// Lo que hay detrás del panel «Anotaciones»: de un documento (PDF, audio, nota), su «.notas.md», esté abierto o no.
// Si está en una pestaña, se usa ese mismo texto. Si no, uno propio, con las mismas reglas de guardado,
// que se escribe en cuanto cambia: así nunca hay dos copias con cosas distintas.
class PanelAnotaciones : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Boveda *boveda MEMBER m_boveda WRITE ponerBoveda NOTIFY cambioBoveda)
    Q_PROPERTY(QString archivo READ archivo WRITE ponerArchivo NOTIFY cambioArchivo) // el anotado, entero
    Q_PROPERTY(Editor *documento READ documento NOTIFY cambio) // nulo: no tiene notas
    Q_PROPERTY(QVariantList lista READ lista NOTIFY cambioLista) // ver listar()
    Q_PROPERTY(bool listando READ listando NOTIFY cambioLista)

public:
    explicit PanelAnotaciones(QObject *padre = nullptr);
    ~PanelAnotaciones() override;

    QString archivo() const { return m_archivo; }
    void ponerArchivo(const QString &a);
    void ponerBoveda(Boveda *b);
    Editor *documento() const { return m_actual; }
    QVariantList lista() const { return m_lista; }
    bool listando() const { return m_encargo != nullptr; }

    Q_INVOKABLE void mirar(); // qué texto toca ahora
    // Los archivos de la bóveda con anotaciones: { archivo, nombre, carpeta, tipo, cuantas, repetir }. Los últimos cambiados, primero.
    Q_INVOKABLE void listar();

signals:
    void cambioBoveda();
    void cambioArchivo();
    void cambio();
    void cambioLista();
    void fallo(const QString &texto);

private:
    void poner(Editor *e);
    void guardar();

    QPointer<Boveda> m_boveda;
    QString m_archivo;
    QPointer<Editor> m_actual;
    std::unique_ptr<QTextDocument> m_texto; // el del propio
    std::unique_ptr<Editor> m_propio;
    QTimer m_guardar, m_otra;
    std::shared_ptr<Encargo> m_encargo;
    QVariantList m_lista;
    bool m_repetirLista = false;
};
