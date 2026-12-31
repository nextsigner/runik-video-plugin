#include "reproductor.h"
#include "sonido.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickOpenGLUtils>
#include <QUrl>

#include <cmath>
#include <thread>

// ---------- Nucleo ----------

Nucleo::~Nucleo()
{
    if (!mpv)
        return;
    Mpv::f().mpv_set_wakeup_callback(mpv, nullptr, nullptr);
    // Cerrar mpv puede tardar un momento: se hace aparte para no trabar la pantalla
    std::thread([m = mpv] { Mpv::f().mpv_terminate_destroy(m); }).detach();
}

void Nucleo::avisar(const char *metodo)
{
    QMutexLocker l(&llave);
    if (dueno)
        QMetaObject::invokeMethod(dueno, metodo, Qt::QueuedConnection);
}

// ---------- Dibujo: todo esto corre en el hilo que dibuja, con OpenGL activo ----------

static void *funcionGl(void *, const char *nombre)
{
    QOpenGLContext *c = QOpenGLContext::currentContext();
    return c ? reinterpret_cast<void *>(c->getProcAddress(nombre)) : nullptr;
}

class Dibujante : public QQuickFramebufferObject::Renderer
{
public:
    explicit Dibujante(std::shared_ptr<Nucleo> n) : m_nucleo(std::move(n)) {}

    ~Dibujante() override
    {
        if (m_nucleo && m_nucleo->dibujo) {
            Mpv::f().mpv_render_context_free(m_nucleo->dibujo);
            m_nucleo->dibujo = nullptr;
        }
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &medida) override
    {
        if (m_nucleo && !m_nucleo->dibujo)
            crear();
        return new QOpenGLFramebufferObject(medida);
    }

    void render() override
    {
        if (!m_nucleo || !m_nucleo->dibujo)
            return;
        QOpenGLFramebufferObject *cuadro = framebufferObject();
        mpv_opengl_fbo destino{int(cuadro->handle()), cuadro->width(), cuadro->height(), 0};
        int invertir = 0, esperar = 0;
        mpv_render_param p[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &destino},
                                {MPV_RENDER_PARAM_FLIP_Y, &invertir},
                                {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &esperar},
                                {MPV_RENDER_PARAM_INVALID, nullptr}};
        Mpv::f().mpv_render_context_render(m_nucleo->dibujo, p);
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    void crear()
    {
        mpv_opengl_init_params gl{funcionGl, nullptr};
        mpv_render_param p[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
                                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
                                {MPV_RENDER_PARAM_INVALID, nullptr}};
        const int r = Mpv::f().mpv_render_context_create(&m_nucleo->dibujo, m_nucleo->mpv, p);
        if (r < 0) {
            m_nucleo->dibujo = nullptr;
            qWarning() << "runik-video-plugin: mpv no puede dibujar:" << Mpv::f().mpv_error_string(r);
        } else {
            Mpv::f().mpv_render_context_set_update_callback(
                m_nucleo->dibujo, [](void *n) { static_cast<Nucleo *>(n)->avisar("repintar"); }, m_nucleo.get());
        }
        m_nucleo->avisar("dibujoListo");
    }

    std::shared_ptr<Nucleo> m_nucleo;
};

// ---------- Reproductor ----------

enum Cual { Posicion = 1, Duracion, Pausa, Quieto, EsperaRed, Fin, Pistas, Subtitulo, Titulo, Ancho, Alto };

Reproductor::Reproductor(QQuickItem *parent) : QQuickFramebufferObject(parent)
{
}

Reproductor::~Reproductor()
{
    if (!m_nucleo)
        return;
    {
        QMutexLocker l(&m_nucleo->llave);
        m_nucleo->dueno = nullptr;
    }
    mandar({"stop"});   // calla enseguida. El resto termina cuando lo suelta el Dibujante
}

QQuickFramebufferObject::Renderer *Reproductor::createRenderer() const
{
    return new Dibujante(m_nucleo);
}

void Reproductor::componentComplete()
{
    QQuickFramebufferObject::componentComplete();
    m_completo = true;
    preparar();
    if (m_nucleo && !m_fuente.isEmpty())
        abrir();
}

