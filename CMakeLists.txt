cmake_minimum_required(VERSION 3.22)
project(DOCTextPlus VERSION 0.13.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Linux: 6.4 o posterior (el Qt del sistema). Android: 6.12.1 (ver compilar.yml).
find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick Svg)
qt_standard_project_setup()

qt_add_executable(doctextplus
    src/main.cpp
    src/archivos.cpp
    src/colores.cpp
    src/agenda.cpp
    src/agenda.h
    src/organizar.cpp
    src/procesos.cpp
    src/procesos.h
    src/arbol.cpp
    src/arbol.h
    src/ayudas.cpp
    src/ayudas.h
    externo/md4c/md4c.c
    src/bloques.cpp
    src/bloques.h
    src/boveda.cpp
    src/boveda.h
    src/cambios.cpp
    src/cursores.cpp
    src/datos.cpp
    src/datos.h
    src/descanso.h
    src/diferencias.cpp
    src/diferencias.h
    src/disco.cpp
    src/disco.h
    src/contador.cpp
    src/contador.h
    src/viaje.cpp
    src/viaje.h
    src/red.cpp
    src/red.h
    src/vigia.cpp
    src/vigia.h
    src/editor.cpp
    src/editor.h
    src/emojis.cpp
    src/emojis.h
    src/enlaces.cpp
    src/enlaces.h
    src/exportar.cpp
    src/exportar.h
    src/exportar_dentro.h
    src/exportar_epub.cpp
    src/exportar_html.h
    src/exportar_pdf.cpp
    src/exportar_word.cpp
    src/zip.cpp
    src/zip.h
    src/externos.cpp
    src/externos.h
    src/formato.cpp
    src/hallador.cpp
    src/hallador.h
    src/hallar.cpp
    src/hallar.h
    src/historial.cpp
    src/historial.h
    src/indice.cpp
    src/indice.h
    src/lectura.cpp
    src/lectura.h
    src/lista.cpp
    src/lista.h
    src/listas.cpp
    src/listas.h
    src/nombres.cpp
    src/nombres.h
    src/numeros.cpp
    src/numeros.h
    src/preferencias.h
    src/texto.cpp
    src/texto.h
    src/ordenes.cpp
    src/ordenes.h
    src/reparto.cpp
    src/reparto.h
    src/reemplazos.cpp
    src/reemplazos.h
    src/resaltador.cpp
    src/resaltador.h
    src/rueda.h
    src/selector.cpp
    src/selector.h
    src/sesion.cpp
    src/sesion.h
    src/sugerir.cpp
    src/sugerir.h
    src/tablas.cpp
    src/tablas.h
    src/teclas.cpp
    src/teclas.h
    src/tema.cpp
    src/tema.h
    src/vistaagenda.cpp
    src/vistaagenda.h
    src/vistaanotaciones.cpp
    src/vistaanotaciones.h
    src/panelanotaciones.cpp
    src/panelanotaciones.h
    src/marcasnotas.cpp
    src/marcasnotas.h
    src/notasdoc.cpp
    src/notasdoc.h
    src/anotar.cpp
    src/anotar.h
    src/boveda_anotar.cpp
    src/unica.cpp
    src/unica.h
    src/vistaprocesos.cpp
    src/vistaprocesos.h
    src/mazo.cpp
    src/mazo.h
    src/progreso.cpp
    src/progreso.h
    src/visor.cpp
    src/visor.h
    src/vistatarjetas.cpp
    src/vistatarjetas.h
)

