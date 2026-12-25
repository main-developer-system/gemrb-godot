# fight.py TAG [seconds]: in each game, pause, click the nearest living creature within 500 that is not ours, unpause, let it run
import os,re,subprocess,sys
T=os.environ['TMPDIR']; tag=sys.argv[1]; sec=float(sys.argv[2]) if len(sys.argv)>2 else 6
VX,VY=int(os.environ.get('VMAXX',4000)),int(os.environ.get('VMAXY',2879))
# golems stand still behind walls and are neutral
GOL={(411,1865),(290,1927),(2592,1037),(2944,2853),(1065,2044)}
def do(side,t,s):
    r=subprocess.run(['zsh','-c','./lv "$1" "$2" --only '+side+' --all','x',t,s],capture_output=True,text=True).stdout
    return [m for m in re.findall(r'actor (\S+) party (\d) at (-?\d+),(-?\d+) hp (-?\d+)/(\d+) state (\w+) .*?(?:sel (\d))',r)],r
from concurrent.futures import ThreadPoolExecutor
def one(side):
    a,r=do(side,tag+side[0]+'0','wait 50')
    p=[x for x in a if x[1]!='0' and int(x[4])>0]
    if not p: return side,'no party seen',r[-300:]
    p0=p
    p=p[int(os.environ.get('FROM','0')):] or p; px,py=int(p[0][2]),int(p[0][3])
    skip=set(os.environ.get('SKIP','').split())
    e=sorted((abs(int(x[2])-px)+abs(int(x[3])-py),x) for x in a if x[1]=='0' and int(x[4])>0 and not int(x[6],16)&0x810 and x[0] not in skip and (int(x[2]),int(x[3])) not in GOL)
    e=[x for d,x in e if d<500]
    if not e: return side,'nobody near',[x[:6] for x in p]
    x,y=int(e[0][2]),int(e[0][3]); vy=min(max(y-400,0),VY)
    heal=''
    if os.environ.get('HEAL'):
        heal=''.join(f'do SetHPPercent(Player{m[1]},100);' for m in p0 if int(m[4])<int(m[5])*2/3)
    a,r=do(side,tag+side[0]+'1',heal+f'key 61;do MoveViewPoint([{x}.{y}],INSTANT);wait 300;move {min(640,x+64)} {y-vy-6};wait 150;down {min(640,x+64)} {y-vy-6} 1;up {min(640,x+64)} {y-vy-6} 1;'+(('wait 1500;'+''.join(f'do SetHPPercent(Player{m[1]},100);' for m in p0))*int(sec/1.5) if os.environ.get('HEAL') else f'wait {int(sec*1000)}'))
    return side,'attack',e[0][:7],'party',[(x[0],x[4],x[5]) for x in a if x[1]!='0'],'enemies',[(x[0],x[4],x[5],x[6]) for x in a if x[1]=='0' and abs(int(x[2])-px)+abs(int(x[3])-py)<600]
with ThreadPoolExecutor(2) as ex:
    for r in ex.map(one,os.environ.get('SIDES','gemrb ours').split()): print(*r)
