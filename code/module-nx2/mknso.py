# ELF -> NSO without compression, with the hash of each segment
import struct,sys,hashlib
e=open(sys.argv[1],'rb').read(); po,=struct.unpack_from('<Q',e,32); pn,=struct.unpack_from('<H',e,56)
S=[p for p in (struct.unpack_from('<IIQQQQQQ',e,po+i*56) for i in range(pn)) if p[0]==1]; assert len(S)==3
so,=struct.unpack_from('<Q',e,40); sn,=struct.unpack_from('<H',e,60); bid=b''
sec=[struct.unpack_from('<IIQQQQIIQQ',e,so+i*64) for i in range(sn)]
for s in sec:
    if s[1]==7 and e[s[4]+12:s[4]+16]==b'GNU\0': bid=e[s[4]+16:s[4]+s[5]]
ro=S[1][3]; at={11:(0,0),3:(0,0)}
for s in sec:
    if s[1]==11: at[11]=(s[3]-ro,s[5])
    if s[1]==3 and s[2]&2: at[3]=(s[3]-ro,s[5])
data=[e[p[2]:p[2]+p[5]] for p in S]; off=[]; pos=0x110
for d in data: off.append(pos); pos=(pos+len(d)+15)&~15
h=b'NSO0'+struct.pack('<III',0,0,0x38)
h+=struct.pack('<IIII',off[0],S[0][3],len(data[0]),0x100)+struct.pack('<IIII',off[1],S[1][3],len(data[1]),1)+struct.pack('<IIII',off[2],S[2][3],len(data[2]),S[2][6]-S[2][5])
h+=bid[:32].ljust(32,b'\0')+struct.pack('<III',*map(len,data))+bytes(0x1c)+struct.pack('<QQQ',0,at[3][0]|at[3][1]<<32,at[11][0]|at[11][1]<<32)
h+=b''.join(hashlib.sha256(d).digest() for d in data); assert len(h)==0x100
o=bytearray(pos); o[:0x100]=h
for a,d in zip(off,data): o[a:a+len(d)]=d
open(sys.argv[2],'wb').write(o); print('nso',len(o),[hex(p[3]) for p in S],'bss',hex(S[2][6]-S[2][5]),bid.hex())
