# solo.py SECONDS: like fight.py but only in ours, keeps attacking the nearest enemy within 600 until none is left
import os,re,subprocess,sys,time
t0=time.time(); n=0
def do(s):
    global n; n+=1
    r=subprocess.run(['zsh','-c','./lv "$1" "$2" --only ours --all','x',f'z{n}',s],capture_output=True,text=True).stdout
    return [m for m in re.findall(r'actor (\S+) party (\d) at (-?\d+),(-?\d+) hp (-?\d+)/(\d+) state (\w+) .*?(?:sel (\d))',r)]
skip=set(os.environ.get('SKIP','').split())
a=do('wait 50')
while time.time()-t0<float(sys.argv[1]):
    p=[x for x in a if x[1]!='0' and int(x[4])>0]
    if not p or not any(x[1]=='1' for x in p): print('hero down'); break
    px,py=int(p[0][2]),int(p[0][3])
    e=sorted((abs(int(x[2])-px)+abs(int(x[3])-py),x) for x in a if x[1]=='0' and int(x[4])>0 and not int(x[6],16)&0x800 and x[0] not in skip and x[5] not in os.environ.get('SKIPHP','').split())
    e=[x for d,x in e if d<int(os.environ.get('NEAR',600))]
    if not e: print('no enemy near'); break
    x,y=int(e[0][2]),int(e[0][3]); vy=min(max(y-400,0),int(os.environ.get('VMAXY',2879)))
    a=do(f'key 61;do MoveViewPoint([{x}.{y}],INSTANT);wait 250;move {min(640,x+64)} {y-vy-6};wait 100;down {min(640,x+64)} {y-vy-6} 1;up {min(640,x+64)} {y-vy-6} 1;wait 6000')
    print([(x[0],x[4]) for x in a if x[1]!='0'],e[0][:6],flush=True)
