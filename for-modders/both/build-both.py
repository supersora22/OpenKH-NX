#!/usr/bin/env python3
"""Builds one source for Switch 1 and Switch 2, and leaves the folders of the mod ready.

    python build-both.py bbs script.c "My mod" [--out folder] [--module 4] [--main <Switch 1 main>]

Games: bbs, kh1, kh2. Needs Linux or WSL with clang-18 and lld. It makes, in the --out folder ("mod" by default):

    atmosphere/contents/<game ID>/exefs/subsdk4             Switch 1
    atmosphere/exefs_patches/My mod/<build ID>.ips
    kaihen/contents/0400b08022a58000/exefs/subsdk4          Switch 2

Copy them next to your mod.yml. --main is only needed if you use MOD_HOOK in other places than EVERY_FRAME: it is the exefs/main
of your own copy of the game, to know which instruction is there (pip install lz4).
"""
import hashlib, os, re, shutil, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); S2 = os.path.join(HERE, '..', 'switch-2')
# number, build ID, nnMain, where the code ends (up to the next 0x1000 is free), end of its memory, and the function that reads the controller
GAMES = {'bbs': (4, 'F6716B59006BE88B0C55874FBF83DC3B24AB4D93', 0x3B2AF0, 0x4D1340, 0xD0E65A8, 0x13360, 0xD10203FF),
         'kh1': (1, 'BADF2FAF580B712464365C4D529D92C9D9511A9B', 0x10D40, 0x2F0C00, 0x31C55A8, 0x190F70, 0xD10383FF),
         'kh2': (3, 'E1BCED80FFD14436980F7490B1D3C3E7EAF06E7A', 0xDF0, 0x400D50, 0x2D2D5A8, 0x3087F8, 0xA9BE7BFD)}


def code_of(path, build):
    import lz4.block
    b = open(path, 'rb').read()
    if b[:4] != b'NSO0' or b[0x40:0x54].hex().upper() != build: sys.exit('That main is not the Switch 1 version of the game: ' + path)
    at, _, size = struct.unpack_from('<3I', b, 16)
    d = b[at:at + struct.unpack_from('<I', b, 0x60)[0]]
    return lz4.block.decompress(d, uncompressed_size=size) if b[12] & 1 else d


def branch(at, to): return 0x14000000 | (to - at) // 4 & 0x3FFFFFF
def adrp(reg, at, to): p = (to >> 12) - (at >> 12); return 0x90000000 | (p & 3) << 29 | (p >> 2 & 0x7FFFF) << 5 | reg


def moved(w, at, to):
    """The instruction of `at`, to be run at `to`"""
    if w & 0x9F000000 == 0x90000000:
        p = (w >> 5 & 0x7FFFF) << 2 | w >> 29 & 3; p = (p ^ 1 << 20) - (1 << 20)
        return adrp(w & 31, to, (at & ~0xFFF) + p * 4096)
    if w >> 26 == 5: return branch(to, at + ((w & 0x3FFFFFF ^ 1 << 25) - (1 << 25)) * 4)
    if w >> 26 == 37 or w >> 24 == 0x54 or w & 0x7E000000 in (0x34000000, 0x36000000) or w & 0x3B000000 == 0x18000000 or w & 0x9F000000 == 0x10000000:
        sys.exit('A hook can\'t go at %X on Switch 1: that instruction depends on its place. Choose the start of the function.' % at)
    return w


def run(*a, **k): subprocess.run(a, check=True, **k)


def build(src, out, console, extra, tmp):
    cc = os.environ.get('CLANG', 'clang-18'); ld = os.environ.get('LLD', 'ld.lld')
    f = ['--target=aarch64-none-elf', '-mcpu=cortex-a57', '-O2', '-fPIC', '-ffixed-x18', '-ffreestanding', '-fno-builtin', '-fvisibility=hidden', '-fno-stack-protector',
         '-fno-asynchronous-unwind-tables', '-fno-strict-aliasing', '-fno-plt', '-Wall', '-I' + tmp, '-I' + HERE]
    run(cc, *f, '-DNX%d' % console, *extra, '-c', src, '-o', tmp + '/m.o')
    run(cc, '--target=aarch64-none-elf', '-c', S2 + '/crt0.s', '-o', tmp + '/c.o')
    elf = tmp + '/m%d.elf' % console
    run(ld, '-shared', '-T', S2 + '/module.ld', '-z', 'text', '-z', 'norelro', '-z', 'max-page-size=4096', '--hash-style=sysv', '--build-id=sha1', '-Bsymbolic',
        '-init=moduleInit', '--gc-sections', tmp + '/c.o', tmp + '/m.o', '-o', elf)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    run(sys.executable, S2 + '/mknso.py', elf, out, stdout=subprocess.DEVNULL)
    shutil.copy(elf, os.path.splitext(os.path.basename(src))[0] + '-switch%d.elf' % console)    # keep them: a crash address is looked up in them


