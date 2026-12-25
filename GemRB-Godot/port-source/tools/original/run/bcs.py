import struct,glob,sys,re
g='game/'; b=open(g+'Chitin.key','rb').read(); nb,nr,bo,ro=struct.unpack_from('<IIII',b,8)
bifs=[]
for i in range(nb):
    ln,off,nl,loc=struct.unpack_from('<IIHH',b,bo+i*12); bifs.append(b[off:off+nl-1].decode().replace('\\','/'))
allf={f.lower():f for f in glob.glob(g+'**/*',recursive=True)}
idx={}
for i in range(nr):
    n,t,l=struct.unpack_from('<8sHI',b,ro+i*14); idx[(n.rstrip(b'\0').decode().upper(),t)]=l
def unpack(f):
    if f[:8]!=b'BIFCV1.0': return f
    import zlib
    out=[]; p=12
    while p<len(f):
        a,c=struct.unpack_from('<II',f,p); out.append(zlib.decompress(f[p+8:p+8+c])); p+=8+c
    return b''.join(out)
def get(name,t):
    l=idx.get((name.upper(),t))
    if l is None: return None
    p=allf.get((g+bifs[l>>20]).lower())
    if not p: return None
    f=unpack(open(p,'rb').read()); nf,nt,o=struct.unpack_from('<III',f,8)
    for k in range(nf):
        loc,off,sz,_t,_=struct.unpack_from('<IIIHH',f,o+k*16)
        if loc&0x3fff==l&0x3fff: return f[off:off+sz]
def ids(n):
    d=get(n,0x3f0)
    if d[:2]==b'\xff\xff':
        k=[0x88,0xa8,0x8f,0xba,0x8a,0xd3,0xb9,0xf5,0xed,0xb1,0xcf,0xea,0xaa,0xe4,0xb5,0xfb,0xeb,0x82,0xf9,0x90,0xca,0xc9,0xb5,0xe7,0xdc,0x8e,0xb7,0xac,0xee,0xf7,0xe0,0xca,0x8e,0xea,0xca,0x80,0xce,0xc5,0xad,0xb7,0xc4,0xd0,0x84,0x93,0xd5,0xf0,0xeb,0xc8,0xb4,0x9d,0xcc,0xaf,0xa5,0x95,0xba,0x99,0x87,0xd2,0x9d,0xe3,0x91,0xba,0x90,0xca]
        d=bytes(c^k[i%64] for i,c in enumerate(d[2:]))
    r={}
    for l in d.decode('latin1').splitlines():
        m=re.match(r'\s*(0x[0-9a-fA-F]+|\d+)\s+(\w+)',l)
        if m: r.setdefault(int(m.group(1),0),m.group(2))
    return r
if __name__=='__main__':
    A,T=ids('ACTION'),ids('TRIGGER')
    d=get(sys.argv[1],0x3ef).decode('latin1')
    for i,c in enumerate(re.findall(r'CR\n(.*?)CR\n',d,re.S)):
        print('BLOCK',i)
        for m in re.finditer(r'TR\n(-?\d+) (.*?)TR\n',c,re.S): print('  if',T.get(int(m.group(1)),m.group(1)),re.sub(r'\s*OB.*?OB\s*',' ',m.group(2),flags=re.S).strip())
        for m in re.finditer(r'AC\n(-?\d+)(.*?)AC\n',c,re.S): print('     do',A.get(int(m.group(1)),m.group(1)),re.sub(r'\s*\n\s*',' ',re.sub(r'OB\n[-\d ]*""OB\n','',m.group(2)))[:110])
