"""prep.py [dual=CLASS:LEVEL:XP]: puts the original quick save into both clones, the hero changed as asked"""
import os, shutil, struct, sys
B='/Users/main/Custom/AI-Projects/GemRB/GemRB-Godot/port-source/build/'
src=B+'original/game/save/000000001-Quick-Save'
g=bytearray(open(src+'/'+next(n for n in os.listdir(src) if n.lower()=='baldur.gam'),'rb').read())
u=lambda o:struct.unpack_from('<I',g,o)[0]
e=u(0x20); c=u(e+4)
print('hero race',g[c+0x272-1] if 0 else g[c+0x272],'class',g[c+0x273],'levels',g[c+0x234:c+0x237].hex(),'stats',list(g[c+0x238:c+0x23f]),'xp',u(c+0x18),'kit',hex(u(c+0x244)))
for a in sys.argv[1:]:
    k,v=a.split('='); v=[int(x) for x in v.split(':')]
    if k=='swap':
        so=c+u(c+0x2b8); a1,b1=so+v[0]*2,so+v[1]*2; g[a1:a1+2],g[b1:b1+2]=g[b1:b1+2],g[a1:a1+2]
    if k=='count':
        n=struct.unpack_from('<H',g,c+u(c+0x2b8)+v[0]*2)[0]; struct.pack_into('<H',g,c+u(c+0x2bc)+n*20+10,v[1])
    if k=='align': g[c+0x27b]=v[0]
    if k=='dual':
        g[c+0x272]=1; g[c+0x273]=v[0]; g[c+0x234:c+0x237]=bytes([v[1],0,0]); g[c+0x238:c+0x23f]=bytes([18,100,18,18,18,18,18])
        struct.pack_into('<I',g,c+0x18,v[2]); struct.pack_into('<I',g,c+0x244,0)
for r in ('orig','dev/external/bg2demo-game'):
    d=B+'tob/'+r+'/save'
    for n in os.listdir(d):
        if not n.endswith('Quick-Save'): continue
        shutil.rmtree(d+'/'+n)
    q=d+'/000000001-Quick-Save'; shutil.copytree(src,q)
    open(q+'/'+next(n for n in os.listdir(q) if n.lower()=='baldur.gam'),'wb').write(g)
