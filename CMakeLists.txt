cmake_minimum_required(VERSION 3.22)
project(DOCTextPlus VERSION 0.2.3 LANGUAGES CXX)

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
    src/arbol.cpp
    src/arbol.h
    src/boveda.cpp
    src/boveda.h
    src/diferencias.cpp
    src/diferencias.h
    src/disco.cpp
    src/disco.h
    src/editor.cpp
    src/editor.h
    src/enlaces.cpp
    src/enlaces.h
    src/externos.cpp
    src/externos.h
    src/historial.cpp
    src/historial.h
    src/indice.cpp
    src/indice.h
    src/lista.cpp
    src/lista.h
    src/nombres.cpp
    src/nombres.h
    src/numeros.cpp
    src/numeros.h
    src/preferencias.h
    src/texto.cpp
    src/texto.h
    src/reparto.cpp
    src/reparto.h
    src/resaltador.cpp
    src/resaltador.h
    src/selector.cpp
    src/selector.h
    src/sesion.cpp
    src/sesion.h
    src/teclas.cpp
    src/teclas.h
    src/tema.cpp
    src/tema.h
)

# Bóveda inventada, para probar sin tocar notas de nadie.
file(GLOB_RECURSE EJEMPLO CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/ejemplo/*.md")

# Iconos de Breeze y DejaVu Sans Mono (ver LICENCIAS.md).
file(GLOB RECURSOS CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/recursos/*/*")

# El QML va como recurso, sin precompilar: así el mismo ejecutable de Linux
# funciona con versiones de Qt más nuevas que la usada al compilar.
qt_add_resources(doctextplus recursos
    PREFIX "/"
    FILES
        qml/Arbol.qml
        qml/Boton.qml
        qml/Campo.qml
        qml/Dialogo.qml
        qml/Elegir.qml
        qml/ElegirArchivo.qml
        qml/Icono.qml
        qml/Interruptor.qml
        qml/Filas.qml
        qml/Comandos.qml
        qml/Main.qml
        qml/Menus.qml
        qml/Opcion.qml
        qml/Paleta.qml
        qml/Derecha.qml
        qml/Segmentos.qml
        qml/Tirador.qml
        qml/Ubicacion.qml
        qml/Pestanas.qml
        qml/Panel.qml
        qml/Paneles.qml
        qml/PanelNotas.qml
        qml/Rapida.qml
        qml/Vista.qml
        ${EJEMPLO}
        ${RECURSOS}
)

target_link_libraries(doctextplus PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Svg)
target_compile_definitions(doctextplus PRIVATE VERSION_APP="${PROJECT_VERSION}")

# En Linux, el selector de carpetas se pide al portal del escritorio.
if(UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(doctextplus PRIVATE Qt6::DBus)
    target_compile_definitions(doctextplus PRIVATE CON_PORTAL)
endif()

if(WIN32)
    set_target_properties(doctextplus PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# Pruebas (ver pruebas/): «volcar» escribe en JSON lo que entiende el índice; las demás se pasan con ctest.
option(PRUEBAS "Compilar las pruebas" OFF)
if(PRUEBAS)
    enable_testing()
    set(NUCLEO src/disco.cpp src/enlaces.cpp src/historial.cpp src/indice.cpp src/nombres.cpp src/texto.cpp)
    foreach(p volcar etapa1)
        qt_add_executable(${p} pruebas/${p}.cpp ${NUCLEO})
        target_include_directories(${p} PRIVATE src)
        target_link_libraries(${p} PRIVATE Qt6::Core)
    endforeach()
    add_test(NAME etapa1 COMMAND etapa1)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(sesion pruebas/sesion.cpp ${NUCLEO}
        src/arbol.cpp src/arbol.h src/boveda.cpp src/boveda.h src/diferencias.cpp src/editor.cpp src/editor.h src/externos.cpp src/externos.h
        src/lista.cpp src/lista.h src/reparto.cpp src/resaltador.cpp src/sesion.cpp src/sesion.h src/tema.cpp src/tema.h)
    target_include_directories(sesion PRIVATE src)
    target_link_libraries(sesion PRIVATE Qt6::Quick Qt6::Svg Qt6::Test)
    add_test(NAME sesion COMMAND sesion)
    set_tests_properties(sesion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

if(ANDROID)
    set_target_properties(doctextplus PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "es.doc.doctextplus"
        QT_ANDROID_APP_NAME "DOCText Plus"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 7
        # 34, como DOCText: la barra de estado no tapa la app.
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_COMPILE_SDK_VERSION 36
    )
endif()

qt_finalize_executable(doctextplus)
