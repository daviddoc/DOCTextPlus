#pragma once

#include "editor.h"
#include "hallar.h"

#include <QPointer>
#include <QQuickItem>
#include <QTextCursor>

// Buscar y reemplazar en la nota que se ve. Marca lo encontrado detrás del texto; el que toca es el seleccionado.
class Hallador : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *editor MEMBER m_editor NOTIFY cambioPone)
    Q_PROPERTY(Editor *documento MEMBER m_nota NOTIFY cambioPone)
    Q_PROPERTY(QString texto MEMBER m_texto NOTIFY cambioBusca)
    Q_PROPERTY(QString pone MEMBER m_pone NOTIFY cambioPone)
    Q_PROPERTY(bool caso MEMBER m_caso NOTIFY cambioBusca)
    Q_PROPERTY(bool palabra MEMBER m_palabra NOTIFY cambioBusca)
    Q_PROPERTY(bool regex MEMBER m_regex NOTIFY cambioBusca)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY cambioVista)
    Q_PROPERTY(double desde MEMBER m_desde NOTIFY cambioVista) // lo que se ve, en el editor
    Q_PROPERTY(double alto MEMBER m_alto NOTIFY cambioVista)
    Q_PROPERTY(int cuantos READ cuantos NOTIFY cambio)
    Q_PROPERTY(int cual READ cual NOTIFY cambio) // el seleccionado, desde 1; 0 si no es ninguno
    Q_PROPERTY(QString error READ error NOTIFY cambio)
    Q_PROPERTY(bool limitado READ limitado NOTIFY cambio)

public:
    explicit Hallador(QQuickItem *padre = nullptr);

    int cuantos() const { return int(m_hay.size()); }
    int cual() const { return m_cual; }
    QString error() const { return m_error; }
    bool limitado() const { return !m_ini.isNull(); }

    // Selecciona el siguiente (1) o el anterior (-1), y da la vuelta al llegar al final. Con «aqui», vale el que empieza donde se está.
    // Devuelve su línea; -1 si no hay.
    Q_INVOKABLE int ir(int paso, bool aqui = false);
    Q_INVOKABLE int reemplazarEste(); // y va al siguiente
    Q_INVOKABLE int reemplazarTodos(); // cuántos
    // Solo dentro de lo seleccionado (o de lo que lo estaba al abrir). Falso si no había nada.
    Q_INVOKABLE bool limitar(bool si);

signals:
    void cambioBusca();
    void cambioPone();
    void cambioVista();
    void cambio();

protected:
    void componentComplete() override;
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *) override;

private slots:
    void mirarCual();

private:
    int numero(const char *propiedad) const { return m_editor->property(propiedad).toInt(); }
    void buscar();
    void alDia() { if (m_sucio) buscar(); }
    bool puede() const { return m_doc && m_nota && m_nota->documento() && !m_nota->soloLectura(); }

    QPointer<QQuickItem> m_editor;
    QPointer<Editor> m_nota;
    QPointer<QTextDocument> m_doc;
    QString m_texto, m_pone, m_error;
    bool m_caso = false, m_palabra = false, m_regex = false, m_sucio = false;
    QColor m_color;
    double m_desde = 0, m_alto = 0;
    QList<Cambio> m_hay;
    int m_cual = 0, m_revision = -1;
    QTextCursor m_ini, m_fin;   // hasta dónde se busca
    int m_antes = 0, m_antesFin = 0; // lo seleccionado al abrir
    QTimer m_espera;
    QList<QRectF> m_zonas;
};
