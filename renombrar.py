#!/usr/bin/env python3
"""Prepara las librerías de mpv para que convivan con las de Runik.

Runik ya trae un FFmpeg (el de Qt Multimedia) y una libc++ con los mismos nombres que usa mpv, pero de
otra versión. Android reconoce las librerías por su nombre interno: si dos se llaman igual, usa la que
ya está cargada y el plugin falla. Este script les cambia el nombre, del mismo largo, a las de mpv:

    libavcodec.so -> libmvcodec.so    libswscale.so -> libmwscale.so    libc++_shared.so -> libc++_mpvlib.so

Uso: python3 renombrar.py carpeta_origen carpeta_destino
"""
import os
import re
import struct
import sys

PATRON = re.compile(rb'lib(?:av(?:util|codec|format|filter|device)|sw(?:resample|scale)|c\+\+_shared)\.so\x00')
SISTEMA = {'libc.so', 'libm.so', 'libdl.so', 'liblog.so', 'libz.so', 'libandroid.so', 'libmediandk.so',
           'libEGL.so', 'libGLESv2.so', 'libGLESv3.so', 'libOpenSLES.so', 'libaaudio.so', 'libvulkan.so',
           'libcamera2ndk.so', 'libjnigraphics.so', 'libnativewindow.so', 'libstdc++.so', 'libsync.so'}


def nuevo(nombre):
    """El nombre nuevo, en bytes. Siempre del mismo largo."""
    n = nombre.replace(b'libc++_shared', b'libc++_mpvlib')
    if n.startswith(b'libav'):
        n = b'libmv' + n[5:]
    elif n.startswith(b'libsw'):
        n = b'libmw' + n[5:]
    assert len(n) == len(nombre)
    return n


def leer_elf(d):
    """(nombre interno, librerías que necesita, menor alineación de los segmentos, bits)"""
    if d[:4] != b'\x7fELF' or d[5] != 1:
        raise ValueError('no es una librería ELF')
    b64 = d[4] == 2
    if b64:
        phoff, = struct.unpack_from('<Q', d, 32)
        phent, phnum = struct.unpack_from('<HH', d, 54)
    else:
        phoff, = struct.unpack_from('<I', d, 28)
        phent, phnum = struct.unpack_from('<HH', d, 42)
    carga, dinamico, alineacion = [], None, 1 << 30
    for i in range(phnum):
        p = phoff + i * phent
        if b64:
            tipo, _, des, vdir, _, tam, _, ali = struct.unpack_from('<IIQQQQQQ', d, p)
        else:
            tipo, des, vdir, _, tam, _, _, ali = struct.unpack_from('<IIIIIIII', d, p)
        if tipo == 1:
            carga.append((vdir, des, tam))
            alineacion = min(alineacion, ali)
        elif tipo == 2:
            dinamico = (des, tam)
    if not dinamico:
        raise ValueError('no es una librería dinámica')
    entradas, paso = [], 16 if b64 else 8
    for p in range(dinamico[0], dinamico[0] + dinamico[1], paso):
        clave, valor = struct.unpack_from('<qQ' if b64 else '<iI', d, p)
        if clave == 0:
            break
        entradas.append((clave, valor))
    textos = next(v for c, v in entradas if c == 5)
    textos = next(des + textos - v for v, des, t in carga if v <= textos < v + t)

    def texto(v):
        return d[textos + v:d.index(b'\x00', textos + v)].decode()
    return (next((texto(v) for c, v in entradas if c == 14), ''),
            [texto(v) for c, v in entradas if c == 1], alineacion, 64 if b64 else 32)


def main(origen, destino):
    archivos = sorted(a for a in os.listdir(origen) if a.endswith('.so') and a != 'libplayer.so')
    if 'libmpv.so' not in archivos:
        sys.exit('renombrar.py: no está libmpv.so en ' + origen)
    os.makedirs(destino, exist_ok=True)
    nuevos, necesita = {}, {}
    for a in archivos:
        with open(os.path.join(origen, a), 'rb') as f:
            d = PATRON.sub(lambda m: nuevo(m.group()[:-1]) + b'\x00', f.read())
        n = nuevo(a.encode()).decode()
        interno, deps, alineacion, bits = leer_elf(d)
        if interno and interno != n:
            sys.exit(f'renombrar.py: {a} tiene un nombre interno inesperado: {interno}')
        if bits == 64 and alineacion < 16384:
            print(f'Aviso: {n} no sirve en equipos con páginas de 16 KB')
        nuevos[n], necesita[n] = d, deps
    for n, deps in necesita.items():
        faltan = [x for x in deps if x not in nuevos and x not in SISTEMA]
        if faltan:
            sys.exit(f'renombrar.py: {n} necesita {", ".join(faltan)}, que no está')
    for viejo in os.listdir(destino):
        if viejo.endswith('.so') and viejo not in nuevos:
            os.remove(os.path.join(destino, viejo))
    for n, d in nuevos.items():
        with open(os.path.join(destino, n), 'wb') as f:
            f.write(d)
        print(f'  {n}  {len(d) / 1048576:.1f} MB')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
