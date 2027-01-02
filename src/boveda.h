#pragma once

#include "arbol.h"
#include "bloques.h"
#include "datos.h"
#include "enlaces.h"
#include "indice.h"
#include "lista.h"
#include "reemplazos.h"
#include "sesion.h"
#include "sugerir.h"

#include "vigia.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class QTextDocument;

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
    Q_PROPERTY(bool sinRed READ sinRed NOTIFY cambioEstado) // su unidad de red no contesta
    Q_PROPERTY(bool esEjemplo READ esEjemplo NOTIFY cambioEstado)
    Q_PROPERTY(bool suelta READ suelta NOTIFY cambioEstado) // sin bóveda: solo archivos sueltos
    Q_PROPERTY(bool escribible READ escribible NOTIFY cambioEstado)
    Q_PROPERTY(bool buscando READ buscando NOTIFY cambioBuscando)
    Q_PROPERTY(int notaActual READ notaActual NOTIFY cambioIndice)
    Q_PROPERTY(bool puedeDeshacer READ puedeDeshacer NOTIFY cambioMudanza)
    Q_PROPERTY(QStringList pendientes READ pendientes NOTIFY cambioEstado) // notas con texto sin guardar de otra vez
    Q_PROPERTY(Datos *datos READ datos CONSTANT) // snippets, etiquetas base y personas
    Q_PROPERTY(Arbol *arbol READ arbol CONSTANT)
    Q_PROPERTY(QVariantList cuentas READ cuentas NOTIFY cambioCuentas) // las cuentas atrás de la agenda (ver vistaagenda.h)
    Q_PROPERTY(Lista *rapida READ rapida CONSTANT)
    Q_PROPERTY(Lista *carpetasMover READ carpetasMover CONSTANT)
    Q_PROPERTY(Lista *mazos READ mazos CONSTANT) // los .csv de la bóveda
    Q_PROPERTY(Lista *resultados READ resultados CONSTANT)
    Q_PROPERTY(Lista *ficha READ ficha CONSTANT) // el panel derecho
    Q_PROPERTY(Lista *afectadas READ afectadas CONSTANT)
    Q_PROPERTY(Lista *borradas READ borradas CONSTANT)
    Q_PROPERTY(Lista *destinos READ destinos CONSTANT)       // notas a las que enviar algo o con las que comparar
    Q_PROPERTY(Lista *comparacion READ comparacion CONSTANT) // dos textos, línea a línea
    Q_PROPERTY(Reemplazos *reemplazos READ reemplazos CONSTANT) // lo que cambiaría en toda la bóveda
    Q_PROPERTY(Reemplazos *renombres READ renombres CONSTANT)   // lo mismo, al renombrar una etiqueta
    Q_PROPERTY(bool cambiando READ cambiando NOTIFY cambioTarea)
    Q_PROPERTY(QString avance READ avance NOTIFY cambioTarea)
    Q_PROPERTY(bool puedeDeshacerCambios READ puedeDeshacerCambios NOTIFY cambioTarea)
    Q_PROPERTY(QString ultimoCambio READ ultimoCambio NOTIFY cambioTarea) // «el reemplazo»…
    Q_PROPERTY(QStringList bovedas READ bovedas NOTIFY cambioBovedas) // las que se han abierto; la última, primero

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
    bool suelta() const { return m_indice && m_raiz.isEmpty(); }
    bool sinRed() const;
    bool escribible() const { return m_escribible; }
    bool buscando() const { return m_buscando; }
    int notaActual() const;
    QStringList pendientes() const { return m_pendientes; }
    Datos *datos() { return &m_datos; }
    Arbol *arbol() { return &m_arbol; }
    Lista *rapida() { return &m_rapida; }
    Lista *carpetasMover() { return &m_carpetasMover; }
    Lista *mazos() { return &m_mazos; }
    Q_INVOKABLE void filtrarMazos(const QString &texto);
    Q_INVOKABLE QString mazoEn(int cual) const { return m_rutasMazos.value(cual); }
    Lista *resultados() { return &m_resultados; }
    Lista *ficha() { return &m_ficha; }
    Lista *afectadas() { return &m_afectadas; }
    Lista *borradas() { return &m_borradas; }
    Lista *destinos() { return &m_destinos; }
    Lista *comparacion() { return &m_comparacion; }
    // Las notas que se parecen a lo escrito. «linea» de cada fila: 0; con «nueva», la última ofrece crearla y es de tipo «nueva».
    Q_INVOKABLE void filtrarDestinos(const QString &texto, const QString &salvo, bool nueva);
    // Añade un texto a unas notas (rutas) y crea otras (nombres). Devuelve { hechos, fallos }: solo cuenta lo que ya está en el disco.
    Q_INVOKABLE QVariantMap enviar(const QString &texto, const QStringList &rutas, const QStringList &nuevas, bool alFinal);
    Q_INVOKABLE QString textoDeNota(const QString &ruta) const { return textoDe(notaDe(ruta)); }
    Q_INVOKABLE int comparar(const QString &uno, const QString &otro); // rellena «comparacion»; devuelve cuántas líneas son distintas
    Reemplazos *reemplazos() { return &m_reemplazos; }
    Reemplazos *renombres() { return &m_renombres; }
    QStringList bovedas() const;
    Q_INVOKABLE void olvidarBoveda(const QString &ruta); // de la lista; la carpeta no se toca

    // La del argumento o la última que se abrió. En Android, la de ejemplo.
    void abrirInicial(const QString &argumento);

    // Una bóveda se abre para solo leer mientras no se dé permiso; se recuerda para cada una.
    Q_INVOKABLE void abrir(const QString &carpeta);
    Q_INVOKABLE void abrirUrl(const QUrl &carpeta) { abrir(carpeta.toLocalFile()); }
    Q_INVOKABLE void abrirEjemplo();
    Q_INVOKABLE void abrirSinBoveda();
    // Un archivo de fuera de la bóveda (o de dentro: entonces se abre como nota suya). Devuelve por qué no se puede, o vacío.
    Q_INVOKABLE QString abrirExterna(const QString &ruta);
    Q_INVOKABLE bool trayendo() const { return m_trayendo; } // la última que se ha pedido abrir aún no ha llegado: avisará «externaTraida»
    Q_INVOKABLE QString guardarEnBoveda(const QString &nombre, const QString &texto); // una copia, en la raíz
    Q_INVOKABLE void permitirEscribir(bool si);

    // Apertura rápida: notas, o con una barra al final, solo carpetas.
    Q_INVOKABLE void filtrarRapida(const QString &texto);
    // «Mover a…»: las carpetas donde puede ir «ruta», y si lo escrito no existe, crearla.
    Q_INVOKABLE void filtrarMover(const QString &texto, const QString &ruta);
    Q_INVOKABLE QString carpetaMover(int cual) const { return m_destinosMover.value(cual); } // vacía, la raíz
    Q_INVOKABLE QString carpetaRapida(int cual) const { return m_carpetasRapida.value(cual); }
    // Qué enseña el panel derecho.
    enum Ficha { Enlaces, Esquema, Etiquetas, Snippets, Personas };
    Q_INVOKABLE void verFicha(int cual, const QString &filtro);
    Q_INVOKABLE void buscar(const QString &texto); // en las notas y en la agenda
    // La nota de la agenda: la que esté abierta o, si no, la de la bóveda. Vacía si no hay.
    Q_INVOKABLE QString agenda() const;
    Q_INVOKABLE QString procesos() const; // lo mismo, con la de los procesos
    QVariantList cuentas() const { return m_cuentas; }
    void ponerCuentas(const QString &ruta, const QVariantList &cuentas); // las de la agenda, si es esa
    // Al buscar, lo que se ofrece para la «#» o la «@» que se está escribiendo.
    Q_INVOKABLE QString completar(const QString &texto, const QString &elegida) const; // con ella puesta
    // Lo que se puede poner donde se está escribiendo.
    Sugerencias sugerencias(Contexto c, const QString &ruta, const QTextDocument *texto) const;
    // Abre en una pestaña un archivo de datos («snippets.md»…). Devuelve por qué no se puede, o vacío.
    Q_INVOKABLE QString abrirDatos(const QString &archivo);
    // El texto de un snippet, listo para insertar: { texto, atras } (cuánto antes del final va el cursor).
    Q_INVOKABLE QVariantMap snippet(int cual) const;
    Q_INVOKABLE QString persona(int cual) const; // con su @

    Q_INVOKABLE int notaDe(const QString &ruta) const { return m_indice ? m_indice->numeroDe(ruta) : -1; }
    Q_INVOKABLE QString rutaDe(int nota) const { return valida(nota) ? m_indice->notas[nota].ruta : QString(); }
    // Nota a la que lleva el enlace [[ ]] que hay en esa posición del texto; -1 si no hay.
    Q_INVOKABLE int enlaceEn(const QString &texto, int posicion) const;
    // Cualquier enlace de esa posición, como los de la lectura: «nota:…», «etiqueta:#…» o una dirección.
    Q_INVOKABLE QString enlaceEscrito(const QString &texto, int posicion) const;
    // Encabezados que contienen esa línea de la nota, del más general al más concreto: [{texto, linea}].
    Q_INVOKABLE QVariantList seccionesDe(const QString &ruta, int linea) const;
    // Mira si algo ha cambiado en la carpeta (al volver a la ventana y cuando avisa el sistema).
    // A dónde lleva un enlace de la vista de lectura: { nota, linea }, { archivo } o nada.
    Q_INVOKABLE QVariantMap destinoDe(const QString &enlace, const QString &desde) const;
    // Para saltar al sitio de un enlace (ver texto.h).
    Q_INVOKABLE QString citaDe(const QString &texto, const QString &destino, int linea) const;
    Q_INVOKABLE QVariantMap lineaDe(const QString &texto, const QString &ancla, const QString &cita) const; // { linea, hallada }
    Q_INVOKABLE int lineaEn(const QString &texto, int posicion) const;
    Leyente leyente() const; // para la vista de lectura
    Leyente leyenteAparte() const; // para otro hilo: con lo que hay escrito ahora
    QStringList notasDentro(const QString &carpeta) const; // en el orden del árbol; vacía, todas
    Q_INVOKABLE void refrescar();

    // Puntos de parecido entre lo escrito y un texto; -1 si no se parecen (para la paleta de comandos).
    Q_INVOKABLE static QString fechaDeHoy(const QString &formato) { return datos::fechaEscrita(QDate::currentDate(), formato); }
    Q_INVOKABLE int puntos(const QString &consulta, const QString &texto) const;

    // Operaciones. Las rutas de notas llevan extensión; las de carpetas, no. Devuelven el error, o vacío si ha ido bien.
    Q_INVOKABLE QString crear(const QString &escrita, const QString &texto = {});
    // Anota ese momento de un audio en su «.notas.md»: { ok, mensaje, destino }. Ver anotar.h.
    Q_INVOKABLE QVariantMap anotarAudio(const QString &archivo, qint64 ms, qint64 duracion, const QString &titulo, const QString &texto, int cat);
    // Lo mismo en un PDF. «donde»: { cita, pagina (desde 1), conIndice, capitulos, debajo, seccionesDebajo }.
    Q_INVOKABLE QVariantMap anotarPdf(const QString &archivo, const QVariantMap &donde, const QString &titulo, const QString &texto, int cat);
    // Lo mismo en un texto. «donde»: { contenido, desde, hasta } del editor, o { contenido, linea, cita } de la lectura.
    Q_INVOKABLE QVariantMap anotarTexto(const QString &archivo, const QVariantMap &donde, const QString &titulo, const QString &texto, int cat);
    // Traer las notas de otro archivo (formato común, o lo que exporta DOCListen). Primero se mira qué trae:
    // { ok, mensaje, nombre, traen, nuevas, cambian, habia, sobran, duda }; luego se hace: { ok, mensaje }.
    Q_INVOKABLE QVariantMap mirarImportar(const QString &archivo, const QString &de);
    Q_INVOKABLE QVariantMap importarNotas(const QString &archivo, const QString &de, bool sustituir);
    Q_INVOKABLE QVariantMap deshacerImportar(); // lo último, si nadie lo ha tocado después
    Q_INVOKABLE QString rutaDeNotas(const QString &archivo) const; // dónde están o estarían
    Q_INVOKABLE bool notasAparte(const QString &archivo) const;    // no van al lado, sino en los datos del programa
    Q_INVOKABLE QString originalDe(const QString &notas) const;    // lo anotado; lo mismo, si no es un archivo de notas
    Q_INVOKABLE void recordarOriginal(const QString &archivo);
    Q_INVOKABLE QStringList nombresDeCategorias() const;
    QStringList archivosDeNotas() const; // todos los «.notas.md»: los de la bóveda y los de aparte, enteros
    Sesion *sesion() const { return m_sesion; }
    Q_INVOKABLE QString crearCarpeta(const QString &escrita);
    Q_INVOKABLE QString prepararMudanza(const QString &ruta, const QString &escrita); // rellena «afectadas»
    Q_INVOKABLE QString mudar(const QString &ruta, const QString &escrita);
    bool puedeDeshacer() const { return !m_ultima.hasta.isEmpty(); }
    Q_INVOKABLE QString deshacerMudanza(); // la última; también deja los enlaces como estaban
    Q_INVOKABLE QVariantMap resumenDe(const QString &ruta) const; // antes de borrar: notas, otros archivos y quién enlaza
    Q_INVOKABLE QString borrar(const QString &ruta, bool paraSiempre = false); // «sin papelera» si no hay dónde dejarla

    // Buscar y reemplazar en todas las notas: primero se prepara y se ve; luego se aplica lo marcado.
    Q_INVOKABLE void buscarCambios(const QString &texto, const QString &pone, bool caso, bool palabra, bool regex, const QString &carpeta);
    Q_INVOKABLE QString aplicarCambios();
    Q_INVOKABLE QString buscarEtiqueta(const QString &vieja, const QString &nueva); // sin «#»
    Q_INVOKABLE QString renombrarEtiqueta(const QString &vieja, const QString &nueva);
    QStringList todasLasEtiquetas() const; // las de la lista base y las escritas en las notas, sin «#»
    Q_INVOKABLE bool hayEtiqueta(const QString &nombre) const;
    Q_INVOKABLE bool etiquetaEnBase(const QString &nombre) const; // ella o las de dentro
    Q_INVOKABLE QString deshacerCambios(); // los últimos, en todas las notas que nadie haya tocado desde entonces
    Q_INVOKABLE void terminarCambios();    // lo que quede, sin esperar
    bool cambiando() const { return m_tarea != nullptr; }
    QString avance() const;
    bool puedeDeshacerCambios() const { return !m_tarea && (!m_cambiado.notas.isEmpty() || !m_cambiado.baseDespues.isEmpty()); }
    QString ultimoCambio() const { return m_cambiado.que; }

    // Lo que no son notas (ver archivos.cpp). «nota», «texto», «imagen», «audio», «video», «pdf» u «otro».
    Q_INVOKABLE QString claseDe(const QString &ruta) const;
    // Copia unos archivos a la carpeta «adjuntos» de la nota (los que ya son de la bóveda, no). Devuelve { texto, cuantos, error }: el texto los enlaza.
    Q_INVOKABLE QVariantMap adjuntar(const QStringList &archivos, const QString &nota);
    Q_INVOKABLE QVariantMap adjuntarImagen(const QString &nota); // la del portapapeles
    Q_INVOKABLE QString enlaceA(const QString &ruta) const;       // de un archivo de la bóveda, para copiarlo
    // Notas sueltas: con bóveda, van a su carpeta «Borradores»; sin ella, las guarda el programa. Devuelve { ruta, error }; con bóveda, sin ruta: se abre sola.
    Q_INVOKABLE QVariantMap nuevaSuelta(const QString &texto = {});
    Q_INVOKABLE QVariantList sueltas(); // [{ ruta, titulo, fecha }], y de paso borra las vacías
    Q_INVOKABLE bool esSuelta(const QString &ruta) const;
    Q_INVOKABLE void quitarSuelta(const QString &ruta); // ya está guardada en otro sitio
    Q_INVOKABLE static QString nombreSugerido(const QString &texto); // por su título o su primera línea; vacío si no hay
    Q_INVOKABLE QString escribirEn(const QString &archivo, const QString &texto); // «Guardar como» en el ordenador

    Q_INVOKABLE void cargarBorradas();
    Q_INVOKABLE QString textoDeBorrada(int fila) const;
    Q_INVOKABLE QString recuperarBorrada(int fila);

