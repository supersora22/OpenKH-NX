import sys,struct,os,subprocess,errno
from unicorn import *; from unicorn.arm64_const import *
nro,elf,root,game,outdir,keys=sys.argv[1:7]
O=struct.unpack('<%dQ'%(os.path.getsize(os.path.join(os.path.dirname(os.path.abspath(__file__)),'off.bin'))//8),open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'off.bin'),'rb').read())
(ST,STM,STS,STB,DSZ,DFD,DTY,DNM,PSZ,PCUR,POLD,OCREAT,OTRUNC,ORDWR,OWRONLY,OAPP)=O[:16]; K=dict(zip('abxylrzZ+-ud<>',O[16:30]))
SY={}
for l in subprocess.check_output(['aarch64-linux-gnu-nm',elf],text=True).split('\n'):
  p=l.split()
  if len(p)==3: SY.setdefault(p[2],int(p[0],16))
rev=sorted((v,k) for k,v in SY.items())
def sym(a):
  import bisect
  i=bisect.bisect(rev,(a-BASE,'~'))-1; return '%s+%x'%(rev[i][1],a-BASE-rev[i][0]) if 0<=a-BASE<0x200000 else hex(a)
BASE=0x8000000; TLS=0x1000000; STACK=0x20000000; HEAP=0x40000000; HS=0x18000000; FONT=0x30000000; FB=0x38000000; MISC=0x3c000000
b=open(nro,'rb').read(); size,=struct.unpack_from('<I',b,0x18); bss,=struct.unpack_from('<I',b,0x38)
u=Uc(UC_ARCH_ARM64,UC_MODE_ARM); u.ctl_set_cpu_model(UC_CPU_ARM64_A57)
u.mem_map(BASE,(size+bss+0x20000)&~0xffff); u.mem_write(BASE,b[:size])
# permisos como en la consola: codigo RX, solo lectura R, datos RW
segs=[struct.unpack_from('<II',b,0x20+i*8) for i in range(3)]
u.mem_protect(BASE+segs[0][0],segs[0][1],UC_PROT_READ|UC_PROT_EXEC); u.mem_protect(BASE+segs[1][0],segs[1][1],UC_PROT_READ)
for a,s in((TLS,0x1000),(STACK,0x100000),(HEAP,HS),(FONT,0x400000),(FB,0x800000),(MISC,0x10000)): u.mem_map(a,s)
u.reg_write(UC_ARM64_REG_TPIDRRO_EL0,TLS); u.reg_write(UC_ARM64_REG_TPIDR_EL0,0); u.reg_write(UC_ARM64_REG_CPACR_EL1,3<<20)
X=lambda i:u.reg_read(UC_ARM64_REG_X0+i if i<29 else UC_ARM64_REG_X29+i-29)
def cs(a):
  r=b''
  while True:
    c=bytes(u.mem_read(a,1))
    if c==b'\0': return r.decode('utf8','replace')
    r+=c; a+=1
w64=lambda a,v:u.mem_write(a,struct.pack('<Q',v&(2**64-1))); w32=lambda a,v:u.mem_write(a,struct.pack('<I',v))
def busy(p):
  if p in [fds[k] for k in wr]: print('BLOQUEADO: borrar o mover abierto',p,flush=True)
  return p
def path(p):
  if p.startswith('sdmc:'): return root+p[5:]
  if p.startswith('game:'): return game+p[5:]
  return root+'/'+p
eno=lambda e: (w32(BASE+SY['errno_dummy'],e) if 'errno_dummy' in SY else None, -1)[1]
fds={}; wr={}; dirs={}; log=[]; state=dict(frame=0,step=0,calls=0,fbs=0)
def st_fill(a,s):
  u.mem_write(a,bytes(ST)); w32(a+STM,s.st_mode); w64(a+STS,s.st_size); w64(a+STB,4096)
def _open(r,p,f,m):
  p=path(cs(p)); fl={OWRONLY:os.O_WRONLY,ORDWR:os.O_RDWR}.get(f&3,os.O_RDONLY)
  if f&OCREAT: fl|=os.O_CREAT
  if f&OTRUNC: fl|=os.O_TRUNC
  if f&OAPP: fl|=os.O_APPEND
  w=(f&3)!=0; others=[k for k,v in fds.items() if v==p and k in wr]
  if others and (w or any(wr[k] for k in others)): print('BLOQUEADO: ya abierto',p,flush=True); return -1
  try: h=os.open(p,fl,0o666)
  except OSError as e: return -1
  fds[h]=p; wr[h]=w; return h
def _read(r,h,a,n): d=os.read(h,n); u.mem_write(a,d); return len(d)
def _write(r,h,a,n):
  d=bytes(u.mem_read(a,n))
  if h in(1,2): sys.stderr.write(d.decode('latin1')); return n
  return os.write(h,d)
def tr(f):
  def g(*a):
    try: r=f(*a); return 0 if r is None else r
    except OSError: return -1
  return g
def _stat(p,a): st_fill(a,os.stat(path(cs(p))))
def opend(p):
  l=sorted(os.scandir(path(cs(p))),key=lambda e:e.name); a=alloc(DSZ); dirs[a]=l; return a
def readd(d):
  if not dirs[d]: return 0
  e=dirs[d].pop(0); f=d+DFD; u.mem_write(f+DTY,bytes([4 if e.is_dir() else 8])); u.mem_write(f+DNM,e.name.encode()+b'\0'); return f
mp=[MISC]
def alloc(n): r=mp[0]; mp[0]+=(n+15)&~15; assert mp[0]<MISC+0x10000; return r
def svfs(p,a):
  u.mem_write(a,bytes(80)); w64(a,4096); w64(a+8,4096); [u.mem_write(a+o,struct.pack('<Q',10**7)) for o in (16, 24, 32)]
font={}
def plfont(f,t):
  if t!=0: return 0xdead
  d=open('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf','rb').read(); u.mem_write(FONT,d); u.mem_write(f,struct.pack('<IIIIQ',0,0,len(d),0,FONT))
def fbBegin(fb,stride):
  if stride: w32(stride,1280*4)
  return FB
def fbEnd(fb): state['fbs']+=1
def shot(n):
  from PIL import Image
  Image.frombytes('RGBA',(1280,720),bytes(u.mem_read(FB,1280*720*4))).convert('RGB').save(f'{outdir}/{n}.png')
pads=[0]
def padUpd(p):
  if 'main' in sym(X(30)): # una tecla por vuelta, soltandola entre medias
    state['step']+=1; i=state['step']
    old=pads[0]; pads[0]=0
    if i%4==0:
      k=i//4-1-8
      if k>=len(keys): shot('final'); print('TECLAS TERMINADAS: la app sigue viva; cuadros',state['fbs']); u.emu_stop(); state['done']=1; return
      if k>=0:
        c=keys[k]
        if c=='s': shot('s%d'%state['frame']); state['frame']+=1
        else: pads[0]=K[c]
    w64(p+PCUR,pads[0]); w64(p+POLD,old)
  else: w64(p+PCUR,0); w64(p+POLD,0)
state['main']=1
def heap():
  w64(BASE+SY['fake_heap_start'],HEAP); w64(BASE+SY['fake_heap_end'],HEAP+HS)
def brk(*a): print('ABORT/BREAK en',sym(X(30)),'x0=%x'%X(0)); bt(); u.emu_stop()
def mount(n):
  return 0 if game!='-' else 0xd401
gm=dict(ok=game!='-')
H={'__libnx_initheap':(heap,0),'__appInit':(lambda:0,0),'__appExit':(lambda:0,0),'__libnx_init_time':(lambda:0,0),
 '_open_r':(tr(_open),4),'_read_r':(tr(_read),4),'_write_r':(tr(_write),4),'_lseek_r':(tr(lambda r,h,o,w:os.lseek(h,o-(1<<64) if o>>63 else o,w)),4),
 '_close_r':(tr(lambda r,h:(wr.pop(h,0),fds.pop(h,0),os.close(h))[2] if h>2 else 0),2),'_fstat_r':(tr(lambda r,h,a:st_fill(a,os.fstat(h))),3),'_stat_r':(tr(lambda r,p,a:_stat(p,a)),3),'stat':(tr(_stat),2),
 '_unlink_r':(tr(lambda r,p:os.unlink(busy(path(cs(p))))),2),'_rename_r':(tr(lambda r,a,c:os.rename(busy(path(cs(a))),path(cs(c)))),3),'rename':(tr(lambda a,c:os.rename(busy(path(cs(a))),path(cs(c)))),2),
 'mkdir':(tr(lambda p,m:os.mkdir(path(cs(p)))),2),'rmdir':(tr(lambda p:os.rmdir(path(cs(p)))),1),'ftruncate':(tr(lambda h,n:os.ftruncate(h,n)),2),'statvfs':(tr(svfs),2),
 'opendir':(lambda p: max(0,tr(opend)(p)),1),'readdir':(readd,1),'closedir':(lambda d:(dirs.pop(d),0)[1],1),'_isatty_r':(lambda r,h:0,2),
 'plInitialize':(lambda:0,0),'plExit':(lambda:0,0),'plGetSharedFontByType':(plfont,2),'framebufferCreate':(lambda:0,0),'framebufferMakeLinear':(lambda:0,0),'framebufferBegin':(fbBegin,2),'framebufferEnd':(fbEnd,1),'framebufferClose':(lambda:0,0),'nwindowGetDefault':(lambda:MISC,0),
 'padConfigureInput':(lambda:0,0),'padInitializeWithMask':(lambda p:u.mem_write(p,bytes(PSZ)),1),'padUpdate':(padUpd,1),'appletMainLoop':(lambda:1,0),
 'romfsMountFromStorage':(lambda:0,0),'serviceDispatchImpl':(lambda:0 if gm['ok'] else 0xd401,0),'romfsMountFromCurrentProcess':(lambda:0 if gm['ok'] else 0xd401,0),'svcSendSyncRequest':(lambda:0xd401,0),'romfsMountDataStorageFromProgram':(lambda:0xd401,0),'romfsUnmount':(lambda:0,0),'fsGetServiceSession':(lambda:MISC,0),
 'svcGetInfo':(lambda o:(w64(o,int(os.environ.get('PID','010090C022978004'),16)),0)[1],1),'appletGetAppletType':(lambda:int(os.environ.get('ATYPE','0')),0),
 'svcExitProcess':(lambda:(print('SALIDA LIMPIA; cuadros',state['fbs']),state.__setitem__('done',1),u.emu_stop())[0],0),'svcBreak':(brk,0),'abort':(brk,0),'diagAbortWithResult':(brk,0),'svcSleepThread':(lambda:0,0),'svcSetHeapSize':(lambda:0,0)}
for n in SY:
  if n.startswith('applet') and n not in H: H[n]=(lambda:0,0)
at={BASE+SY[n]:(n,f,c) for n,(f,c) in H.items() if n in SY}
print('sin simbolo:',[n for n in H if n not in SY])
hist=[]
import signal
signal.signal(signal.SIGUSR1,lambda *a:None)
def hook(uc,a,s,d):
  h=at.get(a)
  if not h: return
  n,f,c=h; lr=X(30); hist.append(n+' <- '+sym(lr)); del hist[:-12]; state['n']=state.get('n',0)+1
  if state['n']%5000==0: print('H',state['n'],n,sym(lr),state['fbs'],flush=True)
  v=f(*[X(i) for i in range(c)])
  if state.get('done'): return
  if n in('svcBreak','abort','diagAbortWithResult'): return
  if v is None: v=0
  u.reg_write(UC_ARM64_REG_X0,v&(2**64-1)); u.reg_write(UC_ARM64_REG_PC,lr)
for a in at: u.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
def intr(uc,no,d):
  pc=u.reg_read(UC_ARM64_REG_PC); hist.append('INT %d '%no+sym(pc)); del hist[:-12]
  if len(hist)==12 and len(set(hist))==1 and not state.get('rep'): state['rep']=1; print('REPETIDO',hist[0],flush=True); bt()
  try: ins,=struct.unpack('<I',u.mem_read(pc-4,4))
  except UcError: ins=0
  state['calls']+=1
  if state['calls']<12: print('INT',no,sym(pc),hex(ins),flush=True)
  if state['calls']>200000: print('bucle'); bt(); u.emu_stop(); return
  if no==2: u.reg_write(UC_ARM64_REG_X0,0); state['svc']=(ins>>5)&0xffff; return
  print('EXCEPCION',no,'pc',sym(pc)); bt(); u.emu_stop()
u.hook_add(UC_HOOK_INTR,intr)
def bt():
  fp=X(29); print('  pila:',sym(u.reg_read(UC_ARM64_REG_PC)),'<-',sym(X(30)),end='')
  for _ in range(14):
    try: fp,l=struct.unpack('<QQ',u.mem_read(fp,16))
    except UcError: break
    if not l: break
    print(' <-',sym(l),end='')
  print()
RET=TLS+0x800
u.reg_write(UC_ARM64_REG_SP,STACK+0x100000-0x100); u.reg_write(UC_ARM64_REG_X0,0); u.reg_write(UC_ARM64_REG_X1,0x1234); u.reg_write(UC_ARM64_REG_X30,0xdead0000)
w32(MISC,0x1234)
mp[0]+=0x100
if os.environ.get('X29'):
  lo=BASE+SY[[k for k in SY if k.startswith('_ZN7Library5buildE') and not k.endswith('.cold')][0]]; last=[None,0]
  def blk(uc,a,sz,d):
    x=X(29); sp=u.reg_read(UC_ARM64_REG_SP)
    if lo<=a<lo+0x6000: last.append(1) if len(last)<3 else None
    if len(last)>2 and last[0] is not None and (x!=last[0]) and not (STACK<=x<STACK+0x100000): print('x29 %x -> %x en'%(last[0],x),sym(a),'desde',sym(last[1]),flush=True); u.emu_stop()
    last[0]=x; last[1]=a
  u.hook_add(UC_HOOK_BLOCK,blk)
import threading,time
if os.environ.get('SAMPLE'):
  cn=[0]
  def smp(uc,a,sz,d):
    cn[0]+=1
    if cn[0]%3000000==0: print('...',sym(a),'<-',sym(X(30)),state['fbs'],flush=True)
  u.hook_add(UC_HOOK_BLOCK,smp)
def spy():
  while not state.get('end'):
    time.sleep(8); print('...',sym(u.reg_read(UC_ARM64_REG_PC)),'cuadros',state['fbs'],flush=True)
if os.environ.get('SPY'): threading.Thread(target=spy,daemon=True).start()
try: u.emu_start(BASE,0xdead0000)
except UcError as e:
  print('*** FALLO:',e,'x29=%x sp=%x'%(X(29),u.reg_read(UC_ARM64_REG_SP)),'pc=',sym(u.reg_read(UC_ARM64_REG_PC))); bt()
else:
  if not state.get('done'): print('fin en',sym(u.reg_read(UC_ARM64_REG_PC)))

d=bytes(u.mem_read(STACK,0x100000)); n=next((i for i,c in enumerate(d) if c),0); print('pila usada: %d KB'%((0x100000-n)//1024))