void Reproductor::preparar()
{
    // La carpeta del plugin la sabe el objeto "plugins" de Runik
    QString carpeta;
    const QQmlEngine *motor = qmlEngine(this);
    QObject *plugins = motor ? motor->rootContext()->contextProperty(QStringLiteral("plugins")).value<QObject *>() : nullptr;
    if (plugins)
        QMetaObject::invokeMethod(plugins, "carpeta", Q_RETURN_ARG(QString, carpeta),
                                  Q_ARG(QString, QStringLiteral("runik-video-plugin")));
    const QString e = Mpv::cargar(carpeta);
    if (!e.isEmpty()) {
        ponerError(e);
        return;
    }

    const Mpv::Funciones &f = Mpv::f();
    mpv_handle *h = f.mpv_create();
    if (!h) {
        ponerError(QStringLiteral("No se pudo iniciar mpv"));
        return;
    }
    const auto opcion = [&f, h](const char *nombre, const QByteArray &valor) {
        const int r = f.mpv_set_option_string(h, nombre, valor.constData());
        if (r < 0)
            qWarning() << "runik-video-plugin:" << nombre << f.mpv_error_string(r);
    };
    opcion("config", "no");
    opcion("terminal", "no");
    opcion("load-scripts", "no");
    opcion("ytdl", "no");
    opcion("idle", "yes");
    opcion("osd-level", "0");
    opcion("input-default-bindings", "no");
    opcion("vo", "libmpv");
    m_sesion = Sonido::nuevaSesion();
#ifdef Q_OS_ANDROID
    opcion("ao", "audiotrack,opensles");
    if (m_sesion > 0 && f.mpv_set_option_string(h, "audiotrack-session-id", QByteArray::number(m_sesion).constData()) < 0) {
        qWarning() << "runik-video-plugin: mpv no acepta la sesión de audio: sin ecualizador";
        m_sesion = 0;
    }
#else
    opcion("ao", "alsa");
#endif
    opcion("keep-open", "yes");              // al terminar queda el último cuadro
    opcion("volume-max", "200");
    opcion("audio-display", "no");           // sin mostrar la tapa de los discos como video
    // Memoria acotada: la radio del auto tiene poca
    opcion("demuxer-max-bytes", "40MiB");
    opcion("demuxer-max-back-bytes", "15MiB");
    opcion("network-timeout", "20");
    const QString pem = Mpv::certificados();
    if (!pem.isEmpty()) {
        opcion("tls-ca-file", pem.toUtf8());
        opcion("tls-verify", "yes");
    }
    opcion("sub-fonts-dir", Mpv::carpetaLetras().toUtf8());
#ifdef Q_OS_ANDROID
    opcion("sub-font", "Roboto");
#else
    opcion("sub-font", "DejaVu Sans");
#endif
    opcion("sub-bold", "yes");
    opcion("sub-auto", "fuzzy");             // toma solo el .srt que se llama parecido al video
    opcion("slang", "es,spa,es-419,es-AR");
    const int r = f.mpv_initialize(h);
    if (r < 0) {
        ponerError(QStringLiteral("No se pudo iniciar mpv: ") + QString::fromUtf8(f.mpv_error_string(r)));
        f.mpv_terminate_destroy(h);
        return;
    }
    f.mpv_request_log_messages(h, "error");

    m_nucleo = std::make_shared<Nucleo>();
    m_nucleo->mpv = h;
    m_nucleo->dueno = this;
    f.mpv_observe_property(h, Posicion, "time-pos", MPV_FORMAT_DOUBLE);
    f.mpv_observe_property(h, Duracion, "duration", MPV_FORMAT_DOUBLE);
    f.mpv_observe_property(h, Pausa, "pause", MPV_FORMAT_FLAG);
    f.mpv_observe_property(h, Quieto, "core-idle", MPV_FORMAT_FLAG);
    f.mpv_observe_property(h, EsperaRed, "paused-for-cache", MPV_FORMAT_FLAG);
    f.mpv_observe_property(h, Fin, "eof-reached", MPV_FORMAT_FLAG);
    f.mpv_observe_property(h, Pistas, "track-list", MPV_FORMAT_NODE);
    f.mpv_observe_property(h, Subtitulo, "sub-text", MPV_FORMAT_STRING);
    f.mpv_observe_property(h, Titulo, "media-title", MPV_FORMAT_STRING);
    f.mpv_observe_property(h, Ancho, "dwidth", MPV_FORMAT_INT64);
    f.mpv_observe_property(h, Alto, "dheight", MPV_FORMAT_INT64);
    f.mpv_set_wakeup_callback(h, [](void *n) { static_cast<Nucleo *>(n)->avisar("atender"); }, m_nucleo.get());

    // Lo que se haya puesto en QML antes de empezar
    propiedad("pause", m_pausa);
    propiedad("volume", qreal(m_volumen));
    propiedad("mute", m_silencio);
    propiedad("speed", m_velocidad);
    propiedad("loop-file", QByteArray(m_repetir ? "inf" : "no"));
    propiedad("audio-delay", m_retardoAudio);
    if (!m_ecualizador.isEmpty() || m_refuerzoGraves > 0 || m_refuerzoVolumen > 0)
        aplicarSonido();
    emit efectosChanged();
    setAceleracion(m_aceleracion);
    aplicarAspecto();
    update();
}