signals:
    void cambioCuentas();
    void cambioEstado();
    void cambioBuscando();
    void cambioIndice();
    void abierta();
    void notaCreada(const QString &ruta);
    void externaTraida(const QString &ruta, const QString &error);
    void mudada(const QString &desde, const QString &hasta, const QString &fallos); // «fallos»: enlaces que no se han podido cambiar
    void deshecha(const QString &ruta);
    void aparecida(const QString &ruta); // lo creado, movido o recuperado ya está en el árbol
    void cambioMudanza();
    void cambioTarea();
    void cambiosHechos(const QString &texto, bool sePuedeDeshacer, bool conFallos);
    void cambioBovedas();
    void sinAbrir(const QString &porque); // la carpeta elegida; se sigue con la que había

private:
    bool valida(int nota) const { return m_indice && nota >= 0 && nota < m_indice->notas.size(); }
    QString destinoValido(const QString &escrita, QString *ruta) const;
    QString darDestino(const QString &ruta, const QString &escrita, QString *destino) const;
    QString choque(const QString &ruta, const QString &destino) const;
    QString guardado(const QString &ruta);
    QString m_importadoEn, m_antesDeImportar, m_trasImportar;
    QString textoDeNotas(const QString &archivo) const; // lo que hay ahora, abierto o en el disco
    QVariantMap escribirNotas(const QString &archivo, const std::function<QString(const QString &, QString *)> &anotado);
    void ponerAlDia(); // como refrescar(), pero sin dejarlo para luego: la siguiente operación necesita la lista de verdad
    QString mudarA(const QString &ruta, const QString &destino, QStringList *fallos);
    bool esCarpeta(const QString &ruta) const;
    QStringList notasEn(const QString &ruta) const; // ella misma, o las de la carpeta
    bool esOtro(const QString &ruta) const { return m_indice && m_indice->otros.contains(ruta); } // de la bóveda, pero no una nota
    QList<Editor *> abiertosEn(const QString &ruta) const; // archivos de texto de la bóveda abiertos: él mismo, o los de la carpeta
    Mudanza mudanzaDe(const QString &ruta, const QString &destino) const;
    QString anotacionesDe(const QString &ruta) const; // su «.notas.md», si lo tiene
    QVariantMap adjuntarCon(const QString &nota, const QStringList &nombres, const std::function<bool(int, const QString &, QString *)> &copiar);
    void ponerArbol();
    void cargar(const QString &raiz);
    void poner(std::shared_ptr<const Indice> indice);
    void releer(const QStringList &rutas);
    void mostrarFicha();
    void filtrar(Lista &lista, const QString &texto, int tope);
    void mirarDatos() { m_datos.mirar(m_raiz, m_escribible); }
    void ponerEstado(const QString &estado, const QString &error = {});
    void ponerBuscando(bool si);
    void ponerResumen();
    void vigilar();
    QString textoDe(int nota) const;
    const Nota *notaDeRuta(const QString &ruta) const; // también de los externos abiertos; nulo si no hay
    void analizarExterna(const QString &ruta);
    void abrirAparte(const QString &ruta);
    void podar(bool ahora);
    void refrescarYa();

    // Lo necesario para deshacer la última mudanza.
    struct Hecha {
        struct Nota {
            QString ruta; // la de después
            Contenido antes;
            QByteArray huella; // la de después: si ha cambiado, no se toca
        };
        QString desde, hasta;
        QStringList carpetas; // las que hubo que crear
        QList<Nota> notas;
    };

    // Un cambio en muchas notas, a medias o hecho.
    struct Cambiada {
        QString ruta;
        QByteArray antes;  // su texto, comprimido
        QByteArray huella; // la del texto de después: si ha cambiado, no se toca
    };
    struct Hechos {
        QString que;
        QList<Cambiada> notas;
        QString baseAntes, baseDespues; // la lista base de etiquetas
    };
    struct Tarea {
        bool deshacer = false;
        QString que, baseAntes, baseDespues, notaBase;
        QList<Reemplazos::Grupo> grupos;
        QList<Cambiada> hechas;
        QStringList saltadas;
        int i = 0, cambios = 0, enPestana = 0;
    };
    void preparar(Reemplazos &donde, const QString &carpeta, const std::function<QList<Cambio>(const QString &)> &hacer);
    void olvidarCambios();
    QString empezar(const Reemplazos &de, const QString &que);
    void pasoDeCambios(int rato);
    bool cambiarNota(const Reemplazos::Grupo &g);
    bool devolver(const Cambiada &n);
    Reemplazos m_reemplazos, m_renombres;
    std::shared_ptr<std::atomic_bool> m_cancelarReemplazo, m_cancelarRenombre;
    std::unique_ptr<Tarea> m_tarea;
    Hechos m_cambiado;
    QTimer m_pasos;

    struct Externa {
        Nota nota;
        QStringList etiquetas;
    };
    QHash<QString, Externa> m_externas;

    Sesion *m_sesion;
    Hecha m_ultima;
    QString m_porMostrar;
    int m_verFicha = Enlaces;
    QString m_estado, m_error, m_raiz, m_resumen, m_aviso;
    QString m_filtroFicha, m_consulta;
    QStringList m_pendientes;
    bool m_escribible = false, m_buscando = false, m_refrescando = false, m_otraVez = false;
    std::shared_ptr<const Indice> m_indice;
    std::shared_ptr<Historial> m_historial;
    QList<Etiqueta> m_todasEtiquetas;
    std::shared_ptr<std::atomic_bool> m_cancelarCarga, m_cancelarBusqueda;
    Vigia m_vigia;
    QTimer m_reintento; // lo que no se pudo guardar
    QTimer m_calma, m_recoger;
    QElapsedTimer m_podado;
    bool m_trayendo = false;
    Lista m_rapida, m_resultados, m_ficha, m_afectadas, m_borradas, m_destinos, m_comparacion, m_carpetasMover;
    QStringList m_destinosMover, m_rutasMazos;
    Lista m_mazos;
    Arbol m_arbol;
    Datos m_datos;
    QStringList m_carpetasRapida;
    QStringList m_rutasBorradas;

    void leerCuentas(); // de la agenda, si ha cambiado
    QVariantList m_cuentas;
    QString m_cuentasDe; // qué se leyó: nota, fecha y día
};
