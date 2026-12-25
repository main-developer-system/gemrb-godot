"""place.py AREA X Y: the test saves start with the whole party in that area"""
import sys,struct,os
a=sys.argv[1].encode().ljust(8,b'\0'); X,Y=int(sys.argv[2]),int(sys.argv[3])
for r in ('orig','dev/external/bg2demo-game'):
    p=r+'/save/000000001-Quick-Save/baldur.gam'; g=bytearray(open(p,'rb').read())
    o,n=struct.unpack_from('<II',g,0x20)
    for i in range(n):
        q=o+i*0x160; print(i,g[q+0x18:q+0x20],struct.unpack_from('<HH',g,q+0x20)) if r=='orig' else 0
        g[q+0x18:q+0x20]=a; struct.pack_into('<HH',g,q+0x20,X+40*(i%2),Y+40*(i//2))
    for h in (0x40,0x58):
        if g[h:h+6].upper()==b'AR0603': g[h:h+8]=a
    open(p,'wb').write(g)
