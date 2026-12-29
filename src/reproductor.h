#ifndef VIDEO_REPRODUCTOR_H
#define VIDEO_REPRODUCTOR_H

#include "mpv.h"

#include <QMutex>
#include <QColor>
#include <QPointer>
#include <QQuickFramebufferObject>
#include <QStringList>
#include <QVariantList>

#include <memory>
#include <vector>

class Reproductor;
class Sonido;

// Una instancia de mpv. La comparten el elemento QML y quien dibuja, que está en otro hilo:
// se destruye cuando la sueltan los dos.
struct Nucleo
{
    ~Nucleo();
    mpv_handle *mpv = nullptr;
    mpv_render_context *dibujo = nullptr;   // solo se toca en el hilo que dibuja
    QMutex llave;
    Reproductor *dueno = nullptr;           // con la llave. nullptr si ya no existe
    void avisar(const char *metodo);        // desde cualquier hilo
};

// Tipo QML "Reproductor" (import runik.Video): un video dentro de la app. Ver README.md
class Reproductor : public QQuickFramebufferObject
{
    Q_OBJECT
    Q_PROPERTY(QString fuente READ fuente WRITE setFuente NOTIFY fuenteChanged)
    Q_PROPERTY(qreal inicio MEMBER m_inicio NOTIFY inicioChanged)
    Q_PROPERTY(bool soloAudio READ soloAudio WRITE setSoloAudio NOTIFY soloAudioChanged)
    Q_PROPERTY(QString aceleracion READ aceleracion WRITE setAceleracion NOTIFY aceleracionChanged)

    Q_PROPERTY(bool pausa READ pausa WRITE setPausa NOTIFY pausaChanged)
    Q_PROPERTY(bool abierto READ abierto NOTIFY estadoChanged)
    Q_PROPERTY(bool cargando READ cargando NOTIFY estadoChanged)
    Q_PROPERTY(bool reproduciendo READ reproduciendo NOTIFY estadoChanged)
    Q_PROPERTY(bool terminado READ terminado NOTIFY estadoChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString titulo READ titulo NOTIFY tituloChanged)
    Q_PROPERTY(qreal posicion READ posicion WRITE irA NOTIFY posicionChanged)
    Q_PROPERTY(qreal duracion READ duracion NOTIFY duracionChanged)
    Q_PROPERTY(int anchoVideo READ anchoVideo NOTIFY medidasChanged)
    Q_PROPERTY(int altoVideo READ altoVideo NOTIFY medidasChanged)

    Q_PROPERTY(int volumen READ volumen WRITE setVolumen NOTIFY volumenChanged)
    Q_PROPERTY(bool silencio READ silencio WRITE setSilencio NOTIFY silencioChanged)
    Q_PROPERTY(qreal velocidad READ velocidad WRITE setVelocidad NOTIFY velocidadChanged)
    Q_PROPERTY(bool repetir READ repetir WRITE setRepetir NOTIFY repetirChanged)
    Q_PROPERTY(qreal retardoAudio READ retardoAudio WRITE setRetardoAudio NOTIFY retardoAudioChanged)

    // Efectos de Android sobre el sonido de este reproductor. bandas vacía: el equipo no trae ecualizador
    Q_PROPERTY(QVariantList bandas READ bandas NOTIFY efectosChanged)
    Q_PROPERTY(qreal nivelMinimo READ nivelMinimo NOTIFY efectosChanged)
    Q_PROPERTY(qreal nivelMaximo READ nivelMaximo NOTIFY efectosChanged)
    Q_PROPERTY(bool hayRefuerzoGraves READ hayRefuerzoGraves NOTIFY efectosChanged)
    Q_PROPERTY(bool hayRefuerzoVolumen READ hayRefuerzoVolumen NOTIFY efectosChanged)
    Q_PROPERTY(QVariantList ecualizador READ ecualizador WRITE setEcualizador NOTIFY ecualizadorChanged)
    Q_PROPERTY(int refuerzoGraves READ refuerzoGraves WRITE setRefuerzoGraves NOTIFY refuerzoGravesChanged)
    Q_PROPERTY(qreal refuerzoVolumen READ refuerzoVolumen WRITE setRefuerzoVolumen NOTIFY refuerzoVolumenChanged)

