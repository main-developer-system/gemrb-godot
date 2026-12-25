"""wmap.py [ENC]: the saves' world map gets the demo's areas (AR0700 -> AR0603, AR0400 -> AR0602, AR0300 -> AR0601), five hours apart"""
import struct,os,sys
for r in ('orig','dev/external/bg2demo-game'):
    q=r+'/save/000000001-Quick-Save'; p=q+'/'+next(n for n in os.listdir(q) if n.lower()=='worldmap.wmp')
    d=bytearray(open(p,'rb').read()); e=struct.unpack_from('<I',d,12)[0]; ao,lo=struct.unpack_from('<II',d,e+0x24)
    for i,n in ((0,b'AR0603'),(1,b'AR0602'),(2,b'AR0601')):
        d[ao+i*0xf0:ao+i*0xf0+16]=(n.ljust(8,b'\0'))*2; struct.pack_into('<I',d,ao+i*0xf0+0x30,0xf)
    for i in range(141): struct.pack_into('<I',d,lo+i*0xd8+0x24,5)
    for i in range(141):
        o=lo+i*0xd8; d[o+4:o+36]=b'\0'*32
        d[o+0x2c:o+0x54]=b'\0'*40; struct.pack_into('<I',d,o+0x54,0)
    if len(sys.argv)>1:
        for i in range(141):
            o=lo+i*0xd8; d[o+0x2c:o+0x34]=sys.argv[1].encode().ljust(8,b'\0'); struct.pack_into('<I',d,o+0x54,100)
    open(p,'wb').write(d)