void Reproductor::mandar(const QList<QByteArray> &orden)
{
    if (!m_nucleo)
        return;
    std::vector<const char *> p;
    for (const QByteArray &b : orden)
        p.push_back(b.constData());
    p.push_back(nullptr);
    Mpv::f().mpv_command_async(m_nucleo->mpv, 0, p.data());
}

void Reproductor::propiedad(const char *nombre, const QByteArray &valor)
{
    if (!m_nucleo)
        return;
    const char *v = valor.constData();
    Mpv::f().mpv_set_property_async(m_nucleo->mpv, 0, nombre, MPV_FORMAT_STRING, &v);
}

void Reproductor::ponerError(const QString &e)
{
    if (e != m_error) {
        m_error = e;
        emit errorChanged();
    }
    if (!e.isEmpty()) {
        qWarning() << "runik-video-plugin:" << e;
        emit fallo(e);
    }
}

void Reproductor::limpiar()
{
    m_abierto = m_esperaRed = m_terminado = false;
    m_quieto = true;
    m_posicion = m_duracion = 0;
    m_titulo.clear();
    m_subtitulo.clear();
    m_pistasAudio.clear();
    m_pistasSubtitulos.clear();
    m_pistaAudio = m_pistaSubtitulos = 0;
    emit posicionChanged();
    emit duracionChanged();
    emit tituloChanged();
    emit subtituloChanged();
    emit pistasChanged();
}

void Reproductor::setFuente(const QString &v)
{
    if (v == m_fuente)
        return;
    m_fuente = v;
    emit fuenteChanged();
    if (!m_completo)
        return;
    if (m_fuente.isEmpty())
        detener();
    else
        abrir();
}

void Reproductor::abrir()
{
    if (!m_nucleo) {
        emit fallo(m_error);
        return;
    }
    limpiar();
    ponerError(QString());
    m_abriendo = true;
    emit estadoChanged();
    // Si mpv abre el archivo antes de poder dibujar, descarta el video y queda solo el sonido
    m_pendiente = !m_hayDibujo && !m_soloAudio;
    if (m_pendiente) {
        update();
        return;
    }
    QString f = m_fuente;
    if (f.startsWith(QLatin1String("file:")))
        f = QUrl(f).toLocalFile();
    propiedad("vid", QByteArray(m_soloAudio ? "no" : "auto"));
    propiedad("start", m_inicio > 0 ? QByteArray::number(m_inicio, 'f', 3) : QByteArray("none"));
    mandar({"loadfile", f.toUtf8(), "replace"});
}

void Reproductor::dibujoListo()
{
    const bool era = m_hayDibujo;
    m_hayDibujo = true;
    if (m_pendiente) {
        abrir();
    } else if (era && m_abierto && !m_soloAudio) {
        // Android rehízo la pantalla: hay que volver a prender el video
        propiedad("vid", QByteArray("no"));
        propiedad("vid", QByteArray("auto"));
    }
}

void Reproductor::repintar()
{
    update();
}

