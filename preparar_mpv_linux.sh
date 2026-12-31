#!/bin/sh
# Compila mpv para Runik Linux (Alpine 3.24, x86_64) y lo deja en mpv/linux-x86_64/libmpv.so
# Se corre DENTRO de Alpine 3.24: usa musl, así que no sirve para Ubuntu ni otras distribuciones con glibc.
#   apk add build-base meson nasm python3 py3-jinja2 py3-glad fast_float openssl-dev alsa-lib-dev freetype-dev \
#           harfbuzz-dev fribidi-dev libxml2-dev dav1d-dev zlib-dev perl curl
# FFmpeg, libass y libplacebo quedan adentro de libmpv.so, con sus nombres ocultos: Runik ya tiene otro
# FFmpeg cargado, el de Qt Multimedia, y no se tienen que mezclar.
set -e
cd "$(dirname "$0")"
AQUI=$(pwd)
T="${TRABAJO:-$AQUI/build/mpv-linux}"
N="${N:-$(nproc)}"
P="$T/listo"
mkdir -p "$T"; cd "$T"

bajar() {   # $1 = archivo, $2 = dirección, $3 = sha512
    [ -f "$1" ] || curl -fL --retry 2 --connect-timeout 15 -o "$1" "$2"
    echo "$3  $1" | sha512sum -c -
    [ -d "$(basename "$(basename "$1" .tar.gz)" .tar.xz)" ] || tar xf "$1"
}
bajar ffmpeg-8.1.4.tar.xz https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz \
  d022bc5c703219fa686f9b9a1cba8679dedf4a17fb6cbe585405a036375531fbf98b94ed6695c7876979b06c4f50c86ac45e5df98eadc6d2d4303483e3c1f3bb
bajar libass-0.17.4.tar.xz https://github.com/libass/libass/releases/download/0.17.4/libass-0.17.4.tar.xz \
  0dd9a869644a7898531c9cb40a05e41fe6a7a9105e95f723af3a9801f7b98d34970e296247894256c8bac1d01c9e2a8113dd4e3d485fdcca70343931e6e40dd0
bajar libplacebo-v7.360.1.tar.gz https://code.videolan.org/videolan/libplacebo/-/archive/v7.360.1/libplacebo-v7.360.1.tar.gz \
  ea41f3852a5d877313d1969d771b0ba38338906a2a872abc67d2990f50c68848757616dc21cde1dbaa7e0fd46282e455bc7b3b14bfea14079935ff3afe7096e1
bajar mpv-0.41.0.tar.gz https://github.com/mpv-player/mpv/archive/v0.41.0/mpv-v0.41.0.tar.gz \
  d8806ef04455aeb65d45c5956b4589d7a9728f869b74b9bcd8c9ab08475c28538334399ddc7fc2aee6a31fd178fe4b87ec755cd99ffa6e29ab4b6b61757b9320
[ "$SOLO_BAJAR" = 1 ] && exit 0

export PKG_CONFIG_PATH="$P/lib/pkgconfig" CFLAGS="-O2 -fPIC" CXXFLAGS="-O2 -fPIC"
MESON="--prefix=$P --libdir=lib --buildtype=release -Dauto_features=disabled"

[ -f "$P/lib/libavcodec.a" ] || ( cd ffmpeg-8.1.4 && ./configure --prefix="$P" --enable-gpl --enable-version3 \
    --enable-static --disable-shared --enable-pic --disable-autodetect --disable-programs --disable-doc \
    --disable-debug --disable-avdevice --disable-encoders --enable-encoder=png,mjpeg --disable-muxers \
    --enable-zlib --enable-openssl --enable-libxml2 --enable-libdav1d && make -j"$N" && make install )
[ -f "$P/lib/libass.a" ] || ( cd libass-0.17.4 && ./configure --prefix="$P" --enable-static --disable-shared --with-pic \
    --disable-fontconfig --disable-libunibreak --disable-require-system-font-provider && make -j"$N" && make install )
[ -f "$P/lib/libplacebo.a" ] || ( meson setup placebo libplacebo-v7.360.1 $MESON -Ddefault_library=static \
    -Dopengl=enabled -Ddemos=false -Dtests=false && ninja -j"$N" -C placebo install )
[ -f "$P/lib/libmpv.so.2" ] || ( meson setup mpv mpv-0.41.0 $MESON -Ddefault_library=shared -Dlibmpv=true -Dcplayer=false \
    -Dgpl=true -Dgl=enabled -Dplain-gl=enabled -Dalsa=enabled -Diconv=disabled -Dbuild-date=false \
    -Dc_link_args="-Wl,-Bsymbolic -Wl,--exclude-libs,ALL -lstdc++ -lm" && ninja -j"$N" -C mpv install )

mkdir -p "$AQUI/mpv/linux-x86_64"
cp "$(readlink -f "$P/lib/libmpv.so")" "$AQUI/mpv/linux-x86_64/libmpv.so"
strip --strip-unneeded "$AQUI/mpv/linux-x86_64/libmpv.so"
ls -la "$AQUI/mpv/linux-x86_64"
