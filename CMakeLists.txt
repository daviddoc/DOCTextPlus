cmake_minimum_required(VERSION 3.22)
project(DOCTextPlus VERSION 0.0.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Linux: 6.4 o posterior (el Qt del sistema). Android: 6.12.1 (ver compilar.yml).
find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick)
qt_standard_project_setup()

qt_add_executable(doctextplus
    src/main.cpp
    src/boveda.cpp
    src/boveda.h
    src/indice.cpp
    src/indice.h
    src/lista.cpp
    src/lista.h
    src/texto.cpp
    src/texto.h
    src/resaltador.cpp
    src/resaltador.h
)

# Bóveda inventada, para probar sin tocar notas de nadie.
file(GLOB_RECURSE EJEMPLO CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/ejemplo/*.md")

# El QML va como recurso, sin precompilar: así el mismo ejecutable de Linux
# funciona con versiones de Qt más nuevas que la usada al compilar.
qt_add_resources(doctextplus recursos
    PREFIX "/"
    FILES
        qml/Boton.qml
        qml/Campo.qml
        qml/Elegir.qml
        qml/Filas.qml
        qml/Main.qml
        qml/Panel.qml
        qml/Rapida.qml
        ${EJEMPLO}
)

target_link_libraries(doctextplus PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick)

if(WIN32)
    set_target_properties(doctextplus PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# Programa de pruebas: escribe en JSON lo que entiende el índice (ver pruebas/).
option(PRUEBAS "Compilar las pruebas" OFF)
if(PRUEBAS)
    qt_add_executable(volcar pruebas/volcar.cpp src/indice.cpp src/texto.cpp)
    target_include_directories(volcar PRIVATE src)
    target_link_libraries(volcar PRIVATE Qt6::Core)
endif()

if(ANDROID)
    set_target_properties(doctextplus PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "es.doc.doctextplus"
        QT_ANDROID_APP_NAME "DOCText Plus"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 2
        # 34, como DOCText: la barra de estado no tapa la app.
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_COMPILE_SDK_VERSION 36
    )
endif()

qt_finalize_executable(doctextplus)