void Reproductor::setSoloAudio(bool v)
{
    if (v == m_soloAudio)
        return;
    m_soloAudio = v;
    emit soloAudioChanged();
    if (m_pendiente)
        abrir();
    else
        propiedad("vid", QByteArray(v ? "no" : "auto"));
}

void Reproductor::setAceleracion(const QString &v)
{
    const QByteArray modo = v == QLatin1String("directa") ? "mediacodec,mediacodec-copy"
                            : v == QLatin1String("no")    ? "no"
                                                          : "mediacodec-copy";
#ifdef Q_OS_ANDROID
    propiedad("hwdec", modo);
#else
    Q_UNUSED(modo)                           // en Linux decodifica el procesador
#endif
    if (v == m_aceleracion)
        return;
    m_aceleracion = v;
    emit aceleracionChanged();
}

void Reproductor::setPausa(bool v)
{
    propiedad("pause", v);
    if (v == m_pausa)
        return;
    m_pausa = v;
    emit pausaChanged();
}

void Reproductor::reproducir()
{
    if (m_terminado)
        irA(0);
    setPausa(false);
}

void Reproductor::alternar()
{
    if (m_pausa || m_terminado)
        reproducir();
    else
        pausar();
}

void Reproductor::detener()
{
    m_pendiente = m_abriendo = false;
    mandar({"stop"});
    limpiar();
    emit estadoChanged();
}

void Reproductor::irA(qreal segundos)
{
    mandar({"seek", QByteArray::number(std::max<qreal>(0, segundos), 'f', 3), "absolute"});
}

void Reproductor::saltar(qreal segundos)
{
    mandar({"seek", QByteArray::number(segundos, 'f', 3), "relative"});
}

void Reproductor::cuadro(int cuantos)
{
    mandar({cuantos < 0 ? "frame-back-step" : "frame-step"});
}

void Reproductor::repetirTramo(qreal desde, qreal hasta)
{
    propiedad("ab-loop-a", std::min(desde, hasta));
    propiedad("ab-loop-b", std::max(desde, hasta));
}

void Reproductor::dejarTramo()
{
    propiedad("ab-loop-a", QByteArray("no"));
    propiedad("ab-loop-b", QByteArray("no"));
}

void Reproductor::cargarSubtitulos(const QString &archivo)
{
    const QString a = archivo.startsWith(QLatin1String("file:")) ? QUrl(archivo).toLocalFile() : archivo;
    mandar({"sub-add", a.toUtf8(), "select"});
}

void Reproductor::poner(const QString &nombre, const QString &valor)
{
    propiedad(nombre.toUtf8().constData(), valor.toUtf8());
}

QString Reproductor::obtener(const QString &nombre) const
{
    if (!m_nucleo)
        return QString();
    char *v = Mpv::f().mpv_get_property_string(m_nucleo->mpv, nombre.toUtf8().constData());
    const QString r = QString::fromUtf8(v);
    Mpv::f().mpv_free(v);
    return r;
}

void Reproductor::setVolumen(int v)
{
    v = qBound(0, v, 200);
    if (v == m_volumen)
        return;
    m_volumen = v;
    propiedad("volume", qreal(v));
    emit volumenChanged();
}

void Reproductor::setSilencio(bool v)
{
    if (v == m_silencio)
        return;
    m_silencio = v;
    propiedad("mute", v);
    emit silencioChanged();
}

void Reproductor::setVelocidad(qreal v)
{
    v = qBound<qreal>(0.25, v, 4);
    if (v == m_velocidad)
        return;
    m_velocidad = v;
    propiedad("speed", v);
    emit velocidadChanged();
}

void Reproductor::setRepetir(bool v)
{
    if (v == m_repetir)
        return;
    m_repetir = v;
    propiedad("loop-file", QByteArray(v ? "inf" : "no"));
    emit repetirChanged();
}

void Reproductor::setRetardoAudio(qreal v)
{
    if (v == m_retardoAudio)
        return;
    m_retardoAudio = v;
    propiedad("audio-delay", v);
    emit retardoAudioChanged();
}

// ---------- Efectos de sonido ----------