def main():
    v = sys.argv[1:]; o = {'--out': 'mod', '--module': '4', '--main': None}
    for k in o:
        if k in v: i = v.index(k); o[k] = v[i + 1]; del v[i:i + 2]
    if len(v) != 3 or v[0] not in GAMES or not re.fullmatch(r'[2-8]', o['--module']) or not re.fullmatch(r'[\w .-]+', v[2]): sys.exit(__doc__)
    game, src, name = v; num, bid, nnmain, cave, end, frame, first = GAMES[game]
    text = re.sub(r'//[^\n]*|/\*.*?\*/', '', open(src, encoding='utf8').read(), flags=re.S)
    sites = {int(x, 16) for x in re.findall(r'\bMOD_HOOK\(\s*0x([0-9A-Fa-f]+)\s*,', text)}
    if len(re.findall(r'\bMOD_HOOK\(', text)) != len(re.findall(r'\bMOD_HOOK\(\s*0x[0-9A-Fa-f]+\s*,\s*0x[0-9A-Fa-f]+\s*,', text)): sys.exit('Write the two addresses of each MOD_HOOK as numbers (0x...)')
    if re.search(r'\bEVERY_FRAME\(', text): sites.add(frame)
    sites = sorted(sites); img = code_of(o['--main'], bid) if o['--main'] else None
    slots = end + 15 & ~15; mark = ('NX' + hashlib.sha1((name + text + str(sites)).encode()).hexdigest()[:14]).encode()
    if cave + 16 + 24 * len(sites) > (cave + 0xFFF & ~0xFFF) or slots + 8 * len(sites) > (end + 0xFFF & ~0xFFF): sys.exit('Too many hooks for Switch 1')
    ips = b'PATCH'; body = bytearray(mark)
    def rec(at, d): return struct.pack('>I', at + 0x100)[1:] + struct.pack('>H', len(d)) + d
    for i, s in enumerate(sites):
        if img: w, = struct.unpack_from('<I', img, s)
        elif s == frame: w = first
        else: sys.exit('For the hook at %X, use --main with the exefs/main of your Switch 1 game' % s)
        a = cave + 16 + 24 * i; t = slots + 8 * i
        # the slot is empty until the module fills it: without the module, the game does the same as always
        body += struct.pack('<6I', adrp(16, a, t), 0xF9400210 | (t & 0xFFF) // 8 << 10, 0xB4000050, 0xD61F0200, moved(w, s, a + 16), branch(a + 20, s + 4))
        ips += rec(s, struct.pack('<I', branch(s, a)))
    ips += rec(cave, bytes(body)) + b'EOF'
    with tempfile.TemporaryDirectory() as tmp:
        open(tmp + '/hooks.inc', 'w').write('#define MOD_GAME %d\n#define MOD_NNMAIN 0x%Xul\n#define MOD_CAVE 0x%Xul\n#define MOD_SLOTS 0x%Xul\n#define MOD_MARK "%s"\n#define MOD_SITES %s\n'
                                            % (num, nnmain, cave, slots, mark.decode(), ''.join('0x%X, ' % s for s in sites)))
        d = ['-DMOD_' + game.upper()]
        build(src, os.path.join(o['--out'], 'atmosphere/contents/010090C02297800%d/exefs/subsdk%s' % (num, o['--module'])), 1, d, tmp)
        build(src, os.path.join(o['--out'], 'kaihen/contents/0400b08022a58000/exefs/subsdk' + o['--module']), 2, d, tmp)
    p = os.path.join(o['--out'], 'atmosphere/exefs_patches', name); os.makedirs(p, exist_ok=True)
    open(os.path.join(p, bid + '.ips'), 'wb').write(ips)
    print('Done, %d hook(s), in %s' % (len(sites), o['--out']))


if __name__ == '__main__': main()
