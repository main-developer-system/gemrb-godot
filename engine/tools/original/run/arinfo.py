import sys
from bcs import *
d=get(sys.argv[1],0x3f2); u=struct.unpack_from
# containers: offset 0x70, count 0x74 ; doors: count 0xa4, offset 0xa8 ; infopoints offset 0x5c count 0x5a
io,ic=u('<IH',d,0x5c)[0],u('<H',d,0x5a)[0]; co,cc=u('<IH',d,0x70); it=u('<I',d,0x78)[0]; dc,do=u('<II',d,0xa4)
s=lambda b:b.split(b'\0')[0].decode('latin1')
print('DOORS')
for i in range(dc):
    o=do+i*0xc8; fl=u('<I',d,o+0x28)[0]; bb=u('<4h',d,o+0x38)
    print(s(d[o:o+32]),'flags %x'%fl,'open box',bb,'closed box',u('<4h',d,o+0x40),'use',u('<4h',d,o+0x90),'key',s(d[o+0x78:o+0x80]),'lock',u('<I',d,o+0x8c)[0])
print('CONTAINERS')
for i in range(cc):
    o=co+i*0xc0; x,y,t,l,f=u('<HHHHI',d,o+32); fi,n=u('<II',d,o+0x40)
    print(s(d[o:o+32]),(x,y),'type',t,'lock',l,'flags %x'%f,[s(d[it+k*20:it+k*20+8]) for k in range(fi,fi+n)],'bb',u('<4h',d,o+0x38))
print('REGIONS')
for i in range(ic):
    o=io+i*0xc4; print(s(d[o:o+32]),u('<H',d,o+32)[0],u('<4h',d,o+34),s(d[o+0x38:o+0x40]),s(d[o+0x7c:o+0x84]))