Sonido *Reproductor::sonido() const
{
    if (!m_sonido && m_sesion > 0)
        m_sonido = std::make_unique<Sonido>(m_sesion);
    return m_sonido.get();
}

void Reproductor::aplicarSonido()
{
    Sonido *s = sonido();
    if (!s)
        return;
    QList<qreal> db;
    for (const QVariant &v : std::as_const(m_ecualizador))
        db.append(v.toReal());
    s->ponerNiveles(db);
    s->ponerGraves(m_refuerzoGraves);
    s->ponerVolumen(m_refuerzoVolumen);
#ifndef Q_OS_ANDROID
    propiedad("af", s->filtro());
#endif
}

QVariantList Reproductor::bandas() const
{
    QVariantList l;
    if (const Sonido *s = sonido()) {
        for (int hz : s->bandas())
            l.append(hz);
    }
    return l;
}

qreal Reproductor::nivelMinimo() const { return sonido() ? sonido()->minimo() : 0; }
qreal Reproductor::nivelMaximo() const { return sonido() ? sonido()->maximo() : 0; }
bool Reproductor::hayRefuerzoGraves() const { return sonido() && sonido()->hayGraves(); }
bool Reproductor::hayRefuerzoVolumen() const { return sonido() && sonido()->hayVolumen(); }

void Reproductor::setEcualizador(const QVariantList &db)
{
    if (db == m_ecualizador)
        return;
    m_ecualizador = db;
    aplicarSonido();
    emit ecualizadorChanged();
}

void Reproductor::setRefuerzoGraves(int porciento)
{
    porciento = qBound(0, porciento, 100);
    if (porciento == m_refuerzoGraves)
        return;
    m_refuerzoGraves = porciento;
    aplicarSonido();
    emit refuerzoGravesChanged();
}

void Reproductor::setRefuerzoVolumen(qreal db)
{
    db = qBound<qreal>(0, db, 20);
    if (db == m_refuerzoVolumen)
        return;
    m_refuerzoVolumen = db;
    aplicarSonido();
    emit refuerzoVolumenChanged();
}

void Reproductor::setPistaAudio(int id)
{
    propiedad("aid", id > 0 ? QByteArray::number(id) : QByteArray("no"));
}

void Reproductor::setPistaSubtitulos(int id)
{
    propiedad("sid", id > 0 ? QByteArray::number(id) : QByteArray("no"));
}

// ---------- Cómo se ve ----------

void Reproductor::aplicarAspecto()
{
    propiedad("sub-scale", m_tamano);
    // Con tamaño, color o fondo elegidos, también se aplican a los subtítulos ASS, que traen su propio estilo
    propiedad("sub-ass-override", QByteArray("force"));
    propiedad("sub-color", m_color.name(QColor::HexArgb).toUtf8());
    propiedad("sub-border-style", QByteArray(m_fondo ? "opaque-box" : "outline-and-shadow"));
    propiedad("sub-outline-color", QByteArray("#FF000000"));
    propiedad("sub-back-color", QByteArray(m_fondo ? "#FF000000" : "#00000000"));
    propiedad("sub-delay", m_retardoSubtitulos);
    propiedad("keepaspect", m_ajuste != QLatin1String("estirar"));
    propiedad("panscan", qreal(m_ajuste == QLatin1String("llenar") ? 1 : 0));
    propiedad("video-rotate", QByteArray::number(m_giro));
    propiedad("video-zoom", std::log2(m_acercar));
}