# Bóveda inventada, para probar sin tocar notas de nadie.
file(GLOB_RECURSE EJEMPLO CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/ejemplo/*.md")

# Iconos de Breeze y DejaVu Sans Mono (ver LICENCIAS.md).
file(GLOB RECURSOS CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/recursos/*/*")
list(FILTER RECURSOS EXCLUDE REGEX "recursos/app/")
# El de la ventana. En Windows lo lleva el .exe; en Android, la app.
if(UNIX AND NOT ANDROID)
    list(APPEND RECURSOS recursos/app/icono-48.png recursos/app/icono-128.png)
endif()

# El QML va como recurso, sin precompilar: así el mismo ejecutable de Linux
# funciona con versiones de Qt más nuevas que la usada al compilar.
qt_add_resources(doctextplus recursos
    PREFIX "/"
    FILES
        qml/Agenda.qml
        qml/Anotaciones.qml
        qml/Anotar.qml
        qml/AgendaAno.qml
        qml/AgendaCategorias.qml
        qml/AgendaColumnas.qml
        qml/AgendaCuenta.qml
        qml/AgendaFicha.qml
        qml/AgendaMes.qml
        qml/AgendaPeriodo.qml
        qml/AgendaTarjeta.qml
        qml/Arbol.qml
        qml/BarraBuscar.qml
        qml/BarraLado.qml
        qml/BarraMovil.qml
        qml/BarraTabla.qml
        qml/Boton.qml
        qml/Campo.qml
        qml/CampoLargo.qml
        qml/Dialogo.qml
        qml/Cambios.qml
        qml/Diferencias.qml
        qml/Elegir.qml
        qml/ElegirArchivo.qml
        qml/Emojis.qml
        qml/Enviar.qml
        qml/Icono.qml
        qml/Ajustes.qml
        qml/Cuenta.qml
        qml/Cursor.qml
        qml/Fuentes.qml
        qml/Interruptor.qml
        qml/Filas.qml
        qml/Comandos.qml
        qml/ListaBuscada.qml
        qml/Procesos.qml
        qml/ProcesosAjustes.qml
        qml/ProcesosOrden.qml
        qml/ProcesosPaso.qml
        qml/ProcesosPoner.qml
        qml/ProcesosValor.qml
        qml/Leer.qml
        qml/Main.qml
        qml/Menus.qml
        qml/Opcion.qml
        qml/Paleta.qml
        qml/Derecha.qml
        qml/Segmentos.qml
        qml/Sugeridas.qml
        qml/Tirador.qml
        qml/Ubicacion.qml
        qml/Pestanas.qml
        qml/Panel.qml
        qml/PanelAnotaciones.qml
        qml/Paneles.qml
        qml/PanelNotas.qml
        qml/Rapida.qml
        qml/MoverA.qml
        qml/Tarjetas.qml
        qml/AbrirMazo.qml
        qml/Exportar.qml
        qml/Visor.qml
        qml/VisorPdf.qml
        qml/Repaso.qml
        qml/Reproductor.qml
        qml/Vista.qml
        ${EJEMPLO}
        ${RECURSOS}
)

target_link_libraries(doctextplus PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Svg)

# El audio, igual que el visor de PDF: en Linux, aparte («libqt6multimedia6»).
find_package(Qt6 QUIET COMPONENTS Multimedia)
if(Qt6Multimedia_FOUND)
    if(UNIX AND NOT APPLE AND NOT ANDROID)
        qt_add_library(audio MODULE src/audio/motor.cpp src/audio/motor.h)
        target_link_libraries(audio PRIVATE Qt6::Qml Qt6::Multimedia)
        target_compile_definitions(doctextplus PRIVATE AUDIO_APARTE)
        add_dependencies(doctextplus audio)
    else()
        target_sources(doctextplus PRIVATE src/audio/motor.cpp src/audio/motor.h)
        target_link_libraries(doctextplus PRIVATE Qt6::Multimedia)
        target_compile_definitions(doctextplus PRIVATE AUDIO_DENTRO)
    endif()
endif()

# El visor de PDF. En Linux va en una librería aparte: sin «libqt6pdf6», lo demás funciona igual.
find_package(Qt6 QUIET COMPONENTS Pdf)
if(Qt6Pdf_FOUND)
    if(UNIX AND NOT APPLE AND NOT ANDROID)
        qt_add_library(visorpdf MODULE src/pdf/visorpdf.cpp src/pdf/visorpdf.h)
        target_link_libraries(visorpdf PRIVATE Qt6::Quick Qt6::Qml Qt6::Pdf)
        target_compile_definitions(doctextplus PRIVATE VISOR_APARTE)
        add_dependencies(doctextplus visorpdf)
    else()
        target_sources(doctextplus PRIVATE src/pdf/visorpdf.cpp src/pdf/visorpdf.h)
        target_link_libraries(doctextplus PRIVATE Qt6::Pdf)
        target_compile_definitions(doctextplus PRIVATE VISOR_DENTRO)
    endif()
endif()
target_compile_definitions(doctextplus PRIVATE VERSION_APP="${PROJECT_VERSION}")

# En Linux, el selector de carpetas se pide al portal del escritorio.
if(UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(doctextplus PRIVATE Qt6::DBus)
    target_compile_definitions(doctextplus PRIVATE CON_PORTAL)
endif()

if(WIN32)
    set_target_properties(doctextplus PROPERTIES WIN32_EXECUTABLE TRUE)
    target_sources(doctextplus PRIVATE recursos/app/doctextplus.rc) # el icono del .exe
endif()

# Pruebas (ver pruebas/): «volcar» escribe en JSON lo que entiende el índice; las demás se pasan con ctest.
option(PRUEBAS "Compilar las pruebas" OFF)
if(PRUEBAS)
    enable_testing()
    set(NUCLEO src/agenda.cpp src/organizar.cpp src/procesos.cpp src/disco.cpp src/red.cpp src/red.h src/enlaces.cpp src/historial.cpp src/indice.cpp src/nombres.cpp src/texto.cpp)
    foreach(p volcar etapa1)
        qt_add_executable(${p} pruebas/${p}.cpp ${NUCLEO})
        target_include_directories(${p} PRIVATE src)
        target_link_libraries(${p} PRIVATE Qt6::Core)
    endforeach()
    qt_add_executable(agenda pruebas/agenda.cpp src/agenda.cpp) # con <casos.json>, compara con el motor de DOCText
    target_include_directories(agenda PRIVATE src)
    target_link_libraries(agenda PRIVATE Qt6::Core)
    add_test(NAME agenda COMMAND agenda)
    qt_add_executable(procesos pruebas/procesos.cpp src/organizar.cpp src/procesos.cpp)
    target_include_directories(procesos PRIVATE src)
    target_link_libraries(procesos PRIVATE Qt6::Core)
    add_test(NAME procesos COMMAND procesos)
    # El formato común de anotaciones, con los casos de DOCPDF.
    qt_add_executable(notasdoc pruebas/notasdoc.cpp src/notasdoc.cpp src/notasdoc.h src/anotar.cpp src/anotar.h)
    target_include_directories(notasdoc PRIVATE src)
    target_link_libraries(notasdoc PRIVATE Qt6::Core)
    target_compile_definitions(notasdoc PRIVATE CASOS="${CMAKE_CURRENT_SOURCE_DIR}/pruebas/casos-notas.json")
    add_test(NAME notasdoc COMMAND notasdoc)
    # Se pasa a mano: paridad <casos.json>
    qt_add_executable(paridad pruebas/paridad.cpp src/datos.cpp src/datos.h src/hallar.cpp src/enlaces.cpp src/disco.cpp src/red.cpp src/red.h src/listas.cpp src/tablas.cpp src/texto.cpp src/sugerir.cpp src/indice.cpp src/nombres.cpp src/agenda.cpp src/organizar.cpp src/procesos.cpp)
    target_include_directories(paridad PRIVATE src)
    target_link_libraries(paridad PRIVATE Qt6::Gui)
    add_test(NAME etapa1 COMMAND etapa1)
    if(NOT ANDROID)
        qt_add_executable(unica pruebas/unica.cpp src/unica.cpp src/unica.h)
        target_include_directories(unica PRIVATE src)
        target_link_libraries(unica PRIVATE Qt6::Core)
        if(UNIX AND NOT APPLE)
            target_link_libraries(unica PRIVATE Qt6::DBus)
            target_compile_definitions(unica PRIVATE CON_PORTAL)
        endif()
        add_test(NAME unica COMMAND unica)
    endif()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(sesion pruebas/sesion.cpp ${NUCLEO} src/vigia.cpp src/vigia.h
        externo/md4c/md4c.c src/bloques.cpp src/cambios.cpp src/cursores.cpp src/ordenes.cpp src/hallar.cpp src/hallador.cpp src/hallador.h src/reemplazos.cpp src/reemplazos.h src/lectura.cpp src/lectura.h src/archivos.cpp src/colores.cpp src/arbol.cpp src/arbol.h src/boveda.cpp src/boveda.h src/diferencias.cpp src/editor.cpp src/editor.h src/externos.cpp src/externos.h
        src/ayudas.cpp src/ayudas.h src/datos.cpp src/datos.h src/formato.cpp src/sugerir.cpp src/listas.cpp src/tablas.cpp src/lista.cpp src/lista.h src/reparto.cpp src/resaltador.cpp src/sesion.cpp src/sesion.h src/tema.cpp src/tema.h src/vistaagenda.cpp src/vistaagenda.h src/vistaprocesos.cpp src/vistaprocesos.h src/preferencias.h src/contador.cpp src/contador.h src/viaje.cpp src/viaje.h src/exportar.cpp src/exportar.h src/exportar_pdf.cpp src/exportar_word.cpp src/exportar_epub.cpp src/zip.cpp src/mazo.cpp src/progreso.cpp src/progreso.h src/vistaanotaciones.cpp src/vistaanotaciones.h src/panelanotaciones.cpp src/panelanotaciones.h src/marcasnotas.cpp src/marcasnotas.h src/notasdoc.cpp src/notasdoc.h src/anotar.cpp src/anotar.h src/boveda_anotar.cpp src/vistatarjetas.cpp src/vistatarjetas.h src/visor.cpp src/visor.h)
    target_include_directories(sesion PRIVATE src)
    target_link_libraries(sesion PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    add_test(NAME sesion COMMAND sesion)
    get_target_property(FUENTES sesion SOURCES)
    list(REMOVE_ITEM FUENTES pruebas/sesion.cpp)
    qt_add_executable(exportar pruebas/exportar.cpp ${FUENTES}) # con <bóveda> <nota> <salida>, saca esa nota
    target_include_directories(exportar PRIVATE src)
    target_link_libraries(exportar PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    target_compile_definitions(exportar PRIVATE FUENTES="${CMAKE_CURRENT_SOURCE_DIR}/recursos/fuentes")
    add_test(NAME exportar COMMAND exportar)
    set_tests_properties(exportar PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(tarjetas pruebas/tarjetas.cpp ${FUENTES}) # con <casos.json>, compara con el motor de DOCText
    target_include_directories(tarjetas PRIVATE src)
    target_link_libraries(tarjetas PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    add_test(NAME tarjetas COMMAND tarjetas)
    set_tests_properties(tarjetas PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    qt_add_executable(escribir pruebas/escribir.cpp ${FUENTES} src/numeros.cpp src/numeros.h)
    target_include_directories(escribir PRIVATE src)
    target_link_libraries(escribir PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    target_compile_definitions(escribir PRIVATE QML="${CMAKE_CURRENT_SOURCE_DIR}/qml")
    if(TARGET audio)
        target_sources(escribir PRIVATE src/audio/motor.cpp src/audio/motor.h)
        target_link_libraries(escribir PRIVATE Qt6::Multimedia)
        target_compile_definitions(escribir PRIVATE AUDIO_DENTRO)
    endif()
    if(TARGET visorpdf) # las pruebas lo llevan dentro
        target_sources(escribir PRIVATE src/pdf/visorpdf.cpp src/pdf/visorpdf.h)
        target_link_libraries(escribir PRIVATE Qt6::Pdf)
        target_compile_definitions(escribir PRIVATE VISOR_DENTRO)
    endif()
    add_test(NAME escribir COMMAND escribir)
    set_tests_properties(sesion escribir PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    add_test(NAME tactil COMMAND escribir) # con el dedo y un teclado como el de Android
    set_tests_properties(tactil PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;DOCTEXT_TACTIL=1")
endif()

if(ANDROID)
    set_target_properties(doctextplus PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "es.doc.doctextplus"
        QT_ANDROID_APP_NAME "DOCText Plus"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 42
        # 34, como DOCText: la barra de estado no tapa la app.
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_COMPILE_SDK_VERSION 36
    )
endif()

qt_finalize_executable(doctextplus)
