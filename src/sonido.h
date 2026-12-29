#ifndef VIDEO_SONIDO_H
#define VIDEO_SONIDO_H

#include <QJniObject>
#include <QList>

// Efectos de sonido que trae Android (android.media.audiofx), aplicados solo al sonido de una sesión
// de audio: la de un Reproductor. No necesitan permisos. Algunos equipos no traen todos, o ninguno.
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
    bool hayGraves() const { return m_graves.isValid(); }
    bool hayVolumen() const { return m_volumen.isValid(); }

    void ponerNiveles(const QList<qreal> &db);
    void ponerGraves(int porciento);
    void ponerVolumen(qreal db);

private:
    QJniObject m_ecualizador, m_graves, m_volumen;
    QList<int> m_bandas;
    qreal m_minimo = 0, m_maximo = 0;
};

#endif // VIDEO_SONIDO_H