void Reproductor::setTamanoSubtitulos(qreal v)
{
    v = qBound<qreal>(0.5, v, 5);
    if (v == m_tamano)
        return;
    m_tamano = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setColorSubtitulos(const QColor &v)
{
    if (v == m_color || !v.isValid())
        return;
    m_color = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setFondoSubtitulos(bool v)
{
    if (v == m_fondo)
        return;
    m_fondo = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setRetardoSubtitulos(qreal v)
{
    if (v == m_retardoSubtitulos)
        return;
    m_retardoSubtitulos = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setAjuste(const QString &v)
{
    if (v == m_ajuste)
        return;
    m_ajuste = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setGiro(int v)
{
    v = ((v % 360) + 360) % 360;
    if (v == m_giro)
        return;
    m_giro = v;
    aplicarAspecto();
    emit aspectoChanged();
}

void Reproductor::setAcercar(qreal v)
{
    v = qBound<qreal>(0.25, v, 8);
    if (v == m_acercar)
        return;
    m_acercar = v;
    aplicarAspecto();
    emit aspectoChanged();
}

// ---------- Novedades de mpv ----------

static QVariant aVariant(const mpv_node &n)
{
    switch (n.format) {
    case MPV_FORMAT_STRING: return QString::fromUtf8(n.u.string);
    case MPV_FORMAT_FLAG: return n.u.flag != 0;
    case MPV_FORMAT_INT64: return qlonglong(n.u.int64);
    case MPV_FORMAT_DOUBLE: return n.u.double_;
    case MPV_FORMAT_NODE_ARRAY: {
        QVariantList l;
        for (int i = 0; i < n.u.list->num; ++i)
            l.append(aVariant(n.u.list->values[i]));
        return l;
    }
    case MPV_FORMAT_NODE_MAP: {
        QVariantMap m;
        for (int i = 0; i < n.u.list->num; ++i)
            m.insert(QString::fromUtf8(n.u.list->keys[i]), aVariant(n.u.list->values[i]));
        return m;
    }
    default: return QVariant();
    }
}

static QString idioma(const QString &codigo)
{
    static const struct { const char *codigos; const char *nombre; } lista[] = {
        {" es spa ", "Español"}, {" en eng ", "Inglés"}, {" pt por ", "Portugués"}, {" it ita ", "Italiano"},
        {" fr fre fra ", "Francés"}, {" de ger deu ", "Alemán"}, {" ja jpn ", "Japonés"}, {" ko kor ", "Coreano"},
        {" zh chi zho ", "Chino"}, {" ru rus ", "Ruso"}};
    const QString c = QLatin1Char(' ') + codigo.section(QLatin1Char('-'), 0, 0).toLower() + QLatin1Char(' ');
    for (const auto &i : lista) {
        if (QLatin1String(i.codigos).contains(c))
            return QString::fromUtf8(i.nombre);
    }
    return codigo;
}

void Reproductor::leerPistas(const QVariantList &pistas)
{
    m_pistasAudio.clear();
    m_pistasSubtitulos.clear();
    m_pistaAudio = m_pistaSubtitulos = 0;
    for (const QVariant &v : pistas) {
        const QVariantMap p = v.toMap();
        const QString tipo = p.value(QStringLiteral("type")).toString();
        const bool audio = tipo == QLatin1String("audio");
        if (!audio && tipo != QLatin1String("sub"))
            continue;
        const int id = p.value(QStringLiteral("id")).toInt();
        const QString titulo = p.value(QStringLiteral("title")).toString();
        const QString lengua = idioma(p.value(QStringLiteral("lang")).toString());
        const bool ciegos = p.value(QStringLiteral("visual-impaired")).toBool()
                            || titulo.contains(QLatin1String("descri"), Qt::CaseInsensitive);
        QStringList partes;
        if (!lengua.isEmpty())
            partes << lengua;
        if (!titulo.isEmpty() && titulo != lengua)
            partes << titulo;
        if (partes.isEmpty())
            partes << QStringLiteral("Pista %1").arg(id);
        const QVariantMap una{{QStringLiteral("id"), id},
                              {QStringLiteral("texto"), partes.join(QStringLiteral(", "))},
                              {QStringLiteral("idioma"), p.value(QStringLiteral("lang"))},
                              {QStringLiteral("audiodescripcion"), audio && ciegos}};
        (audio ? m_pistasAudio : m_pistasSubtitulos).append(una);
        if (p.value(QStringLiteral("selected")).toBool())
            (audio ? m_pistaAudio : m_pistaSubtitulos) = id;
    }
    emit pistasChanged();
}

void Reproductor::cambio(int cual, const mpv_event_property *p)
{
    const bool hay = p->format != MPV_FORMAT_NONE && p->data;   // sin valor: no hay nada abierto
    const bool si = hay && p->format == MPV_FORMAT_FLAG && *static_cast<int *>(p->data);
    const double n = hay && p->format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(p->data) : 0;
    const int e = hay && p->format == MPV_FORMAT_INT64 ? int(*static_cast<int64_t *>(p->data)) : 0;
    const QString t = hay && p->format == MPV_FORMAT_STRING ? QString::fromUtf8(*static_cast<char **>(p->data)) : QString();

    switch (cual) {
    case Posicion:
        // mpv avisa en cada cuadro: a QML le alcanza con 5 veces por segundo
        if (hay && std::abs(n - m_posicion) >= 0.2) {
            m_posicion = n;
            emit posicionChanged();
        }
        break;
    case Duracion:
        if (n != m_duracion) {
            m_duracion = n;
            emit duracionChanged();
        }
        break;
    case Pausa:
        if (hay && si != m_pausa) {
            m_pausa = si;
            emit pausaChanged();
        }
        break;
    case Quieto:
        m_quieto = !hay || si;
        emit estadoChanged();
        break;
    case EsperaRed:
        m_esperaRed = si;
        emit estadoChanged();
        break;
    case Fin: {
        const bool nuevo = si && !m_terminado;
        m_terminado = si;
        emit estadoChanged();
        if (nuevo)
            emit fin();
        break;
    }
    case Pistas:
        leerPistas(hay && p->format == MPV_FORMAT_NODE ? aVariant(*static_cast<mpv_node *>(p->data)).toList() : QVariantList());
        break;
    case Subtitulo:
        if (t != m_subtitulo) {
            m_subtitulo = t;
            emit subtituloChanged();
        }
        break;
    case Titulo:
        if (t != m_titulo) {
            m_titulo = t;
            emit tituloChanged();
        }
        break;
    case Ancho:
    case Alto:
        (cual == Ancho ? m_anchoVideo : m_altoVideo) = e;
        emit medidasChanged();
        break;
    }
}

static QString motivo(int codigo)
{
    switch (codigo) {
    case MPV_ERROR_LOADING_FAILED: return QStringLiteral("No se pudo abrir. Revisá la dirección, el archivo o la conexión a internet");
    case MPV_ERROR_UNKNOWN_FORMAT: return QStringLiteral("No se reconoce el formato");
    case MPV_ERROR_NOTHING_TO_PLAY: return QStringLiteral("No tiene audio ni video para reproducir");
    case MPV_ERROR_AO_INIT_FAILED: return QStringLiteral("No se pudo usar la salida de audio");
    case MPV_ERROR_VO_INIT_FAILED: return QStringLiteral("No se pudo mostrar el video");
    default: return QStringLiteral("No se pudo reproducir: ") + QString::fromUtf8(Mpv::f().mpv_error_string(codigo));
    }
}

void Reproductor::atender()
{
    // Una función de QML puede cambiar o borrar este reproductor en medio de las novedades
    const std::shared_ptr<Nucleo> nucleo = m_nucleo;
    const QPointer<Reproductor> sigo(this);
    while (sigo && nucleo) {
        const mpv_event *e = Mpv::f().mpv_wait_event(nucleo->mpv, 0);
        switch (e->event_id) {
        case MPV_EVENT_NONE:
            return;
        case MPV_EVENT_PROPERTY_CHANGE:
            cambio(int(e->reply_userdata), static_cast<mpv_event_property *>(e->data));
            break;
        case MPV_EVENT_FILE_LOADED:
            m_abriendo = false;
            m_abierto = true;
            emit estadoChanged();
            if (sigo)
                emit listo();
            break;
        case MPV_EVENT_END_FILE: {
            const auto *f = static_cast<mpv_event_end_file *>(e->data);
            if (f->reason == MPV_END_FILE_REASON_ERROR) {
                const QString texto = motivo(f->error);
                m_abriendo = false;
                limpiar();
                emit estadoChanged();
                if (sigo)
                    ponerError(texto);
            }
            break;
        }
        case MPV_EVENT_LOG_MESSAGE: {
            const auto *m = static_cast<mpv_event_log_message *>(e->data);
            qWarning("mpv: %s: %s", m->prefix, QByteArray(m->text).trimmed().constData());
            break;
        }
        default:
            break;
        }
    }
}
