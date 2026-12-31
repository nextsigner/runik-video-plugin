# Plugin de video con mpv para Runik (se carga en tiempo de ejecución).
# Compilar con el mismo Qt que Runik (6.11.1). Ver README.md
TEMPLATE = lib
CONFIG += plugin c++17 hide_symbols release
CONFIG -= debug debug_and_release
QT = core gui network qml quick opengl
TARGET = runikvideo

!android:!linux: error("runik-video-plugin se compila para Android y Linux: usar compilar.sh")

INCLUDEPATH += include
HEADERS += src/mpv.h src/plugin.h src/reproductor.h src/sonido.h
SOURCES += src/mpv.cpp src/plugin.cpp src/reproductor.cpp
android: SOURCES += src/sonido.cpp
else: SOURCES += src/sonido_linux.cpp
OTHER_FILES += plugin.json README.md compilar.sh preparar_mpv.sh preparar_mpv_linux.sh renombrar.py main.qml

# Páginas de 16k (Android 15/16), igual que Runik
android: QMAKE_LFLAGS += -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
