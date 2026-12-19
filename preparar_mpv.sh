#!/bin/sh
# Baja mpv ya compilado para Android y lo deja listo en mpv/arm64-v8a y mpv/armeabi-v7a.
# Lo corre compilar.sh la primera vez. Necesita curl, unzip y python3.
#
# Sale de https://github.com/jarnedemeulemeester/libmpv-android (Maven Central). Para usar otra versión:
#   VERSION_MPV=1.0.1 sh preparar_mpv.sh
# Los archivos de include/mpv tienen que ser de esa versión de mpv o de una anterior.
set -e
cd "$(dirname "$0")"
V="${VERSION_MPV:-1.0.0}"
URL="https://repo1.maven.org/maven2/dev/jdtech/mpv/libmpv/$V/libmpv-$V.aar"
for p in curl unzip python3 sha1sum sha256sum; do
    command -v "$p" >/dev/null || { echo "preparar_mpv.sh: falta instalar $p"; exit 1; }
done
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
echo "Bajando $URL"
curl -fL --retry 3 -o "$T/mpv.aar" "$URL"
SHA1=$(curl -fsSL --retry 3 "$URL.sha1" | cut -c1-40)
if [ "$(sha1sum "$T/mpv.aar" | cut -c1-40)" != "$SHA1" ]; then
    echo "preparar_mpv.sh: el archivo se bajó mal. Probar de nuevo."; exit 1
fi
unzip -q "$T/mpv.aar" 'jni/*' -d "$T"
for abi in arm64-v8a armeabi-v7a; do
    echo "== $abi =="
    python3 renombrar.py "$T/jni/$abi" "mpv/$abi"
done
# El plugin vuelve a copiar las librerías cuando cambia este archivo
echo "libmpv-android $V sha256:$(sha256sum "$T/mpv.aar" | cut -c1-64)" > mpv/VERSION.txt
cat mpv/VERSION.txt
