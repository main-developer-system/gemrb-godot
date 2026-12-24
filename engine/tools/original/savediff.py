"""Compare two saved games: savediff.py FOLDER_A FOLDER_B (the original's and ours)."""
import struct,sys,zlib,os
def u(b,o): return struct.unpack_from('<I',b,o)[0]
def gam(b):
    names=['header']; r={}
    f=dict(npcOff=0x20,npcN=0x24,invOff=0x28,invN=0x2c,nonOff=0x30,nonN=0x34,varOff=0x38,varN=0x3c)
    r['fields']={k:u(b,o) for k,o in f.items()}
    r['head']=b[:0xb4]
    for kind,off,n in (('pc',u(b,0x20),u(b,0x24)),('npc',u(b,0x30),u(b,0x34))):
        for i in range(n):
            e=b[off+i*0x160:off+(i+1)*0x160]; co,cs=u(e,4),u(e,8)
            r['%s%d entry'%(kind,i)]=e; r['%s%d cre'%(kind,i)]=b[co:co+cs]
    o,n=u(b,0x38),u(b,0x3c); r['vars']={b[o+i*84:o+i*84+32].split(b'\0')[0]:u(b,o+i*84+40) for i in range(n)}
    o,n=u(b,0x50),u(b,0x4c); r['journal']=(n,b[o:o+n*12])
    return r
def sav(b):
    r={}; o=8
    while o<len(b):
        n=u(b,o); name=b[o+4:o+4+n].split(b'\0')[0].decode().lower(); o+=4+n
        full,comp=u(b,o),u(b,o+4); r[name]=zlib.decompress(b[o+8:o+8+comp]); o+=8+comp
    return r
def rng(x,y):
    d=[i for i in range(min(len(x),len(y))) if x[i]!=y[i]]
    return ' '.join('%x:%02x/%02x'%(i,x[i],y[i]) for i in d[:24])+(' ... %d in all'%len(d) if len(d)>24 else '')
def find(d,n): return open(os.path.join(d,next(f for f in os.listdir(d) if f.lower()==n)),'rb').read()
A,B=sys.argv[1:3]
for n,p in (('baldur.gam',gam),('baldur.sav',sav)):
    a,b=p(find(A,n)),p(find(B,n)); print('==',n)
    for k in list(a)+[k for k in b if k not in a]:
        x,y=a.get(k),b.get(k)
        if x==y: continue
        if x is None or y is None: print(' ',k,'only in',B if x is None else A)
        elif isinstance(x,dict): print(' ',k,{q:(x.get(q),y.get(q)) for q in {*x,*y} if x.get(q)!=y.get(q)})
        elif isinstance(x,bytes): print(' ',k,len(x),len(y),rng(x,y))
        else: print(' ',k,x[0],y[0])
