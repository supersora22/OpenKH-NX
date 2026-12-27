#!/usr/bin/env python3
"""Compares the Switch 1 and Switch 2 executables of KH HD 1.5+2.5: finds addresses and shows both versions of a function.

    pip install lz4 capstone

    python compare.py bbs addr 1EB0 65F1C7 CBB44CC --s1 <main> --s2 <main>      equivalent addresses
    python compare.py bbs show 1EB0 --s1 <main> --s2 <main>                     the same function on both consoles, side by side
    python compare.py bbs show2 2000 --s1 <main> --s2 <main>                    the same, from a Switch 2 address

Games: bbs, kh1, kh2. The two `main` files come from your own copy of the game (exefs/main).
Without --s1 and --s2 it looks for <game>-switch1 and <game>-switch2 next to this file.
"""
import bisect, difflib, os, pickle, re, struct, sys
from collections import Counter, defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
IDS = {'kh1': 1, 'kh2': 3, 'bbs': 4}
BUILDS = {'bbs': ('f6716b59006be88b', '4f4a750df8fedcd9'), 'kh1': ('badf2faf580b7124', '2c539d754f013ca2'), 'kh2': ('e1bced80ffd14436', 'd3a7e06c2befd73d')}
import lz4.block


class Img:
    def __init__(s,path):
        b=open(path,'rb').read(); fl,=struct.unpack_from('<I',b,12); cz=struct.unpack_from('<3I',b,0x60); s.seg=[]; im=bytearray()
        for i in range(3):
            o,m,n=struct.unpack_from('<3I',b,16+16*i); d=b[o:o+cz[i]]
            if fl>>i&1: d=lz4.block.decompress(d,uncompressed_size=n)
            im+=bytes(m-len(im))+d[:n]; s.seg.append((m,n))
        s.bss,=struct.unpack_from('<I',b,0x3c); s.b=bytes(im); s.id=b[0x40:0x54].hex(); s.text=s.seg[0][1]; s.W=struct.unpack('<%dI'%(s.text//4),s.b[:s.text//4*4])
        mod,=struct.unpack_from('<I',im,4); f=struct.unpack_from('<6i',im,mod+4); s.dynat=mod+f[0]; s.eh=(mod+f[3],mod+f[4]); s.bss0=mod+f[1]; s.end=mod+f[2]
        s.dyn={}; a=s.dynat
        while struct.unpack_from('<Q',im,a)[0]: k,v=struct.unpack_from('<QQ',im,a); s.dyn[k]=v; a+=16
        d=s.dyn; st=s.b[d[5]:d[5]+d[10]]; s.sym=[]
        for a in range(d[6],d[5] if d[5]>d[6] else d[6],24):
            if a+24>len(s.b): break
            nm,inf,o,sh,v,sz=struct.unpack_from('<IBBHQQ',s.b,a); s.sym.append((st[nm:st.index(b'\0',nm)].decode('latin1') if nm<len(st) else '',sh,v))
        s.rel={}; s.imp={}
        for t,z in((7,8),(23,2)):
            for a in range(d.get(t,0),d.get(t,0)+d.get(z,0),24):
                o,inf,ad=struct.unpack_from('<QQq',s.b,a); ty=inf&0xffffffff
                if ty==1027: s.rel[o]=ad
                else: s.imp[o]=s.sym[inf>>32][0]
        if 36 in d:
            a=0
            for q in range(d[36],d[36]+d[35],8):
                v,=struct.unpack_from('<Q',s.b,q)
                if not v&1: s.rel[v]=struct.unpack_from('<Q',s.b,v)[0]; a=v+8
                else:
                    for i in range(63):
                        if v>>(i+1)&1: s.rel[a+i*8]=struct.unpack_from('<Q',s.b,a+i*8)[0]
                    a+=63*8

def fdes(im):
    a,e=im.eh; ptr=struct.unpack_from('<i',im.b,a+4)[0]+a+4; n,=struct.unpack_from('<I',im.b,a+8); r=[]
    for i in range(n):
        s,f=struct.unpack_from('<ii',im.b,a+12+8*i); s+=a; f+=a
        ln,=struct.unpack_from('<I',im.b,f); r.append((s,struct.unpack_from('<I',im.b,f+12)[0]))
    return r
def sx(v,b): return (v^(1<<(b-1)))-(1<<(b-1))
SKIP={0xd503233f,0xd50323bf,0xd503245f,0xd50324df,0xd503249f,0xd503201f}
def feats(im,s,n):
    """what doesn't depend on addresses or registers, and the references in order"""
    F=Counter(); refs=[]; calls=[]; reg={}; ni=0
    for pc in range(s,s+n,4):
        w=im.W[pc//4]
        if w in SKIP: continue
        ni+=1; top=w>>24
        if w>>26==0x25: calls.append((pc,pc+4*sx(w&0x3ffffff,26))); F['bl']+=1; reg={k:v for k,v in reg.items() if 19<=k<=28}; continue
        if w>>26==5:
            t=pc+4*sx(w&0x3ffffff,26)
            if not s<=t<s+n: calls.append((pc,t)); F['bl']+=1
            continue
        if w&0x9f000000==0x90000000: reg[w&31]=(pc&~0xfff)+4096*sx((w>>5&0x7ffff)<<2|w>>29&3,21); continue
        if w&0x9f000000==0x10000000: refs.append((pc,pc+sx((w>>5&0x7ffff)<<2|w>>29&3,21))); continue
        rn=w>>5&31; a=None
        if rn in reg:
            p=reg[rn]
            if w&0xffc00000==0x91000000: a=p+(w>>10&0xfff); d=w&31; refs.append((pc,a)); reg[d]=a; continue
            if w&0x3b000000==0x39000000:
                z=4 if w&0x04800000==0x04800000 else w>>30; a=p+((w>>10&0xfff)<<z); refs.append((pc,a))
                if not w&0x04000000 and w&0xc00000 and (w&31) in reg: del reg[w&31]
                continue
            if w&0xffc003ff==w and 0: pass
        if w&0x3b000000==0x39000000: z=4 if w&0x04800000==0x04800000 else w>>30; F[('m',w>>22,(w>>10&0xfff)<<z if rn!=31 else -1)]+=1
        elif w&0x7f800000 in(0x52800000,0x72800000,0x12800000): F[('i',w&0x7fffe0)]+=1
        elif w&0x1f000000==0x11000000: F[('a',w>>29&3,w>>10&0xfff if rn!=31 else -1)]+=1
        elif w&0x7f000000 in(0x34000000,0x35000000,0x36000000,0x37000000) or top==0x54: F['j']+=1
        elif w&0x1e000000==0x1e000000 or w&0x0e000000==0x0e000000: F[('f',w>>21&0x7ff if 0 else w>>24,w>>10&0x3f)]+=1
        else: F[top]+=1
        if w&31 in reg and top not in(0x39,0x79,0xb9,0xf9,0xa9): reg.pop(w&31,None)
    F['n']=ni
    return F,refs,calls,ni
def sim(a,b):
    k=0; t=0
    for x,v in a.items():
        if x=='n': continue
        t+=v; k+=min(v,b.get(x,0))
    t2=sum(v for x,v in b.items() if x!='n')
    return 1. if not t and not t2 else 2*k/(t+t2)
def align(A, B):
    """Functions are in the same order: they are paired like two texts that are almost equal"""
    fa, fb = fdes(A), fdes(B); FA = [feats(A, *f) for f in fa]; FB = [feats(B, *f) for f in fb]
    R=60; n,m=len(fa),len(fb); G=-0.15
    prev={j:j*G for j in range(R+1)}; bt=[]
    for i in range(1,n+1):
        cur={}; row={}
        for j in range(max(0,i-R),min(m,i+R)+1):
            best=(-1e9,0)
            if j and j-1 in prev: x=FA[i-1]; y=FB[j-1]; best=(prev[j-1]+sim(x[0],y[0])-0.25,1)
            if j in prev and prev[j]+G>best[0]: best=(prev[j]+G,2)
            if j-1 in cur and cur[j-1]+G>best[0]: best=(cur[j-1]+G,3)
            cur[j]=best[0]; row[j]=best[1]
        bt.append(row); prev=cur
    i,j=n,m; M=[]
    while i and j:
        k=bt[i-1].get(j,3)
        if k==1: M.append((i-1,j-1)); i-=1;j-=1
        elif k==2: i-=1
        else: j-=1
    M.reverse()
    s=[sim(FA[i][0],FB[j][0]) for i,j in M]
    mp = {fa[i][0]: fb[j][0] for i, j in M}; new = defaultdict(Counter); dv = defaultdict(Counter)
    for i, j in M:
        if len(FA[i][2]) == len(FB[j][2]):
            for (_, x), (_, y) in zip(FA[i][2], FB[j][2]):
                if x not in mp: new[x][y] += 1
        if len(FA[i][1]) == len(FB[j][1]):
            for (_, x), (_, y) in zip(FA[i][1], FB[j][1]): dv[x][y] += 1
    D = {x: c.most_common(1)[0][0] for x, c in dv.items() if c.most_common(1)[0][1] >= .6 * sum(c.values())}
    return fa, fb, M, s, mp, D, {x: c.most_common(1)[0][0] for x, c in new.items()}




class T:
    def __init__(s,A,B,m):
        s.A,s.B=A,B; s.fa,s.fb,s.M,s.s,s.mp,s.D,s.new=m
        s.st=[a for a,_ in s.fa]; s.i2={i:(j,q) for (i,j),q in zip(s.M,s.s)}; s.xs=sorted(s.D)
    def tok(s,im,a,n,right,solo=False):
        r=[]
        for pc in range(a,a+n,4):
            w=im.W[pc//4]
            if w in SKIP: continue
            t=w>>24
            if t>>2==0x25 or t>>2==5:
                y=pc+4*sx(w&0x3ffffff,26); r.append((pc,('b',t>>2,0 if solo else (y if right else s.mp.get(y,s.new.get(y,0))) if not a<=y<a+n else 0))); continue
            if w&0x9f000000==0x90000000: r.append((pc,('adrp',))); continue
            if w&0x7e000000==0x34000000 or t==0x54 or w&0x7e000000==0x36000000: r.append((pc,('j',w>>24,w&15 if t==0x54 else 0))); continue
            if w&0x3b000000==0x39000000: r.append((pc,('m',w>>22,w&31))); continue
            if w&0x1f000000==0x11000000: r.append((pc,('a',w>>24))); continue
            r.append((pc,w))
        return r
    def code(s,x):
        """(Switch 2 address, how sure)"""
        k=bisect.bisect_right(s.st,x)-1
        if k<0 or x>=s.fa[k][0]+s.fa[k][1]: return (s.new.get(x),'plt') if x in s.new else (None,'outside')
        if k not in s.i2: return None,'not paired'
        j,q=s.i2[k]
        if x==s.fa[k][0]: return s.fb[j][0],'start %.2f'%q
        for solo in (False,True):
         a=s.tok(s.A,*s.fa[k],False,solo); b=s.tok(s.B,*s.fb[j],True,solo)
         for blk in difflib.SequenceMatcher(None,[t for _,t in a],[t for _,t in b],False).get_matching_blocks():
             for z in range(blk.size):
                 if a[blk.a+z][0]==x: return b[blk.b+z][0],'instruction (%d equal around it)'%blk.size
        # the compiler moved that block: it is looked for by the instructions around it
        a=s.tok(s.A,*s.fa[k],False); b=s.tok(s.B,*s.fb[j],True); ya={b[m.b+z][0] for m in difflib.SequenceMatcher(None,[t for _,t in a],[t for _,t in b],False).get_matching_blocks() for z in range(m.size)}; i=next((i for i,(p,_) in enumerate(a) if p==x),None)
        if i is not None:
            q=sorted(((sum(1/(1+abs(z)) for z in range(-6,7) if 0<=i+z<len(a) and 0<=n+z<len(b) and a[i+z][1]==b[n+z][1]),p) for n,(p,t) in enumerate(b) if t==a[i][1] and p not in ya),reverse=True)
            if q and (len(q)==1 or q[0][0]>q[1][0]+.3): return q[0][1],'moved block'
        return None,'that instruction has no equal'
    def data(s,x):
        if x>=s.A.end: return None,'outside'
        if x in s.D: return s.D[x],'seen'
        i=bisect.bisect(s.xs,x); lo=s.xs[max(0,i-3):i]; hi=s.xs[i:i+3]; d={s.D[y]-y for y in lo+hi}
        if len(d)==1 or len(d)==2 and lo and hi and s.D[lo[-1]]-lo[-1]==s.D[hi[0]]-hi[0]: return x+s.D[(lo or hi)[-1 if lo else 0]]-(lo or hi)[-1 if lo else 0],'between known ones'
        l={s.D[y]-y for y in lo}; h={s.D[y]-y for y in hi}
        return (x+l.pop() if len(l)==1 else None),'unsure'
    def find(s,x): return s.code(x) if x<s.A.text else s.data(x)


def load(g, a, b):
    for r, n in ((a, 0), (b, 1)):
        if not os.path.exists(r): sys.exit('Not found: ' + r)
    A, B = Img(a), Img(b)
    for i, im in enumerate((A, B)):
        if im.id[:16] != BUILDS[g][i]: print('WARNING: %s is another version of the game (%s). Check the results.' % ((a, b)[i], im.id), file=sys.stderr)
    c = os.path.join(HERE, 'cache-%s-%s-%s.pkl' % (g, A.id[:8], B.id[:8]))
    if os.path.exists(c): return T(A, B, pickle.load(open(c, 'rb')))
    print('Comparing the two executables (only the first time)...', file=sys.stderr)
    m = align(A, B)
    try: pickle.dump(m, open(c, 'wb'))
    except OSError: pass
    return T(A, B, m)


def H(x): return '-' if x is None else '%X' % x


def disasm(im, a, n):
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_ARM64, 0)
    r = []
    for p in range(a, a + n, 4):
        i = next(md.disasm(im.b[p:p + 4], p), None)
        r.append((p, (i.mnemonic + ' ' + i.op_str).strip() if i else '.word %08x' % struct.unpack_from('<I', im.b, p)[0]))
    return r


def side(t, k):
    a, b = t.fa[k], t.fb[t.i2[k][0]]
    A, B = disasm(t.A, *a), disasm(t.B, *b)
    par = {}
    for p, _ in A:
        r, w = t.code(p) if p != a[0] else (b[0], '')
        if r is not None: par[p] = r
    print('Switch 1: %X (%d bytes)     Switch 2: %X (%d bytes)     alike %.2f' % (*a, *b, t.i2[k][1]))
    j = 0
    for p, x in A:
        q = par.get(p)
        if q is not None and q >= b[0] + 4 * j:
            while b[0] + 4 * j < q: print('%-54s %6X  %s' % ('', *B[j])); j += 1
            print('%6X  %-46s %6X  %s' % (p, x, *B[j])); j += 1
        else: print('%6X  %-46s' % (p, x))
    while j < len(B): print('%-54s %6X  %s' % ('', *B[j])); j += 1


def main():
    v = sys.argv[1:]; o = {}
    for k in ('--s1', '--s2'):
        if k in v: i = v.index(k); o[k] = v[i + 1]; del v[i:i + 2]
    if len(v) < 3 or v[0] not in IDS: sys.exit(__doc__)
    g, cmd, r = v[0], v[1], v[2:]
    t = load(g, o.get('--s1') or os.path.join(HERE, g + '-switch1'), o.get('--s2') or os.path.join(HERE, g + '-switch2'))
    if cmd == 'addr':
        for x in r: a, w = t.find(int(x, 16)); print('%-8s -> %-8s %s' % (x.upper(), H(a), w))
    elif cmd in ('show', 'show2'):
        for x in r:
            x = int(x, 16)
            if cmd == 'show2': k = next((i for i, (j, _) in t.i2.items() if t.fb[j][0] <= x < sum(t.fb[j])), None)
            else: k = bisect.bisect_right(t.st, x) - 1; k = k if k >= 0 and x < sum(t.fa[k]) and k in t.i2 else None
            if k is None: print('%X is not inside a paired function' % x)
            else: side(t, k)
    else: sys.exit(__doc__)


if __name__ == '__main__':
    try: main()
    except BrokenPipeError: pass
