"""incl.py FILE.sample [N]: time per function, itself and what it calls, on the main thread"""
import re,sys
tot={};stack=[];on=False;root=0
for l in open(sys.argv[1],errors='replace'):
    m=re.match(r'^([ +!:|]*)(\d+) (.*?)  \(in (.*?)\)',l)
    if 'Thread_' in l and re.match(r'^ +\d+ Thread_',l):
        on='main-thread' in l; stack=[]; 
        if on: root=int(l.split()[0])
        continue
    if l.startswith('Total number'): break
    if not on or not m: continue
    d=len(m[1]); n=int(m[2]); f=re.sub(r'\(.*','',m[3]) or m[3]; f=m[3][:90] if f.startswith('(') or not f else f[:90]
    while stack and stack[-1][0]>=d: stack.pop()
    if f not in [x[1] for x in stack] and 'libgemrb' in m[4]: tot[f]=tot.get(f,0)+n
    stack.append((d,f))
print('samples',root)
for f,n in sorted(tot.items(),key=lambda x:-x[1])[:int(sys.argv[2]) if len(sys.argv)>2 else 45]: print(n,f)
