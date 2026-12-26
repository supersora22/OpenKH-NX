#!/usr/bin/env python3
"""Comprueba las traducciones: idiomas.py
Avisa si un texto dentro de T() no está en una tabla de source/idiomas, si sobra alguno, o si los %d/%s no coinciden."""
import glob, os, re, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source')
LIT = r'"((?:[^"\\]|\\.)*)"'
# textos que llegan a T() en una variable
DYNAMIC = {'juego', 'mod instalado a mano', 'copia en la SD', 'archivos guardados', 'Principal'}
src = {f: open(f, encoding='utf8').read() for f in glob.glob(root + '/**/*.[ch]*', recursive=True) if 'third_party' not in f and not f.endswith('.inc')}
used = {m for t in src.values() for m in re.findall(r'\bT\(' + LIT + r'\)', t)} | DYNAMIC
bad = 0
for t in sorted(glob.glob(root + '/idiomas/*.inc')):
    table = re.findall(r'\{' + LIT + r', ' + LIT + r'\}', open(t, encoding='utf8').read())
    keys = [a for a, _ in table]
    spec = lambda s: re.findall(r'%[-0-9.l]*[a-zA-Z]', s)
    msgs = ['falta: ' + k for k in sorted(used - set(keys))] + ['sobra: ' + k for k in sorted(set(keys) - used)]
    msgs += ['repetido: ' + k for k in sorted({k for k in keys if keys.count(k) > 1})] + ['formato distinto: ' + a for a, b in table if spec(a) != spec(b)]
    print(os.path.basename(t), len(table), 'textos;', 'todo bien' if not msgs else '')
    for m in msgs: print('  ' + m)
    bad += len(msgs)
sys.exit(bool(bad))
