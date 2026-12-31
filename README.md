# runik-video-plugin

Plugin para [Runik](https://github.com/nextsigner/runik) que agrega un **reproductor de video potente** para las
apps hechas en QML, con el motor de [mpv](https://mpv.io): más formatos, subtítulos grandes, pistas de audio,
listas M3U8 y cámaras de red.

Runik es una aplicación de Android que abre apps hechas en QML desde GitHub. Este plugin está escrito en
C++ y Runik lo descarga y lo carga mientras funciona: no va dentro de la APK.

## Probarlo

1. **Instalar Runik** desde [Runik Releases](https://github.com/nextsigner/runik/releases/latest):
   - `..._arm64-v8a.apk`: celulares de 64 bits, casi todos los actuales.
   - `..._armeabi-v7a.apk`: equipos de 32 bits, como algunas radios Android de auto.
2. Abrir Runik, escribir `https://github.com/nextsigner/runik-video-plugin` y tocar **Actualizar**. Son varias
   decenas de MB: conviene usar Wi-Fi.
3. Elegir un video del teléfono, o copiar una dirección y tocar **PEGAR UNA DIRECCIÓN Y ABRIR**.

Al tocar la imagen se muestran u ocultan los controles. En **OPCIONES** están las pistas, los subtítulos y la
opción de **leer los subtítulos en voz alta**. Si se cierra un video por la mitad, después sigue donde quedó.

## Qué no hace

- No abre videos protegidos, como los de Netflix o Disney+.
- No tiene desentrelazado: el mpv que usa se compila sin ese filtro.
- Con una dirección de YouTube no funciona: hace falta la dirección del video en sí.

## Usarlo en una app

```qml
import QtQuick

Window {
    id: app
    visible: true
    width: 540; height: 960
    color: "black"
    property var video: null

    Component.onCompleted: {
        if (plugins.cargar("runik-video-plugin")) { crear(); return }
        plugins.instalado.connect(function (nombre, ok, error) {
            if (nombre !== "runik-video-plugin") return
            if (ok) crear(); else console.log(error)
        })
        plugins.instalar("runik-video-plugin")
    }
    function crear() {
        video = Qt.createQmlObject("import runik.Video; Reproductor { anchors.fill: parent }", marco)
        if (video.error !== "") { console.log(video.error); return }
        video.fallo.connect(function (error) { console.log(error) })
        video.fuente = "/sdcard/Movies/video.mkv"
    }
    Item { id: marco; anchors.fill: parent }
    MouseArea { anchors.fill: parent; onClicked: app.video.alternar() }
}
```

El `import` va dentro de `createQmlObject`, después de cargar el plugin: si está arriba del archivo,
la app no abre.

`Reproductor` es un elemento visual como cualquier otro: se le ponen botones encima, se mueve y se anima.
Tiene que estar visible y con tamaño para abrir un video. Para usar solo el sonido, `soloAudio: true`.
Para guardar una imagen, `video.grabToImage(...)`, de Qt Quick.

### Abrir y controlar

| Miembro | Para qué |
|---|---|
| `fuente` | Archivo (ruta o `file://`) o dirección: `https`, `rtsp`, M3U8... Al ponerla, empieza. `""` cierra. |
| `inicio` | Segundo desde donde empezar. Se pone antes que `fuente`. |
| `reproducir()`, `pausar()`, `alternar()`, `detener()`, `pausa` | Control. |
| `irA(s)`, `saltar(s)`, `posicion`, `duracion` | En segundos. `saltar(-10)` va hacia atrás. |
| `velocidad` | De 0.25 a 4, sin deformar la voz. |
| `volumen`, `silencio` | De 0 a 200. Más de 100 amplifica y puede distorsionar. |
| `repetir`, `repetirTramo(a, b)`, `dejarTramo()` | Repite todo, o un tramo. |
| `cuadro(1)`, `cuadro(-1)` | Avanza o retrocede un cuadro. |
| `abierto`, `cargando`, `reproduciendo`, `terminado`, `titulo`, `error` | Estado. |
| `anchoVideo`, `altoVideo` | Medidas del video. |
| `listo()`, `fin()`, `fallo(error)` | Señales: se abrió, llegó al final, no se pudo. |

### Audio y subtítulos

| Miembro | Para qué |
|---|---|
| `pistasAudio`, `pistasSubtitulos` | `[{id, texto, idioma, audiodescripcion}]`. |
| `pistaAudio`, `pistaSubtitulos` | El `id` elegido. `0` = ninguna. |
| `cargarSubtitulos(archivo)` | `.srt`, `.ass` o `.vtt`. Si se llama como el video y está en su carpeta, se carga solo. |
| `subtitulo` | El texto que se está mostrando, por ejemplo para leerlo con `accesibilidad.decir`. |
| `tamanoSubtitulos`, `colorSubtitulos`, `fondoSubtitulos` | De fábrica: 1.3, blanco, en negrita y con fondo negro. |
| `retardoSubtitulos`, `retardoAudio` | En segundos, para corregir la sincronización. |

### Ecualizador

Desde la versión 1.1.0. En Android son los efectos que trae el equipo, aplicados solo al sonido de este reproductor. Cada equipo trae
los suyos: lo común son 5 bandas de -15 a 15 dB, pero algunos no tienen ninguna. Conviene preguntar antes de mostrarlos.

| Miembro | Para qué |
|---|---|
| `bandas` | El centro de cada banda en Hz, de graves a agudos: `[60, 230, 910, 3600, 14000]`. Vacía si no hay. |
| `nivelMinimo`, `nivelMaximo` | Hasta dónde se puede bajar y subir cada banda, en dB. |
| `ecualizador` | Los dB de cada banda, en el mismo orden: `video.ecualizador = [-6, -3, 3, 6, 1]`. `[]` = normal. |
| `refuerzoGraves`, `hayRefuerzoGraves` | De 0 a 100. |
| `refuerzoVolumen`, `hayRefuerzoVolumen` | De 0 a 20 dB. Sube lo que suena bajo cuidando que no distorsione. |

Con una versión anterior del plugin, `video.bandas` es `undefined`. Lo usa
[runik-iptv](https://github.com/nextsigner/runik-iptv).

### Imagen

| Miembro | Para qué |
|---|---|
| `ajuste` | `"entero"`, `"llenar"` (recorta) o `"estirar"`. |
| `giro`, `acercar` | Grados, y zoom (1 = normal). |
| `aceleracion` | `"copia"` (de fábrica), `"directa"` (más rápida, puede fallar en algunos equipos) o `"no"`. |
| `poner(propiedad, valor)`, `obtener(propiedad)` | Cualquier propiedad de [mpv](https://mpv.io/manual/stable/#properties), en texto. |

## Compilar

En la PC, con el mismo Qt que Runik (6.11.1), y con curl, unzip y python3:

```sh
sh compilar.sh        # 64 y 32 bits. Uno solo: sh compilar.sh 64
git add lib mpv && git commit -m "Plugin compilado" && git push
```

La primera vez, `preparar_mpv.sh` baja mpv ya compilado de
[libmpv-android](https://github.com/jarnedemeulemeester/libmpv-android) y `renombrar.py` les cambia el nombre interno a
sus librerías. Hace falta porque Runik ya trae otra versión de FFmpeg, para Qt Multimedia, y Android las
confundiría. Se prueba en la PC con `sh pruebas/probar_nombres.sh`.

### Linux

También anda en **Runik Linux** (Alpine 3.24, `linux-x86_64`). Se compila dentro de Alpine 3.24:

```sh
sh compilar.sh linux
```

`preparar_mpv_linux.sh` compila mpv 0.41.0 con FFmpeg 8.1.4, libass 0.17.4 y libplacebo 7.360.1 adentro, y arriba de todo
dice qué paquetes hacen falta. No sirve para Ubuntu ni otras distribuciones con glibc. Diferencias con Android: el
ecualizador y los refuerzos los hacen los filtros de FFmpeg, el sonido sale por ALSA y `aceleracion` no tiene efecto.

## Licencia

GPL versión 3 ([LICENSE](LICENSE)), porque incluye mpv y FFmpeg compilados con partes GPL. Los archivos de
`include/mpv` son de mpv, con licencia ISC. El código fuente de mpv, FFmpeg y las demás librerías, con sus versiones,
está en [libmpv-android, versión 1.0.0](https://github.com/jarnedemeulemeester/libmpv-android/tree/v1.0.0).
