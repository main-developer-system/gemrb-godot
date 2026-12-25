import re
for s in ('gemrb','ours'):
    t=f=None; prev=None; print(s)
    for l in open(f'runs/live/{s}.log',errors='replace'):
        l=l.replace('\0','')
        m=re.match(r'step (\d+) describe',l)
        m2=re.match(r'area frames (\d+)',l); m3=re.match(r'area \w+ time (\d+)',l)
        if m2: f=int(m2[1])
        if m3: g=int(m3[1])
        elif not m: continue
        if m: t=int(m[1])
        if m3 or m: rec=(t,f,g if 'g' in dir() else 0,'m' if m else 'a')
        if s=='gemrb' and m or s=='ours' and m:
            cur=(t,f,globals().get('g',0))
            if prev and cur[0]>prev[0] and f: print('  %6.1fs +%5.1fs fps %.0f ticks/s %.1f'%(t/1000,(t-prev[0])/1000,(f-(prev[1] or 0))*1000/(t-prev[0]),(cur[2]-prev[2])*1000/(t-prev[0])))
            prev=cur
