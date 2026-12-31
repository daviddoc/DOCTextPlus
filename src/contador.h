#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QTextDocument>
#include <QTimer>
#include <QVariantList>

// Los bloques «```contador:280»: cuántos caracteres llevan y de cuántos no deben pasar. Como en DOCText,
// se cuentan caracteres, no bytes, y cada salto de línea es uno.
namespace contador {
struct Bloque {
    int max = 0, n = 0;
    int abre = 0, cierra = 0; // sus líneas; «cierra», la de las comillas o la última
    int desde = 0, hasta = 0; // el cuerpo, en el texto
};
int maximo(const QString &tras); // «contador:280» → 280; -1 si no lo es
int contar(const QString &s);
int corte(const QString &s, int max); // dónde empieza lo que sobra
int nivel(int n, int max);            // 0 bien, 1 desde el 60 %, 2 desde el 80 %, 3 desde el 90 %, 4 se pasa
QList<Bloque> bloques(const QTextDocument *d);
}

class Contador : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *editor READ editor WRITE ponerEditor NOTIFY cambio)
    Q_PROPERTY(bool exceso MEMBER m_exceso WRITE ponerExceso NOTIFY cambio)
    Q_PROPERTY(QVariantList etiquetas READ etiquetas NOTIFY cambio) // [{ texto, nivel, x, y, alto, desde, hasta }]
    Q_PROPERTY(QVariantList sobra READ sobra NOTIFY cambio)         // rectángulos de lo que pasa del máximo
    Q_PROPERTY(QVariantMap actual READ actual NOTIFY cambioActual)  // el del cursor o el más cercano: { texto, nivel, dentro }
public:
    explicit Contador(QObject *padre = nullptr);
    QQuickItem *editor() const { return m_editor; }
    void ponerEditor(QQuickItem *e);
    void ponerExceso(bool si);
    QVariantList etiquetas() const { return m_etiquetas; }
    QVariantList sobra() const { return m_sobra; }
    QVariantMap actual() const { return m_actual; }
    Q_INVOKABLE void recolocar(); // ha cambiado el ancho o la letra
    Q_INVOKABLE void copiar(int cual) const;
    void mirar();

signals:
    void cambio();
    void cambioActual();

private slots:
    void elActual();

private:
    QPointer<QQuickItem> m_editor;
    QPointer<QTextDocument> m_doc;
    QList<contador::Bloque> m_bloques;
    QVariantList m_etiquetas, m_sobra;
    QVariantMap m_actual;
    bool m_exceso = true;
    QTimer m_espera, m_colocar;
};
