#!/usr/bin/env python3
"""Checks the translations: languages.py
Warns if a text inside T() isn't in a table of source/languages, if a table has any left over, or if the %d/%s don't match."""
import glob, os, re, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source')
LIT = r'"((?:[^"\\]|\\.)*)"'
# texts that reach T() in a variable
DYNAMIC = {'game', 'mod installed by hand', 'copy on the SD card', 'saved files'}
src = {f: open(f, encoding='utf8').read() for f in glob.glob(root + '/**/*.[ch]*', recursive=True) if 'third_party' not in f and not f.endswith('.inc')}
used = {m for t in src.values() for m in re.findall(r'\bT\(' + LIT + r'\)', t)} | DYNAMIC
bad = 0
for t in sorted(glob.glob(root + '/languages/*.inc')):
    table = re.findall(r'\{' + LIT + r', ' + LIT + r'\}', open(t, encoding='utf8').read())
    keys = [a for a, _ in table]
    spec = lambda s: re.findall(r'%[-0-9.l]*[a-zA-Z]', s)
    msgs = ['missing: ' + k for k in sorted(used - set(keys))] + ['left over: ' + k for k in sorted(set(keys) - used)]
    msgs += ['repeated: ' + k for k in sorted({k for k in keys if keys.count(k) > 1})] + ['different format: ' + a for a, b in table if spec(a) != spec(b)]
    print(os.path.basename(t), len(table), 'texts;', 'all good' if not msgs else '')
    for m in msgs: print('  ' + m)
    bad += len(msgs)
sys.exit(bool(bad))
