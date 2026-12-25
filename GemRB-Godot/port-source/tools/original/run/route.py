# route.py AREA X Y X2 Y2 [locked door boxes x0,y0,x1,y1 ...]: walking route on the search map, as points to click
import sys
from bcs import *
from collections import deque
from io import BytesIO
from PIL import Image
raw=get(sys.argv[1]+'SR',1)
if raw[:4]==b'BMPC': raw=__import__('zlib').decompress(raw[12:])
i=raw.find(b'BM'); im=Image.open(BytesIO(raw[max(i,0):])); W,H=im.size; px=im.load()
n=[int(v) for v in sys.argv[2:6]]; boxes=[tuple(map(int,a.split(','))) for a in sys.argv[6:]]
bad={0,8,10,12,13}
def ok(x,y):
    if not(0<=x<W and 0<=y<H) or px[x,y] in bad: return False
    X,Y=x*16+8,y*12+6
    return not any(a-8<=X<=c+8 and b-8<=Y<=d+30 for a,b,c,d in boxes)
def near(x,y):
    x//=16;y//=12
    return min(((i-x)**2+(j-y)**2,i,j) for i in range(x-12,x+13) for j in range(y-12,y+13) if ok(i,j))[1:]
s,t=near(n[0],n[1]),near(n[2],n[3]); prev={s:None}; q=deque([s])
while q and t not in prev:
    c=q.popleft()
    for dx in(-1,0,1):
        for dy in(-1,0,1):
            m=(c[0]+dx,c[1]+dy)
            if m not in prev and ok(*m): prev[m]=c; q.append(m)
if t not in prev:
    print('no way; reachable box x',min(a for a,b in prev)*16,max(a for a,b in prev)*16,'y',min(b for a,b in prev)*12,max(b for a,b in prev)*12,len(prev))
else:
    p=[];c=t
    while c: p.append((c[0]*16+8,c[1]*12+6)); c=prev[c]
    p.reverse(); print(len(p),'cells:',*[('%d,%d'%v) for v in p[::14]+[p[-1]]])
