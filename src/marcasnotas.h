#pragma once

#include "editor.h"

#include <QColor>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QVariant>

// Lo anotado de una nota de texto: dónde está cada cita ahora, aunque las líneas se hayan movido. Lo pinta detrás del texto
// del editor; la vista de lectura usa «tramos».
class MarcasNotas : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *editor MEMBER m_editor WRITE ponerEditor NOTIFY cambioFuente)
    Q_PROPERTY(QVariantList filas MEMBER m_filas WRITE ponerFilas NOTIFY cambioFuente) // las de VistaAnotaciones
    Q_PROPERTY(QVariantList colores MEMBER m_colores NOTIFY cambioVista)
    Q_PROPERTY(double desde MEMBER m_desde NOTIFY cambioVista) // lo que se ve, en el editor
    Q_PROPERTY(double alto MEMBER m_alto NOTIFY cambioVista)
    Q_PROPERTY(QVariantList tramos READ tramos NOTIFY cambio) // { id, cat, cita, linea, hasta } (desde 0)

public:
    explicit MarcasNotas(QQuickItem *padre = nullptr);
    QVariantList tramos() const { return m_tramos; }
    void ponerEditor(QQuickItem *e);
    void ponerFilas(const QVariantList &f);
    // Dónde está una cita dentro de un trozo ya sin formato: { desde, hasta }; vacío si no está.
    Q_INVOKABLE static QVariantMap buscarEn(const QString &trozo, const QString &cita);

signals:
    void cambioFuente();
    void cambioVista();
    void cambio();

protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *viejo, UpdatePaintNodeData *) override;

private:
    void situar();
    struct Tramo { int desde, hasta, cat; };
    QPointer<QQuickItem> m_editor;
    QPointer<QTextDocument> m_doc;
    QVariantList m_filas, m_colores, m_tramos;
    QList<Tramo> m_sitios;
    double m_desde = 0, m_alto = 0;
    QTimer m_espera;
    QList<std::pair<QRectF, int>> m_zonas;
};
