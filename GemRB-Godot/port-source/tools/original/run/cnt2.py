import re,sys
for s in ('gemrb','ours'):
    t=open(f'runs/live/{s}.log',errors='replace').read().replace('\0','')
    print(s,{n:(len(re.findall(rf'Performattack for {n}',t))) for n in ('Aldric','Imoen','Jaheira','Otyugh','Ooze Mephit')})
    r=re.findall(r'InitRound.*?Name: (\w+).*?Attacks: (\d+)',t); print('  rounds',{n:(sum(x[0]==n for x in r),{x[1] for x in r if x[0]==n}) for n in {x[0] for x in r}})
    print('  results',{k:len(re.findall(k,t)) for k in (r'\[Hit',r'\[Miss',r'Critical Hit',r'Critical Miss')})
