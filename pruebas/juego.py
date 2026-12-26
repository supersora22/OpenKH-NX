#!/usr/bin/env python3
"""juego.py carpeta: crea paquetes inventados con el formato de BBS, rellenos de la letra x. No contienen nada del juego."""
import hashlib, os, struct, sys
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for pack in ('first', 'second', 'third', 'fourth'):
    hed = pkg = b''
    for i in range(1000):
        entry = struct.pack('<4i', 100, 0, -2, 5) + b'x' * 100
        entry += bytes(128 - len(entry))
        hed += hashlib.md5(f'prueba/{pack}/{i // 100}/{i}.bin'.encode()).digest() + struct.pack('<qii', len(pkg), 128, 100)
        pkg += entry
    open(f'{out}/bbs_{pack}.hed', 'wb').write(hed)
    open(f'{out}/bbs_{pack}.pkg', 'wb').write(pkg)
