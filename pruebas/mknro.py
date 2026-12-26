# Equivalente a elf2nro + nacptool
import struct,sys
elf=open(sys.argv[1],'rb').read(); out=sys.argv[2]; icon=open(sys.argv[3],'rb').read(); title,author,ver=sys.argv[4:7]
phoff,=struct.unpack_from('<Q',elf,32); phn,=struct.unpack_from('<H',elf,56)
segs=[]
for i in range(phn):
    t,f,off,va,pa,fs,ms,al=struct.unpack_from('<IIQQQQQQ',elf,phoff+i*56)
    if t==1: segs.append((off,va,fs,ms))
assert len(segs)==3
P=lambda v:(v+0xfff)&~0xfff
img=bytearray(); info=[]
for off,va,fs,ms in segs:
    assert va==len(img),(hex(va),hex(len(img)))
    d=elf[off:off+fs]; img+=d+bytes(P(fs)-fs); info.append((va,P(fs)))
bss=P(segs[2][3])-info[2][1]
bid=b''
shoff,=struct.unpack_from('<Q',elf,40); shn,=struct.unpack_from('<H',elf,60)
for i in range(shn):
    ty,=struct.unpack_from('<I',elf,shoff+i*64+4); o,s=struct.unpack_from('<QQ',elf,shoff+i*64+24)
    if ty==7 and elf[o+12:o+16]==b'GNU\0': bid=elf[o+16:o+s]
hdr=b'NRO0'+struct.pack('<III',0,len(img),0)+b''.join(struct.pack('<II',*x) for x in info)+struct.pack('<II',bss,0)+bid[:32].ljust(32,b'\0')+bytes(32)
assert len(hdr)==0x70 and not any(img[0x10:0x80]),(len(hdr),bytes(img[:0x90]).hex())
img[0x10:0x80]=hdr
nacp=bytearray(0x4000)
for i in range(16):
    nacp[i*0x300:i*0x300+0x200]=title.encode().ljust(0x200,b'\0'); nacp[i*0x300+0x200:(i+1)*0x300]=author.encode().ljust(0x100,b'\0')
nacp[0x3060:0x3070]=ver.encode().ljust(16,b'\0')
h=0x38; ast=b'ASET'+struct.pack('<I',0)+struct.pack('<6Q',h,len(icon),h+len(icon),len(nacp),0,0)
open(out,'wb').write(img+ast+icon+nacp); print('nro',len(img),info,'bss',bss,'mod0',img[:16].hex())