    Q_PROPERTY(QVariantList pistasAudio READ pistasAudio NOTIFY pistasChanged)
    Q_PROPERTY(QVariantList pistasSubtitulos READ pistasSubtitulos NOTIFY pistasChanged)
    Q_PROPERTY(int pistaAudio READ pistaAudio WRITE setPistaAudio NOTIFY pistasChanged)
    Q_PROPERTY(int pistaSubtitulos READ pistaSubtitulos WRITE setPistaSubtitulos NOTIFY pistasChanged)
    Q_PROPERTY(QString subtitulo READ subtitulo NOTIFY subtituloChanged)

    Q_PROPERTY(qreal tamanoSubtitulos READ tamanoSubtitulos WRITE setTamanoSubtitulos NOTIFY aspectoChanged)
    Q_PROPERTY(QColor colorSubtitulos READ colorSubtitulos WRITE setColorSubtitulos NOTIFY aspectoChanged)
    Q_PROPERTY(bool fondoSubtitulos READ fondoSubtitulos WRITE setFondoSubtitulos NOTIFY aspectoChanged)
    Q_PROPERTY(qreal retardoSubtitulos READ retardoSubtitulos WRITE setRetardoSubtitulos NOTIFY aspectoChanged)
    Q_PROPERTY(QString ajuste READ ajuste WRITE setAjuste NOTIFY aspectoChanged)
    Q_PROPERTY(int giro READ giro WRITE setGiro NOTIFY aspectoChanged)
    Q_PROPERTY(qreal acercar READ acercar WRITE setAcercar NOTIFY aspectoChanged)

public:
    explicit Reproductor(QQuickItem *parent = nullptr);
    ~Reproductor() override;

    Renderer *createRenderer() const override;

    QString fuente() const { return m_fuente; }
    void setFuente(const QString &v);
    bool soloAudio() const { return m_soloAudio; }
    void setSoloAudio(bool v);
    QString aceleracion() const { return m_aceleracion; }
    void setAceleracion(const QString &v);
    bool pausa() const { return m_pausa; }
    void setPausa(bool v);
    bool abierto() const { return m_abierto; }
    bool cargando() const { return m_abriendo || m_esperaRed; }
    bool reproduciendo() const { return m_abierto && !m_quieto; }
    bool terminado() const { return m_terminado; }
    QString error() const { return m_error; }
    QString titulo() const { return m_titulo; }
    qreal posicion() const { return m_posicion; }
    qreal duracion() const { return m_duracion; }
    int anchoVideo() const { return m_anchoVideo; }
    int altoVideo() const { return m_altoVideo; }
    int volumen() const { return m_volumen; }
    void setVolumen(int v);
    bool silencio() const { return m_silencio; }
    void setSilencio(bool v);
    qreal velocidad() const { return m_velocidad; }
    void setVelocidad(qreal v);
    bool repetir() const { return m_repetir; }
    void setRepetir(bool v);
    qreal retardoAudio() const { return m_retardoAudio; }
    void setRetardoAudio(qreal v);
    QVariantList bandas() const;
    qreal nivelMinimo() const;
    qreal nivelMaximo() const;
    bool hayRefuerzoGraves() const;
    bool hayRefuerzoVolumen() const;
    QVariantList ecualizador() const { return m_ecualizador; }
    void setEcualizador(const QVariantList &db);
    int refuerzoGraves() const { return m_refuerzoGraves; }
    void setRefuerzoGraves(int porciento);
    qreal refuerzoVolumen() const { return m_refuerzoVolumen; }
    void setRefuerzoVolumen(qreal db);
    QVariantList pistasAudio() const { return m_pistasAudio; }
    QVariantList pistasSubtitulos() const { return m_pistasSubtitulos; }
    int pistaAudio() const { return m_pistaAudio; }
    void setPistaAudio(int id);
    int pistaSubtitulos() const { return m_pistaSubtitulos; }
    void setPistaSubtitulos(int id);
    QString subtitulo() const { return m_subtitulo; }
    qreal tamanoSubtitulos() const { return m_tamano; }
    void setTamanoSubtitulos(qreal v);
    QColor colorSubtitulos() const { return m_color; }
    void setColorSubtitulos(const QColor &v);
    bool fondoSubtitulos() const { return m_fondo; }
    void setFondoSubtitulos(bool v);
    qreal retardoSubtitulos() const { return m_retardoSubtitulos; }
    void setRetardoSubtitulos(qreal v);
    QString ajuste() const { return m_ajuste; }
    void setAjuste(const QString &v);
    int giro() const { return m_giro; }
    void setGiro(int v);
    qreal acercar() const { return m_acercar; }
    void setAcercar(qreal v);

