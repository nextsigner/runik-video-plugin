#include "plugin.h"
#include "reproductor.h"
#include <qqml.h>

bool RunikVideoPlugin::registrar()
{
    return qmlRegisterType<Reproductor>("runik.Video", 1, 0, "Reproductor") >= 0;
}
