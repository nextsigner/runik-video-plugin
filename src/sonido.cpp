#include "sonido.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJniEnvironment>

#include <cmath>

// Los niveles de Android van en centésimas de dB, y las frecuencias en milésimas de Hz

static void prender(QJniObject &efecto, bool si)
{
    efecto.callMethod<jint>("setEnabled", "(Z)I", jboolean(si));
}

static void soltar(QJniObject &efecto)
{
    if (efecto.isValid())
        efecto.callMethod<void>("release", "()V");
    QJniEnvironment().checkAndClearExceptions();
}

int Sonido::nuevaSesion()
{
    QJniEnvironment env;
    QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject am = ctx.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                         QJniObject::fromString(QStringLiteral("audio")).object<jstring>());
    if (env.checkAndClearExceptions() || !am.isValid())
        return 0;
    const jint s = am.callMethod<jint>("generateAudioSessionId", "()I");
    return env.checkAndClearExceptions() || s <= 0 ? 0 : int(s);
}

Sonido::Sonido(int sesion)
{
    // La sesión 0 es la de todo el teléfono: esa no se toca
    if (sesion <= 0)
        return;
    QJniEnvironment env;

    // Si el equipo no trae el efecto, el constructor de Java falla y el objeto queda no válido
    m_ecualizador = QJniObject("android/media/audiofx/Equalizer", "(II)V", jint(0), jint(sesion));
    if (env.checkAndClearExceptions())
        m_ecualizador = QJniObject();
    if (m_ecualizador.isValid()) {
        const int cuantas = m_ecualizador.callMethod<jshort>("getNumberOfBands", "()S");
        const QJniObject rango = m_ecualizador.callObjectMethod("getBandLevelRange", "()[S");
        jshort r[2] = {0, 0};
        if (rango.isValid() && env->GetArrayLength(rango.object<jshortArray>()) >= 2)
            env->GetShortArrayRegion(rango.object<jshortArray>(), 0, 2, r);
        m_minimo = r[0] / 100.0;
        m_maximo = r[1] / 100.0;
        for (int i = 0; i < cuantas; ++i)
            m_bandas.append(int(m_ecualizador.callMethod<jint>("getCenterFreq", "(S)I", jshort(i)) / 1000));
        if (env.checkAndClearExceptions() || m_maximo <= m_minimo) {
            m_bandas.clear();
            soltar(m_ecualizador);
            m_ecualizador = QJniObject();
        }
    }

    m_graves = QJniObject("android/media/audiofx/BassBoost", "(II)V", jint(0), jint(sesion));
    if (env.checkAndClearExceptions())
        m_graves = QJniObject();

    m_volumen = QJniObject("android/media/audiofx/LoudnessEnhancer", "(I)V", jint(sesion));
    if (env.checkAndClearExceptions())
        m_volumen = QJniObject();

    qInfo() << "runik-video-plugin: ecualizador" << m_bandas << m_minimo << m_maximo
            << "graves" << hayGraves() << "volumen" << hayVolumen();
}

Sonido::~Sonido()
{
    soltar(m_ecualizador);
    soltar(m_graves);
    soltar(m_volumen);
}

void Sonido::ponerNiveles(const QList<qreal> &db)
{
    if (!m_ecualizador.isValid())
        return;
    bool plano = true;
    for (int i = 0; i < m_bandas.size(); ++i) {
        const qreal v = qBound(m_minimo, i < db.size() ? db.at(i) : 0.0, m_maximo);
        plano = plano && std::abs(v) < 0.05;
        m_ecualizador.callMethod<void>("setBandLevel", "(SS)V", jshort(i), jshort(std::lround(v * 100)));
    }
    prender(m_ecualizador, !plano);     // en cero se apaga: el sonido pasa sin tocar
    QJniEnvironment().checkAndClearExceptions();
}

void Sonido::ponerGraves(int porciento)
{
    if (!m_graves.isValid())
        return;
    m_graves.callMethod<void>("setStrength", "(S)V", jshort(qBound(0, porciento, 100) * 10));
    prender(m_graves, porciento > 0);
    QJniEnvironment().checkAndClearExceptions();
}

void Sonido::ponerVolumen(qreal db)
{
    if (!m_volumen.isValid())
        return;
    m_volumen.callMethod<void>("setTargetGain", "(I)V", jint(std::lround(qBound(0.0, db, 20.0) * 100)));
    prender(m_volumen, db > 0);
    QJniEnvironment().checkAndClearExceptions();
}
