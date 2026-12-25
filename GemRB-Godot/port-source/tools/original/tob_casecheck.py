import struct,os,glob
u=lambda b,o:struct.unpack_from('<I',b,o)[0]
def g(p):
    d=max(glob.glob(p+'/save/*Quick-Save*'),key=os.path.getmtime); return open(d+'/'+next(n for n in os.listdir(d) if n.lower()=='baldur.gam'),'rb').read()
a,b=g('orig'),g('dev/external/bg2demo-game')
d=[i for i in range(min(len(a),len(b))) if a[i]!=b[i]]; low=lambda c:c+32 if 65<=c<=90 else c
print(len(a),len(b),'differ',len(d),'not only by letter case at',[(hex(i),a[i],b[i]) for i in d if low(a[i])!=low(b[i])][:20])
