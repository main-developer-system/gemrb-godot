import sys,struct
from bcs import get
d=get(sys.argv[1],0x3f3); u=lambda o,n=1: struct.unpack_from('<%dI'%n,d,o)
ns,so,nt,to,sto,nst,tto,ntt,ao,na=u(8,10)
def s(o,i): a,l=u(o+i*8,2); return ' '.join(d[a:a+l].decode('latin1').split())
for i in range(ns):
    t,f,n,g=struct.unpack_from('<4i',d,so+i*16)
    print(f"S{i} text{t} if[{s(sto,g) if g>=0 else '-'}]")
    for k in range(f,f+n):
        fl,tx,j,tr,ac=u(to+k*32,5); nx=d[to+k*32+20:to+k*32+28].split(b'\0')[0].decode(); ni,=u(to+k*32+28)
        print(f"   T if[{s(tto,tr) if fl&2 else ''}] do[{s(ao,ac) if fl&4 else ''}] -> {'END' if fl&8 else nx+':'+str(ni)}")
