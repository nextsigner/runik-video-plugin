#ifndef VIDEO_MPV_H
#define VIDEO_MPV_H

#include <QString>

#include <mpv/client.h>
#include <mpv/render_gl.h>

// libmpv se abre mientras Runik funciona (no se enlaza): sus funciones quedan en Mpv::f()
#define MPV_FUNCIONES(X) \
    X(mpv_create) X(mpv_initialize) X(mpv_terminate_destroy) X(mpv_error_string) X(mpv_free) \
    X(mpv_set_option_string) X(mpv_command_async) X(mpv_set_property_async) X(mpv_get_property_string) \
    X(mpv_observe_property) X(mpv_wait_event) X(mpv_set_wakeup_callback) X(mpv_request_log_messages) \
    X(mpv_render_context_create) X(mpv_render_context_free) X(mpv_render_context_render) \
    X(mpv_render_context_set_update_callback)

namespace Mpv {

struct Funciones
{
#define X(nombre) decltype(&::nombre) nombre = nullptr;
    MPV_FUNCIONES(X)
#undef X
};

// carpeta: la del repositorio del plugin. Devuelve el error, o vacío. Se hace una sola vez.
QString cargar(const QString &carpeta);
const Funciones &f();
// Archivos que necesita mpv, ya listos: letra para los subtítulos y certificados para https
QString carpetaLetras();
QString certificados();

} // namespace Mpv

#endif // VIDEO_MPV_H
