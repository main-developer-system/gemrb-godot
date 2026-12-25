"""follow.py RUN [WORDS...]: what each describe says about the party (and actors whose name has a WORD), and new message lines."""
import sys,re
run,words=sys.argv[1],sys.argv[2:]
for s in ('gemrb','ours'):
    print('==',s); t0=None; old=''
    for b in open(f'runs/{run}/{s}.log',errors='replace').read().split('area frames ')[1:]:
        m=re.search(r'area \w+ time (\d+) view (\S+)',b)
        if not m: continue
        t0=t0 or int(m[1]); line=[]
        for a in re.finditer(r"^ actor (\S+) party (\d+) at (\S+) hp (\S+) state (\S+) stance (\S+) face (\S+) sel (\d) action (\S+)",b,re.M):
            if a[2]!='0' or any(w in a[1] or w==a[3] for w in words): line.append(f'{a[1][:8]}{a[2]} {a[3]} hp{a[4]} st{a[6]} a{a[9]}'+(f' S{a[5]}' if a[5]!='0' else ''))
        print(f'+{int(m[1])-t0:4} view {m[2]} |',' | '.join(line))
        x=re.search(r"@208,718 \d+x\d+ '(.*)'\n  2 @",b,re.S)
        if x and x[1]!=old:
            n=x[1][len(old):] if x[1].startswith(old) else x[1]; print('      text:',n[-400:].replace('\n','/')); old=x[1]
