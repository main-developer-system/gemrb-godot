"""restare.py [CRE]: the empty area AR0607 becomes an outdoor forest with day, night and weather; CRE: every rest there is interrupted by it"""
import sys,struct,os
c=os.getcwd(); sys.path.insert(0,'../original'); os.chdir('../original'); import bcs
d=bytearray(bcs.get('AR0607',0x3f2)); os.chdir(c)
d[0x94:0x9c]=b'\0'*8; struct.pack_into('<H',d,0x48,1|2|4|0x10); r=struct.unpack_from('<I',d,0xc0)[0]
if len(sys.argv)>1:
    d[r+0x48:r+0x50]=sys.argv[1].encode().ljust(8,b'\0')
    struct.pack_into('<HHIHHHHHH',d,r+0x98,1,1,1000,10,10,2,1,100,100)
for x in ('orig','dev/external/bg2demo-game'): open(x+'/override/ar0607.are','wb').write(d)
