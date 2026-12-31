#ifndef VIDEO_SONIDO_H
#define VIDEO_SONIDO_H

#include <QByteArray>
#include <QList>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

// Efectos de sonido que trae Android (android.media.audiofx), aplicados solo al sonido de una sesión
// de audio: la de un Reproductor. En Linux los hace mpv: ver sonido_linux.cpp. No necesitan permisos. Algunos equipos no traen todos, o ninguno.
class Sonido
{
public:
    static int nuevaSesion();               // 0 si Android no la da

    explicit Sonido(int sesion);
    ~Sonido();
    Sonido(const Sonido &) = delete;
    Sonido &operator=(const Sonido &) = delete;

    const QList<int> &bandas() const { return m_bandas; }   // el centro de cada una, en Hz. Vacía: no hay ecualizador
    qreal minimo() const { return m_minimo; }               // en dB
    qreal maximo() const { return m_maximo; }
#ifdef Q_OS_ANDROID
    bool hayGraves() const { return m_graves.isValid(); }
    bool hayVolumen() const { return m_volumen.isValid(); }
#else
    bool hayGraves() const { return true; }
    bool hayVolumen() const { return true; }
    QByteArray filtro() const;                              // para la propiedad "af" de mpv
#endif

    void ponerNiveles(const QList<qreal> &db);
    void ponerGraves(int porciento);
    void ponerVolumen(qreal db);

private:
#ifdef Q_OS_ANDROID
    QJniObject m_ecualizador, m_graves, m_volumen;
#else
    QList<qreal> m_niveles;
    int m_nivelGraves = 0;
    qreal m_nivelVolumen = 0;
#endif
    QList<int> m_bandas;
    qreal m_minimo = 0, m_maximo = 0;
};

#endif // VIDEO_SONIDO_H
