#include "sonido.h"

#include <QStringList>

#include <cmath>

// En Linux no están los efectos de Android: se hace con los filtros de FFmpeg, dentro de mpv.
// Las bandas y los límites son los que trae la mayoría de los celulares.

int Sonido::nuevaSesion() { return 1; }

Sonido::Sonido(int) : m_bandas{60, 230, 910, 3600, 14000}, m_minimo(-15), m_maximo(15) {}

Sonido::~Sonido() = default;

void Sonido::ponerNiveles(const QList<qreal> &db)
{
    m_niveles.clear();
    for (int i = 0; i < m_bandas.size(); ++i)
        m_niveles.append(qBound(m_minimo, i < db.size() ? db.at(i) : 0.0, m_maximo));
}

void Sonido::ponerGraves(int porciento) { m_nivelGraves = qBound(0, porciento, 100); }

void Sonido::ponerVolumen(qreal db) { m_nivelVolumen = qBound(0.0, db, 20.0); }

QByteArray Sonido::filtro() const
{
    const auto n = [](qreal v) { return QString::number(v, 'f', 2); };
    QStringList f;
    for (int i = 0; i < m_niveles.size(); ++i) {
        if (std::abs(m_niveles.at(i)) >= 0.05)
            f << QStringLiteral("equalizer=f=%1:t=o:w=2:g=%2").arg(m_bandas.at(i)).arg(n(m_niveles.at(i)));
    }
    if (m_nivelGraves > 0)
        f << QStringLiteral("bass=f=100:g=") + n(m_nivelGraves * 0.12);
    if (m_nivelVolumen > 0)
        f << QStringLiteral("volume=%1dB").arg(n(m_nivelVolumen));
    if (f.isEmpty())
        return QByteArray();                                // el sonido pasa sin tocar
    f << QStringLiteral("alimiter=limit=0.95:level=false"); // que no distorsione al subir
    return "lavfi=[" + f.join(QLatin1Char(',')).toLatin1() + ']';
}
