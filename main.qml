import QtQuick
import QtCore
import Qt.labs.folderlistmodel

// Reproductor de video con el motor mpv. Abrir este repositorio con Runik (Actualizar) descarga la
// última versión del plugin y la carga. Se elige un video del teléfono o se pega una dirección.
Window {
    id: app
    visible: true
    width: 540
    height: 960
    visibility: Qt.platform.os === 'android' ? Window.FullScreen : Window.Windowed
    title: "Video"
    color: 'black'

    readonly property string nombrePlugin: "runik-video-plugin"
    property int fs: Math.min(width, height) * 0.06
    property var video: null
    property bool viendo: false          // false: lista de archivos
    property string panel: 'controles'   // 'controles', 'opciones' o '' (solo el video)
    property string mensaje: "Cargando..."
    property var elegir: null            // {titulo, lista: [{texto, f}]}

    readonly property var velocidades: [0.5, 0.75, 1, 1.25, 1.5, 2]
    readonly property var ajustes: ['entero', 'llenar', 'estirar']

    Settings {
        id: cfg
        category: 'runik_video'
        property string carpeta: 'file:///sdcard'
        property string direccion: ''
        property string posiciones: '{}'     // para seguir donde quedó
        property real subtitulos: 1.3
        property bool leer: false
    }

    Component.onCompleted: Qt.callLater(cargar)
    onClosing: (c) => { if (viendo) { c.accepted = false; cerrarVideo() } }

    function cargar() {
        if (typeof plugins === 'undefined') {
            mensaje = "Esta versión de Runik no carga plugins. Hay que instalar la APK nueva."
            return
        }
        if (!plugins.cargar(nombrePlugin)) {
            mensaje = plugins.error
            return
        }
        try {
            video = Qt.createQmlObject('import runik.Video; Reproductor { anchors.fill: parent }', marco, 'video')
        } catch (e) {
            mensaje = "No se pudo iniciar el plugin: " + e
            return
        }
        if (video.error !== "") {
            mensaje = video.error
            video = null
            return
        }
        video.tamanoSubtitulos = cfg.subtitulos
        video.listo.connect(function () { mensaje = ""; app.panel = 'controles' })
        video.fallo.connect(function (error) { avisar(error) })
        video.fin.connect(function () { olvidar(); app.panel = 'controles' })
        video.subtituloChanged.connect(function () {
            if (cfg.leer && video.subtitulo !== "" && typeof accesibilidad !== 'undefined')
                accesibilidad.decir(video.subtitulo)
        })
        mensaje = ""
    }
    function avisar(t) {
        mensaje = t
        if (typeof accesibilidad !== 'undefined') accesibilidad.anunciar(t)
    }

    // ---------- Abrir y cerrar ----------
    function abrir(fuente) {
        const p = JSON.parse(cfg.posiciones)
        video.inicio = p[fuente] || 0
        video.velocidad = 1
        video.fuente = ""
        video.fuente = fuente
        video.pausa = false
        viendo = true
        panel = 'controles'
        mensaje = "Abriendo..."
    }
    function guardarPosicion() {
        if (!video || !video.abierto || video.duracion < 120 || video.terminado) return
        const p = JSON.parse(cfg.posiciones)
        delete p[video.fuente]                       // queda último
        if (video.posicion > 20) p[video.fuente] = Math.floor(video.posicion)
        const claves = Object.keys(p)
        while (claves.length > 50) delete p[claves.shift()]
        cfg.posiciones = JSON.stringify(p)
    }
    function olvidar() {
        const p = JSON.parse(cfg.posiciones)
        delete p[video.fuente]
        cfg.posiciones = JSON.stringify(p)
    }
    function cerrarVideo() {
        guardarPosicion()
        video.fuente = ""
        viendo = false
        elegir = null
        mensaje = ""
    }
    Timer { interval: 10000; repeat: true; running: app.viendo; onTriggered: app.guardarPosicion() }
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive || !app.viendo) return
            app.guardarPosicion()
            app.video.pausar()
        }
    }
    // La pantalla no se apaga mientras se mira
    readonly property bool mirando: viendo && video !== null && video.reproduciendo
    onMirandoChanged: if (typeof dispositivo !== 'undefined') dispositivo.pantallaEncendida = mirando

    function hora(s) {
        s = Math.max(0, Math.floor(s))
        const dos = function (n) { return (n < 10 ? "0" : "") + n }
        return (s >= 3600 ? Math.floor(s / 3600) + ":" : "") + dos(Math.floor(s / 60) % 60) + ":" + dos(s % 60)
    }
    function siguiente(lista, valor) { return lista[(lista.indexOf(valor) + 1) % lista.length] }
    function nombrePista(pistas, id) {
        for (let i = 0; i < pistas.length; i++) if (pistas[i].id === id) return pistas[i].texto
        return "no"
    }
    function elegirPista(titulo, pistas, poner) {
        const l = [{ texto: "Ninguna", f: function () { poner(0) } }]
        pistas.forEach(function (p) {
            l.push({ texto: p.texto + (p.audiodescripcion ? " (audiodescripción)" : ""), f: function () { poner(p.id) } })
        })
        elegir = { titulo: titulo, lista: l }
    }

    component Texto: Text {
        width: parent ? parent.width : 100
        color: 'white'
        font.pixelSize: app.fs
        font.bold: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    component Boton: Rectangle {
        id: boton
        property string texto: ""
        property string voz: texto
        signal tocado()
        width: parent ? parent.width : 100
        height: Math.max(app.fs * 2.4, rotulo.contentHeight + app.fs)
        radius: app.fs * 0.3
        color: zona.pressed ? 'white' : 'black'
        border.color: 'white'
        border.width: 2
        opacity: enabled ? 1 : 0.4
        Text {
            id: rotulo
            anchors.centerIn: parent
            width: parent.width - app.fs * 0.6
            text: boton.texto
            textFormat: Text.PlainText
            color: zona.pressed ? 'black' : 'white'
            font.pixelSize: app.fs
            font.bold: true
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            Accessible.ignored: true
        }
        MouseArea { id: zona; anchors.fill: parent; onClicked: boton.tocado() }
        Accessible.role: Accessible.Button
        Accessible.name: voz
        Accessible.focusable: true
        Accessible.onPressAction: if (boton.enabled) boton.tocado()
    }

    // ---------- Elegir qué ver ----------
    FolderListModel {
        id: archivos
        folder: cfg.carpeta
        nameFilters: ["*.mp4", "*.mkv", "*.avi", "*.mov", "*.webm", "*.m4v", "*.mpg", "*.mpeg", "*.ts", "*.m2ts", "*.wmv",
                      "*.flv", "*.3gp", "*.ogv", "*.vob", "*.mp3", "*.m4a", "*.flac", "*.ogg", "*.opus", "*.wav", "*.m3u", "*.m3u8"]
        caseSensitive: false
        showDirsFirst: true
        showDotAndDotDot: false
    }
    Item {
        visible: !app.viendo
        anchors.fill: parent
        anchors.margins: app.fs * 0.7
        Column {
            id: cabeza
            width: parent.width
            spacing: app.fs * 0.5
            Texto { text: "Video"; font.pixelSize: app.fs * 1.4 }
            Texto { visible: text !== ""; text: app.mensaje }
            Boton {
                enabled: app.video !== null
                texto: "PEGAR UNA DIRECCIÓN Y ABRIR"
                onTocado: {
                    const d = (typeof clipboard !== 'undefined' ? '' + clipboard.getText() : '').trim()
                    if (!/^(https?|rtsp|rtsps|rtmp|udp|srt|file):\/\//i.test(d)) { app.avisar("Lo que copiaste no es una dirección de video"); return }
                    cfg.direccion = d
                    app.abrir(d)
                }
            }
            Boton {
                visible: cfg.direccion !== ""
                enabled: app.video !== null
                texto: "ABRIR LA ÚLTIMA DIRECCIÓN"
                onTocado: app.abrir(cfg.direccion)
            }
            Texto { text: decodeURIComponent(cfg.carpeta.replace('file://', '')); font.pixelSize: app.fs * 0.8 }
        }
        ListView {
            id: lista
            anchors { left: parent.left; right: parent.right; top: cabeza.bottom; bottom: pie.top; topMargin: app.fs * 0.5; bottomMargin: app.fs * 0.5 }
            clip: true
            spacing: app.fs * 0.4
            model: archivos
            delegate: Boton {
                required property string fileName
                required property url fileUrl
                required property bool fileIsDir
                width: ListView.view.width
                enabled: fileIsDir || app.video !== null
                texto: (fileIsDir ? "📁 " : "") + fileName
                voz: (fileIsDir ? "Carpeta " : "") + fileName
                onTocado: fileIsDir ? cfg.carpeta = fileUrl.toString() : app.abrir(fileUrl.toString())
            }
            Texto {
                visible: archivos.status === FolderListModel.Ready && archivos.count === 0
                text: "No hay videos en esta carpeta"
            }
        }
        Row {
            id: pie
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: app.fs * 0.5
            Boton {
                width: (parent.width - parent.spacing) / 2
                enabled: cfg.carpeta !== 'file:///sdcard'
                texto: "SUBIR"
                voz: "Subir a la carpeta anterior"
                onTocado: cfg.carpeta = cfg.carpeta.substring(0, cfg.carpeta.lastIndexOf('/'))
            }
            Boton { width: (parent.width - parent.spacing) / 2; texto: "CERRAR"; onTocado: Qt.quit() }
        }
    }

    // ---------- El video ----------
    Item {
        id: marco                        // acá adentro se crea el Reproductor
        visible: app.viendo
        anchors.fill: parent
    }
    MouseArea {
        visible: app.viendo
        anchors.fill: parent
        onClicked: app.panel = app.panel === '' ? 'controles' : ''
        Accessible.role: Accessible.Button
        Accessible.name: app.panel === '' ? "Mostrar los controles" : "Ocultar los controles"
        Accessible.onPressAction: app.panel = app.panel === '' ? 'controles' : ''
    }
    Texto {
        visible: app.viendo && (app.mensaje !== "" || (app.video !== null && app.video.cargando))
        y: app.height * 0.3
        style: Text.Outline
        text: app.mensaje !== "" ? app.mensaje : "Cargando..."
    }
    Rectangle {
        visible: app.viendo && app.panel !== '' && app.video !== null
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Math.min(colPanel.height + app.fs, app.height * 0.75)
        color: '#D0000000'
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors.fill: parent
            anchors.margins: app.fs * 0.5
            contentHeight: colPanel.height
            clip: true
            Column {
                id: colPanel
                width: parent.width
                spacing: app.fs * 0.4
                readonly property var v: app.video

                // Barra de avance: tocar o arrastrar
                Texto {
                    visible: app.panel === 'controles'
                    text: !colPanel.v ? "" : app.hora(colPanel.v.posicion) + (colPanel.v.duracion > 0 ? " / " + app.hora(colPanel.v.duracion) : "")
                }
                Rectangle {
                    id: barra
                    visible: app.panel === 'controles' && colPanel.v !== null && colPanel.v.duracion > 0
                    width: parent.width
                    height: app.fs * 1.6
                    color: 'black'
                    border.color: 'white'
                    border.width: 2
                    property real tocada: -1
                    Rectangle {
                        height: parent.height
                        width: parent.width * (barra.tocada >= 0 ? barra.tocada : barra.visible ? Math.min(1, colPanel.v.posicion / colPanel.v.duracion) : 0)
                        color: 'white'
                    }
                    MouseArea {
                        anchors.fill: parent
                        preventStealing: true
                        onPressed: (m) => barra.tocada = Math.max(0, Math.min(1, m.x / width))
                        onPositionChanged: (m) => barra.tocada = Math.max(0, Math.min(1, m.x / width))
                        onReleased: { colPanel.v.irA(barra.tocada * colPanel.v.duracion); barra.tocada = -1 }
                        onCanceled: barra.tocada = -1
                    }
                }
                Grid {
                    visible: app.panel === 'controles'
                    width: parent.width
                    columns: 3
                    spacing: app.fs * 0.4
                    readonly property real ancho: (width - spacing * 2) / 3
                    Boton { width: parent.ancho; texto: "− 10"; voz: "Atrás 10 segundos"; onTocado: colPanel.v.saltar(-10) }
                    Boton {
                        width: parent.ancho
                        texto: colPanel.v && !colPanel.v.pausa && !colPanel.v.terminado ? "PAUSA" : "SEGUIR"
                        onTocado: colPanel.v.alternar()
                    }
                    Boton { width: parent.ancho; texto: "+ 10"; voz: "Adelante 10 segundos"; onTocado: colPanel.v.saltar(10) }
                    Boton { width: parent.ancho; texto: "VOL −"; voz: "Bajar el volumen"; onTocado: colPanel.v.volumen -= 10 }
                    Texto { width: parent.ancho; height: app.fs * 2.4; verticalAlignment: Text.AlignVCenter; text: colPanel.v ? colPanel.v.volumen + " %" : "" }
                    Boton { width: parent.ancho; texto: "VOL +"; voz: "Subir el volumen"; onTocado: colPanel.v.volumen += 10 }
                    Boton { width: parent.ancho; texto: "OPCIONES"; onTocado: app.panel = 'opciones' }
                    Boton { width: parent.ancho; texto: "OCULTAR"; voz: "Ocultar los controles"; onTocado: app.panel = '' }
                    Boton { width: parent.ancho; texto: "SALIR"; onTocado: app.cerrarVideo() }
                }

                // ---------- Opciones ----------
                Column {
                    visible: app.panel === 'opciones' && colPanel.v !== null
                    width: parent.width
                    spacing: app.fs * 0.4
                    Boton { texto: "VOLVER A LOS CONTROLES"; onTocado: app.panel = 'controles' }
                    Boton {
                        texto: !colPanel.v ? "" : "Audio: " + app.nombrePista(colPanel.v.pistasAudio, colPanel.v.pistaAudio)
                        onTocado: app.elegirPista("Pista de audio", colPanel.v.pistasAudio, function (id) { colPanel.v.pistaAudio = id })
                    }
                    Boton {
                        texto: !colPanel.v ? "" : "Subtítulos: " + app.nombrePista(colPanel.v.pistasSubtitulos, colPanel.v.pistaSubtitulos)
                        onTocado: app.elegirPista("Subtítulos", colPanel.v.pistasSubtitulos, function (id) { colPanel.v.pistaSubtitulos = id })
                    }
                    Boton {
                        texto: "Tamaño de subtítulos: " + Math.round(cfg.subtitulos * 100) + " %"
                        onTocado: {
                            cfg.subtitulos = cfg.subtitulos >= 2.6 ? 0.7 : Math.round((cfg.subtitulos + 0.3) * 10) / 10
                            colPanel.v.tamanoSubtitulos = cfg.subtitulos
                        }
                    }
                    Boton {
                        texto: "Fondo negro en subtítulos: " + (colPanel.v && colPanel.v.fondoSubtitulos ? "sí" : "no")
                        onTocado: colPanel.v.fondoSubtitulos = !colPanel.v.fondoSubtitulos
                    }
                    Boton {
                        texto: "Leer subtítulos en voz alta: " + (cfg.leer ? "sí" : "no")
                        onTocado: {
                            cfg.leer = !cfg.leer
                            if (!cfg.leer && typeof accesibilidad !== 'undefined') accesibilidad.callar()
                        }
                    }
                    Boton {
                        texto: "Velocidad: " + (colPanel.v ? colPanel.v.velocidad : 1)
                        onTocado: colPanel.v.velocidad = app.siguiente(app.velocidades, colPanel.v.velocidad)
                    }
                    Boton {
                        texto: "Imagen: " + (colPanel.v ? colPanel.v.ajuste : "")
                        onTocado: colPanel.v.ajuste = app.siguiente(app.ajustes, colPanel.v.ajuste)
                    }
                    Boton { texto: "Girar la imagen"; onTocado: colPanel.v.giro += 90 }
                    Boton {
                        texto: "Repetir: " + (colPanel.v && colPanel.v.repetir ? "sí" : "no")
                        onTocado: colPanel.v.repetir = !colPanel.v.repetir
                    }
                }
            }
        }
    }

    // ---------- Elegir una pista ----------
    Rectangle {
        visible: app.elegir !== null
        anchors.fill: parent
        color: 'black'
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors.fill: parent
            anchors.margins: app.fs
            contentHeight: colElegir.height
            Column {
                id: colElegir
                width: parent.width
                spacing: app.fs * 0.5
                Texto { text: app.elegir ? app.elegir.titulo : ""; font.pixelSize: app.fs * 1.3 }
                Repeater {
                    model: app.elegir ? app.elegir.lista.length : 0
                    Boton {
                        texto: app.elegir && app.elegir.lista[index] ? app.elegir.lista[index].texto : ""
                        onTocado: {
                            const f = app.elegir.lista[index].f
                            app.elegir = null
                            f()
                        }
                    }
                }
                Boton { texto: "VOLVER"; onTocado: app.elegir = null }
            }
        }
    }
}
