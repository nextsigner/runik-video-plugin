#!/bin/sh
# Prueba en la PC (Linux) que renombrar.py evita el choque entre dos librerías con el mismo nombre.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d); mkdir "$T/runik" "$T/mpv" "$T/listo"
echo 'V_61 { global: version_codec; local: *; };' > "$T/v61"; echo 'V_62 { global: version_codec; solo_nueva; local: *; };' > "$T/v62"
echo 'int version_codec(){return 61;}' | gcc -shared -fPIC -xc - -o "$T/runik/libavcodec.so" -Wl,-soname,libavcodec.so,--version-script="$T/v61"
echo 'int version_codec(){return 62;} int solo_nueva(){return 1;}' | gcc -shared -fPIC -xc - -o "$T/mpv/libavcodec.so" -Wl,-soname,libavcodec.so,--version-script="$T/v62",-z,max-page-size=16384
echo 'int version_codec();int solo_nueva(); int mpv(){return version_codec()*solo_nueva();}' | gcc -shared -fPIC -xc - -o "$T/mpv/libmpv.so" -L"$T/mpv" -lavcodec -Wl,-soname,libmpv.so,-z,max-page-size=16384
cat > "$T/p.c" <<'C'
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
static void *abrir(const char *c, const char *n) { char r[500]; snprintf(r, 500, "%s/%s", c, n); return dlopen(r, RTLD_NOW | RTLD_LOCAL); }
int main(int n, char **a) {
    int (*v)();
    void *q = abrir(a[1], "libavcodec.so"), *c = abrir(a[2], a[3]), *m = abrir(a[2], "libmpv.so");
    if (!m) { printf("no carga: %s\n", dlerror()); return 1; }
    v = (int (*)())dlsym(q, "version_codec"); int de_runik = v();
    v = (int (*)())dlsym(m, "mpv"); printf("Runik usa %d, mpv usa %d\n", de_runik, v());
    return !(c && de_runik == 61 && v() == 62);
}
C
gcc "$T/p.c" -o "$T/p" -ldl
echo "Sin renombrar:"; "$T/p" "$T/runik" "$T/mpv" libavcodec.so || true
sed 's/^SISTEMA = {/SISTEMA = {"libc.so.6", /' renombrar.py > "$T/r.py"
python3 "$T/r.py" "$T/mpv" "$T/listo"
echo "Renombradas:"; "$T/p" "$T/runik" "$T/listo" libmvcodec.so && echo "Todo bien"
