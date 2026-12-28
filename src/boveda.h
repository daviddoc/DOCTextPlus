#pragma once

#include "indice.h"
#include "lista.h"

#include <QObject>
#include <QUrl>

// Une el índice con la interfaz. La bóveda se abre SIEMPRE en modo de solo lectura:
// aquí no hay ninguna función que escriba en ella. Los cambios viven en memoria.
class Boveda : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY cambioEstado) // «», «cargando», «lista»
    Q_PROPERTY(QString error READ error NOTIFY cambioEstado)
    Q_PROPERTY(QString nombre READ nombre NOTIFY cambioEstado)
    Q_PROPERTY(QString resumen READ resumen NOTIFY cambioEstado)
    Q_PROPERTY(bool esEjemplo READ esEjemplo NOTIFY cambioEstado)
    Q_PROPERTY(bool buscando READ buscando NOTIFY cambioBuscando)
    Q_PROPERTY(Lista *notas READ notas CONSTANT)
    Q_PROPERTY(Lista *rapida READ rapida CONSTANT)
    Q_PROPERTY(Lista *resultados READ resultados CONSTANT)
    Q_PROPERTY(Lista *etiquetas READ etiquetas CONSTANT)
    Q_PROPERTY(Lista *ficha READ ficha CONSTANT)

public:
    explicit Boveda(QObject *padre = nullptr);
    ~Boveda() override;

    QString estado() const { return m_estado; }
    QString error() const { return m_error; }
    QString nombre() const;
    QString resumen() const { return m_resumen; }
    bool esEjemplo() const { return m_raiz.startsWith(QLatin1Char(':')); }
    bool buscando() const { return m_buscando; }
    Lista *notas() { return &m_notas; }
    Lista *rapida() { return &m_rapida; }
    Lista *resultados() { return &m_resultados; }
    Lista *etiquetas() { return &m_etiquetas; }
    Lista *ficha() { return &m_ficha; }

    // La del argumento o la última que se abrió. En Android, la de ejemplo.
    void abrirInicial(const QString &argumento);

    Q_INVOKABLE void abrir(const QString &carpeta);
    Q_INVOKABLE void abrirUrl(const QUrl &carpeta) { abrir(carpeta.toLocalFile()); }
    Q_INVOKABLE void abrirEjemplo();
    Q_INVOKABLE void filtrarNotas(const QString &texto) { filtrar(m_notas, texto, 0); }
    Q_INVOKABLE void filtrarRapida(const QString &texto) { filtrar(m_rapida, texto, 50); }
    Q_INVOKABLE void filtrarEtiquetas(const QString &texto);
    Q_INVOKABLE void buscar(const QString &texto);
    Q_INVOKABLE void mostrarFicha(int nota);

    Q_INVOKABLE QString tituloDe(int nota) const;
    Q_INVOKABLE QString textoDe(int nota) const;
    // Guarda en memoria una nota cambiada (nunca en la bóveda).
    Q_INVOKABLE void recordar(int nota, const QString &texto);
    Q_INVOKABLE bool cambiada(int nota) const { return m_cambiadas.contains(nota); }
    Q_INVOKABLE void descartar(int nota) { m_cambiadas.remove(nota); }
    // Nota a la que lleva el enlace [[ ]] que hay en esa posición del texto; -1 si no hay.
    Q_INVOKABLE int enlaceEn(const QString &texto, int posicion, int desde) const;

signals:
    void cambioEstado();
    void cambioBuscando();
    void abierta();

private:
    bool valida(int nota) const { return m_indice && nota >= 0 && nota < m_indice->notas.size(); }
    void cargar(const QString &raiz);
    void filtrar(Lista &lista, const QString &texto, int tope);
    void ponerEstado(const QString &estado, const QString &error = {});
    void ponerBuscando(bool si);

    QString m_estado, m_error, m_raiz, m_resumen;
    bool m_buscando = false;
    std::shared_ptr<const Indice> m_indice;
    QList<Etiqueta> m_todasEtiquetas;
    QHash<int, QString> m_cambiadas;
    std::shared_ptr<std::atomic_bool> m_cancelarCarga, m_cancelarBusqueda;
    Lista m_notas, m_rapida, m_resultados, m_etiquetas, m_ficha;
};