    Q_INVOKABLE void reproducir();               // si había terminado, desde el principio
    Q_INVOKABLE void pausar() { setPausa(true); }
    Q_INVOKABLE void alternar();
    Q_INVOKABLE void detener();
    Q_INVOKABLE void irA(qreal segundos);
    Q_INVOKABLE void saltar(qreal segundos);     // negativo: hacia atrás
    Q_INVOKABLE void cuadro(int cuantos = 1);    // de a uno; -1: el anterior
    Q_INVOKABLE void repetirTramo(qreal desde, qreal hasta);
    Q_INVOKABLE void dejarTramo();
    Q_INVOKABLE void cargarSubtitulos(const QString &archivo);
    // Cualquier propiedad de mpv, para lo que no está acá: https://mpv.io/manual
    Q_INVOKABLE void poner(const QString &propiedad, const QString &valor);
    Q_INVOKABLE QString obtener(const QString &propiedad) const;

signals:
    void fuenteChanged();
    void inicioChanged();
    void soloAudioChanged();
    void aceleracionChanged();
    void pausaChanged();
    void estadoChanged();
    void errorChanged();
    void tituloChanged();
    void posicionChanged();
    void duracionChanged();
    void medidasChanged();
    void volumenChanged();
    void silencioChanged();
    void velocidadChanged();
    void repetirChanged();
    void retardoAudioChanged();
    void efectosChanged();
    void ecualizadorChanged();
    void refuerzoGravesChanged();
    void refuerzoVolumenChanged();
    void pistasChanged();
    void subtituloChanged();
    void aspectoChanged();
    void listo();                        // se abrió y ya se saben la duración y las pistas
    void fin();                          // llegó al final
    void fallo(const QString &error);

protected:
    void componentComplete() override;

private slots:
    void atender();                      // hay novedades de mpv
    void repintar();                     // hay un cuadro nuevo
    void dibujoListo();

private:
    void preparar();
    void abrir();
    void mandar(const QList<QByteArray> &orden);
    void propiedad(const char *nombre, const QByteArray &valor);
    void propiedad(const char *nombre, qreal valor) { propiedad(nombre, QByteArray::number(valor, 'f', 3)); }
    void propiedad(const char *nombre, bool valor) { propiedad(nombre, QByteArray(valor ? "yes" : "no")); }
    void aplicarAspecto();
    void cambio(int cual, const mpv_event_property *p);
    void leerPistas(const QVariantList &pistas);
    void limpiar();
    void ponerError(const QString &e);

    void aplicarSonido();
    Sonido *sonido() const;              // se crea la primera vez que se usa

    std::shared_ptr<Nucleo> m_nucleo;
    int m_sesion = 0;                    // de audio. La comparten mpv y los efectos
    mutable std::unique_ptr<Sonido> m_sonido;
    QVariantList m_ecualizador;
    int m_refuerzoGraves = 0;
    qreal m_refuerzoVolumen = 0;
    bool m_completo = false;
    bool m_hayDibujo = false;
    bool m_pendiente = false;            // abrir cuando se pueda dibujar

    QString m_fuente;
    qreal m_inicio = 0;
    bool m_soloAudio = false;
    QString m_aceleracion = QStringLiteral("copia");

    bool m_pausa = false, m_abierto = false, m_abriendo = false, m_esperaRed = false, m_quieto = true, m_terminado = false;
    QString m_error, m_titulo, m_subtitulo;
    qreal m_posicion = 0, m_duracion = 0;
    int m_anchoVideo = 0, m_altoVideo = 0;
    int m_volumen = 100;
    bool m_silencio = false, m_repetir = false;
    qreal m_velocidad = 1, m_retardoAudio = 0;
    QVariantList m_pistasAudio, m_pistasSubtitulos;
    int m_pistaAudio = 0, m_pistaSubtitulos = 0;
    qreal m_tamano = 1.3;
    QColor m_color = Qt::white;
    bool m_fondo = true;
    qreal m_retardoSubtitulos = 0;
    QString m_ajuste = QStringLiteral("entero");
    int m_giro = 0;
    qreal m_acercar = 1;
};

#endif // VIDEO_REPRODUCTOR_H
