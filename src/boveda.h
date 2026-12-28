#pragma once

#include "editor.h"
#include "indice.h"
#include "lista.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QUrl>

// Une el índice, el editor y la interfaz, y hace las operaciones con notas (crear, renombrar, borrar).
class Boveda : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString estado READ estado NOTIFY cambioEstado) // «», «cargando», «lista»
    Q_PROPERTY(QString error READ error NOTIFY cambioEstado)
    Q_PROPERTY(QString nombre READ nombre NOTIFY cambioEstado)
    Q_PROPERTY(QString ruta READ ruta NOTIFY cambioEstado)
    Q_PROPERTY(QString resumen READ resumen NOTIFY cambioEstado)
    Q_PROPERTY(QString aviso READ aviso NOTIFY cambioEstado) // carpetas que no se leen, bóveda desconectada…
    Q_PROPERTY(bool esEjemplo READ esEjemplo NOTIFY cambioEstado)
    Q_PROPERTY(bool escribible READ escribible NOTIFY cambioEstado)
    Q_PROPERTY(bool buscando READ buscando NOTIFY cambioBuscando)
    Q_PROPERTY(int notaActual READ notaActual NOTIFY cambioIndice)
    Q_PROPERTY(QStringList pendientes READ pendientes NOTIFY cambioEstado) // notas con texto sin guardar de otra vez
    Q_PROPERTY(Lista *notas READ notas CONSTANT)
    Q_PROPERTY(Lista *rapida READ rapida CONSTANT)
    Q_PROPERTY(Lista *resultados READ resultados CONSTANT)
    Q_PROPERTY(Lista *etiquetas READ etiquetas CONSTANT)
    Q_PROPERTY(Lista *ficha READ ficha CONSTANT)
    Q_PROPERTY(Lista *afectadas READ afectadas CONSTANT)

public:
    explicit Boveda(Editor *editor, QObject *padre = nullptr);
    ~Boveda() override;

    QString estado() const { return m_estado; }
    QString error() const { return m_error; }
    QString nombre() const;
    QString ruta() const { return esEjemplo() ? QString() : m_raiz; }
    QString resumen() const { return m_resumen; }
    QString aviso() const { return m_aviso; }
    bool esEjemplo() const { return m_raiz.startsWith(QLatin1Char(':')); }
    bool escribible() const { return m_escribible; }
    bool buscando() const { return m_buscando; }
    int notaActual() const;
    QStringList pendientes() const { return m_pendientes; }
    Lista *notas() { return &m_notas; }
    Lista *rapida() { return &m_rapida; }
    Lista *resultados() { return &m_resultados; }
    Lista *etiquetas() { return &m_etiquetas; }
    Lista *ficha() { return &m_ficha; }
    Lista *afectadas() { return &m_afectadas; }

    // La del argumento o la última que se abrió. En Android, la de ejemplo.
    void abrirInicial(const QString &argumento);

    // Una bóveda se abre para solo leer mientras no se dé permiso; se recuerda para cada una.
    Q_INVOKABLE void abrir(const QString &carpeta);
    Q_INVOKABLE void abrirUrl(const QUrl &carpeta) { abrir(carpeta.toLocalFile()); }
    Q_INVOKABLE void abrirEjemplo();
    Q_INVOKABLE void permitirEscribir(bool si);

    Q_INVOKABLE void filtrarNotas(const QString &texto);
    Q_INVOKABLE void filtrarRapida(const QString &texto) { filtrar(m_rapida, texto, 50); }
    Q_INVOKABLE void filtrarEtiquetas(const QString &texto);
    Q_INVOKABLE void buscar(const QString &texto);

    Q_INVOKABLE void abrirNota(int nota);
    Q_INVOKABLE void cerrarNota() { m_editor->cerrar(); }
    Q_INVOKABLE int notaDe(const QString &ruta) const { return m_indice ? m_indice->numeroDe(ruta) : -1; }
    Q_INVOKABLE QString rutaDe(int nota) const { return valida(nota) ? m_indice->notas[nota].ruta : QString(); }
    // Nota a la que lleva el enlace [[ ]] que hay en esa posición del texto; -1 si no hay.
    Q_INVOKABLE int enlaceEn(const QString &texto, int posicion) const;
    // Mira si algo ha cambiado en la carpeta (al volver a la ventana y cuando avisa el sistema).
    Q_INVOKABLE void refrescar();

    // Operaciones. Devuelven el error, o vacío si ha ido bien.
    Q_INVOKABLE QString crear(const QString &ruta);
    Q_INVOKABLE QString prepararRenombrar(const QString &ruta); // rellena «afectadas»
    Q_INVOKABLE QString renombrar(const QString &ruta);
    Q_INVOKABLE int cuantasEnlazan() const;
    Q_INVOKABLE QString borrar(bool paraSiempre = false); // «sin papelera» si no hay dónde dejarla

signals:
    void cambioEstado();
    void cambioBuscando();
    void cambioIndice();
    void abierta();
    void notaCreada(const QString &ruta);

private:
    bool valida(int nota) const { return m_indice && nota >= 0 && nota < m_indice->notas.size(); }
    QString destinoValido(const QString &escrita, QString *ruta) const;
    void cargar(const QString &raiz);
    void poner(std::shared_ptr<const Indice> indice);
    void releer(const QStringList &rutas);
    void mostrarFicha();
    void filtrar(Lista &lista, const QString &texto, int tope);
    void ponerEstado(const QString &estado, const QString &error = {});
    void ponerBuscando(bool si);
    void ponerResumen();
    void vigilar();
    QString textoDe(int nota) const;

    Editor *m_editor;
    QString m_estado, m_error, m_raiz, m_resumen, m_aviso;
    QString m_filtroNotas, m_filtroEtiquetas, m_consulta, m_renombrando;
    QStringList m_pendientes;
    bool m_escribible = false, m_buscando = false, m_refrescando = false, m_otraVez = false;
    std::shared_ptr<const Indice> m_indice;
    std::shared_ptr<Historial> m_historial;
    QList<Etiqueta> m_todasEtiquetas;
    std::shared_ptr<std::atomic_bool> m_cancelarCarga, m_cancelarBusqueda;
    QFileSystemWatcher m_vigia;
    QTimer m_calma;
    Lista m_notas, m_rapida, m_resultados, m_etiquetas, m_ficha, m_afectadas;
};
