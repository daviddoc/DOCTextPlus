#pragma once

#include "arbol.h"
#include "indice.h"
#include "lista.h"
#include "sesion.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

// Une el índice, las notas abiertas y la interfaz, y hace las operaciones con notas (crear, renombrar, borrar).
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
    Q_PROPERTY(Arbol *arbol READ arbol CONSTANT)
    Q_PROPERTY(Lista *notas READ notas CONSTANT)
    Q_PROPERTY(Lista *rapida READ rapida CONSTANT)
    Q_PROPERTY(Lista *resultados READ resultados CONSTANT)
    Q_PROPERTY(Lista *etiquetas READ etiquetas CONSTANT)
    Q_PROPERTY(Lista *ficha READ ficha CONSTANT)
    Q_PROPERTY(Lista *afectadas READ afectadas CONSTANT)
    Q_PROPERTY(Lista *borradas READ borradas CONSTANT)

public:
    explicit Boveda(Sesion *sesion, QObject *padre = nullptr);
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
    Arbol *arbol() { return &m_arbol; }
    Lista *notas() { return &m_notas; }
    Lista *rapida() { return &m_rapida; }
    Lista *resultados() { return &m_resultados; }
    Lista *etiquetas() { return &m_etiquetas; }
    Lista *ficha() { return &m_ficha; }
    Lista *afectadas() { return &m_afectadas; }
    Lista *borradas() { return &m_borradas; }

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

    Q_INVOKABLE int notaDe(const QString &ruta) const { return m_indice ? m_indice->numeroDe(ruta) : -1; }
    Q_INVOKABLE QString rutaDe(int nota) const { return valida(nota) ? m_indice->notas[nota].ruta : QString(); }
    // Nota a la que lleva el enlace [[ ]] que hay en esa posición del texto; -1 si no hay.
    Q_INVOKABLE int enlaceEn(const QString &texto, int posicion) const;
    // Mira si algo ha cambiado en la carpeta (al volver a la ventana y cuando avisa el sistema).
    Q_INVOKABLE void refrescar();

    // Puntos de parecido entre lo escrito y un texto; -1 si no se parecen (para la paleta de comandos).
    Q_INVOKABLE int puntos(const QString &consulta, const QString &texto) const;

    // Operaciones. Las rutas de notas llevan extensión; las de carpetas, no. Devuelven el error, o vacío si ha ido bien.
    Q_INVOKABLE QString crear(const QString &escrita);
    Q_INVOKABLE QString crearCarpeta(const QString &escrita);
    Q_INVOKABLE QString prepararMudanza(const QString &ruta, const QString &escrita); // rellena «afectadas»
    Q_INVOKABLE QString mudar(const QString &ruta, const QString &escrita);
    Q_INVOKABLE QVariantMap resumenDe(const QString &ruta) const; // antes de borrar: notas, otros archivos y quién enlaza
    Q_INVOKABLE QString borrar(const QString &ruta, bool paraSiempre = false); // «sin papelera» si no hay dónde dejarla

    Q_INVOKABLE void cargarBorradas();
    Q_INVOKABLE QString textoDeBorrada(int fila) const;
    Q_INVOKABLE QString recuperarBorrada(int fila);

signals:
    void cambioEstado();
    void cambioBuscando();
    void cambioIndice();
    void abierta();
    void notaCreada(const QString &ruta);

private:
    bool valida(int nota) const { return m_indice && nota >= 0 && nota < m_indice->notas.size(); }
    QString destinoValido(const QString &escrita, QString *ruta) const;
    QString darDestino(const QString &ruta, const QString &escrita, QString *destino) const;
    bool esCarpeta(const QString &ruta) const;
    QStringList notasEn(const QString &ruta) const; // ella misma, o las de la carpeta
    void ponerArbol();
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

    Sesion *m_sesion;
    QString m_estado, m_error, m_raiz, m_resumen, m_aviso;
    QString m_filtroNotas, m_filtroEtiquetas, m_consulta;
    QStringList m_pendientes;
    bool m_escribible = false, m_buscando = false, m_refrescando = false, m_otraVez = false;
    std::shared_ptr<const Indice> m_indice;
    std::shared_ptr<Historial> m_historial;
    QList<Etiqueta> m_todasEtiquetas;
    std::shared_ptr<std::atomic_bool> m_cancelarCarga, m_cancelarBusqueda;
    QFileSystemWatcher m_vigia;
    QTimer m_calma;
    Lista m_notas, m_rapida, m_resultados, m_etiquetas, m_ficha, m_afectadas, m_borradas;
    Arbol m_arbol;
    QStringList m_rutasBorradas;
};
